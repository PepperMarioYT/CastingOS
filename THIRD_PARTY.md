# Third-party components

The supplied development ISO uses official Debian 13 binary packages and independently written Casting OS source. It is intended for private development and testing, not release as a redistributable product. Preserve the upstream notices and satisfy the exact corresponding-source and other license obligations before redistributing.

Versions used to generate the image:
- Linux Debian backports packages linux-image-7.3.4+deb13-amd64, linux-binary-7.3.4+deb13-amd64, linux-modules-7.3.4+deb13-amd64 and linux-base-7.3.4+deb13-amd64, version 7.3.4-1~bpo13+1. Source packages linux and linux-signed-amd64: https://snapshot.debian.org/package/linux/ and https://snapshot.debian.org/package/linux-signed-amd64/. Exact inputs are listed in KERNEL-PACKAGES.txt.
- BusyBox Debian package busybox-static, version 1:1.37.0-6+b9. Source busybox 1:1.37.0-6: https://snapshot.debian.org/package/busybox/1%3A1.37.0-6/
- GRUB Debian packages grub-pc-bin and grub-efi-amd64-bin, 2.12-9+deb13u4. Source grub2 2.12-9+deb13u4: https://snapshot.debian.org/package/grub2/2.12-9%2Bdeb13u4/
- The statically linked C program uses the build machine's glibc 2.41-12+deb13u6 and zlib 1.3.1 libraries; build instructions and the complete original application source are supplied. System library copyrights and exact versions are not relicensed.
- Noto Sans Regular, copyright Google Inc./Google LLC, SIL Open Font License 1.1. Bundled font source and generated coverage atlas; notice in third-party-notices/noto-fonts-copyright.txt.
- Pillow is separately installed on the sender computer or used to regenerate the atlas.

Upstream licenses and notices from Debian binary packages are preserved in the source bundle's third-party-notices directory where available. To rebuild, obtain matching kernel, BusyBox and GRUB packages from official distribution repositories. Obtain exact corresponding upstream source archives and build scripts from the snapshot links before redistribution; check all applicable obligations for a release.

## 0.3 Wi-Fi components

The full build additionally includes selected firmware files from Debian 13
firmware packages, iw, wpa_supplicant, wpa_cli, wpa_passphrase, signed wireless
regulatory data, and their minimal dynamic library closure. Exact input package
names and versions are in WIFI-PACKAGES.txt; corresponding copyright notices
are included. Firmware is packaged as individually compressed original bytes,
not modified firmware. These components have their own licenses and may have
redistribution conditions distinct from Casting OS. Source and package metadata
are available through Debian's official package repository and snapshot archive.

## 0.5 media components

Separate decoding and playback helpers dynamically use the build host's Debian
13 libgdk-pixbuf (JPEG/PNG loaders, no GTK desktop), libjpeg-turbo, OpenH264
2.6 ABI, ALSA, and their runtime dependencies. See MEDIA-DEPENDENCIES.txt and
the copied Debian copyright notices. These libraries retain their respective
licenses. The sender may use locally installed Pillow, FFmpeg or PyAV and
sounddevice. Their installation and distribution are separate from Casting OS.

## 0.6 Wi-Fi Display components

The media worker additionally uses selected GStreamer 1.26 runtime plugins,
FAAD, OpenH264, and their dynamic library dependencies. Exact library versions
and selected plugins are in WFD-DEPENDENCIES.txt; upstream license notices
remain included with the corresponding Debian packages and source bundle.
Do not assume the Casting OS license covers these third-party components.

## 0.6.1 debugging components

Debug Mode uses the Debian OpenSSH server, ssh-keygen, libcrypt and their
runtime dependencies. Exact OpenSSH version and libraries are listed in
DEBUG-DEPENDENCIES.txt; preserved package notices are included in
third-party-notices. No ssh server is enabled on boot.

- Experimental Realtek RTL8821AU module (GPL-2.0-only): https://github.com/morrownr/8821au-20210708, commit 1a819991f5b75e64dfcf922b96a6681f367cbba0. The ISO contains the complete corresponding source ZIP with the Linux 7.3 API patch and GPL v2 license. The Git repository includes the source ZIP, patch and build script; compiled modules and ISO images are not committed.
