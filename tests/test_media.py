"""End-to-end decoder, paired audio, LAN discovery and malformed frame tests."""
import io, os, pathlib, secrets, socket, struct, subprocess, sys, time
from PIL import Image
root=pathlib.Path(__file__).resolve().parents[1]
probe=pathlib.Path(sys.argv[1] if len(sys.argv)>1 else root/'build/tests/kvc-probe').resolve()
env=os.environ.copy()
env.update(KVC_MEDIA_HELPER=str(root/'build/tests/casting-media'),KVC_AUDIO_HELPER=str(root/'build/tests/casting-audio'),KVC_AUDIO_DEVICE='null')
def packet(tag,w,h,data):return struct.pack('!4sHHI',tag,w,h,len(data))+data
def exact(s,n):
    data=b''
    while len(data)<n:
        b=s.recv(n-len(data))
        if not b:raise AssertionError('socket closed')
        data+=b
    return data
def session(frames,discover=False,invalid=False):
    with socket.socket() as sock:sock.bind(('127.0.0.1',0));port=sock.getsockname()[1]
    proc=subprocess.Popen([str(probe),str(port),'2' if invalid else '1'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,env=env)
    try:
        pin=proc.stdout.readline().strip().split()[1]
        if discover:
            with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
                s.settimeout(2);nonce=secrets.token_bytes(8);s.sendto(b'KVD2'+nonce,('127.0.0.1',47568))
                reply,_=s.recvfrom(100);assert reply[:12]==b'KVR2'+nonce and struct.unpack('!H',reply[12:14])[0]==port and reply[15]&7==7
                assert pin.encode() not in reply
        with socket.create_connection(('127.0.0.1',port),timeout=4) as s:
            s.sendall(b'KVC2'+pin.encode());reply=exact(s,8);assert reply[:4]==b'OK2!' and reply[7]&7==7,reply
            for f in frames:s.sendall(f)
            if invalid:
                assert s.recv(1)==b'';print('malformed frame rejected');return
            out=proc.stdout.readline().strip()
            assert out.startswith('FRAME '), (out,proc.stderr.read())
            fields=list(map(int,out.split()[1:]));assert fields[:2]==[64,48] and fields[2]>150 and fields[3]<100 and fields[4]<100,fields
            audio=proc.stdout.readline().strip();assert audio.startswith('AUDIO '),audio
            if discover:assert int(audio.split()[1])>=1,audio
            assert proc.wait(timeout=4)==0
            return out,audio
    finally:
        if proc.poll() is None:proc.kill();proc.wait()
im=Image.new('RGB',(64,48),(220,30,40));b=io.BytesIO();im.save(b,format='JPEG',quality=80)
print('JPEG/audio/discovery:',session([packet(b'AUD2',48000,2,bytes(3840)),packet(b'JPG2',64,48,b.getvalue())],True))
h264=subprocess.check_output(['ffmpeg','-v','error','-f','lavfi','-i','color=c=0xdc1e28:s=64x48:r=10','-frames:v','1','-threads','1','-c:v','libx264','-preset','ultrafast','-tune','zerolatency','-pix_fmt','yuv420p','-f','h264','-'])
print('H264:',session([packet(b'H264',64,48,h264)]))
session([packet(b'JPG2',64,48,b'bad jpeg')],invalid=True)
