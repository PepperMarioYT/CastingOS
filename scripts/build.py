#!/usr/bin/env python3
"""Build a live x86-64 Casting OS ISO from a distro kernel and BusyBox.
Run on Linux; no privileged commands, disk writes, or mounts are performed.
"""
import argparse, gzip, hashlib, lzma, os, re, shlex, shutil, stat, subprocess, time, zipfile
from pathlib import Path

PROJECT=Path(__file__).resolve().parents[1]
MODULES=["evdev","uinput","usbhid","hid_generic","xhci_pci","ehci_pci","ohci_pci","uhci_hcd",
         "i915","bochs","virtio_pci","virtio_gpu","vmwgfx",
         "e1000","e1000e","r8169","tg3","virtio_net","8139too","atl1c","alx",
         "vmxnet3","pcnet32","sky2","forcedeth","b44","via_rhine","r8152","asix","ax88179_178a","cdc_ether","cdc_ncm","r8188eu","r8192e_pci","r8723bs","vt6656_stage",
         "ccm","cmac","gcm","ctr","crypto_null","aesni_intel","arc4","af_alg","algif_skcipher","algif_hash","algif_aead",
         "rtc_cmos","snd_hda_intel","snd_hda_codec_realtek","snd_hda_codec_generic","snd_hda_codec_hdmi","snd_hda_codec_conexant","snd_hda_codec_idt","snd_intel8x0","snd_atiixp","snd_usb_audio","snd_ens1371","snd_ac97_codec","usb_storage","uas","sd_mod","vfat","exfat","ntfs3","ext4","nls_cp437","nls_iso8859_1","nls_utf8","nls_ascii","isofs","sr_mod","ahci","ata_piix","pata_acpi","pata_amd","pata_via","virtio_blk","nvme","nvme_core","usb_storage","uas","md_mod","raid_class","rc_core","ir_rc6_decoder","ir_nec_decoder","ir_rc5_decoder","ene_ir","ite_cir","nuvoton_cir","mceusb"]
def run(*args):
    print("+",shlex.join(map(str,args)),flush=True)
    subprocess.run(list(map(str,args)),check=True)
def write(path,data):
    path.parent.mkdir(parents=True,exist_ok=True);path.write_text(data)
def clear(path):
    if path.exists():shutil.rmtree(path)
    path.mkdir(parents=True)
def find_tool(name,override=None):
    path=str(override) if override else shutil.which(name)
    if not path:raise SystemExit(f"Missing {name}. See README for dependencies.")
    return path
def newc(root,output):
    """Emit deterministic unprivileged newc archive with virtual console nodes."""
    with gzip.GzipFile(filename="",fileobj=output.open("wb"),mode="wb",mtime=0,compresslevel=6) as f:
        number=0
        def add(name,mode,data=b"",major=0,minor=0):
            nonlocal number
            number+=1
            filename=name.encode()+b"\0"
            fields=(number,mode,0,0,2 if stat.S_ISDIR(mode) else 1,0,len(data),0,0,major,minor,len(filename),0)
            f.write(b"070701"+b"".join(f"{v:08x}".encode() for v in fields));f.write(filename)
            f.write(b"\0"*((-110-len(filename))%4));f.write(data);f.write(b"\0"*((-len(data))%4))
        add(".",stat.S_IFDIR|0o755)
        for p in sorted(root.rglob("*")):
            st=p.lstat(); name=str(p.relative_to(root))
            if p.is_symlink():data=os.readlink(p).encode()
            elif p.is_file():data=p.read_bytes()
            elif p.is_dir():data=b""
            else:continue
            add(name,st.st_mode,data)
        add("dev/console",stat.S_IFCHR|0o600,major=5,minor=1)
        add("dev/null",stat.S_IFCHR|0o666,major=1,minor=3)
        add("TRAILER!!!",0)
def modules(src,root,version,depmod):
    # A distro kernel package may not have generated modules.dep yet.
    deps=src/"modules.dep"
    if not deps.exists():
        # Only depmod's text index is needed. A custom unpacked kernel tree is writable.
        # Avoid writing into the host's installed module tree.
        base=src.parent.parent.parent if src.parent.parent.name=="lib" else None
        if src.parent.name!="modules" or not base:raise SystemExit("Provide modules.dep, or an unpacked ROOT/lib/modules/VERSION directory")
        if src.parent.parent.parent.name=="usr":base=src.parent.parent.parent.parent
        # depmod recognizes /lib/modules, not /usr/lib/modules, on older hosts.
        symlink=base/"lib"
        if not symlink.exists():symlink.symlink_to("usr/lib")
        run(depmod,"-b",base,version)
    if not deps.exists():raise SystemExit(f"Module dependency index not found: {deps}")
    database={}
    for entry in deps.read_text().splitlines():
        key,sep,value=entry.partition(":")
        if sep:database[key]=value.split()
    def name(k):
        return k.rsplit("/",1)[-1].split(".ko",1)[0].replace("-","_")
    byname={name(k):k for k in database}
    # 0.3.1 exists specifically for this USB adapter: fail rather than silently
    # generating an image using the previous kernel without its native driver.
    if "rtw88_8821au" not in byname:
        raise SystemExit("Kernel lacks rtw88_8821au; use the matching backports kernel described in README.")
    paths=set()
    def include(k):
        if k in paths:return
        if k not in database:raise ValueError("Unindexed module "+k)
        paths.add(k)
        for d in database[k]:include(d)
    for m in MODULES:
        if m in byname:include(byname[m])
        else:print("Module absent or built in:",m)
    # Full in-tree wireless driver set, including Intel opmodes and helpers.
    for k in database:
        if k.startswith("kernel/drivers/net/wireless/"):include(k)
        if k.startswith("kernel/sound/") and "/snd-hda-codec-" in k:include(k)
    include(byname["rtw88_8821au"])
    dst=root/"lib/modules"/version
    dst.mkdir(parents=True)
    def unpacked(k):return k.removesuffix(".xz").removesuffix(".zst").removesuffix(".gz")
    for k in sorted(paths):
        a=src/k;b=dst/unpacked(k);b.parent.mkdir(parents=True,exist_ok=True)
        if k.endswith(".xz"):b.write_bytes(lzma.decompress(a.read_bytes()))
        elif k.endswith(".gz"):b.write_bytes(gzip.decompress(a.read_bytes()))
        elif k.endswith(".zst"):
            with b.open("wb") as f:subprocess.run(["zstd","-dc",a],stdout=f,check=True)
        else:shutil.copyfile(a,b)
    write(dst/"modules.dep","".join(unpacked(k)+": "+" ".join(unpacked(d) for d in database[k])+"\n" for k in sorted(paths)))
    for name_ in ("modules.builtin","modules.builtin.modinfo","modules.alias","modules.softdep"):
        if (src/name_).exists():shutil.copyfile(src/name_,dst/name_)
    print(f"Included {len(paths)} kernel modules (uncompressed for BusyBox).")
def experimental_driver(module,source,root,version):
    """Bundle an explicitly supplied, kernel-matched module only.
    Do not register experimental USB aliases for automatic hotplug."""
    if not module.is_file() or not source.is_file():
        raise SystemExit("Experimental module and its corresponding source ZIP are required")
    if module.name!="8821au.ko":
        raise SystemExit("Expected an uncompressed 8821au.ko")
    try:
        info=subprocess.check_output(["readelf","-p",".modinfo",str(module)],text=True)
        header=subprocess.check_output(["readelf","-h",str(module)],text=True)
    except (OSError,subprocess.CalledProcessError) as exc:
        raise SystemExit(f"Invalid kernel module: {exc}")
    entries={}
    for line in info.splitlines():
        m=re.search(r"\]\s+(\w+)=(.*)$",line)
        if m:entries.setdefault(m[1],[]).append(m[2])
    vermagic=entries.get("vermagic",[""])[0].split()
    if not vermagic or vermagic[0]!=version:
        raise SystemExit(f"Experimental module vermagic must match {version}")
    if "Advanced Micro Devices X86-64" not in header or "ELF64" not in header:
        raise SystemExit("Experimental module is not an x86-64 ELF")
    if entries.get("name")!=["8821au"] or not any("GPL" in x for x in entries.get("license",[])):
        raise SystemExit("Expected GPL 8821au module")
    if not any(x.upper().startswith("USB:V2357P0120") for x in entries.get("alias",[])):
        raise SystemExit("Experimental module lacks TP-Link 2357:0120 USB alias")
    with zipfile.ZipFile(source) as z:
        names=z.namelist()
        if z.testzip() is not None or not any(n.endswith("/Makefile") or n=="Makefile" for n in names) or not any(n.endswith("/os_dep/linux/usb_intf.c") or n=="os_dep/linux/usb_intf.c" for n in names):
            raise SystemExit("Provide the corresponding complete driver source ZIP")
    dst=root/"lib/modules"/version
    dep=dst/"modules.dep"
    lines=dep.read_text().splitlines()
    available={line.split(":",1)[0].rsplit("/",1)[-1].split(".ko",1)[0].replace("-","_"):line.split(":",1)[0] for line in lines}
    builtin=dst/"modules.builtin"
    builtins={n.rsplit("/",1)[-1].split(".ko",1)[0].replace("-","_") for n in builtin.read_text().splitlines()} if builtin.exists() else set()
    deps=[]
    for name in entries.get("depends",[""])[0].split(","):
        if not name:continue
        name=name.replace("-","_")
        if name in available:deps.append(available[name])
        elif name not in builtins:raise SystemExit(f"Experimental driver dependency not packaged: {name}")
    (dst/"extra").mkdir(exist_ok=True)
    shutil.copy2(module,dst/"extra/8821au.ko")
    with dep.open("a") as f:f.write("extra/8821au.ko: "+" ".join(deps)+"\n")
    write(root/"etc/casting-experimental-8821au",f"version={version}\nsha256={hashlib.sha256(module.read_bytes()).hexdigest()}\n")
    print("EXPERIMENTAL driver bundled: 8821au; automatic hotplug aliases unchanged.",flush=True)

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--kernel",type=Path,required=True,help="vmlinuz-VERSION")
    ap.add_argument("--modules",type=Path,required=True,help="Matching lib/modules/VERSION")
    ap.add_argument("--busybox",type=Path,default=Path("/usr/bin/busybox"),help="Static x86-64 BusyBox")
    ap.add_argument("--grub-dir",type=Path,default=Path("/usr/lib/grub"))
    ap.add_argument("--depmod")
    ap.add_argument("--tools",type=Path,help="Optional directory containing grub-mkimage, xorriso, mformat, mmd, mcopy")
    ap.add_argument("--wifi-root",type=Path,help="Extracted Debian firmware and wireless tools tree (see README)")
    ap.add_argument("--experimental-driver",type=Path,help="Optional kernel-matched 8821au.ko")
    ap.add_argument("--experimental-driver-source",type=Path,help="Corresponding complete driver source ZIP")
    ap.add_argument("--without-experimental-driver",action="store_true",help="Build without the optional experimental driver")
    ap.add_argument("--installer-root",type=Path,required=True,help="Extracted Debian installer tool packages")
    ap.add_argument("--output",type=Path,default=PROJECT/"build")
    ap.add_argument("--release-sequence",type=int,default=1)
    ap.add_argument("--release-name",default="0.7-beta1")
    ap.add_argument("--release-epoch",type=int,help="UTC release timestamp in seconds; prerelease expiry starts here")
    ap.add_argument("--update-public-key",type=Path,help="Release Ed25519 PUBLIC key (never a private key)")
    a=ap.parse_args()
    import re
    if not 1<=a.release_sequence<=999999 or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,47}",a.release_name):
        ap.error("Invalid release identity")
    is_prerelease=bool(re.search(r"-(?:alpha|beta|rc)[0-9]*$",a.release_name))
    release_epoch=a.release_epoch if a.release_epoch is not None else int(time.time())
    if not 1704067200<=release_epoch<=4102444800:
        ap.error("Invalid release timestamp")
    if a.without_experimental_driver and (a.experimental_driver or a.experimental_driver_source):ap.error("Cannot combine --without-experimental-driver with explicit driver assets")
    if not a.without_experimental_driver and not a.experimental_driver and not a.experimental_driver_source:
        local=PROJECT/"experimental-driver"
        if (local/"8821au.ko").is_file() and (local/"8821au-corresponding-source.zip").is_file():
            a.experimental_driver=local/"8821au.ko";a.experimental_driver_source=local/"8821au-corresponding-source.zip"
    if bool(a.experimental_driver)!=bool(a.experimental_driver_source):ap.error("Supply both experimental module and source ZIP")
    if a.kernel.name!="vmlinuz-"+a.modules.name:ap.error("Kernel filename must match the modules directory version")
    for p in (a.kernel,a.busybox,a.modules):
        if not p.exists():ap.error(f"Missing {p}")
    def tool(n):return find_tool(n,a.tools/n if a.tools else None)
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
    if out in (Path("/"),Path.home(),PROJECT):ap.error("Choose a dedicated build output directory")
    root=out/"rootfs";tree=out/"iso-root";clear(root);clear(tree)
    for d in ("bin","sbin","usr/bin","usr/sbin","etc","proc","sys","dev","run","tmp","root","lib64"): (root/d).mkdir(parents=True,exist_ok=True)
    shutil.copyfile(a.busybox,root/"bin/busybox");(root/"bin/busybox").chmod(0o755)
    for app in ["sh","mount","umount","modprobe","mdev","ip","udhcpc","grep","cat","sleep","poweroff","reboot","dmesg","ls","echo","sync","ifconfig","uname","free","ps","openvt","chvt","setsid","cttyhack","stty","clear","ash","lsmod","rmmod","modinfo","ping","route","netstat","nslookup","head","tail","wc","sed","awk","sort","cut","tr","find","readlink","chmod","mkdir","rm","kill","killall","vi","less","more","tty","which","env","id","date","basename","printf","test","od","rmdir","timeout","udhcpd","dirname","blockdev","findfs","sha256sum","cp","mv","touch","df","cmp","dd","stat","unzip"]:
        (root/"bin"/app).symlink_to("busybox")
    write(root/"etc/passwd","root:x:0:0:root:/root:/bin/sh\nnobody:x:65534:65534:nobody:/nonexistent:/bin/false\n")
    write(root/"etc/group","root:x:0:\naudio:x:29:\nnogroup:x:65534:\n")
    # Kernel request_module uses the conventional /sbin/modprobe path.
    (root/"sbin/modprobe").symlink_to("../bin/busybox")
    shutil.copy2(PROJECT/"rootfs/init",root/"init");shutil.copy2(PROJECT/"rootfs/udhcpc.script",root/"etc/udhcpc.script")
    shutil.copy2(PROJECT/"rootfs/terminal",root/"bin/terminal")
    for script in ("wifi-event","wifi-hotplug","wifi-rescan","wfd-dhcp","diagnostic-export","wfd-experimental","casting-install","casting-state","casting-update","update-engine","casting-wallpapers"):
        shutil.copy2(PROJECT/"rootfs"/script,root/"bin"/script)
    shutil.copy2(PROJECT/"rootfs/mdev.conf",root/"etc/mdev.conf")
    shutil.copy2(PROJECT/"wallpapers/manifest.txt",root/"etc/casting-wallpapers")
    if a.wifi_root:
        from wifi_bundle import bundle
        bundle(a.wifi_root.resolve(),root)
        if not (root/"lib/firmware/rtw88/rtw8821a_fw.bin.zst").is_file():
            raise SystemExit("RTL8821AU firmware missing from Wi-Fi package tree")
        shutil.copy2(PROJECT/"rootfs/wifi",root/"bin/wifi")
    else: print("WARNING: Wi-Fi modules only; no firmware or connection tools. See --wifi-root.")
    native_atlas=PROJECT/"build/generated/font_native.h"
    run("python3",PROJECT/"scripts/generate_font.py","--native",native_atlas)
    run("gcc","-std=c11","-O2","-Wall","-Wextra","-Werror","-static","-s","-I"+str(native_atlas.parent),PROJECT/"src/casting.c",PROJECT/"src/media_share.c",PROJECT/"src/kvmcast.c",PROJECT/"src/wifi_ui.c",PROJECT/"src/outputs.c",PROJECT/"src/wfd_client.c","-lz","-lm","-o",root/"bin/casting-ui")
    run(root/"bin/casting-ui","--self-test")
    run("gcc","-std=c11","-O2","-Wall","-Wextra","-Werror","-s",PROJECT/"src/casting_clock.c","-o",root/"bin/casting-clock")
    if not a.wifi_root:raise SystemExit("0.6 media runtime requires --wifi-root for the matching libc loader")
    from media_bundle import build as bundle_media
    bundle_media(PROJECT,root)
    from wfd_bundle import bundle as bundle_wfd
    bundle_wfd(PROJECT,root)
    from debug_bundle import bundle as bundle_debug
    bundle_debug(PROJECT,root)
    from update_bundle import bundle as bundle_update
    bundle_update(PROJECT,root,a.grub_dir.resolve(),a.update_public_key)
    write(root/"etc/casting-release",f"{a.release_sequence} {a.release_name}\n")
    if is_prerelease:
        write(root/"etc/casting-prerelease",f"{a.release_name} {release_epoch}\n")
    from install_bundle import bundle as bundle_install
    bundle_install(PROJECT,root,a.installer_root.resolve(),a.grub_dir.resolve())
    # IANA rules, country names, and representative city entries; no network needed.
    tz=Path("/usr/share/zoneinfo")
    dest=root/"usr/share/zoneinfo";dest.mkdir(parents=True,exist_ok=True)
    for tab in ("zone.tab","iso3166.tab","UTC"):shutil.copy2(tz/tab,dest/tab)
    for line in (tz/"zone.tab").read_text().splitlines():
        if not line or line.startswith("#"):continue
        name=line.split("\t")[2];target=dest/name;target.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(tz/name,target)
    modules(a.modules.resolve(),root,a.modules.name,a.depmod or find_tool("depmod"))
    if a.experimental_driver:experimental_driver(a.experimental_driver,a.experimental_driver_source,root,a.modules.name)
    else:print("Experimental driver not bundled: modal displays the prerequisite without changing drivers.",flush=True)
    archive=out/"initramfs.cpio.gz";newc(root,archive)
    write(out/"release",f"{a.release_sequence} {a.release_name}\n")
    shutil.copyfile(a.kernel,out/"vmlinuz")
    (tree/"boot/grub/i386-pc").mkdir(parents=True)
    shutil.copyfile(archive,tree/"boot/initramfs.cpio.gz");shutil.copyfile(a.kernel,tree/"boot/vmlinuz");shutil.copyfile(out/"release",tree/"boot/release")
    write(tree/"casting-os.marker","Casting OS\n")
    (tree/"doc").mkdir()
    for doc in ("README.md","THIRD_PARTY.md","LICENSE-PLAN.md","WIFI-PACKAGES.txt","KERNEL-PACKAGES.txt","MEDIA-DEPENDENCIES.txt","WFD-DEPENDENCIES.txt","DEBUG-DEPENDENCIES.txt","DEBUG-MODE.md","EXPERIMENTAL-DRIVER.md","MIRACAST.md","ALPHA-NOTES.md","BETA-NOTES.md","RELEASE-PLAN-0.7.md"):
        if (PROJECT/doc).is_file():shutil.copyfile(PROJECT/doc,tree/"doc"/doc)
    if (PROJECT/"third-party-notices").is_dir():shutil.copytree(PROJECT/"third-party-notices",tree/"third-party-notices")
    if a.experimental_driver:
        (tree/"third-party-notices").mkdir(exist_ok=True)
        shutil.copy2(a.experimental_driver_source,tree/"third-party-notices/8821au-corresponding-source.zip")
    preview=out/"boot-preview";preview.mkdir(exist_ok=True)
    run(root/"bin/casting-ui","--preview",preview)
    from PIL import Image
    splash=Image.open(preview/"boot.ppm").convert("RGB");splash.paste((50,50,50),(272,290,582,295))
    boot_canvas=Image.new("RGB",(1024,768));splash=splash.resize((1024,576),Image.Resampling.BILINEAR);boot_canvas.paste(splash,(0,96));boot_canvas.save(tree/"boot/grub/splash.png")
    shutil.copyfile(a.grub_dir.parent.parent/"share/grub/ascii.pf2",tree/"boot/grub/ascii.pf2")
    write(tree/"boot/grub/grub.cfg",'''set default=0
set timeout_style=hidden
set timeout=1
insmod all_video
set gfxmode=1024x768,800x600,auto
if loadfont $prefix/ascii.pf2; then
    terminal_output gfxterm
    background_image $prefix/splash.png
fi
set gfxpayload=keep
menuentry "Casting OS (live)" {
    linux /boot/vmlinuz rootfstype=ramfs quiet loglevel=3 console=ttyS0,115200 console=tty0 vt.global_cursor_default=0
    initrd /boot/initramfs.cpio.gz
}
menuentry "Casting OS (safe graphics)" {
    terminal_output console
    set gfxpayload=text
    echo "Loading Casting OS kernel..."
    linux /boot/vmlinuz rootfstype=ramfs loglevel=4 casting.safe=1 console=ttyS0,115200 console=tty0 vt.global_cursor_default=0
    echo "Loading live system into RAM..."
    initrd /boot/initramfs.cpio.gz
}
''')
    early=out/"early.cfg"
    write(early,'''search --no-floppy --file --set=root /casting-os.marker
set prefix=($root)/boot/grub
configfile $prefix/grub.cfg
''')
    grub=tool("grub-mkimage")
    common=["normal","linux","configfile","search","search_fs_file","iso9660","fat","part_gpt","part_msdos","all_video","echo","test","terminal","gfxterm","gfxterm_background","png","font","reboot","halt","loadenv"]
    for plat in ("i386-pc","x86_64-efi"):
        if not (a.grub_dir/plat).is_dir():raise SystemExit(f"Missing GRUB platform {plat}")
    run(grub,"-d",a.grub_dir/"i386-pc","-O","i386-pc-eltorito","-p","/boot/grub","-c",early,"-o",tree/"boot/grub/i386-pc/eltorito.img","biosdisk",*common)
    installgrub=tree/"boot/install-grub";installgrub.mkdir()
    iearly=out/"installed-early.cfg"
    write(iearly,"search --no-floppy --file --set=root /casting-installed.marker\nset prefix=($root)/boot/grub\nconfigfile $prefix/grub.cfg\n")
    shutil.copy2(a.grub_dir/"i386-pc/boot.img",installgrub/"boot.img")
    run(grub,"-d",a.grub_dir/"i386-pc","-O","i386-pc","-p","/boot/grub","-c",iearly,"-o",installgrub/"core.img","biosdisk",*common)
    run(grub,"-d",a.grub_dir/"x86_64-efi","-O","x86_64-efi","-p","/boot/grub","-c",iearly,"-o",installgrub/"BOOTX64.EFI",*common)
    # A trial is consumed before starting its kernel. A failed boot therefore
    # selects the known-good active slot on the next restart.
    cfg="""set timeout_style=hidden
set timeout=2
set active_slot=A
set next_slot=
if [ -f $prefix/grubenv ]; then load_env -f $prefix/grubenv; fi
if [ "$active_slot" = B ]; then
    set default=slot-b
else
    set default=slot-a
fi
if [ ! -f /boot/slots/A/ready ]; then set default=slot-b; fi
if [ ! -f /boot/slots/B/ready ]; then set default=slot-a; fi
set trial_slot=
if [ "$next_slot" = A -o "$next_slot" = B ]; then
    set trial_slot=$next_slot
    set next_slot=
    if save_env -f $prefix/grubenv next_slot; then
        if [ "$trial_slot" = A -a -f /boot/slots/A/ready ]; then set default=trial-a; fi
        if [ "$trial_slot" = B -a -f /boot/slots/B/ready ]; then set default=trial-b; fi
    else
        set trial_slot=
    fi
fi
insmod all_video
set gfxmode=1024x768,800x600,auto
if loadfont $prefix/ascii.pf2; then
    terminal_output gfxterm
    background_image $prefix/splash.png
fi
set gfxpayload=keep
"""
    for slot in ("A","B"):
        lower=slot.lower()
        for role in ("slot","trial","safe"):
            flag=" casting.trial=1" if role=="trial" else " casting.safe=1" if role=="safe" else ""
            title=f"Casting OS (slot {slot})" if role=="slot" else f"Casting OS ({role} {slot})"
            cfg+=f'if [ -f /boot/slots/{slot}/ready ]; then\n'
            if role=="trial":cfg+=f'if [ "$trial_slot" = {slot} ]; then\n'
            cfg+=f'menuentry "{title}" --id {role}-{lower} {{\n'
            if role=="safe":cfg+='    terminal_output console\n    set gfxpayload=text\n'
            cfg+=f'    linux /boot/slots/{slot}/vmlinuz rootfstype=ramfs quiet loglevel=3 casting.installed=1 casting.state=@STATE_UUID@ casting.slot={slot}{flag} console=ttyS0,115200 console=tty0 vt.global_cursor_default=0\n'
            cfg+=f'    initrd /boot/slots/{slot}/initramfs.cpio.gz\n}}\n'
            if role=="trial":cfg+='fi\n'
            cfg+='fi\n'
    write(installgrub/"installed.cfg",cfg)
    paths=["boot/vmlinuz","boot/initramfs.cpio.gz","boot/release","boot/grub/ascii.pf2","boot/grub/splash.png",*[f"boot/install-grub/{n}" for n in ("boot.img","core.img","BOOTX64.EFI","installed.cfg")]]
    write(tree/"boot/install-payload.sha256","".join(f"{hashlib.sha256((tree/n).read_bytes()).hexdigest()}  {n}\n" for n in paths))
    efi=out/"BOOTX64.EFI"
    run(grub,"-d",a.grub_dir/"x86_64-efi","-O","x86_64-efi","-p","/boot/grub","-c",early,"-o",efi,*common)
    (tree/"EFI/BOOT").mkdir(parents=True,exist_ok=True);shutil.copyfile(efi,tree/"EFI/BOOT/BOOTX64.EFI")
    img=out/"efi.img";img.write_bytes(b"");os.truncate(img,16*1024*1024)
    run(tool("mformat"),"-i",img,"::")
    run(tool("mmd"),"-i",img,"::/EFI","::/EFI/BOOT")
    run(tool("mcopy"),"-i",img,efi,"::/EFI/BOOT/BOOTX64.EFI")
    iso=out/f"CastingOS-{a.release_name}-x86_64.iso"
    run(tool("xorriso"),"-as","mkisofs","-R","-J","-V","CASTING_OS","-o",iso,
        "--grub2-mbr",a.grub_dir/"i386-pc/boot_hybrid.img","-partition_offset","16",
        "-append_partition","2","0xef",img,"-appended_part_as_gpt",
        "-b","boot/grub/i386-pc/eltorito.img","-no-emul-boot","-boot-load-size","4","-boot-info-table","--grub2-boot-info",
        "-eltorito-alt-boot","-e","--interval:appended_partition_2:all::","-no-emul-boot",tree)
    print(f"Built {iso} ({iso.stat().st_size/1048576:.1f} MiB)")
if __name__=="__main__":main()
