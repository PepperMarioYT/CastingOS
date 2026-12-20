"""Package the Debian OpenSSH server and required runtime, with no boot listener."""
from pathlib import Path
import os,re,shutil,subprocess

def bundle(project,root):
    bins=('/usr/sbin/sshd','/usr/lib/openssh/sshd-session','/usr/lib/openssh/sshd-auth','/usr/bin/ssh-keygen')
    files=[]
    for name in bins:
        p=Path(name)
        if not p.is_file():raise RuntimeError(f'Missing {name}; install openssh-server and openssh-client')
        target=root/name.lstrip('/')
        target.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(p,target)
        files.append(p)
    helper=root/'bin/casting-debug'
    subprocess.run(['gcc','-std=c11','-O2','-Wall','-Wextra','-Werror','-s',str(project/'src/debug_server.c'),'-lcrypt','-o',str(helper)],check=True)
    files.append(helper)
    subprocess.run(['gcc','-std=c11','-O2','-Wall','-Wextra','-Werror','-static','-s',str(project/'src/debug_command.c'),'-o',str(root/'bin/debug-command')],check=True)
    dll=root/'lib/x86_64-linux-gnu'
    env={k:v for k,v in os.environ.items() if k!='LD_LIBRARY_PATH'}
    deps={}
    for p in files:
        out=subprocess.check_output(['ldd',str(p)],text=True,env=env)
        for line in out.splitlines():
            m=re.match(r'^\s*(\S+)\s*=>\s*(/\S+)',line)
            if m:deps[m[1]]=Path(m[2])
            elif 'not found' in line:raise RuntimeError(line)
    # OpenSSH verifies its OpenSSL ABI. Keep libcrypto and libssl from the same
    # patched host installation rather than the older Wi-Fi package version.
    for soname in ('libcrypto.so.3','libssl.so.3'):
        p=Path('/usr/lib/x86_64-linux-gnu')/soname
        if p.is_file():deps[soname]=p
    for soname,p in deps.items():
        if not (dll/soname).exists() or soname in ('libcrypto.so.3','libssl.so.3'):
            shutil.copy2(p,dll/soname,follow_symlinks=True)
    shutil.copy2(project/'rootfs/debug-shell',root/'bin/debug-shell')
    (root/'var/log').mkdir(parents=True,exist_ok=True)
    (root/'etc/nsswitch.conf').write_text('passwd: files\ngroup: files\nshadow: files\nhosts: files dns\n')
    (root/'etc/hosts').write_text('127.0.0.1 localhost\n')
    with (root/'etc/passwd').open('a') as f:f.write('sshd:x:996:65534:sshd user:/run/sshd:/bin/false\n')
    (root/'bin/false').symlink_to('busybox')
    with (root/'etc/group').open('a') as f:f.write('debug:x:1500:\n')
    (root/'etc/shadow').write_text('root:!:20000:0:99999:7:::\nnobody:!:20000:0:99999:7:::\nsshd:!:20000:0:99999:7:::\n')
    (root/'etc/shadow').chmod(0o600)
    notices=('openssh-server','openssh-client','libssl3t64','libcrypt1','libwrap0','libaudit1','libpam0g','libgssapi-krb5-2','libkrb5-3','libcom-err2','libwtmpdb0','libcap-ng0','libk5crypto3','libkrb5support0','libkeyutils1','libsqlite3-0')
    for package in notices:
        p=Path('/usr/share/doc')/package/'copyright'
        if p.is_file():
            d=root/'usr/share/doc'/package/'copyright';d.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(p,d)
            shutil.copy2(p,project/'third-party-notices'/(package+'-debug-copyright.txt'))
    version=subprocess.check_output(['/usr/bin/ssh','-V'],stderr=subprocess.STDOUT,text=True,env=env).strip()
    report=version+'\n\n'+'\n'.join(f'{k}: {p.resolve().name}' for k,p in sorted(deps.items()))+'\n'
    (project/'DEBUG-DEPENDENCIES.txt').write_text(report)
    print(f'Debug Mode: OpenSSH one-shot session and {len(deps)} runtime dependencies.',flush=True)
