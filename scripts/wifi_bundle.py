"""Copy kernel Wi-Fi firmware and the minimal Debian userspace runtime.
Source tree is extracted from signed Debian packages, not host OS libraries.
Firmware is individually zstd-compressed for CONFIG_FW_LOADER_COMPRESS_ZSTD.
"""
import os
import hashlib
import pathlib
import shutil
import subprocess

# Wi-Fi directories (no unrelated GPU, sound, Bluetooth or video blobs).
DIRS={"ath6k","ath9k_htc","ath10k","ath11k","ath12k","ar3k","brcm","cypress",
      "libertas","mrvl","mwl8k","mediatek","rtlwifi","rtw88","rtw89","realtek",
      "ti-connectivity","zd1211","nxp","wfx","qca","rtl_nic","ene-ub6250"}
PREFIX=("iwlwifi-","ipw2100-","ipw2200-","rt2","rt3","rt7","htc_","carl9170",
        "ar5523","wil6210","lbtf_","agere_","vntwusb","wsm_")
LIBS=("ld-linux-x86-64.so.2","libc.so.6","libm.so.6","libnl-3.so.200",
      "libnl-genl-3.so.200","libnl-route-3.so.200","libpcsclite.so.1",
      "libssl.so.3","libcrypto.so.3","libdbus-1.so.3","libsystemd.so.0",
      "libcap.so.2","libreadline.so.8","libtinfo.so.6","libzstd.so.1","libz.so.1")

def chosen(p):
    parts=p.parts
    if len(parts)==1:return p.name.startswith(PREFIX)
    if parts[0] not in DIRS:return False
    # Prioritize x86 laptop/client cards over embedded SoC/router firmware.
    if parts[0]=="ath11k" and parts[1] not in ("QCA6390","WCN6855","QCA2066","QCA6698AQ"):return False
    if parts[0]=="ath10k" and parts[1] in ("WCN3990","QCA4019"):return False
    if parts[0]=="mediatek" and parts[1].startswith(("mt798","mt7996","mt7915","mt7916","mt7622","BT_","BT_RAM")):return False
    if parts[0] in ("qca","ar3k") and any(x in p.name.lower() for x in ("bt","rampatch","nvm")):return False
    if parts[0]=="mediatek" and len(parts)>2 and parts[1] in (
        "sof","sof-tplg","mt8173","mt8183","mt8186","mt8188","mt8192","mt8195"):return False
    return True

def copy(source,dest):
    if not source.is_file():raise FileNotFoundError(source)
    dest.parent.mkdir(parents=True,exist_ok=True)
    shutil.copy2(source,dest,follow_symlinks=True)

def bundle(src,root):
    firmware=src/"usr/lib/firmware";dest=root/"lib/firmware"
    if not firmware.is_dir():raise FileNotFoundError(firmware)
    count=0; unique={}
    for p in sorted(firmware.rglob("*")):
        rel=p.relative_to(firmware)
        if not p.is_file() or not chosen(rel) or p.name.endswith((".LICENSE",".txt",".rst")):continue
        # Dereference aliases into the same byte-identical firmware, then package.
        resolved=p.resolve()
        if not resolved.is_relative_to(firmware):continue
        target=dest/rel
        target=target.with_name(target.name+".zst")
        target.parent.mkdir(parents=True,exist_ok=True)
        # Reuse identical original firmware via relative symlinks. Compress once.
        digest=hashlib.sha256(resolved.read_bytes()).digest()
        if digest in unique:
            target.symlink_to(os.path.relpath(unique[digest],target.parent))
        else:
            with target.open("wb") as f:
                subprocess.run(["zstd","-q","-10","-c",str(resolved)],stdout=f,check=True)
            unique[digest]=target
        count+=1
    for name in ("regulatory.db","regulatory.db.p7s"):
        copy(firmware/(name+"-debian"),dest/name)
    libsrc=src/"usr/lib/x86_64-linux-gnu";libdest=root/"lib/x86_64-linux-gnu"
    for name in LIBS:copy(libsrc/name,libdest/name)
    (root/"lib64/ld-linux-x86-64.so.2").symlink_to("../lib/x86_64-linux-gnu/ld-linux-x86-64.so.2")
    for name in ("iw","wpa_supplicant","wpa_cli"):
        copy(src/"usr/sbin"/name,root/"usr/sbin"/name)
    copy(src/"usr/bin/wpa_passphrase",root/"usr/bin/wpa_passphrase")
    # Preserve package notices inside the image as well as in the source bundle.
    notices=root/"usr/share/doc"
    for p in sorted((src/"usr/share/doc").glob("*/copyright")):
        copy(p,notices/p.parent.name/"copyright")
    print(f"Bundled {count} firmware paths ({len(unique)} unique zstd-compressed blobs) and Wi-Fi utilities.")
