"""Run the live initramfs in an isolated QEMU guest: real USB hotplug,
WPA2 association and DHCP using two mac80211_hwsim radios. No real networks.
"""
import argparse,json,os,pathlib,select,subprocess,tempfile,time
p=argparse.ArgumentParser()
p.add_argument('--qemu',default='qemu-system-x86_64')
p.add_argument('--qemu-data')
p.add_argument('--kernel',required=True)
p.add_argument('--initrd',required=True)
a=p.parse_args()
with tempfile.TemporaryDirectory(dir=os.getcwd(),prefix='.hotplug-') as tmp:
    path=str(pathlib.Path(tmp)/'serial')
    os.mkfifo(path+'.in');os.mkfifo(path+'.out')
    rx=os.open(path+'.out',os.O_RDWR|os.O_NONBLOCK)
    tx=os.open(path+'.in',os.O_RDWR|os.O_NONBLOCK)
    argv=[a.qemu,'-machine','pc,accel=tcg','-smp','2','-m','512','-kernel',a.kernel,'-initrd',a.initrd,
          '-append','rootfstype=ramfs console=ttyS0 rdinit=/bin/sh quiet','-display','none','-chardev','pipe,id=ser,path='+path,'-serial','chardev:ser','-qmp','stdio','-device','qemu-xhci,id=usbctl','-nodefaults','-no-reboot']
    if a.qemu_data:argv[1:1]=['-L',a.qemu_data]
    q=subprocess.Popen(argv,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,bufsize=1)
    transcript=bytearray()
    def wait(marker,timeout=40):
        until=time.monotonic()+timeout
        while marker not in transcript and time.monotonic()<until:
            if q.poll() is not None:raise RuntimeError(q.stderr.read())
            if select.select([rx],[],[],.2)[0]:
                b=os.read(rx,65536)
                transcript.extend(b)
        if marker not in transcript:raise RuntimeError(f'missing {marker!r}\n{transcript.decode(errors="replace")}')
    def line(s):os.write(tx,(s+'\n').encode())
    def cmd(name,args=None):
        q.stdin.write(json.dumps({'execute':name,**({'arguments':args} if args else {})})+'\n');q.stdin.flush()
        while True:
            r=json.loads(q.stdout.readline())
            if 'error' in r:raise RuntimeError(r)
            if 'return' in r:return r['return']
    def step(command,marker,timeout=40):
        # Split the marker in shell source so an echoed input does not pass.
        line(command+' && printf "\\n%s%s\\n" "'+marker[:len(marker)//2]+'" "'+marker[len(marker)//2:]+'"')
        wait(('\r\n'+marker+'\r\n').encode(),timeout)
    try:
        q.stdout.readline();cmd('qmp_capabilities')
        wait(b'~ #',50)
        step('mount -t proc proc /proc; mount -t sysfs sysfs /sys; mount -t devtmpfs devtmpfs /dev; mount -t tmpfs tmpfs /run; ip link set lo up; mkdir -p /run/wifi; modprobe xhci_pci; modprobe ccm; modprobe cmac; modprobe gcm; mdev -df >/run/wifi/mdev.log 2>&1 & sleep 1','READY-HOTPLUG')
        cmd('netdev_add',{'type':'user','id':'usbnet'})
        cmd('device_add',{'driver':'usb-net','id':'usbnic','bus':'usbctl.0','netdev':'usbnet'})
        time.sleep(6)
        step('cat /run/wifi/drivers.log; lsmod | grep -E "cdc_ether|rndis_host"; ip link; test -e /sys/class/net/usb0','HOTPLUG-DRIVER-OK',15)
        print('USB network device dynamically attached and driver loaded: passed',flush=True)
        step('MODALIAS=usb:v2357p0120d0200dc00dsc00dp00icFFiscFFipFFin00 /bin/wifi-hotplug; lsmod | grep rtw88_8821au','RTL8821AU-ALIAS-OK')
        step('modprobe mac80211_hwsim radios=2; wifi list; test -e /sys/class/net/wlan0; test -e /sys/class/net/wlan1','HWSIM-OK')
        line("printf 'network={\\nssid=\"CastingTest\"\\nmode=2\\nfrequency=2412\\nkey_mgmt=WPA-PSK\\npsk=\"cast-test-pass\"\\nproto=RSN\\npairwise=CCMP\\n}\\n' >/run/ap.conf")
        step('wpa_supplicant -B -i wlan1 -c /run/ap.conf -f /run/ap.log; sleep 10; cat /run/ap.log; grep -q AP-ENABLED /run/ap.log','AP-OK')
        line('ip addr add 10.77.0.1/24 dev wlan1')
        line("printf 'start 10.77.0.10\\nend 10.77.0.20\\ninterface wlan1\\nlease_file /run/test.leases\\npidfile /run/test.pid\\noption subnet 255.255.255.0\\n' >/run/dhcp-test.conf")
        step('udhcpd /run/dhcp-test.conf; wifi scan wlan0 >/run/scan; cat /run/scan; grep -q CastingTest /run/scan','SCAN-OK',25)
        step("printf '%s\\n' cast-test-pass | wifi connect-stdin wlan0 CastingTest psk; wifi status wlan0; wifi logs wlan0; ip -4 addr show dev wlan0 | grep 'inet 10.77.0.'",'ASSOCIATION-DHCP-OK',110)
        print('WPA2 scan, association, and DHCP lease: passed',flush=True)
        step('wifi disconnect wlan0; ip -4 addr show dev wlan0; ! ip -4 addr show dev wlan0 | grep -q "inet "','DISCONNECT-OK')
        print('Disconnect cleared IPv4: passed',flush=True)
    finally:
        print(transcript.decode(errors='replace'))
        q.terminate()
        try:q.wait(timeout=3)
        except subprocess.TimeoutExpired:q.kill();q.wait()
        os.close(rx);os.close(tx)
