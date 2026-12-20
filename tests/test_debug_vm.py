"""Interactive SSH integration test against the actual ISO and visible UI.
Uses an isolated guest and local QEMU port forwarding; no real device touched.
Requires QEMU, Pillow, tesseract and pexpect on the test host.
"""
import argparse,json,os,pathlib,re,socket,subprocess,time
import pexpect
from PIL import Image
P=pathlib.Path
ap=argparse.ArgumentParser()
ap.add_argument('--iso',required=True)
ap.add_argument('--qemu',required=True)
ap.add_argument('--qemu-data',required=True)
ap.add_argument('--out',required=True)
a=ap.parse_args();out=P(a.out).resolve();out.mkdir(parents=True,exist_ok=True)
with socket.socket() as s:s.bind(('127.0.0.1',0));port=s.getsockname()[1]
log=out/'serial.log'
hostenv={k:v for k,v in os.environ.items() if k!='LD_LIBRARY_PATH'}
with open(out/'qemu.log','w') as err:
 p=subprocess.Popen([a.qemu,'-L',a.qemu_data,'-machine','pc,accel=tcg','-cpu','qemu64','-smp','2','-m','512','-boot','d','-cdrom',str(P(a.iso).resolve()),'-vga','std','-display','none','-serial','file:'+str(log),'-qmp','stdio','-netdev',f'user,id=n,hostfwd=tcp:127.0.0.1:{port}-:22','-device','e1000,netdev=n','-no-reboot'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=err,text=True,bufsize=1)
 ssh=None
 def cmd(name,args=None):
  p.stdin.write(json.dumps({'execute':name,**({'arguments':args} if args else {})})+'\n');p.stdin.flush()
  while 1:
   line=p.stdout.readline()
   if not line:raise RuntimeError('QEMU exited')
   r=json.loads(line)
   if 'return' in r:return r['return']
   if 'error' in r:raise RuntimeError(r)
 def key(k):
  cmd('human-monitor-command',{'command-line':f'sendkey {k} 50'});time.sleep(.18)
 def type_line(line):
  mapping={' ':'spc','/':'slash','-':'minus','.':'dot','>':'shift-dot','_':'shift-minus',';':'semicolon'}
  for ch in line:key(mapping.get(ch,'shift-'+ch.lower() if ch.isupper() else ch))
  key('ret')
 def shot(name,region=None,digits=False):
  ppm=out/'screen.ppm';cmd('screendump',{'filename':str(ppm)})
  im=Image.open(ppm).convert('L')
  fw,fh=im.size;dw=fw;dh=fw*480//854
  if dh>fh:dh=fh;dw=fh*854//480
  x=(fw-dw)//2;y=(fh-dh)//2
  im=im.crop((x,y,x+dw,y+dh)).resize((854,480),Image.Resampling.BILINEAR)
  im.save(out/(name+'.png'))
  if region:im=im.crop(region).resize(((region[2]-region[0])*3,(region[3]-region[1])*3),Image.Resampling.BICUBIC)
  pic=out/'ocr.png';im.save(pic)
  args=['tesseract',str(pic),'stdout','--psm','7' if region else '6']
  if digits:args+=['-c','tessedit_char_whitelist=0123456789']
  return subprocess.check_output(args,stderr=subprocess.DEVNULL,env=hostenv,text=True).strip()
 def attempt_closed():
  try:
   with socket.create_connection(('127.0.0.1',port),timeout=2) as s:
    s.settimeout(2)
    try:b=s.recv(100)
    except (ConnectionResetError,TimeoutError):b=b''
    return not b.startswith(b'SSH-')
  except OSError:return True
 def enter_debug():
  key('f12')
  deadline=time.monotonic()+12
  while time.monotonic()<deadline:
   line=shot('ready',(100,208,754,265))
   m=re.search(r'(d\d{8})\s*@\s*(\d+\.\d+\.\d+\.\d+)',line)
   if m:return m[1]
   time.sleep(.35)
  raise RuntimeError('No ready command; last OCR: '+repr(line))
 def remote(user):
  nonlocal_dummy=None
  client=pexpect.spawn('/usr/bin/ssh',['-F','/dev/null','-tt','-p',str(port),'-o','UserKnownHostsFile='+str(out/'known_hosts'),'-o','StrictHostKeyChecking=ask','-o','PreferredAuthentications=password','-o','PubkeyAuthentication=no',user+'@127.0.0.1'],encoding='utf-8',timeout=12,env=hostenv,echo=False)
  idx=client.expect(['Are you sure you want to continue connecting','password:',pexpect.EOF,pexpect.TIMEOUT])
  if idx==0:client.sendline('yes');client.expect('password:')
  elif idx!=1:raise RuntimeError('SSH failed before prompting: '+client.before)
  for _ in range(6):
   text=shot('connecting',(120,196,734,259),True)
   pin=re.sub(r'\D','',text)
   if len(pin)==12:break
   time.sleep(.3)
  else:raise RuntimeError('Cannot read twelve-digit password from screen')
  client.sendline(pin);client.expect('casting-debug> ')
  return client
 try:
  json.loads(p.stdout.readline());cmd('qmp_capabilities')
  deadline=time.monotonic()+75
  while time.monotonic()<deadline:
   if log.exists() and 'UI started' in log.read_text(errors='replace'):break
   time.sleep(.3)
  else:raise RuntimeError('Guest did not boot')
  print('BIOS UI boot passed',flush=True);key('ret');time.sleep(1.5)
  assert attempt_closed(),'SSH unexpectedly open at boot';print('SSH disabled at boot',flush=True)
  user=enter_debug();print('Debug Ready screen with unique command and countdown',flush=True)
  ssh=remote(user);ssh.sendline('id');ssh.expect('uid=1500');ssh.expect('casting-debug> ')
  print('Authenticated with displayed one-time PIN, restricted non-root console verified',flush=True)
  time.sleep(.5);assert 'Your device is in Debug Mode' in shot('active')
  ssh.sendline('cat /etc/shadow');ssh.expect('Command not supported');ssh.expect('casting-debug> ')
  ssh.sendline('miracast stop');ssh.expect('Enter the 4-digit code')
  time.sleep(.4);approved=re.sub(r'\D','',shot('protected-command',(120,258,734,312),True));assert len(approved)==4,approved
  wrong='0000' if approved!='0000' else '1111'
  for i in range(3):
   ssh.sendline(wrong)
   if i<2:ssh.expect('Incorrect code')
  ssh.expect('Command cancelled');ssh.expect('casting-debug> ')
  print('Wrong approval codes rejected and arbitrary shell commands blocked',flush=True)
  ssh.sendline('miracast stop');ssh.expect('Enter the 4-digit code')
  time.sleep(.4);approved=re.sub(r'\D','',shot('protected-command-approved',(120,258,734,312),True));assert len(approved)==4,approved
  ssh.sendline(approved);ssh.expect('Requested');ssh.expect('casting-debug> ')
  print('Correct four-digit on-screen code authorizes protected operation',flush=True)
  time.sleep(.5);key('esc');time.sleep(.3);assert 'Press Esc again' in shot('first-escape')
  key('esc');ssh.expect(pexpect.EOF,timeout=8);ssh.close();ssh=None
  assert attempt_closed();print('Double Escape disconnects authenticated client and closes port',flush=True)
  key('meta_l');time.sleep(.3);user2=enter_debug();assert user!=user2
  ssh=remote(user2);ssh.sendline('exit');ssh.expect(pexpect.EOF,timeout=8);ssh.close();ssh=None
  time.sleep(.5);assert attempt_closed()
  print('New one-time account, exit closes session',flush=True)
  key('meta_l');time.sleep(.3);before=enter_debug();time.sleep(26)
  after=enter_debug();assert after!=before
  print('Username rotates after 25 seconds without closing Debug Mode',flush=True)
  key('t');time.sleep(.8)
  shot('local');type_line('echo DEBUG-LOCAL >/dev/ttyS0');time.sleep(.5);assert 'DEBUG-LOCAL' in log.read_text(errors='replace');assert attempt_closed()
  print('T opens local shell and cancels SSH',flush=True)
  cmd('quit');p.wait(timeout=8)
 except Exception:
  try:
   shot('failure')
   key('ctrl-alt-f2');time.sleep(.8)
   type_line('cat /run/ssh-debug/sshd.log >/dev/ttyS0');time.sleep(.5)
  except Exception:pass
  raise
 finally:
  if ssh is not None:ssh.close(force=True)
  if p.poll() is None:p.kill();p.wait()
