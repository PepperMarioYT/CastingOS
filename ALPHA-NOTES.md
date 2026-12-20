# Casting OS 0.7 Alpha

This is not a stable release. Use a virtual machine with a disposable
virtual disk before trying physical hardware. Keep backups of any data.
Whole-disk installation is destructive and does not support dual boot.
The installer never selects the live boot drive and cannot format without
local confirmation. For this Alpha, supported targets are fixed internal
512-byte-logical-sector disks from 2 GiB to under 2 TiB; MBR partitioning,
384 MiB FAT32 boot partition, remaining space ext4 media/settings.
The system still runs from an initramfs; the installed state filesystem
is separate from the system image. Prefer at least 768 MiB in Alpha VMs.
Installed state and saved Wi-Fi profiles are local, not cloud synchronized.
Unencrypted storage is not suitable for storing sensitive media/credentials.

## User-facing controls
- Enter first-time greeting; Up/Down choose; Enter next; Esc back.
- Wi-Fi F10 continues/skips; this is an initial reuse of the Wi-Fi UI.
- Launcher is the existing carousel. Esc from Launcher or 2 min inactivity
  activates Standby. Launcher key or navigation returns to Launcher.
- Power offers Shut down, Restart or Standby.
- Hardware volume keys show an OSD. Optional supported CIR receivers map
  standard Linux OK, Back, Home and volume key events; hardware untested.
- Status row shows signal bars (not dBm), wired status, battery when
  detected, volume/mute and clock.

## Build
Use the same Debian 7.3.4+deb13-amd64 kernel, existing source prerequisites,
and the compiled GPL experimental driver from 0.6.6.5 Full.
Additional packages: fdisk, e2fsprogs, dosfstools, libfdisk1, libext2fs2t64,
libcom-err2, libss2, libuuid1, libblkid1, libsmartcols1, libmount1,
libreadline8t64, libncursesw6, libtinfo6, libselinux1, libpcre2-8-0.
Extract these matching Debian packages to a directory and pass
--installer-root /path/to/extracted-root to scripts/build.py.
The existing GRUB directory supplies grub-bios-setup and boot.img.
The host supplies zoneinfo data, which is copied as IANA rules for setup.
No host disk is mounted or written during the ISO build.

## Important scope
Alpha is a foundation rather than all of 0.7. See RELEASE-PLAN-0.7.md.
Media sharing over KVMCast, ad-hoc and KVMCast Wi-Fi Direct,
signed URL-based updates/rollback, complete localization, wallpapers,
per-device audio selection, brightness OSD, sleep/recovery, full
automatic Wi-Fi switching, and broad physical compatibility tests are
not complete. Do not confuse the existing Miracast Wi-Fi Direct receiver
with the planned KVMCast Wi-Fi Direct transport.
