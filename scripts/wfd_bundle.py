"""Bundle only the GStreamer components required for the Wi-Fi Display sink."""
from pathlib import Path
import os,re,shutil,subprocess

PLUGINS="coreelements app rtp rtpmanager mpegtsdemux videoparsersbad openh264 videoconvertscale dvdlpcmdec audioparsers faad audioconvert audioresample typefindfunctions playback wavparse mpg123 flac ogg vorbis isomp4 matroska vpx volume audiorate opus id3demux apetag".split()
LIBS=("libgstreamer-1.0.so.0","libgstapp-1.0.so.0","libglib-2.0.so.0")
PACKAGES=("libgstreamer1.0-0","libgstreamer-plugins-base1.0-0","libgstreamer-plugins-bad1.0-0","gstreamer1.0-plugins-base","gstreamer1.0-plugins-good","gstreamer1.0-plugins-bad","gstreamer1.0-plugins-ugly","liborc-0.4-0t64","libfaad2")
def bundle(project,root):
    media=root/"bin/casting-wfd-media"
    radio=root/"bin/casting-wfd-radio"
    flags=["gcc","-std=c11","-O2","-Wall","-Wextra","-Werror","-s"]
    subprocess.run([*flags,str(project/"src/wfd_media.c"),*["-Wl,-l:"+x for x in LIBS],"-o",str(media)],check=True)
    subprocess.run([*flags,"-static",str(project/"src/wfd_radio.c"),"-o",str(radio)],check=True)
    pdir=root/"usr/lib/casting-gst";pdir.mkdir(parents=True,exist_ok=True)
    local=Path("/usr/lib/x86_64-linux-gnu/gstreamer-1.0")
    player=root/"bin/casting-files"
    subprocess.run([*flags,str(project/"src/casting_files.c"),*["-Wl,-l:"+x for x in (*LIBS,"libgobject-2.0.so.0")],"-o",str(player)],check=True)
    files=[media,player]
    for name in PLUGINS:
        p=local/("libgst"+name+".so")
        if not p.is_file():raise RuntimeError(f"Missing Wi-Fi Display plugin {p}")
        shutil.copy2(p,pdir/p.name);files.append(p)
    scanner=Path("/usr/lib/x86_64-linux-gnu/gstreamer1.0/gstreamer-1.0/gst-plugin-scanner")
    shutil.copy2(scanner,root/"bin/gst-plugin-scanner");files.append(scanner)
    dst=root/"lib/x86_64-linux-gnu";deps={}
    for p in files:
        output=subprocess.check_output(["ldd",str(p)],text=True,env={k:v for k,v in os.environ.items() if k!="LD_LIBRARY_PATH"})
        for line in output.splitlines():
            m=re.match(r"^\s*(\S+)\s*=>\s*(/\S+)",line)
            if m:deps[m.group(1)]=Path(m.group(2))
            elif "not found" in line:raise RuntimeError(line)
    for soname,p in deps.items():
        if not (dst/soname).exists():shutil.copy2(p,dst/soname,follow_symlinks=True)
    packages=set(PACKAGES)
    for path in deps.values():
        for candidate in (path,path.resolve()):
            result=subprocess.run(["dpkg-query","-S",str(candidate)],capture_output=True,text=True)
            if result.returncode==0:
                for line in result.stdout.splitlines():
                    package=line.split(": ",1)[0].split(":")[0]
                    if package:packages.add(package)
                break
    for package in sorted(packages):
        notice=Path("/usr/share/doc")/package/"copyright"
        if not notice.is_file():raise RuntimeError(f"Missing third-party notice: {package}")
        dest=root/"usr/share/doc"/package/"copyright";dest.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(notice,dest)
        shutil.copy2(notice,project/"third-party-notices"/(package+"-wfd-copyright.txt"))
    report="Casting OS 0.6 Wi-Fi Display runtime (Debian 13 x86-64)\n\n"
    report+="Plugins: "+", ".join(PLUGINS)+"\n\n"
    report+="\n".join(f"{k}: {v.resolve().name}" for k,v in sorted(deps.items()))+"\n"
    report+="\nPackage notices included in third-party-notices and /usr/share/doc.\n"
    (project/"WFD-DEPENDENCIES.txt").write_text(report)
    print("Wi-Fi Display:",len(PLUGINS),"GStreamer plugins,",len(deps),"runtime dependencies.",flush=True)
