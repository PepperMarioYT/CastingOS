import os,pathlib,subprocess,tempfile
from PIL import Image
root=pathlib.Path(__file__).resolve().parents[1]
exe=root/'build/tests/photo-probe'
subprocess.run(['gcc','-std=c11','-O2','-Wall','-Wextra','-Werror','tests/photo_probe.c','src/kvmcast.c','-lz','-o',str(exe)],cwd=root,check=True)
env=dict(os.environ,KVC_MEDIA_HELPER=str(root/'build/tests/casting-media'))
(root/'.tmp').mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=root/'.tmp') as d:
    p=pathlib.Path(d)/'photo.png'
    for mode,pixel,expected in [('RGB',(240,60,40),'64 48 240 60 40'),('RGBA',(240,60,40,128),'64 48 120 30 20')]:
        Image.new(mode,(64,48),pixel).save(p)
        assert subprocess.check_output([str(exe),str(p)],text=True,env=env).strip()==expected
    Image.new('RGB',(1281,10)).save(p)
    assert subprocess.run([str(exe),str(p)],env=env).returncode!=0
    p.write_bytes(b'not a photo')
    assert subprocess.run([str(exe),str(p)],env=env).returncode!=0
print('Local PNG RGB/RGBA decoding and image dimension/format bounds passed')
