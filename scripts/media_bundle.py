"""Build isolated decoding/playback helpers and package their ELF dependencies.

No system package installation or network activity. Runtime libraries come
from the Linux build host; build only on matching Debian 13 x86-64.
"""
from pathlib import Path
import shutil,subprocess,re,os
MEDIA_LIBS=("libgdk_pixbuf-2.0.so.0","libgobject-2.0.so.0","libglib-2.0.so.0","libopenh264.so.8")
PHOTO_LIBS=("libgdk_pixbuf-2.0.so.0","libgobject-2.0.so.0","libglib-2.0.so.0","libwebp.so.7")
AUDIO_LIBS=("libasound.so.2",)
def build(project,root):
    dst=root/"lib/x86_64-linux-gnu";dst.mkdir(parents=True,exist_ok=True)
    notice=root/"usr/share/doc";notice.mkdir(parents=True,exist_ok=True)
    # These helpers do not participate in the static launcher. They run as
    # separate processes with bounded buffers and non-root privileges.
    deps={}
    for name,libs in (("casting-media",MEDIA_LIBS),("casting-audio",AUDIO_LIBS),("casting-photo",PHOTO_LIBS)):
        binary=root/"bin"/name
        cmd=["gcc","-std=c11","-O2","-Wall","-Wextra","-Werror","-s",str(project/"src"/(name.replace("-","_")+".c")),*["-Wl,-l:"+lib for lib in libs],"-o",str(binary)]
        subprocess.run(cmd,check=True)
        result=subprocess.check_output(["ldd",str(binary)],text=True,env={k:v for k,v in os.environ.items() if k!="LD_LIBRARY_PATH"})
        for line in result.splitlines():
            m=re.search(r"^\s*(\S+)\s*=>\s*(/[^ ]+)",line)
            if m:deps[m.group(1)]=Path(m.group(2))
            elif "not found" in line:raise RuntimeError(line)
    cache=Path("/usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders.cache")
    sections=cache.read_text().split("\n\n")
    selected=[x for x in sections if any("libpixbufloader-"+kind+".so" in x for kind in ("bmp","gif"))]
    if len(selected)!=2:raise RuntimeError("BMP/GIF loaders unavailable")
    cache_dest=root/str(cache).lstrip("/");cache_dest.parent.mkdir(parents=True,exist_ok=True)
    cache_dest.write_text("\n\n".join(selected)+"\n")
    for section in selected:
        loader=Path(section.splitlines()[0].strip('"'))
        target=root/str(loader).lstrip("/");target.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(loader,target)
        for line in subprocess.check_output(["ldd",str(loader)],text=True).splitlines():
            m=re.search(r"^\s*(\S+)\s*=>\s*(/[^ ]+)",line)
            if m:deps[m.group(1)]=Path(m.group(2))
            elif "not found" in line:raise RuntimeError(line)
    for soname,p in deps.items():
        target=dst/soname
        if not target.exists():shutil.copy2(p,target,follow_symlinks=True)
    # Audio config is required by the ALSA shared-library runtime. Avoid
    # host-specific PulseAudio/pipewire config; use default ALSA hardware PCM.
    alsa=Path("/usr/share/alsa");target=root/"usr/share/alsa"
    for f in ("alsa.conf","cards","pcm","ctl"):
        p=alsa/f
        if p.is_dir():shutil.copytree(p,target/f,symlinks=False,dirs_exist_ok=True)
        elif p.is_file():(target/f).parent.mkdir(parents=True,exist_ok=True);shutil.copy2(p,target/f)
    # Find Debian copyright notices for libraries by matching exact package
    # stems (also include common dependencies and ALSA data).
    mapping={"libwebp.so.7":"libwebp7","libsharpyuv.so.0":"libsharpyuv0","libgdk_pixbuf-2.0.so.0":"libgdk-pixbuf-2.0-0","libgobject-2.0.so.0":"libglib2.0-0t64","libglib-2.0.so.0":"libglib2.0-0t64","libgmodule-2.0.so.0":"libglib2.0-0t64","libgio-2.0.so.0":"libglib2.0-0t64","libopenh264.so.8":"libopenh264-8","libasound.so.2":"libasound2t64","libjpeg.so.62":"libjpeg62-turbo","libpng16.so.16":"libpng16-16t64","libstdc++.so.6":"libstdc++6","libgcc_s.so.1":"libgcc-s1","libatomic.so.1":"libatomic1","libpcre2-8.so.0":"libpcre2-8-0","libffi.so.8":"libffi8","libmount.so.1":"libmount1","libselinux.so.1":"libselinux1","libblkid.so.1":"libblkid1","libz.so.1":"zlib1g","libm.so.6":"libc6","libc.so.6":"libc6"}
    packages=sorted(set(mapping.get(k,k) for k in deps)|{"libasound2-data"})
    for name in packages:
        p=Path("/usr/share/doc")/name/"copyright"
        if p.is_file():
            d=notice/name/"copyright";d.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(p,d)
            dest=project/"third-party-notices"/(name+"-media-copyright.txt");shutil.copy2(p,dest)
        else:print("Media notice not found:",name)
    # Capture the actual closure for reproducibility/audit.
    report="Casting OS 0.5.1 media runtime (host Debian 13 x86-64)\n"
    report+="\n".join(f"{k} : {p.resolve().name}" for k,p in sorted(deps.items()))+"\n"
    report+="JPEG: built-in GdkPixbuf JPEG loader / libjpeg-turbo. H.264: OpenH264 2.6 ABI. Audio: ALSA.\n"
    report+="Build dependencies: gcc, libgdk-pixbuf-2.0-0, libopenh264-8, libasound2t64, libasound2-data, their dependencies.\n"
    report+="Install from signed Debian 13 repositories. The source package notices are in third-party-notices.\n"
    (project/"MEDIA-DEPENDENCIES.txt").write_text(report)
    print("Media helpers and",len(deps),"shared runtime libraries bundled.")
