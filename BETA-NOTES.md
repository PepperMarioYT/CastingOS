# Casting OS 0.7 Beta 1

First Beta development checkpoint based on the tested 0.7 Alpha, not an RC
or a feature-complete/stable release.

## Added
- KVMCast media sharing (TCP port 47569) with an eight-digit pairing code,
  default-Cancel local approval, progress, cancellation, file limits and
  atomic no-overwrite publication. File and PIN are not encrypted; use
  only trusted local networks. JPEG, PNG and 48 kHz stereo PCM WAV.
- Sender GUI Share media and separate CLI sender. Installed media uses
  Alpha's persistent media directory; live files are temporary (16 MiB
  per transfer). Images are limited to 4 MiB compressed and 1280x1024
  pixels on playback; installed WAV files up to 512 MiB subject to free
  space. Receipt checks format headers; decoder validates actual images.
- PNG playback, dimmed monochrome wallpaper from Media Player (W),
  clock-style Standby, and configurable Standby timeout.
- ALSA playback device selection with friendly labels; applies to next
  playback. Brightness keys and OSD where hardware supports them.
- Miracast prefers free P2P adapters; otherwise attempts temporary
  suspension of Casting OS-managed station Wi-Fi and restoration when
  returning to KVMCast. Snapshot is RAM-only.
- Experimental RTL8821AU driver stays opt-in; native driver remains default.

- Signed sequential Update ZIPs and installed-only A/B boot slots,
  user-confirmed updates, resumable chains and rollback on restart
  (see UPDATE-PROTOCOL.md). The production public key is pinned; signed catalog and hardware testing
  are pending. Fresh installation required for earlier Alpha layouts.

## Tested
The production-key Beta 1 candidate was built with the matched experimental
module and tested for both BIOS and UEFI installation/OOBE. The signing
workflow and production catalog are not yet activated. See TEST-RESULTS.md.
Physical HP Pavilion testing remains necessary.

## Deferred
KVMCast ad-hoc and Wi-Fi Direct transports; local video playback; full
localization; production release signing/upgrade validation; storage/recovery and
accessibility expansion; full remote/input-hotplug and hardware validation.
