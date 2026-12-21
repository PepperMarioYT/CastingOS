"""Run the actual downloader against a synthetic local image and fake transport.
No requests, system writes, or real device storage."""
import os,pathlib,subprocess,tempfile
from PIL import Image
root=pathlib.Path(__file__).resolve().parents[1]
tmp=root/'.tmp';tmp.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=tmp) as t:
    d=pathlib.Path(t)
    fake=d/'bin';fake.mkdir()
    source=d/'source.jpg';Image.new('RGB',(240,160),(210,60,22)).save(source)
    log=d/'curl.log';log.touch()
    image=root/'build/tests/casting-photo'
    script=(root/'rootfs/casting-wallpapers').read_text().replace('export PATH=/bin:',f'export PATH={fake}:/bin:')
    script=script.replace('/run/casting-installed',str(d/'installed')).replace('/run/casting-state',str(d/'state')).replace('/run/casting-wallpapers.status',str(d/'status')).replace('/etc/casting-wallpapers',str(root/'wallpapers/manifest.txt')).replace('/bin/casting-photo',str(image))
    runner=d/'download';runner.write_text(script)
    (d/'installed').touch()
    curl=fake/'curl'
    curl.write_text('#!/bin/sh\nset -eu\nwhile [ "$#" -gt 0 ]; do\n if [ "$1" = "-o" ]; then shift; cp "$TEST_IMAGE" "$1"; fi\n case "$1" in https://upload.wikimedia.org/*) printf "%s\\n" "$1" >> "$TEST_LOG";; esac\n shift\ndone\n')
    curl.chmod(0o755)
    env={**os.environ,'TEST_IMAGE':str(source),'TEST_LOG':str(log)}
    def run(w,h,pack):subprocess.run(['sh',runner,str(w),str(h),pack],env=env,check=True,timeout=40)
    library=d/'state/wallpapers'
    run(1024,768,'Nature')
    pictures=sorted(library.glob('*.jpg'));assert len(pictures)==4
    assert all(Image.open(x).size==(1280,960) for x in pictures)
    assert all(x.with_suffix('.credit').stat().st_size>0 for x in pictures)
    assert len(log.read_text().splitlines())==4
    run(1024,768,'Nature')
    assert len(log.read_text().splitlines())==4,'existing pictures should not be downloaded again'
    run(1920,1080,'Nature')
    assert len(log.read_text().splitlines())==8 and all(Image.open(x).size==(1280,720) for x in pictures)
    run(1920,1080,'all')
    assert len(list(library.glob('*.jpg')))==12 and len(log.read_text().splitlines())==16
    assert (library/'size').read_text().strip()=='1280 720'
    assert not list(library.glob('.download-*'))
print('Per-category download, exact crop, cache reuse, new aspect ratio and all 12 fixtures passed.')
