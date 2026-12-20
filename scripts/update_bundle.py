"""Bundle the network client and GRUB environment tool from the build host."""
from pathlib import Path
import os, re, shutil, subprocess

def bundle(project, root, grub, public_key):
    bins = [(Path("/usr/bin/curl"), root/"usr/bin/curl"),
            (grub.parent.parent/"bin/grub-editenv",root/"usr/bin/grub-editenv")]
    libdir=root/"lib/x86_64-linux-gnu"
    notices=set()
    for src,dest in bins:
        if not src.is_file():
            raise RuntimeError(f"Missing update tool: {src}")
        dest.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(src,dest)
        for line in subprocess.check_output(["ldd",str(src)],text=True).splitlines():
            if "not found" in line:
                raise RuntimeError(line)
            m=re.match(r"\s*(\S+)\s*=>\s*(/\S+)",line)
            if m:
                name,path=m.groups()
                destlib=libdir/name
                if not destlib.exists():
                    shutil.copy2(path,destlib)
                try:
                    pkg=subprocess.check_output(["dpkg-query","-S",path],text=True,stderr=subprocess.DEVNULL).split(": ")[0].split(":")[0]
                    notices.add(pkg)
                except subprocess.CalledProcessError:
                    pass
    notices.update(("curl","grub-common","ca-certificates"))
    ca=root/"etc/ssl/certs/ca-certificates.crt"
    ca.parent.mkdir(parents=True,exist_ok=True)
    shutil.copy2("/etc/ssl/certs/ca-certificates.crt",ca)
    for name in notices:
        notice=Path("/usr/share/doc")/name/"copyright"
        if notice.is_file():
            shutil.copy2(notice,project/"third-party-notices"/f"{name}-update-copyright.txt")
    if public_key:
        fields=Path(public_key).read_text().split()
        if len(fields)<2 or fields[0]!="ssh-ed25519" or not re.fullmatch(r"[A-Za-z0-9+/=]{64,128}",fields[1]):
            raise ValueError("Expected an OpenSSH Ed25519 PUBLIC key")
        subprocess.run(["ssh-keygen","-l","-f",str(public_key)],check=True)
        (root/"etc/casting-update-signers").write_text(f"casting-os-release {fields[0]} {fields[1]}\n")
    else:
        print("No production update public key configured; network updater will fail closed.")
