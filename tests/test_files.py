import os,struct,subprocess,fcntl,mmap,pathlib,tempfile,time
from PIL import Image
root=pathlib.Path(__file__).resolve().parents[1]
bin=root/'build/tests'
tmp=root/'.tmp';tmp.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=tmp) as name:
    d=pathlib.Path(name)
    for fmt in ['JPEG','PNG','WEBP','BMP','GIF']:
        p=d/(fmt+'.image')
        Image.new('RGB',(160,100),(200,40,90)).save(p,fmt)
        with p.open('rb') as f: result=subprocess.check_output([bin/'casting-photo','view'],stdin=f,timeout=5)
        assert struct.unpack('=II',result[:8])==(160,100) and len(result)==8+160*100*3,fmt
        with p.open('rb') as f, (d/'crop.jpg').open('wb') as out:subprocess.run([bin/'casting-photo','crop','1280','960'],stdin=f,stdout=out,check=True,timeout=5)
        assert Image.open(d/'crop.jpg').size==(1280,960)
    for dims, expected in [((1920,1080),'1280 720'),((1366,768),'1366 768'),((1024,768),'1280 960'),((1200,1920),'1280 2048')]:
        out=subprocess.check_output(['sh',root/'rootfs/casting-wallpapers','--dimensions',*map(str,dims)],text=True).strip()
        assert out==expected,(dims,out)
    for ext,opts,video in [('wav',[],False),('mp3',[],False),('flac',[],False),('ogg',[],False),('mp4',['-c:v','libx264','-pix_fmt','yuv420p','-c:a','aac'],True),('mkv',['-c:v','libx264','-pix_fmt','yuv420p','-c:a','aac'],True),('webm',['-c:v','libvpx','-c:a','libvorbis'],True)]:
        p=d/('clip.'+ext)
        cmd=['ffmpeg','-hide_banner','-loglevel','error','-f','lavfi','-i','sine=frequency=440:duration=0.6']
        if video:cmd+=['-f','lavfi','-i','testsrc2=size=160x90:rate=10:duration=0.6']
        subprocess.run(cmd+opts+['-y',str(p)],check=True,timeout=30)
        mem=os.memfd_create('files-test');size=224+1280*720*3;os.ftruncate(mem,size)
        with mmap.mmap(mem,size) as buf, p.open('rb') as f:
            struct.pack_into('=I',buf,32,75)
            a=fcntl.fcntl(mem,fcntl.F_DUPFD_CLOEXEC,10);b=fcntl.fcntl(f.fileno(),fcntl.F_DUPFD_CLOEXEC,10)
            try:
                proc=subprocess.run(['bash','-c',f'exec 3<&{a} 4<&{b}; exec "{bin}/casting-files"'],pass_fds=(a,b),env={**os.environ,'WFD_AUDIO_HELPER':str(bin/'casting-audio'),'WFD_AUDIO_DEVICE':'null','GST_REGISTRY':str(d/'registry.bin')},timeout=25)
                phase,_,_,_,_,frames,packets,drops,_,_=struct.unpack_from('=10I',buf)
                assert proc.returncode==0 and phase==7 and packets>0 and (not video or frames>0),(ext,proc.returncode,phase,frames,packets,drops,buf[40:200])
                print(ext,'passed:',frames,'video frames;',packets,'PCM packets',flush=True)
            finally:os.close(a);os.close(b)
        os.close(mem)
print('Image formats, exact wallpaper dimensions and local audio/video playback passed')
