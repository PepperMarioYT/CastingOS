"""Synthetic Wi-Fi Display source: real RTSP handshake, H.264/AAC MPEG-TS over RTP."""
import mmap,os,pathlib,socket,struct,subprocess,sys,time
ROOT=pathlib.Path(__file__).resolve().parents[1]
(ROOT/'.work').mkdir(exist_ok=True)
fd=os.memfd_create('wfd-test');assert fd==3,fd
os.ftruncate(fd,224+1280*720*3);shared=mmap.mmap(fd,0)
struct.pack_into('I',shared,32,75)
server=socket.socket();server.bind(('127.0.0.1',0));server.listen(1);server.settimeout(12)
port=server.getsockname()[1]
env=os.environ.copy();env.update(GST_REGISTRY=str(ROOT/'.work/wfd-test-registry'),WFD_AUDIO_HELPER=str(ROOT/'build/tests/casting-audio'),WFD_AUDIO_DEVICE='null')
binary=sys.argv[1] if len(sys.argv)>1 else str(ROOT/'build/tests/casting-wfd-media')
log=open(ROOT/'.work/wfd-worker.log','wb')
proc=subprocess.Popen([binary,'127.0.0.1','127.0.0.1','-',str(port)],pass_fds=(fd,),env=env,stderr=log)
stream=None
try:
    conn,_=server.accept();conn.settimeout(10);f=conn.makefile('rb')
    def read():
        h=[]
        while 1:
            b=f.readline()
            assert b,"RTSP disconnected"
            if b==b'\r\n':break
            h.append(b.decode().strip())
        hdr=dict((k.lower(),v.strip()) for k,v in (v.split(':',1) for v in h[1:] if ':' in v))
        body=f.read(int(hdr.get('content-length',0))).decode()
        return h[0],hdr,body
    def request(method,seq,body=''):
        conn.sendall((f'{method} rtsp://127.0.0.1/wfd1.0 RTSP/1.0\r\nCSeq: {seq}\r\nContent-Length: {len(body)}\r\n\r\n'+body).encode())
    def reply(seq,headers=''):
        conn.sendall(f'RTSP/1.0 200 OK\r\nCSeq: {seq}\r\n{headers}Content-Length: 0\r\n\r\n'.encode())
    request('OPTIONS',1)
    assert read()[0].startswith('RTSP/1.0 200')
    line,h,_=read();assert line.startswith('OPTIONS ');reply(h['cseq'])
    request('GET_PARAMETER',2,'wfd_video_formats\r\nwfd_audio_codecs\r\nwfd_client_rtp_ports\r\n')
    line,h,body=read();assert line.startswith('RTSP/1.0 200') and 'wfd_client_rtp_ports:' in body
    request('SET_PARAMETER',3,'wfd_video_formats: 28 00 01 02 00000020 00000000 00000000 00 0000 0000 00 none none\r\nwfd_audio_codecs: AAC 00000001 00\r\nwfd_presentation_URL: rtsp://127.0.0.1/wfd1.0/streamid=0 none\r\nwfd_client_rtp_ports: RTP/AVP/UDP;unicast 19000 0 mode=play\r\n')
    assert read()[0].startswith('RTSP/1.0 200')
    request('SET_PARAMETER',4,'wfd_trigger_method: SETUP\r\n')
    assert read()[0].startswith('RTSP/1.0 200')
    line,h,_=read();assert line.startswith('SETUP ');reply(h['cseq'],'Session: test-session;timeout=60\r\nTransport: RTP/AVP/UDP;unicast;client_port=19000-19001;server_port=19002-19003\r\n')
    line,h,_=read();assert line.startswith('PLAY ');reply(h['cseq'],'Session: test-session\r\n')
    print('WFD OPTIONS, capabilities, SETUP, PLAY passed',flush=True)
    stream=subprocess.Popen(['ffmpeg','-hide_banner','-loglevel','error','-re','-f','lavfi','-i','testsrc2=size=320x180:rate=10','-f','lavfi','-i','sine=frequency=440:sample_rate=48000','-t','4','-c:v','libx264','-threads','1','-preset','ultrafast','-tune','zerolatency','-profile:v','baseline','-g','10','-x264-params','repeat-headers=1:aud=1','-pix_fmt','yuv420p','-c:a','aac','-ac','2','-f','rtp_mpegts','rtp://127.0.0.1:19000?pkt_size=1316'],stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
    deadline=time.monotonic()+10
    while time.monotonic()<deadline:
        phase,cmd,seq,w,h,frames,audio,drops=struct.unpack_from('8I',shared)
        if frames>=10 and audio>=5:break
        if proc.poll() is not None:raise RuntimeError('Worker exited')
        time.sleep(.15)
    print('shared',phase,w,h,frames,audio,drops,bytes(shared[40:200]).split(b'\0')[0],flush=True)
    assert (w,h)==(320,180) and frames>=10 and audio>=5,(w,h,frames,audio)
    assert len(set(shared[224:224+320*180*3]))>20
    print('Real RTP MPEG-TS H.264 frames and AAC PCM samples passed',flush=True)
    struct.pack_into('I',shared,4,3)
    proc.wait(timeout=5)
    assert proc.returncode==0
finally:
    if stream and stream.poll() is None:stream.terminate();stream.wait(timeout=3)
    if proc.poll() is None:proc.terminate();proc.wait(timeout=3)
    log.close();print((ROOT/'.work/wfd-worker.log').read_text(errors='replace')[-4000:],flush=True)
    server.close()
