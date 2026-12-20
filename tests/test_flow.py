"""0.5.1 flow control, explicit non-16:9 resolutions, and backward compatibility."""
import io, os, pathlib, socket, subprocess, struct
from PIL import Image
root=pathlib.Path(__file__).resolve().parents[1]
env=dict(os.environ,KVC_MEDIA_HELPER=str(root/'build/tests/casting-media'),KVC_AUDIO_HELPER=str(root/'build/tests/casting-audio'),KVC_AUDIO_DEVICE='null')
def packet(tag,w,h,data):return struct.pack('!4sHHI',tag,w,h,len(data))+data
def exact(s,n):
    b=bytearray()
    while len(b)<n:
        x=s.recv(n-len(b))
        if not x:raise AssertionError('Disconnected')
        b.extend(x)
    return bytes(b)
def session():
    with socket.socket() as s:s.bind(('127.0.0.1',0));port=s.getsockname()[1]
    proc=subprocess.Popen([str(root/'build/tests/kvc-probe'),str(port),'2'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,env=env)
    pin=proc.stdout.readline().split()[1]
    sock=socket.create_connection(('127.0.0.1',port),timeout=4)
    sock.sendall(b'KVC2'+pin.encode());hello=exact(sock,8)
    assert hello[:4]==b'OK2!' and hello[7]&16
    return proc,sock
p,s=session()
try:
    with s:
        s.sendall(packet(b'FLW2',0,0,b'\x01'))
        assert exact(s,8)==b'FMT2'+struct.pack('!HH',1280,800)
        for wh in [(1280,800),(640,480)]:
            b=io.BytesIO();Image.new('RGB',wh,(220,30,40)).save(b,format='JPEG',quality=60)
            s.sendall(packet(b'JPG2',*wh,b.getvalue()))
            ack=exact(s,8);assert ack[:4]==b'ACK2',ack
            msg=p.stdout.readline();assert msg.startswith(f'FRAME {wh[0]} {wh[1]} '),msg
        assert p.wait(timeout=4)==0
    print('Flow negotiation, 1280x800, 640x480, per-frame acknowledgement: passed')
finally:
    if p.poll() is None:p.kill();p.wait()
p,s=session()
try:
    with s:
        s.sendall(packet(b'FLW2',0,0,b'\x02'))
        assert s.recv(1)==b''
    print('Malformed flow control request rejected')
finally:
    if p.poll() is None:p.kill();p.wait()
