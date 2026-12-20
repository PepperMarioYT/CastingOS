#!/usr/bin/env python3
# Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt.
"""KVMCast 0.5.1 sender. JPEG/H.264/lossless video and optional PCM audio.
Trusted private LAN only: the pairing and media transport are not encrypted.
"""
import argparse, getpass, io, math, os, queue, re, secrets, shutil, socket
import struct, subprocess, sys, threading, time, zlib
from dataclasses import dataclass, replace
from fractions import Fraction

PORT=47567
DISCOVERY_PORT=47568
JPEG,H264,AUDIO,LEGACY,FLOW=1,2,4,8,16
MAX_W,MAX_H=1280,1024

@dataclass
class Receiver:
    address:str
    port:int
    name:str
    caps:int
    busy:bool

@dataclass
class Options:
    host:str
    port:int=PORT
    pin:str=""
    width:int=640
    height:int=480
    fps:float=15
    codec:str="auto"
    quality:int=60
    bitrate:int=1000
    demo:bool=False
    frames:int=0
    audio:str="off"
    audio_device:str=""
    legacy:bool=False
    auto_size:bool=False
    adaptive:bool=True

def discover(timeout=1.5,targets=None):
    """UDP query with echoed random nonce. PINs are never advertised."""
    nonce=secrets.token_bytes(8)
    found={}
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
        sock.setsockopt(socket.SOL_SOCKET,socket.SO_BROADCAST,1)
        sock.bind(("",0))
        destinations=targets or ["255.255.255.255"]
        for address in destinations:
            try:sock.sendto(b"KVD2"+nonce,(address,DISCOVERY_PORT))
            except OSError:continue
        deadline=time.monotonic()+timeout
        while time.monotonic()<deadline:
            sock.settimeout(max(.01,deadline-time.monotonic()))
            try:data,addr=sock.recvfrom(256)
            except socket.timeout:break
            if len(data)<18 or data[:12]!=b"KVR2"+nonce:continue
            port,caps,busy,n=struct.unpack("!HHBB",data[12:18])
            if not port or n>64 or len(data)!=18+n:continue
            name=data[18:].decode("utf-8","replace")
            found[(addr[0],port)]=Receiver(addr[0],port,name,caps,bool(busy))
    return sorted(found.values(),key=lambda x:(x.address,x.port))

def packet(tag,width,height,data):
    return struct.pack("!4sHHI",tag,width,height,len(data))+data

def frame(sock,width,height,data):
    """Old public helper retained for existing callers."""
    if len(data)!=width*height*3:raise ValueError("Incorrect RGB frame length")
    sock.sendall(packet(b"FRM1",width,height,zlib.compress(data,1)))

def recv_exact(sock,size):
    chunks=bytearray()
    while len(chunks)<size:
        data=sock.recv(size-len(chunks))
        if not data:raise ConnectionError("Receiver closed connection")
        chunks.extend(data)
    return bytes(chunks)

def capture_screen(grabber):
    try:return grabber.grab().convert("RGB")
    except (subprocess.CalledProcessError,OSError,RuntimeError) as exc:
        if sys.platform=="darwin":
            raise RuntimeError("Unable to capture the macOS display. In System Settings > Privacy & Security > Screen & System Audio Recording, allow your terminal or sender if you choose. Quit and reopen it, then retry. Use --demo to test without capturing a screen.") from exc
        raise RuntimeError("Unable to capture the display. Check screen capture permissions or try --demo.") from exc

def fit_dimensions(sw,sh,bw,bh):
    """Fit source inside requested bounds, never bake letterboxing into frames."""
    if min(sw,sh,bw,bh)<2:raise ValueError("Resolution must be at least 2 x 2")
    if sw*bh>sh*bw:w,h=bw,max(2,bw*sh//sw)
    else:w,h=max(2,bh*sw//sh),bh
    return max(2,w//2*2),max(2,h//2*2)

class ScreenCapture:
    """Use optional in-process MSS rather than spawning screencapture every frame."""
    def __init__(self):
        self.mss=None
        try:
            import mss
            self.mss=mss.mss()
            self.monitor=self.mss.monitors[1]
        except Exception:self.close()
    def grab(self):
        from PIL import Image,ImageGrab
        if self.mss is not None:
            try:
                shot=self.mss.grab(self.monitor)
                return Image.frombytes("RGB",shot.size,shot.bgra,"raw","BGRX")
            except Exception:self.close()
        return capture_screen(ImageGrab)
    def close(self):
        if self.mss is not None:
            try:self.mss.close()
            except Exception:pass
            self.mss=None

class FFmpegH264:
    """Persistent low-latency software encoder; AUD NALs delimit access units."""
    AUD=re.compile(b"\x00\x00\x00\x01\x09|\x00\x00\x01\x09")
    def __init__(self,opts):
        self.proc=subprocess.Popen([
            shutil.which("ffmpeg") or "ffmpeg","-v","error","-nostdin","-threads","1",
            "-f","rawvideo","-pix_fmt","rgb24","-video_size",f"{opts.width}x{opts.height}",
            "-framerate",str(opts.fps),"-i","pipe:0","-an","-threads","2","-c:v","libx264",
            "-preset","ultrafast","-tune","zerolatency","-profile:v","baseline","-pix_fmt","yuv420p",
            "-b:v",f"{opts.bitrate}k","-g",str(max(1,int(opts.fps*2))),"-bf","0",
            "-x264-params","aud=1:repeat-headers=1:annexb=1","-flush_packets","1","-f","h264","pipe:1"
        ],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
        self.q=queue.Queue(2);self.done=threading.Event();self.failed=None
        self.reader=threading.Thread(target=self._read,daemon=True);self.reader.start()
    def _enqueue(self,data):
        while not self.done.is_set():
            try:self.q.put(data,timeout=.1);return
            except queue.Full:pass
    def _read(self):
        pending=bytearray()
        try:
            while not self.done.is_set():
                chunk=self.proc.stdout.read(65536)
                if not chunk:break
                pending.extend(chunk)
                marks=list(self.AUD.finditer(pending))
                if len(marks)>=2:
                    for a,b in zip(marks,marks[1:]):self._enqueue(bytes(pending[a.start():b.start()]))
                    del pending[:marks[-1].start()]
                if len(pending)>3_000_000:raise RuntimeError("H.264 encoder produced an oversized access unit")
            if pending and self.AUD.search(pending):self._enqueue(bytes(pending))
        except Exception as exc:self.failed=exc
    def encode(self,image):
        if self.failed:raise RuntimeError(str(self.failed))
        if self.proc.poll() is not None:raise RuntimeError("FFmpeg encoder exited")
        data=image.tobytes()
        view=memoryview(data)
        while view:
            n=self.proc.stdin.write(view)
            if not n:raise RuntimeError("H.264 encoder pipe closed")
            view=view[n:]
        return self.drain()
    def drain(self):
        result=[]
        while True:
            try:result.append(self.q.get_nowait())
            except queue.Empty:return result
    def flush(self):
        self.proc.stdin.close()
        deadline=time.monotonic()+2
        result=[]
        while self.reader.is_alive() and time.monotonic()<deadline:
            result.extend(self.drain());time.sleep(.01)
        result.extend(self.drain())
        return result
    def close(self):
        self.done.set()
        if self.proc.poll() is None:self.proc.terminate()
        try:self.proc.wait(timeout=1)
        except subprocess.TimeoutExpired:self.proc.kill();self.proc.wait()
        for stream in (self.proc.stdin,self.proc.stdout):
            if stream:stream.close()
        self.reader.join(timeout=1)

class AvH264:
    """PyAV is optional. Use low-latency H.264 with Annex B access units."""
    def __init__(self,opts):
        import av
        self.av=av
        self.ctx=av.CodecContext.create("libx264","w")
        self.ctx.width=opts.width;self.ctx.height=opts.height;self.ctx.pix_fmt="yuv420p"
        self.ctx.time_base=Fraction(1,round(opts.fps));self.ctx.framerate=Fraction(round(opts.fps),1)
        self.ctx.bit_rate=opts.bitrate*1000;self.ctx.gop_size=max(1,int(opts.fps*2));self.ctx.max_b_frames=0
        self.ctx.options={"preset":"ultrafast","tune":"zerolatency","profile":"baseline",
                          "x264-params":"aud=1:repeat-headers=1:annexb=1:bframes=0"}
        self.ctx.open();self.i=0
    def encode(self,image):
        f=self.av.VideoFrame.from_image(image);f.pts=self.i;self.i+=1
        return [bytes(p) for p in self.ctx.encode(f)]
    def flush(self):return [bytes(p) for p in self.ctx.encode(None)]
    def close(self):pass

def video_encoder(opts):
    if opts.width%2 or opts.height%2:return None
    try:return AvH264(opts)
    except Exception:pass
    if shutil.which("ffmpeg"):
        try:return FFmpegH264(opts)
        except OSError:pass
    return None

def choose_codec(opts,caps,report):
    if opts.legacy:return "lossless",None
    if opts.codec=="lossless":return "lossless",None
    if (opts.codec=="h264" or (opts.codec=="auto" and not caps&JPEG)) and caps&H264:
        encoder=video_encoder(opts)
        if encoder:return "h264",encoder
        report("H.264 encoder unavailable; using JPEG (install PyAV or FFmpeg for H.264).")
    if caps&JPEG:return "jpeg",None
    if caps&LEGACY:return "lossless",None
    raise RuntimeError("Receiver has no supported codec")

def demo_image(opts,count,Image,ImageDraw):
    im=Image.new("RGB",(opts.width,opts.height),"#111111")
    draw=ImageDraw.Draw(im)
    for i,color in enumerate(("#e94646","#43cc7a","#4585ef","#f6d14b")):
        x=(i*opts.width//4+count*5)%opts.width
        draw.rectangle((x,0,min(opts.width-1,x+opts.width//4-2),opts.height//3),fill=color)
    draw.text((12,opts.height//2),"KVMCast live test - frame "+str(count),fill="white")
    return im

def start_audio(opts,stop,send,report):
    if opts.audio=="off":return None
    def run_demo():
        phase=0;target=time.monotonic()
        while not stop.is_set():
            samples=bytearray()
            for i in range(960):
                x=int(700*math.sin(2*math.pi*440*phase/48000));phase=(phase+1)%48000
                samples.extend(struct.pack("<hh",x,x))
            try:send(packet(b"AUD2",48000,2,samples))
            except OSError:break
            target+=.02;stop.wait(max(0,target-time.monotonic()))
            if time.monotonic()-target>.15:target=time.monotonic()
    def run_input():
        try:import sounddevice as sd
        except ImportError:report("Audio input needs sounddevice. Video continues.");return
        q=queue.Queue(3)
        def callback(data,frames,timing,status):
            # Explicitly selected recording input only. Bounded audio queue.
            if frames!=960:return
            try:q.put_nowait(bytes(data))
            except queue.Full:
                # PCM packets are independent: keep recent audio, not stale input.
                try:q.get_nowait()
                except queue.Empty:pass
                try:q.put_nowait(bytes(data))
                except queue.Full:pass
        dev=int(opts.audio_device) if opts.audio_device.isdigit() else opts.audio_device or None
        try:
            with sd.RawInputStream(samplerate=48000,channels=2,dtype="int16",blocksize=960,device=dev,callback=callback):
                while not stop.is_set():
                    try:data=q.get(timeout=.1)
                    except queue.Empty:continue
                    send(packet(b"AUD2",48000,2,data))
        except Exception as exc:report("Audio input unavailable: "+str(exc))
    thread=threading.Thread(target=run_demo if opts.audio=="demo" else run_input,daemon=True)
    thread.start();return thread

def run_cast(opts,stop=None,report=print):
    from PIL import Image,ImageDraw,ImageOps
    if not 2<=opts.width<=MAX_W or not 2<=opts.height<=MAX_H or not .5<=opts.fps<=30 or not 30<=opts.quality<=95 or not 100<=opts.bitrate<=12000:
        raise ValueError("Limit: 2–1280 x 2–1024, 0.5–30 FPS, JPEG quality 30–95, bitrate 100–12000 kbps")
    if len(opts.pin)!=8 or not opts.pin.isascii() or not opts.pin.isdigit():raise ValueError("Enter the eight-digit pairing code")
    if not opts.host:raise ValueError("Enter a receiver address")
    if opts.legacy and opts.audio!="off":raise ValueError("Legacy mode does not support audio")
    stop=stop or threading.Event()
    capture=None;first=None;encoder=None;audio_thread=None
    try:
        if not opts.demo:
            capture=ScreenCapture();first=capture.grab()
            report("In-process screen capture ready." if capture.mss else "Using Pillow screen capture; install mss for faster capture.")
        with socket.create_connection((opts.host,opts.port),timeout=5) as sock:
            sock.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
            # Reduce buffered data in the fallback mode as well.
            sock.setsockopt(socket.SOL_SOCKET,socket.SO_SNDBUF,32768)
            sock.sendall((b"KVC1" if opts.legacy else b"KVC2")+opts.pin.encode("ascii"))
            reply=recv_exact(sock,4)
            if opts.legacy:
                if reply!=b"OKAY":raise ConnectionError("Pairing rejected. Check the newly displayed code.")
                caps=LEGACY
            else:
                if reply!=b"OK2!":raise ConnectionError("Pairing rejected or old receiver. Use --legacy for 0.4, with the new PIN.")
                caps=struct.unpack("!I",recv_exact(sock,4))[0]
            flow=bool(caps&FLOW and not opts.legacy)
            display=(0,0)
            if flow:
                sock.sendall(packet(b"FLW2",0,0,b"\x01"))
                fmt=recv_exact(sock,8)
                if fmt[:4]!=b"FMT2":raise ConnectionError("Receiver flow negotiation failed")
                display=struct.unpack("!HH",fmt[4:])
            bw,bh=opts.width,min(opts.height,MAX_H if flow else 720)
            if opts.auto_size and all(display):
                # Automatic low-latency mode derives its resolution bounds from the
                # actual output aspect ratio, not a hard-coded 16:9 canvas.
                bw,bh=fit_dimensions(*display,min(bw,display[0]),min(bh,display[1]))
            if first is not None:w,h=fit_dimensions(*first.size,bw,bh)
            else:w,h=bw//2*2,bh//2*2
            cfg=replace(opts,width=w,height=h)
            codec,encoder=choose_codec(cfg,caps,report)
            sock.settimeout(4);lock=threading.Lock()
            sent_bytes=0;sent_frames=0;ack_ms=0.;render_ms=0.
            def send(data):
                nonlocal sent_bytes
                with lock:
                    if stop.is_set():return
                    sock.sendall(data);sent_bytes+=len(data)
            def send_video(tag,w,h,payload):
                nonlocal sent_frames,ack_ms,render_ms
                start=time.monotonic()
                send(packet(tag,w,h,payload))
                if stop.is_set():return
                if flow:
                    response=recv_exact(sock,8)
                    if response[:4]!=b"ACK2":raise ConnectionError("Invalid receiver frame acknowledgement")
                    ack_ms=(time.monotonic()-start)*1000
                    render_ms=struct.unpack("!I",response[4:])[0]
                sent_frames+=1
            screen=f" • display {display[0]}×{display[1]}" if all(display) else ""
            report(f"Connected using {codec.upper()} • {w}×{h}{screen} • {'frame-paced' if flow else 'legacy transport'}. Trusted LAN only.")
            if opts.audio!="off":
                if caps&AUDIO:audio_thread=start_audio(opts,stop,send,report)
                else:report("Receiver does not support audio.")
            quality=opts.quality;count=0;last=time.monotonic();last_frames=0;last_bytes=0;slow_intervals=0
            while not stop.is_set() and (not opts.frames or count<opts.frames):
                start=time.monotonic()
                if opts.demo:im=demo_image(cfg,count,Image,ImageDraw)
                else:
                    screenshot=first if first is not None else capture.grab();first=None
                    # Actual frame content is scaled, not padded. If the capture source
                    # changes aspect mid-stream, crop to the negotiated frame size.
                    im=ImageOps.fit(screenshot,(cfg.width,cfg.height),method=Image.Resampling.BILINEAR)
                if codec=="h264":
                    try:payloads=encoder.encode(im)
                    except (OSError,RuntimeError,ValueError) as exc:
                        encoder.close();encoder=None
                        codec="jpeg" if caps&JPEG else "lossless"
                        report("H.264 failed; using "+codec+": "+str(exc))
                    else:
                        for payload in payloads:send_video(b"H264",im.width,im.height,payload)
                if codec=="jpeg":
                    buf=io.BytesIO();im.save(buf,format="JPEG",quality=quality,subsampling=2)
                    payload=buf.getvalue();send_video(b"JPG2",im.width,im.height,payload)
                    if opts.adaptive:
                        elapsed=time.monotonic()-start
                        if elapsed>.85/opts.fps:quality=max(35,quality-3)
                        elif elapsed<.5/opts.fps:quality=min(opts.quality,quality+1)
                elif codec=="lossless":
                    send_video(b"FRM1",im.width,im.height,zlib.compress(im.tobytes(),1))
                count+=1;since=time.monotonic()-last
                if since>=2:
                    measured=(sent_frames-last_frames)/since
                    details=f" • ack {ack_ms:.0f} ms / receiver {render_ms:.0f} ms" if flow else ""
                    report(f"{codec.upper()} • {cfg.width}×{cfg.height} • {measured:.1f} FPS • {(sent_bytes-last_bytes)*8/since/1e6:.2f} Mbps"+details)
                    # No frame queue: the attainable FPS naturally follows capacity.
                    # For Auto JPEG adjust dimensions if throughput remains insufficient.
                    if opts.auto_size and opts.adaptive and codec=="jpeg":
                        slow_intervals=slow_intervals+1 if measured<opts.fps*.75 else 0
                        if slow_intervals>=2 and cfg.width>320 and cfg.height>200:
                            nw=max(320,int(cfg.width*.8)//2*2);nh=max(200,int(cfg.height*.8)//2*2)
                            nw,nh=fit_dimensions(cfg.width,cfg.height,nw,nh)
                            cfg=replace(cfg,width=nw,height=nh);quality=min(opts.quality,quality+8);slow_intervals=0
                            report(f"Auto: lowering resolution to {nw}×{nh} to reduce latency.")
                    last=time.monotonic();last_frames=sent_frames;last_bytes=sent_bytes
                stop.wait(max(0,1/opts.fps-(time.monotonic()-start)))
            if opts.frames and encoder and not stop.is_set():
                for payload in encoder.flush():send_video(b"H264",cfg.width,cfg.height,payload)
            stop.set()
            if audio_thread:audio_thread.join(timeout=.3)
    finally:
        stop.set()
        if encoder:encoder.close()
        if audio_thread:audio_thread.join(timeout=.3)
        if capture:capture.close()

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("host",nargs="?");p.add_argument("--discover",action="store_true");p.add_argument("--port",type=int,default=PORT)
    p.add_argument("--pin");p.add_argument("--width",type=int,default=640);p.add_argument("--height",type=int,default=480)
    p.add_argument("--fps",type=float,default=15);p.add_argument("--codec",choices=["auto","h264","jpeg","lossless"],default="auto")
    p.add_argument("--quality",type=int,default=60);p.add_argument("--bitrate",type=int,default=1000);p.add_argument("--demo",action="store_true")
    p.add_argument("--auto-size",action="store_true");p.add_argument("--fixed-quality",action="store_true");p.add_argument("--frames",type=int,default=0);p.add_argument("--legacy",action="store_true")
    p.add_argument("--audio",choices=["off","demo","input"],default="off");p.add_argument("--audio-device",default="")
    args=p.parse_args()
    if args.discover:
        devices=discover()
        for i,d in enumerate(devices,1):print(f"{i}. {d.name} – {d.address}:{d.port}"+(" (busy)" if d.busy else ""))
        if not args.host:
            if len(devices)!=1:return
            args.host=devices[0].address;args.port=devices[0].port
    if not args.host:p.error("Specify a receiver IPv4 address or use --discover")
    if args.frames<0:p.error("Frame count must be nonnegative")
    args.pin=args.pin or getpass.getpass("Pairing code: ")
    del args.discover
    args.adaptive=not args.fixed_quality;del args.fixed_quality
    run_cast(Options(**vars(args)))

if __name__=="__main__":
    try:main()
    except KeyboardInterrupt:print("\nDisconnected.")
    except (OSError,ConnectionError,RuntimeError,ValueError,ImportError) as exc:sys.exit(str(exc))
