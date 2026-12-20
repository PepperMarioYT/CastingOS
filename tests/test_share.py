"""Test the exact compiled receiver and sender without hardware or persistent host changes."""
import io, os, pathlib, socket, struct, subprocess, sys, tempfile, threading
from PIL import Image
root=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'scripts'))
from kvmcast_share import share_media
tmpdir=root/'.tmp';tmpdir.mkdir(exist_ok=True)
probe=root/'build/tests/share-probe'
probe.parent.mkdir(parents=True,exist_ok=True)
subprocess.run(['gcc','-std=c11','-Wall','-Wextra','-Werror','-O2',str(root/'tests/share_probe.c'),str(root/'src/media_share.c'),'-o',str(probe)],check=True)
buf=io.BytesIO();Image.new('RGB',(64,48),(180,60,40)).save(buf,'PNG');png=buf.getvalue()
with tempfile.TemporaryDirectory(dir=tmpdir) as t:
    dest=pathlib.Path(t);src=dest/'sender';src.mkdir()
    photo=src/'Wall.png';photo.write_bytes(png)
    def scenario(action,approve=1,existing=None,expect=None):
        directory=dest/'library';directory.mkdir(exist_ok=True)
        for f in directory.iterdir():f.unlink()
        if existing:(directory/'Wall.png').write_bytes(existing)
        with socket.socket() as s:s.bind(('127.0.0.1',0));port=s.getsockname()[1]
        proc=subprocess.Popen([str(probe),str(port),str(directory),str(approve)],stdout=subprocess.PIPE,text=True)
        try:
            assert proc.stdout.readline().strip()=='ready'
            action(port)
            if expect is not None:assert (directory/'Wall.png').read_bytes()==expect
            else:assert not list(directory.iterdir()),list(directory.iterdir())
            assert not list(directory.glob('.upload-*'))
        finally:
            if proc.poll() is None:proc.terminate()
            proc.wait(timeout=4)
    def send(port):
        share_media('127.0.0.1','12345678',photo,port=port,status=lambda _:None)
    scenario(send,expect=png)
    print('Approved transfer: exact bytes saved')
    def denied(port):
        try:send(port)
        except RuntimeError:return
        raise AssertionError('Unexpected acceptance')
    scenario(denied,approve=0)
    print('Default deny: no file')
    scenario(denied,existing=b'original',expect=b'original')
    print('Collision: original preserved')
    def request(port,name,pin=b'12345678',payload=png,claimed=None,expected=b'E',approve=False):
        with socket.create_connection(('127.0.0.1',port),timeout=3) as sock:
            name=name.encode()
            sock.sendall(struct.pack('!4s8sQH',b'KMS1',pin,len(payload) if claimed is None else claimed,len(name))+name)
            if approve:
                assert sock.recv(1)==b'A';sock.sendall(payload)
                if claimed and claimed>len(payload):sock.shutdown(socket.SHUT_WR)
            assert sock.recv(1)==expected
    scenario(lambda p:request(p,'../Wall.png'))
    scenario(lambda p:request(p,'Wall.png',pin=b'87654321',expected=b'D'))
    scenario(lambda p:request(p,'Wall.png',claimed=17*1024*1024))
    scenario(lambda p:request(p,'Wall.exe'))
    scenario(lambda p:request(p,'Wall.png',payload=b'X'*32,approve=True))
    scenario(lambda p:request(p,'Wall.png',claimed=len(png)+2,approve=True))
    print('Traversal, PIN, size, unsupported formats, invalid magic and interruption: rejected')
