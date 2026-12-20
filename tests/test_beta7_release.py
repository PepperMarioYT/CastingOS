"""Exercise the real Beta 7 signing scripts using tiny fixtures and an ephemeral key.
No GitHub calls, no production credentials, no real device writes.
"""
import hashlib, os, pathlib, shutil, subprocess, tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
TMP=ROOT/'.tmp';TMP.mkdir(exist_ok=True)
def call(*args, **kw):
    return subprocess.run([str(a) for a in args],check=True,**kw)
def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
with tempfile.TemporaryDirectory(dir=TMP) as tmp:
    t=pathlib.Path(tmp)
    root=t/'repo';root.mkdir()
    for d in ('scripts','rootfs','updates'):(root/d).mkdir()
    for name in ('release_sign.py','make_update.py','ci-stage-beta7.sh','ci-publish-beta7.sh'):
        shutil.copy2(ROOT/'scripts'/name,root/'scripts'/name)
    shutil.copy2(ROOT/'rootfs/update-engine',root/'rootfs/update-engine')
    key=t/'key';call('ssh-keygen','-q','-t','ed25519','-N','','-f',key)
    shutil.copy2(key.with_suffix('.pub'),root/'updates/release.pub')
    previous=t/'previous';previous.mkdir()
    stage=t/'stage';stage.mkdir()
    def boot(seq,label,dest):
        d=t/label;d.mkdir()
        (d/'vmlinuz').write_bytes(b'fixture kernel')
        (d/'initramfs.cpio.gz').write_bytes(f'fixture initramfs {seq}'.encode())
        (d/'release').write_text(f'{seq} {label}\n')
        call('python3',root/'scripts/release_sign.py','pack',d,dest)
    boot(1,'0.7-beta1',t/'base.zip')
    boot(2,'0.7-beta2',t/'beta2.zip')
    boot(3,'0.7-beta3',t/'beta3.zip')
    boot(4,'0.7-beta4',t/'beta4.zip')
    boot(5,'0.7-beta5',t/'beta5.zip')
    boot(6,'0.7-beta6',previous/'CastingOS-boot-payload.zip')
    boot(7,'0.7-beta7',stage/'CastingOS-boot-payload.zip')
    initial=t/'initial'
    call('python3',root/'scripts/release_sign.py','sign','--tag','v0.7-beta1','--new',t/'base.zip','--key',key,'--pub',root/'updates/release.pub','--out',initial)
    signed=t/'signed2'
    call('python3',root/'scripts/release_sign.py','sign','--tag','v0.7-beta2','--new',t/'beta2.zip','--previous-tag','v0.7-beta1','--old',t/'base.zip','--catalog',initial/'catalog.txt','--key',key,'--pub',root/'updates/release.pub','--out',signed)
    signed3=t/'signed3'
    call('python3',root/'scripts/release_sign.py','sign','--tag','v0.7-beta3','--new',t/'beta3.zip','--previous-tag','v0.7-beta2','--old',t/'beta2.zip','--catalog',signed/'catalog.txt','--key',key,'--pub',root/'updates/release.pub','--out',signed3)
    signed4=t/'signed4'
    call('python3',root/'scripts/release_sign.py','sign','--tag','v0.7-beta4','--new',t/'beta4.zip','--previous-tag','v0.7-beta3','--old',t/'beta3.zip','--catalog',signed3/'catalog.txt','--key',key,'--pub',root/'updates/release.pub','--out',signed4)
    signed5=t/'signed5'
    call('python3',root/'scripts/release_sign.py','sign','--tag','v0.7-beta5','--new',t/'beta5.zip','--previous-tag','v0.7-beta4','--old',t/'beta4.zip','--catalog',signed4/'catalog.txt','--key',key,'--pub',root/'updates/release.pub','--out',signed5)
    signed6=t/'signed6'
    call('python3',root/'scripts/release_sign.py','sign','--tag','v0.7-beta6','--new',previous/'CastingOS-boot-payload.zip','--previous-tag','v0.7-beta5','--old',t/'beta5.zip','--catalog',signed5/'catalog.txt','--key',key,'--pub',root/'updates/release.pub','--out',signed6)
    signed=signed6
    for n in ('catalog.txt','catalog.txt.sig'):
        shutil.copy2(signed/n,previous/n);shutil.copy2(signed/n,root/'updates'/n)
    pinned=sha(previous/'CastingOS-boot-payload.zip')
    manifest=previous/'SHA256SUMS'
    manifest.write_text(f'{pinned}  CastingOS-boot-payload.zip\n')
    call('ssh-keygen','-Y','sign','-f',key,'-n','casting-os-release-assets',manifest)
    script=root/'scripts/ci-stage-beta7.sh'
    script.write_text(script.read_text().replace('c8577e811e4204937fd145639f7faf239714d18f58594e45a8b9efb80b0b7043',pinned))
    for n in ('CastingOS-0.7-beta7-x86_64.iso','BUILD-INPUTS.txt','BUILD-TESTS.txt'):
        (stage/n).write_text(f'fixture {n}\n')
    names=['CastingOS-0.7-beta7-x86_64.iso','CastingOS-boot-payload.zip','BUILD-INPUTS.txt','BUILD-TESTS.txt']
    (stage/'SHA256SUMS').write_text(''.join(f'{sha(stage/n)}  {n}\n' for n in names))
    call('git','init','-q',root)
    call('git','-C',root,'add','.')
    call('git','-C',root,'-c','user.name=Fixture','-c','user.email=fixture@example.invalid','commit','-qm','fixture')
    commit=subprocess.check_output(['git','-C',str(root),'rev-parse','HEAD'],text=True).strip()
    env=dict(os.environ,GITHUB_REPOSITORY='PepperMarioYT/CastingOS',GITHUB_REF='refs/heads/main',GITHUB_SHA=commit,CASTING_OS_SIGNING_KEY=key.read_text())
    call('bash',script,'sign',stage,previous,env=env)
    for n in ('KVMCast-windows-x64.zip','KVMCast-macos-universal.zip','KVMCast-linux-x86_64.tar.gz'):
        (stage/n).write_bytes(b'fixture binary')
    call('bash',root/'scripts/ci-publish-beta7.sh','sign-native',stage,env=env)
    # A changed release asset must block the final stage before publication.
    (stage/'CastingOS-0.7-beta7-x86_64.iso').write_bytes(b'tampered')
    assert subprocess.run(['bash',str(root/'scripts/ci-publish-beta7.sh'),'sign-native',str(stage)],env=env).returncode!=0
print('Beta 7 exact transition, signed catalog, native asset signing and tamper rejection passed.')
