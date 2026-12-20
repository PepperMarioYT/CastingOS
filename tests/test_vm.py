import argparse, json, os, pathlib, shutil, socket, subprocess, sys, time, threading
from PIL import Image, ImageDraw, ImageFont
root=None
q=None
exe=None
iso=None
code_path=None
vars_path=None
env=os.environ.copy()
def pin_from_screen(path):
    # Pairing code is rendered at a known location in the real UI.
    # Compare normal grayscale font templates; no test-only protocol hook or PIN logging.
    im=Image.open(path).convert("L")
    fw,fh=im.size;dw=fw;dh=fw*480//854
    if dh>fh:dh=fh;dw=fh*854//480
    ox=(fw-dw)//2;oy=(fh-dh)//2
    logical=im.crop((ox,oy,ox+dw,oy+dh)).resize((854,480),Image.Resampling.BILINEAR)
    path_font=pathlib.Path(__file__).resolve().parents[1]/"assets/NotoSans-Regular.ttf"
    font=ImageFont.truetype(str(path_font),24)
    cap=-font.getbbox("H",anchor="ls")[1]
    adv=round(font.getlength("0")*64)
    assert all(round(font.getlength(str(i))*64)==adv for i in range(10))
    x0=(854-(8*adv+32)//64)//2
    baseline=383+cap
    result=""
    for i in range(8):
        x=(x0*64+i*adv+32)//64
        top=380;bottom=baseline+4
        left=x;right=(x0*64+(i+1)*adv+32)//64
        crop=logical.crop((left,top,right,bottom))
        actual=list(crop.getdata())
        if max(actual,default=0)<105:raise AssertionError("Pairing code is not visible")
        scores=[]
        for d in range(10):
            sample=Image.new("L",crop.size)
            ImageDraw.Draw(sample).text((0,baseline-top),str(d),font=font,fill=240,anchor="ls")
            predicted=list(sample.getdata())
            score=sum((a-b)**2 for a,b in zip(actual,predicted))/len(actual)
            scores.append(score)
        best=min(range(10),key=scores.__getitem__)
        if scores[best]>3400:raise AssertionError(f"Pairing code match error {scores[best]}")
        result+=str(best)
    return result
def boot(firmware,send,terminal_test=False,wifi_test=False,codec="h264",audio=False,local_audio=False,wfd_radio=False,live_flow=False,experimental_driver=False,share_test=False):
    with socket.socket() as sock:sock.bind(('127.0.0.1',0));port=sock.getsockname()[1]
    with socket.socket() as sock:sock.bind(('127.0.0.1',0));share_port=sock.getsockname()[1]
    log=root/(firmware+'-verified.log')
    args=[str(exe),'-machine','pc,accel=tcg','-cpu','qemu64','-smp','2','-m','512','-boot','d','-cdrom',str(iso),'-vga','std','-display','none','-serial','file:'+str(log),'-qmp','stdio','-netdev',f'user,id=n,hostfwd=tcp:127.0.0.1:{port}-:47567,hostfwd=tcp:127.0.0.1:{share_port}-:47569','-device','e1000,netdev=n','-no-reboot']
    if q:args[1:1]=['-L',str(q)]
    if audio:args+=['-audiodev','driver=wav,id=aud0,path='+str(root/(firmware+'-audio.wav')),'-device','intel-hda','-device','hda-duplex,audiodev=aud0']
    if firmware=="virtio_multi":
        i=args.index('-vga');args[i+1]='none';args+=['-device','virtio-vga,max_outputs=2,xres=1280,yres=800']
    if firmware in ('vmware','uefi_vmware'):
        i=args.index('-vga');args[i+1]='vmware'
    if firmware in ('vmware','uefi_vmware','vmxnet3'):
        i=args.index('-device');args[i+1]='vmxnet3,netdev=n'
    if firmware.endswith('_usb'):
        i=args.index('-boot');del args[i:i+4]
        args+=['-drive','if=none,id=stick,format=raw,readonly=on,file='+str(iso),'-device','qemu-xhci','-device','usb-storage,drive=stick,bootindex=1']
    if firmware.startswith('uefi'):
        code=code_path
        var=root/(firmware+'-vars.fd');shutil.copyfile(vars_path,var)
        args+=['-drive','if=pflash,format=raw,readonly=on,file='+str(code),'-drive','if=pflash,format=raw,file='+str(var)]
    with open(root/(firmware+'-qemu-errors.txt'),'w') as err:
        p=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=err,text=True,bufsize=1,env=env)
        sender=None
        def recv(timeout=5):
            # Standard QMP response is line buffered.
            line=p.stdout.readline()
            if not line:raise RuntimeError('QEMU QMP closed')
            return json.loads(line)
        def cmd(ex,args=None):
            p.stdin.write(json.dumps({'execute':ex,**({'arguments':args} if args else {})})+'\n');p.stdin.flush()
            while True:
                v=recv()
                if 'return'in v:return v['return']
                if 'error'in v:raise RuntimeError(v)
        def key(k,hold=45):
            cmd('human-monitor-command',{'command-line':f'sendkey {k} {hold}'})
            time.sleep(.075)
        def type_line(line, quick=True, enter=True):
            mapping={' ':'spc','/':'slash','>':'shift-dot','<':'shift-comma','-':'minus','_':'shift-minus','=':'equal',';':'semicolon',':':'shift-semicolon','.':'dot','&':'shift-7','"':'shift-apostrophe','|':'shift-backslash'}
            mapping.update({"'":"apostrophe","\\":"backslash","{":"shift-bracket_left","}":"shift-bracket_right","!":"shift-1","+":"shift-equal","*":"shift-8","(":"shift-9",")":"shift-0"})
            for ch in line:
                k=mapping.get(ch,('shift-'+ch.lower()) if ch.isupper() else ch)
                if quick:
                    cmd('human-monitor-command',{'command-line':f'sendkey {k} 25'});time.sleep(.045)
                else:key(k)
            if enter:key('ret')
        def wait_log(marker,timeout=12):
            until=time.monotonic()+timeout
            while time.monotonic()<until:
                if marker in log.read_text(errors='replace'):return
                time.sleep(.2)
            raise RuntimeError('Missing serial marker: '+marker+'; see '+str(log))
        def screen(name):
            path=root/(name+'.ppm');cmd('screendump',{'filename':str(path)})
            im=Image.open(path);im.save(root/(name+'.png'));return path
        try:
            recv();cmd('qmp_capabilities')
            deadline=time.monotonic()+65
            while time.monotonic()<deadline:
                if p.poll() is not None:raise RuntimeError('QEMU exited '+str(p.returncode))
                if log.exists():
                    status=log.read_text(errors='replace')
                    if 'UI started' in status:break
                    if 'no supported framebuffer' in status:
                        screen(firmware+'-failure');raise RuntimeError(f'{firmware}: no supported framebuffer')
                time.sleep(.25)
            else:
                screen(firmware+'-failure');raise RuntimeError(f'{firmware} no UI boot; see logs')
            screen(firmware+'-setup-verified')
            print(firmware,'boot reached UI:',log.read_text().strip(),flush=True)
            def ocr(name):
                path=screen(firmware+'-'+name)
                return subprocess.check_output(['tesseract',str(path),'stdout','--psm','6'],
                    stderr=subprocess.DEVNULL,env={k:v for k,v in os.environ.items() if k!='LD_LIBRARY_PATH'},text=True).lower()
            if live_flow:
                key('right');key('ret');time.sleep(2.5)
                words=ocr('boot-install-no-drive')
                assert 'install casting os' in words and ('installation unavailable' in words or 'looking for suitable drives' in words),words
                key('esc');time.sleep(.5);key('left');time.sleep(.4)
                assert 'try casting os' in ocr('boot-return'), 'Boot preview must return to boot choices'
            cmd('human-monitor-command',{'command-line':'sendkey ret'})
            time.sleep(1.5)
            shot=screen(firmware+'-standby-verified')
            if live_flow:
                original_pin=pin_from_screen(shot)
                key('esc');time.sleep(.5)
                assert 'standby' in ocr('live-standby'), 'Esc opens Standby, not the live boot menu'
                key('meta_l');time.sleep(.5)
                assert pin_from_screen(screen(firmware+'-live-esc-verified'))==original_pin
                key('left');time.sleep(.35);key('ret');time.sleep(2.5)
                words=ocr('live-install-no-drive')
                assert 'install casting os' in words and ('installation unavailable' in words or 'looking for suitable drives' in words),words
                key('esc');time.sleep(.5)
                words=ocr('live-install-return')
                assert 'live session' in words and 'install' in words,words
                key('right');time.sleep(.6);shot=screen(firmware+'-live-cast-return')
                assert len(pin_from_screen(shot))==8,'Receiver must resume after leaving installer'
                print(firmware,'boot installer no-drive guard, one-way live session, Standby and resumed receiver passed',flush=True)
            if terminal_test:
                # Launcher Terminal app should activate VT2 and accept real keyboard commands.
                key('right');key('right');key('ret');time.sleep(.7);key('t');time.sleep(.7)
                screen(firmware+'-terminal-verified')
                type_line('echo local-shell-ok >/dev/ttyS0')
                wait_log('local-shell-ok')
                type_line('iw --version >/dev/ttyS0 2>&1')
                wait_log('iw version')
                type_line('wpa_supplicant -v >/dev/ttyS0 2>&1')
                wait_log('wpa_supplicant v')
                # Resolve a real RTL8821AU USB modalias and load the native
                # driver inside the running guest, without claiming hardware.
                type_line('modprobe usb:v0BDAp0811d0000dc00dsc00dp00icFFiscFFipFFin00')
                type_line('lsmod >/dev/ttyS0')
                wait_log('rtw88_8821au')
                type_line('test -s /lib/firmware/rtw88/rtw8821a_fw.bin.zst && echo rtl-fw-ok >/dev/ttyS0')
                wait_log('rtl-fw-ok')
                print(firmware,'native RTL8821AU USB alias, module load, firmware path: passed',flush=True)
                type_line('modprobe mac80211_hwsim radios=2')
                type_line('wifi list >/dev/ttyS0 2>&1')
                wait_log('phy#0')
                wait_log('phy#1')
                screen(firmware+'-wifi-terminal-verified')
                if wifi_test:
                    # WPA2 AP and DHCP server are confined to two emulated radios.
                    # No test credentials or services are installed in the live image.
                    type_line("printf 'network={\\nssid=\"CastingTest\"\\nmode=2\\nfrequency=2412\\nkey_mgmt=WPA-PSK\\npsk=\"cast-test-pass\"\\nproto=RSN\\npairwise=CCMP\\n}\\n' >/run/ap.conf",True)
                    type_line("wpa_supplicant -B -i wlan1 -c /run/ap.conf -f /run/ap.log >/dev/ttyS0 2>&1",True)
                    type_line("ip addr add 10.77.0.1/24 dev wlan1",True)
                    type_line("printf 'start 10.77.0.10\\nend 10.77.0.20\\ninterface wlan1\\nlease_file /run/test.leases\\npidfile /run/test.pid\\noption subnet 255.255.255.0\\n' >/run/dhcp-test.conf",True)
                    type_line("udhcpd /run/dhcp-test.conf",True)
                    type_line("cat /run/ap.log >/dev/ttyS0",True)
                    wait_log("AP-ENABLED",15)
                    type_line("exit");time.sleep(.6)
                    key("meta_l");key("right");key("right");key("right");key("ret");time.sleep(.6)
                    screen(firmware+'-wifi-adapters')
                    key("ret");time.sleep(11)
                    screen(firmware+'-wifi-networks')
                    key("ret");time.sleep(.5)
                    screen(firmware+'-wifi-password')
                    type_line("cast-test-pass",True);time.sleep(34)
                    screen(firmware+'-wifi-connect')
                    key("ctrl-alt-f2");time.sleep(.6)
                    type_line("wifi status wlan0 >/dev/ttyS0 2>&1; wifi logs wlan0 >/dev/ttyS0 2>&1",True)
                    wait_log("wpa_state=COMPLETED",8)
                    wait_log("inet 10.77.0.",8)
                    print(firmware,"GUI WPA2 association and DHCP lease: passed",flush=True)
                # Terminal exit returns to UI; launcher key returns to Cast.
                type_line('exit');time.sleep(.8)
                key('meta_l');time.sleep(.5)
                shot=screen(firmware+'-returned-verified')
                pin_from_screen(shot)
                print(firmware,'terminal, Wi-Fi tools, two simulated radios, return to launcher: passed',flush=True)
            if experimental_driver:
                key('ctrl-alt-f2');time.sleep(.8)
                type_line('test -s /etc/casting-experimental-8821au && echo EXP-MARKER >/dev/ttyS0')
                wait_log('EXP-MARKER')
                type_line('modprobe usb:v2357p0120d0200dc00dsc00dp00icFFiscFFipFFin00')
                type_line('test -d /sys/module/rtw88_8821au && test ! -d /sys/module/8821au && echo EXP-NATIVE-ONLY >/dev/ttyS0')
                wait_log('EXP-NATIVE-ONLY')
                type_line('modprobe 8821au >/dev/ttyS0 2>&1; test -d /sys/module/8821au && echo EXP-MODULE-OK >/dev/ttyS0')
                wait_log('EXP-MODULE-OK',20)
                type_line('ls /sys/module/8821au/drivers | grep usb: && echo EXP-USB-REGISTERED >/dev/ttyS0')
                wait_log('EXP-USB-REGISTERED')
                type_line('rmmod 8821au; test ! -d /sys/module/8821au && test -d /sys/module/rtw88_8821au && echo EXP-UNLOAD-OK >/dev/ttyS0')
                wait_log('EXP-UNLOAD-OK')
                type_line('wfd-experimental lo; cat /run/wfd/experimental.status >/dev/ttyS0')
                wait_log('Adapter is no longer using rtw88_8821au.')
                print(firmware,'experimental module marker, native-only alias, load, USB driver registration, unload and invalid-interface guard: passed',flush=True)
                type_line('exit');time.sleep(.8);key('meta_l')
                shot=screen(firmware+'-experimental-return-verified')
                pin_from_screen(shot)
            if wfd_radio:
                key('ctrl-alt-f2');time.sleep(.8)
                type_line('modprobe mac80211_hwsim radios=2; echo WFD-RADIOS >/dev/ttyS0',True)
                wait_log('WFD-RADIOS',10)
                type_line('exit');time.sleep(.8);key('meta_l')
                key('ret');key('down');key('ret');time.sleep(.4)
                screen(firmware+'-miracast-ready-verified')
                key('ret')
                try:
                    wait_log('Discover Casting OS in Windows or Android wireless display',15)
                except RuntimeError:
                    key('ctrl-alt-f2');time.sleep(.8)
                    type_line('cat /run/wfd/supplicant.log >/dev/ttyS0; ls /run/wfd/control >/dev/ttyS0; echo WFD-DIAG >/dev/ttyS0',True)
                    wait_log('WFD-DIAG',10)
                    raise
                time.sleep(.5);screen(firmware+'-miracast-discovery-verified')
                key('ctrl-alt-f2');time.sleep(.7)
                type_line('cat /run/wfd/radio.log >/dev/ttyS0; echo WFD-RESULT >/dev/ttyS0',True)
                wait_log('WFD-RESULT',10)
                diagnostic=log.read_text(errors='replace')
                assert 'global: SET wifi_display 1: OK' in diagnostic, diagnostic
                assert 'WFD_SUBELEM_SET 0 000600111c440064: OK' in diagnostic, diagnostic
                assert 'P2P: GET wifi_display: 1' in diagnostic, diagnostic
                assert 'P2P_FIND: OK' in diagnostic or 'P2P_FIND type=social: OK' in diagnostic, diagnostic
                print(firmware,'Miracast Wi-Fi Direct global enable, sink advertisement and discovery using hwsim: passed',flush=True)
                type_line('exit');time.sleep(.7)
                key('esc');time.sleep(1.5);key('meta_l')
                shot=screen(firmware+'-miracast-return-verified')
                pin_from_screen(shot)
            if local_audio:
                # From Cast, two Left presses reach Settings; T opens audio diagnostics.
                key('left');key('left');key('ret');key('t');time.sleep(.4)
                screen(firmware+'-audio-ready-verified')
                key('ret');wait_log('Test tone sent to',8);time.sleep(.3)
                screen(firmware+'-audio-test-verified')
                print(firmware,'local Audio diagnostics test tone: passed',flush=True)
                key('esc');key('esc');key('meta_l');time.sleep(.4)
                shot=screen(firmware+'-standby-verified')
            if share_test:
                sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'scripts'))
                from kvmcast_share import share_media
                key('meta_l');time.sleep(.6);pin=pin_from_screen(screen(firmware+'-share-pin'))
                photo=root/'Test-Wallpaper.png';Image.new('RGB',(640,360),(240,240,240)).save(photo)
                error=[];messages=[]
                def transfer():
                    try:share_media('127.0.0.1',pin,photo,port=share_port,status=messages.append)
                    except Exception as e:error.append(str(e))
                thread=threading.Thread(target=transfer,daemon=True);thread.start()
                for i in range(20):
                    if 'receive media' in ocr('share-approval'):break
                    time.sleep(.4)
                else:raise AssertionError((messages,error))
                key('right');key('ret')
                thread.join(20);assert not thread.is_alive() and not error,(messages,error)
                time.sleep(.5);assert 'saved to media player' in ocr('share-saved')
                key('ret');time.sleep(.6)
                for i in range(7):key('right')
                key('ret');time.sleep(.7)
                assert 'test-wallpaper.png' in ocr('share-library').replace(' ','-'),ocr('share-library-check')
                key('ret');time.sleep(1)
                pic=Image.open(screen(firmware+'-share-photo')).convert('RGB')
                assert min(pic.getpixel((pic.width//2,pic.height//2)))>200,'PNG did not display'
                key('esc');time.sleep(.4);key('w');time.sleep(1);key('esc');time.sleep(.4);key('esc');time.sleep(.7)
                standby=Image.open(screen(firmware+'-share-wallpaper')).convert('L')
                assert 20<standby.getpixel((standby.width//4,standby.height//3))<100, 'Wallpaper was not displayed dimmed'
                key('meta_l');time.sleep(.5);shot=screen(firmware+'-share-return')
                print(firmware,'local approval, live media library, PNG playback and dimmed wallpaper passed',flush=True)
            if send:
                # DHCP may still be a fraction of a second behind the UI start.
                for _ in range(10):
                    try:pin=pin_from_screen(shot);break
                    except AssertionError:time.sleep(.5);shot=screen(firmware+'-standby-verified')
                else:raise RuntimeError('No receiver pairing code displayed')
                sender=subprocess.Popen([sys.executable,'scripts/kvmcast_sender.py','127.0.0.1','--port',str(port),'--pin',pin,'--demo','--frames','120' if terminal_test else '70','--fps','10','--codec',codec]+(['--audio','demo'] if audio else []),env={k:v for k,v in os.environ.items() if k!='LD_LIBRARY_PATH'},stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
                time.sleep(2.5)
                if sender.poll() is not None:raise RuntimeError(sender.stdout.read())
                frame=screen(firmware+'-cast-verified')
                im=Image.open(frame).convert('RGB')
                colorful=sum(max(pix)-min(pix)>50 for pix in list(im.resize((160,90)).getdata()))
                assert colorful>1000, colorful
                print(firmware,'end-to-end KVMCast captured color frame:',colorful,'color pixels in 160x90 sample',flush=True)
                key('f');time.sleep(.25)
                filled=Image.open(screen(firmware+'-fill-verified')).convert('RGB')
                # Source demo background is non-black; after Fill the bottom edges
                # must contain video instead of letterboxing.
                fw,fh=filled.size
                assert min(max(filled.getpixel((5,fh-5))),max(filled.getpixel((fw-6,fh-5))))>5, "Fill mode retained a black border"
                key('f3');time.sleep(.25);screen(firmware+'-stats-verified')
                print(firmware,'Fill and statistics toggles: passed',flush=True)
                key('f3')
                if terminal_test:
                    key('ctrl-alt-f2');time.sleep(.5);screen(firmware+'-stream-terminal-verified')
                    key('ctrl-alt-f1');time.sleep(.6)
                    ret=screen(firmware+'-stream-returned-verified')
                    rr=Image.open(ret).convert('RGB').resize((160,90))
                    assert sum(max(p)-min(p)>50 for p in rr.getdata())>1000
                    print(firmware,'terminal shortcut and return during live video: passed',flush=True)
                output=sender.communicate(timeout=35)[0];assert sender.returncode==0,output
                print(output,flush=True)
                time.sleep(.5);screen(firmware+'-disconnected-verified')
            cmd('quit');p.wait(timeout=8)
        finally:
            if sender and sender.poll() is None:sender.kill();sender.wait()
            if p.poll() is None:p.kill();p.wait()
if __name__=='__main__':
    ap=argparse.ArgumentParser(description="Boot and video integration checks; requires QEMU and Pillow. Run from the project directory.")
    ap.add_argument("--iso",type=pathlib.Path,default=pathlib.Path("build/CastingOS-0.6.1-x86_64.iso"))
    ap.add_argument("--out",type=pathlib.Path,default=pathlib.Path("build/vm-tests"))
    ap.add_argument("--qemu",default="qemu-system-x86_64")
    ap.add_argument("--qemu-data",type=pathlib.Path)
    ap.add_argument("--ovmf-code",type=pathlib.Path,default=pathlib.Path("/usr/share/OVMF/OVMF_CODE_4M.fd"))
    ap.add_argument("--ovmf-vars",type=pathlib.Path,default=pathlib.Path("/usr/share/OVMF/OVMF_VARS_4M.fd"))
    ap.add_argument("--terminal",action="store_true",help="Exercise terminal, hwsim Wi-Fi devices and active-stream switching in BIOS test")
    ap.add_argument("--wifi",action="store_true",help="Exercise Wi-Fi GUI with simulated WPA2 AP and DHCP")
    ap.add_argument("--codec",choices=["jpeg","h264","lossless"],default="h264")
    ap.add_argument("--audio",action="store_true",help="Attach virtual Intel HDA sound card and send test tone")
    ap.add_argument("--experimental-driver",action="store_true",help="Load and unload the bundled experimental module in a guest (no real USB adapter)")
    ap.add_argument("--wfd-radio",action="store_true",help="Exercise Wi-Fi Direct discovery on an emulated radio")
    ap.add_argument("--live-flow",action="store_true",help="Test boot and live installer previews, and one-way live navigation (requires tesseract)")
    ap.add_argument("--share",action="store_true",help="Test local approval, photo playback and wallpaper")
    ap.add_argument("--local-audio",action="store_true",help="Exercise local UI sound-test button (requires --audio)")
    ap.add_argument("firmwares",nargs="*",default=["bios","uefi","bios_usb","uefi_usb","vmxnet3"])
    a=ap.parse_args()
    root=a.out.resolve();root.mkdir(parents=True,exist_ok=True)
    q=a.qemu_data;exe=a.qemu;iso=a.iso.resolve();code_path=a.ovmf_code;vars_path=a.ovmf_vars
    for f in a.firmwares:
        if f not in ("bios","uefi","bios_usb","uefi_usb","vmware","uefi_vmware","vmxnet3","virtio_multi"):ap.error("Unknown firmware test "+f)
        boot(f,f in ("bios","vmware","uefi_vmware","vmxnet3","virtio_multi"),(a.terminal or a.wifi) and f=="bios",a.wifi and f=="bios",a.codec,a.audio,a.local_audio,a.wfd_radio,a.live_flow,a.experimental_driver,a.share)
