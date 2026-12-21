#!/usr/bin/env python3
"""Destructive installer test confined to a new sparse disk image in QEMU.
Never passes any host block device to QEMU."""
import argparse,json,subprocess,time,os,shutil,datetime
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--qemu',required=True,type=Path);p.add_argument('--qemu-data',required=True,type=Path)
p.add_argument('--iso',required=True,type=Path);p.add_argument('--out',required=True,type=Path)
p.add_argument('--ovmf-code',required=True,type=Path);p.add_argument('--ovmf-vars',required=True,type=Path)
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
disk=a.out/'test-disposable.raw'
# Never overwrite a pre-existing image.
with disk.open('xb') as f:f.truncate(4*1024**3)
class VM:
 def __init__(self,name,live=False,uefi=False,rtc=None):
    self.name=name;self.log=a.out/(name+'.serial');self.errors=(a.out/(name+'.errors')).open('w')
    args=[str(a.qemu),'-L',str(a.qemu_data),'-machine','pc,accel=tcg','-cpu','qemu64','-smp','2','-m','768','-vga','std','-display','none','-serial','file:'+str(self.log),'-qmp','stdio','-drive',f'file={disk},format=raw,if=ide,index=0','-no-reboot']
    # Expiry tests intentionally have no NIC: network clock sync must not
    # undo the guest-only simulated future date.
    if rtc:args+=['-nic','none','-rtc','base='+rtc]
    else:args+=['-netdev','user,id=n','-device','e1000,netdev=n']
    if live:args+=['-boot','d','-cdrom',str(a.iso)]
    else:args+=['-boot','c']
    if uefi:
        vars=a.out/(name+'.fd');shutil.copyfile(a.ovmf_vars,vars)
        args+=['-drive',f'if=pflash,format=raw,readonly=on,file={a.ovmf_code}','-drive',f'if=pflash,format=raw,file={vars}']
    self.p=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=self.errors,text=True,bufsize=1)
    self.recv();self.cmd('qmp_capabilities')
 def recv(self):
    l=self.p.stdout.readline()
    if not l:raise RuntimeError('guest closed')
    return json.loads(l)
 def cmd(self,e,args=None):
    self.p.stdin.write(json.dumps({'execute':e,**({'arguments':args} if args else {})})+'\n');self.p.stdin.flush()
    while True:
        r=self.recv()
        if 'error'in r:raise RuntimeError(r)
        if 'return'in r:return r['return']
 def key(self,k):
    self.cmd('human-monitor-command',{'command-line':'sendkey '+k+' 65'});time.sleep(.3)
 def line(self,line):
    mapping={' ':'spc','/':'slash','>':'shift-dot','-':'minus','_':'shift-minus','=':'equal',';':'semicolon',':':'shift-semicolon','.':'dot','&':'shift-7','|':'shift-backslash','!':'shift-1'}
    for c in line:
        k=mapping.get(c,('shift-'+c.lower()) if c.isupper() else c)
        self.cmd('human-monitor-command',{'command-line':'sendkey '+k+' 25'});time.sleep(.048)
    self.key('ret')
 def wait_log(self,needle,timeout=90):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        if self.log.exists() and needle in self.log.read_text(errors='replace'):return
        if self.p.poll() is not None:raise RuntimeError('guest exited')
        time.sleep(.25)
    raise RuntimeError('missing serial '+needle)
 def ocr(self,label):
    image=a.out/(self.name+'-'+label+'.ppm');self.cmd('screendump',{'filename':str(image)})
    return subprocess.check_output(['tesseract',str(image),'stdout','--psm','6'],stderr=subprocess.DEVNULL,env={k:v for k,v in os.environ.items() if k!='LD_LIBRARY_PATH'},text=True).lower()
 def wait_text(self,needle,timeout=45):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        words=self.ocr('last')
        if needle in words:
            shutil.copyfile(a.out/(self.name+'-last.ppm'),a.out/(self.name+'-'+''.join(c if c.isalnum() else '-' for c in needle)+'.ppm'));print(self.name,needle,flush=True);return
        if 'installation unavailable' in words or 'could not configure' in words:raise RuntimeError(words)
        time.sleep(.65)
    raise RuntimeError(f'Expected {needle}: {words}')
 def close(self):
    if self.p.poll() is None:
        try:self.cmd('quit')
        except Exception:pass
        try:self.p.wait(timeout=8)
        except subprocess.TimeoutExpired:self.p.kill()
    self.errors.close()
v=VM('live-bios',live=True)
try:
 v.wait_log('UI started');v.key('right');v.key('ret');v.wait_text('choose the drive')
 v.key('ret');v.wait_text('erase the selected drive')
 v.key('ret');v.wait_text('choose the drive') # default Cancel
 with disk.open('rb') as f:assert f.read(1048576)==bytes(1048576), 'Cancel unexpectedly modified target'
 v.key('ret');v.key('right');v.key('ret')
 try:v.wait_text('installation complete',100)
 except RuntimeError:
    v.key('ctrl-alt-f2');time.sleep(.7);v.line('cat /run/casting-install/status >/dev/ttyS0; cat /run/casting-install/install.log >/dev/ttyS0; echo INSTALL-DIAG >/dev/ttyS0')
    v.wait_log('INSTALL-DIAG',20);raise
 v.key('ret');v.wait_text('restart casting os');v.key('right');v.key('ret');time.sleep(2)
finally:v.close()
v=VM('installed-bios')
try:
 v.wait_log('UI started');v.wait_text('press enter')
 v.key('ret');v.wait_text('select language')
 v.key('ret');v.wait_text('select region')
 v.key('ret');v.wait_text('select time zone')
 v.key('ret');v.wait_text('wi-fi')
 v.key('f10');v.wait_text('name your device')
 v.key('ret');v.wait_text('wallpaper library');v.key('esc');v.wait_text('preferred casting mode')
 v.key('ret');v.wait_text("ready to cast")
 v.key('ret');v.wait_text('kvmcast');time.sleep(1.5)
 # Ambient is the default standby style. It deliberately has no central
 # Standby label, so assert its actual unique content and functional navigation.
 v.key('esc');v.wait_text('change wallpaper');v.wait_text('available to cast')
 v.key('w');v.wait_text('choose wallpaper library');v.key('esc');v.wait_text('change wallpaper')
 v.key('b');time.sleep(1.5);v.key('meta_l');v.wait_text('kvmcast')
 v.key('ctrl-alt-f2');time.sleep(.7);v.line('grep -qx style=2 /run/casting-state/settings/preferences && grep -qx wall_builtin=2 /run/casting-state/settings/preferences && echo PERSIST-OK >/dev/ttyS0');v.wait_log('PERSIST-OK',15)
 v.line('sync');v.line('exit');time.sleep(.4)
finally:v.close()
v=VM('installed-uefi',uefi=True)
try:
 v.wait_log('UI started');v.wait_text('kvmcast');print('Installed BIOS/OOBE and UEFI persistent boot passed.',flush=True)
finally:v.close()

# A guest-only future clock verifies the real installed initramfs expiry path.
# It does not change the runner or host clock.
future=(datetime.datetime.now(datetime.timezone.utc)+datetime.timedelta(days=31)).strftime('%Y-%m-%dT%H:%M:%S')
v=VM('expired-bios',rtc=future)
try:
 v.wait_log('UI started');v.wait_text('finished its course');v.wait_text('update now')
 v.key('esc');v.key('meta_l');v.wait_text('finished its course')
 for key in ('up','up','down','down','left','right','left','right','b','a','meta_l'):v.key(key)
 v.wait_text('kvmcast')
 print('Expired prerelease local recovery sequence accepted.',flush=True)
finally:v.close()
v=VM('expired-again',rtc=future)
try:
 v.wait_log('UI started');v.wait_text('finished its course')
 print('Expiry returns on reboot; bypass is not persisted.',flush=True)
finally:v.close()
