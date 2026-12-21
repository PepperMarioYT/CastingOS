"""Signed catalog, sequential package and image staging tests; no real disk writes."""
import pathlib, os, shutil, subprocess, tempfile, zipfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
TMP=ROOT/'.tmp';TMP.mkdir(exist_ok=True)
generator=ROOT/'scripts/make_update.py';engine=ROOT/'rootfs/update-engine'
def call(*args,check=True,**kw):
    return subprocess.run([str(x) for x in args],check=check,**kw)
with tempfile.TemporaryDirectory(dir=TMP) as tmp:
    t=pathlib.Path(tmp);key=t/'key'
    call('ssh-keygen','-q','-t','ed25519','-N','','-f',key)
    signers=t/'signers';signers.write_text('casting-os-release '+key.with_suffix('.pub').read_text())
    env=dict(os.environ,UPDATE_SIGNERS=str(signers))
    def shell(code,*args,check=True):
        return call('bash','-c','set -eu; . "$1"; shift; '+code,'--',engine,*args,env=env,check=check)
    # A failed/interrupted automatic installation leaves a persistent hold.
    hold=t/'hold';hold.mkdir()
    shell('update_auto_begin "$1" start-auto',hold)
    assert (hold/'auto-blocked').is_file()
    assert shell('update_auto_begin "$1" start-auto',hold,check=False).returncode
    shell('update_auto_begin "$1" start',hold)
    assert (hold/'auto-blocked').is_file()
    shell('update_auto_complete "$1"',hold)
    assert not (hold/'auto-blocked').exists()
    shell('update_auto_begin "$1" start-auto',hold)
    print('Persistent auto-install hold blocks retries until successful completion; manual retry allowed')
    assert shell('update_notice_write "$1" 2 3 0.7-beta2',hold,check=False).returncode
    assert not (hold/'updated-notice').exists()
    (hold/'pending').touch()
    assert shell('update_notice_write "$1" 3 3 0.7-beta3',hold,check=False).returncode
    assert not (hold/'updated-notice').exists()
    (hold/'pending').unlink()
    shell('update_notice_write "$1" 3 3 0.7-beta3',hold)
    assert (hold/'updated-notice').read_text()=='0.7-beta3\n'
    print('Update completion notice absent on intermediate/unconfirmed boots; stored on final confirmation')
    def slot(seq,label,kernel,ram,metadata=None):
        p=t/label;p.mkdir();(p/'vmlinuz').write_bytes(kernel);(p/'initramfs.cpio.gz').write_bytes(ram)
        (p/'release').write_text(f'{seq} {label}\n')
        if metadata is not None:(p/'metadata.txt').write_bytes(metadata)
        return p
    a=slot(1,'0.7-beta1',b'kernel',b'initramfs-v1')
    b=slot(2,'0.7-beta2',b'kernel',b'initramfs-v2',b'metadata')
    c=slot(3,'0.7-rc1',b'kernel-v3',b'initramfs-v2')
    p1=t/'CastingOS-beta1-beta2.update.zip';p2=t/'CastingOS-beta2-rc1.update.zip'
    for old,new,p in [(a,b,p1),(b,c,p2)]:
        call('python3',generator,'package',old,new,p,'--key',key)
    catalog=t/'catalog.txt';call('python3',generator,'catalog',catalog,p1,p2,'--key',key)
    plan=t/'plan';shell('update_catalog_plan "$1" "$2" "$3" "$4"',catalog,'1','0.7-beta1',plan)
    assert len(plan.read_text().splitlines())==2
    shell('update_catalog_plan "$1" "$2" "$3" "$4"',catalog,'2','0.7-beta2',plan)
    assert len(plan.read_text().splitlines())==1
    shell('update_catalog_plan "$1" "$2" "$3" "$4"',catalog,'3','0.7-rc1',plan)
    assert not plan.read_text()
    print('Signed sequential catalog and current-version detection passed')
    source=t/'warnings-source.txt';warnings=t/'warnings.txt';output=t/'review'
    source.write_text('2|First update needs attention.\n3|Read this warning too.\n')
    call('python3',ROOT/'scripts/make_warnings.py',catalog,source,warnings)
    def sign_warning():
        sig=pathlib.Path(str(warnings)+'.sig')
        sig.unlink(missing_ok=True)
        call('ssh-keygen','-Y','sign','-f',key,'-n','casting-os-update',warnings)
    sign_warning()
    shell('update_catalog_plan "$1" 1 0.7-beta1 "$2"',catalog,plan)
    shell('update_warning_plan "$@"',catalog,plan,warnings,output)
    assert output.read_text().splitlines()==['0.7-beta2|First update needs attention.','0.7-rc1|Read this warning too.']
    for action in ('start','start-auto'):
        assert shell('update_warning_allowed "$@"',output,action,check=False).returncode
    shell('update_warning_allowed "$@"',output,'start-reviewed')
    shell('update_catalog_plan "$1" 2 0.7-beta2 "$2"',catalog,plan)
    shell('update_warning_plan "$@"',catalog,plan,warnings,output)
    assert output.read_text().splitlines()==['0.7-rc1|Read this warning too.']
    original=warnings.read_text();warnings.write_text(original.replace('attention','something'))
    assert shell('update_warning_plan "$@"',catalog,plan,warnings,output,check=False).returncode
    warnings.write_text(original.replace('catalog ','catalog 0'));sign_warning()
    assert shell('update_warning_plan "$@"',catalog,plan,warnings,output,check=False).returncode
    warnings.write_text(original+'99|Unrelated warning.\n');sign_warning()
    assert shell('update_warning_plan "$@"',catalog,plan,warnings,output,check=False).returncode
    source.write_text('# No release warnings.\n')
    call('python3',ROOT/'scripts/make_warnings.py',catalog,source,warnings);sign_warning()
    shell('update_warning_plan "$@"',catalog,plan,warnings,output)
    assert not output.read_text();shell('update_warning_allowed "$@"',output,'start-auto')
    print('Signed catalog-bound warnings, sequential filtering, review requirement, tamper and wrong catalog rejection passed')

    stage=t/'stage';shell('update_prepare "$@"',p1,a,stage,'1','2','0.7-beta1','0.7-beta2')
    for f in b.iterdir():assert (stage/f.name).read_bytes()==f.read_bytes()
    stage2=t/'stage2';shell('update_prepare "$@"',p2,stage,stage2,'2','3','0.7-beta2','0.7-rc1')
    assert not (stage2/'metadata.txt').exists()
    for f in c.iterdir():assert (stage2/f.name).read_bytes()==f.read_bytes()
    print('Keep, replacement, add and delete; exact target bytes for both versions passed')
    wrong=t/'wrong';shutil.copytree(a,wrong);(wrong/'vmlinuz').write_bytes(b'wrong')
    assert shell('update_prepare "$@"',p1,wrong,t/'badbase','1','2','0.7-beta1','0.7-beta2',check=False).returncode
    tampered=t/'tampered.zip'
    with zipfile.ZipFile(p1) as inp,zipfile.ZipFile(tampered,'w') as out:
        for n in inp.namelist():out.writestr(n,b'tampered' if n=='files/initramfs.cpio.gz' else inp.read(n))
    assert shell('update_prepare "$@"',tampered,a,t/'badpayload','1','2','0.7-beta1','0.7-beta2',check=False).returncode
    assert shell('update_prepare "$@"',p1,a,t/'badversion','1','3','0.7-beta1','0.7-rc1',check=False).returncode
    catalog.write_text(catalog.read_text().replace('beta2','evil'))
    assert shell('update_catalog_plan "$1" "$2" "$3" "$4"',catalog,'1','0.7-beta1',plan,check=False).returncode
    # Even a signed manifest cannot direct writes outside the explicit whitelist.
    mal=t/'mal.txt';mal.write_text('CASTING-UPDATE 1\nfrom 1 0.7-beta1\nto 2 0.7-beta2\nadd ../escape - '+'0'*64+' 1\n')
    call('ssh-keygen','-Y','sign','-f',key,'-n','casting-os-update',mal)
    with zipfile.ZipFile(t/'evil.zip','w') as z:
        z.write(mal,'manifest.txt');z.write(str(mal)+'.sig','manifest.txt.sig');z.writestr('files/../escape',b'x')
    assert shell('update_prepare "$@"',t/'evil.zip',a,t/'badescape','1','2','0.7-beta1','0.7-beta2',check=False).returncode
    assert not (t/'escape').exists()
    print('Wrong base/version, modified payload/catalog and signed traversal rejected')
