"""Package exact Debian disk tools. No host devices are opened."""
from pathlib import Path
import os,shutil,re,subprocess
def bundle(project,root,tools,grub):
    libs=tools/'usr/lib/x86_64-linux-gnu'
    env=dict(os.environ)
    env['LD_LIBRARY_PATH']=str(libs)+':'+env.get('LD_LIBRARY_PATH','')
    files=[tools/'usr/sbin'/n for n in ('sfdisk','mke2fs','mkfs.fat')]
    files.append(grub/'i386-pc/grub-bios-setup')
    for p in files:
        if not p.is_file():raise SystemExit(f'Missing installer tool {p}')
        shutil.copy2(p,root/'sbin'/p.name)
        for line in subprocess.check_output(['ldd',str(p)],env=env,text=True).splitlines():
            if 'not found' in line:raise SystemExit(line)
            m=re.match(r'\s*(\S+)\s*=>\s*(/\S+)',line)
            if m:
                name,path=m.groups();dest=root/'lib/x86_64-linux-gnu'/name
                if not dest.exists():shutil.copy2(path,dest)
    shutil.copy2(tools/'etc/mke2fs.conf',root/'etc/mke2fs.conf')
    for package in (tools/'usr/share/doc').iterdir():
        notice=package/'copyright'
        if notice.is_file():shutil.copy2(notice,project/'third-party-notices'/f'{package.name}-installer-copyright.txt')
    print('Installer tools and dependencies bundled.',flush=True)
