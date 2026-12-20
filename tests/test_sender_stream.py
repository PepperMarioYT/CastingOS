"""Test actual Python sender with a live receiver probe, including H.264 interframes."""
import os,pathlib,socket,subprocess,sys
root=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/"scripts"))
from kvmcast_sender import discover
env=os.environ.copy()
env.update(KVC_MEDIA_HELPER=str(root/'build/tests/casting-media'),KVC_AUDIO_HELPER=str(root/'build/tests/casting-audio'),KVC_AUDIO_DEVICE='null')
for codec in ("jpeg","h264","lossless"):
    with socket.socket() as s:s.bind(('127.0.0.1',0));port=s.getsockname()[1]
    p=subprocess.Popen([str(root/'build/tests/kvc-probe'),str(port),'5'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,env=env)
    try:
        pin=p.stdout.readline().strip().split()[1]
        receivers=discover(.25,targets=["127.0.0.1"])
        assert any(r.port==port for r in receivers),receivers
        args=[sys.executable,str(root/'scripts/kvmcast_sender.py'),'127.0.0.1','--port',str(port),'--pin',pin,
              '--demo','--frames','5','--codec',codec,'--fps','15','--width','320','--height','180']
        if codec=="h264":args+=['--audio','demo']
        if codec=="lossless":args+=['--legacy']
        result=subprocess.run(args,capture_output=True,text=True,timeout=20)
        out,err=p.communicate(timeout=8)
        assert result.returncode==p.returncode==0,(result.stdout,result.stderr,out,err)
        assert out.count('FRAME 320 180')==5,out
        if codec=="h264":
            assert "using H264" in result.stdout and int(out.split("AUDIO ")[1].split()[0])>0,(result.stdout,out)
        print(codec,"actual sender: 5 received frames, discovery passed")
    finally:
        if p.poll() is None:p.kill();p.wait()
