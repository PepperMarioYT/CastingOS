# Casting OS 0.7 RC2 — Release Candidate 2

A tiny, keyboard-first Linux receiver appliance. **Release candidate, not production-ready.** See RC2-NOTES.md for current changes, RC1-NOTES.md for RC1, BETA9-NOTES.md for the unpublished Beta 9, BETA8-NOTES.md for Beta 8, BETA7-NOTES.md for Beta 7, BETA6-NOTES.md for Beta 6, BETA5-NOTES.md for Beta 5, BETA4-NOTES.md for Beta 4, BETA3-NOTES.md for Beta 3, BETA2-NOTES.md for Beta 2, BETA-NOTES.md for Beta 1, ALPHA-NOTES.md for the installer and OOBE, and RELEASE-PLAN-0.7.md for future release gates. Download verified builds from the GitHub Releases page, or build the image locally.

## Prerelease period

RC2 is a testing build. System screens identify the prerelease and show its
remaining days. Installed prereleases show an Update Now notice 30 days after
the UTC release-build timestamp; it opens the signed updater. If offline or
the clock is wrong, use W (Wi-Fi) or T (sync clock) on the update screen.
Live media remains usable for installation and recovery, and cast video is
not watermarked. An incorrect clock earlier than the release timestamp is
treated as unknown instead of expired.

## Licensing

KVMCast is MIT-licensed; see LICENSES/MIT.txt. Casting OS core licensing and the community-fork exception are pending final confirmation. See LICENSE and THIRD_PARTY.md.

## Quick start

1. Prefer a virtual machine first. Attach `CastingOS-0.7-rc2-x86_64.iso` as the virtual CD. Use at least 512 MiB RAM, two virtual CPUs, standard VGA graphics when available, and a virtual Ethernet adapter.
2. For a physical x86-64 PC, write the ISO as a **raw boot image** to an empty USB stick using a trusted imaging utility. This erases the selected USB stick, so back up its contents and double-check that the selected device is the USB, not your computer's drive.
3. Boot in legacy BIOS or 64-bit UEFI mode. This privately built UEFI image is unsigned and therefore is not supported by Secure Boot. Prefer a compatible virtual machine for testing rather than changing security settings.
4. On the Try Casting OS screen, press Enter. The live receiver defaults to KVMCast Middleman mode. Plug the receiver into an existing network with Ethernet and DHCP. A wireless sender on the same LAN can also connect. For wireless receiver setup, open Settings from the launcher (Right, Enter from Cast), then Network → Wi-Fi.
5. Wait for the displayed IPv4 address and eight-digit pairing code. No internet connection or online account is needed.

## Native KVMCast sender

Download the standalone Windows, macOS or Linux app from the release assets.
Select **Find**, choose the correct receiver, enter its eight-digit pairing code,
then start casting or choose **Share media**. Use 480p for older machines or
1280-wide detail mode for a faster receiver. The source aspect ratio is retained.
Files require approval on Casting OS. See [native sender details](native/README.md).

## Python KVMCast sender

On the sender computer, install Python 3 and Pillow. The GUI uses Tkinter
(included with many Python distributions; install your distro's python3-tk
if necessary). Run from the extracted source directory:

```sh
python3 -m pip install Pillow mss
python3 scripts/kvmcast_gui.py
```

The GUI discovers receivers on the same local network. Select one, enter the
eight-digit code and choose Screen or Test pattern. If discovery is blocked
by the network or VM NAT, manually enter the receiver address.

Command line (the demo requires no screen-recording permission):

```sh
python3 scripts/kvmcast_sender.py --discover
python3 scripts/kvmcast_sender.py 192.168.1.204 --demo --codec jpeg
python3 scripts/kvmcast_sender.py 192.168.1.204 --demo --codec h264 --audio demo
```

Use the actual receiver IP. Automatic mode now prefers JPEG for older receiver CPUs. Choose H.264
explicitly when PyAV (optional `python3 -m pip install av`) or FFmpeg with
libx264 is installed. If the encoder is unavailable, the sender falls back to
JPEG. The original zlib lossless mode remains available with `--codec lossless`.
The optional MSS dependency captures in-process, avoiding the per-frame
screencapture subprocess on systems where MSS works. Pillow is the fallback.
`--legacy` pairs with 0.4. JPEG automatically reduces quality when sends are slow;
H.264 uses a low-latency fixed bitrate controlled by `--bitrate`.
0.5.1 supports frames up to 1280x1024, including non-16:9 video. Older
receivers remain capped at 1280x720. Resolution presets and editable custom
sizes represent maximum dimensions: the source aspect ratio is retained.
Auto (low latency) starts with a 640x480 bound, adjusts for the receiver
display, and reduces the JPEG resolution if the requested FPS cannot be met.
The sender waits for an acknowledgement following each submitted frame on
0.5.1 receivers, eliminating a queue of outstanding TCP video frames.
It reports achieved FPS, bitrate, acknowledgement RTT and receiver processing
time; these are not measurements of end-to-end screen-to-screen latency.
Start with Automatic/JPEG, Auto (low latency), 15 FPS, audio off. An explicit
command for the HP laptop test:
```sh
python3 scripts/kvmcast_sender.py RECEIVER_IP --codec jpeg --auto-size --fps 15
```
Playback is software-rendered, and actual performance depends on the machine.
H.264's dependency chain is preserved (encoded frames are not randomly dropped).

Omit --demo for screen capture. Optional audio is off by default. Use
`--audio demo` for a quiet generated test tone, or `--audio input` with
sounddevice installed (`python3 -m pip install sounddevice`) and an explicitly
selected compatible recording input (`--audio-device`). The cross-platform
sender does not promise system-audio loopback on every OS; actual availability
depends on OS and selected input. Use the source-only native macOS preview in
macos/ for ScreenCaptureKit JPEG and opt-in system audio. The native app has not
been built with the macOS SDK here. Audio packets are PCM stereo at 48 kHz;
best-effort playback is not synchronized to frame timestamps.

**Security:** KVMCast 1 and 2 transmit the PIN and media without encryption.
Never expose the receiver port to the Internet, cast only on a trusted private
LAN, and don't transmit sensitive content. No remote input or network shell.

## Sharing media

Open the sender GUI and choose **Share media**, enter the receiver address
and PIN, then approve the transfer on the receiver. Command-line alternative:

    python3 scripts/kvmcast_share.py RECEIVER_IP photo.png

Open Media Player on the receiver. Enter opens the selected image, audio or video;
W sets a photo as the Standby wallpaper. Settings includes Standby style,
timeout, wallpaper clearing and audio-device selection. Transfers are
unencrypted and restricted to trusted local networks. See BETA-NOTES.md.

## Launcher and Settings

The installed launcher retains the keyboard-operated carousel: Cast, Settings,
Standby, Media, Power and Debug Mode. The live session adds Install. Arrow keys
select an app; Enter opens it; Esc goes back. The corner status bar stays fixed
during transitions. In Settings, Up/Down select a row, Left/Right change values
and Enter opens a detail page or performs the labeled action.

- **Network:** Wi-Fi, device name, receiver address and discovery.
- **Casting:** casting configuration, media sharing, Standby pairing code and statistics.
- **Display:** display information, 854-wide or 1280-wide interface resolution, Fit/Fill/Stretch, external display policy,
  brightness and performance. Press F while casting to cycle scaling and F3
  to toggle statistics.
- **Audio:** volume, mute, output route/device, test tone and system sounds.
- **Date and time:** date, city-based time zone, time format, network time,
  optional UTC hardware-clock synchronization and manual sync.
- **Personalization:** six Standby styles, wallpaper, individual status indicators,
  and motion preferences.
- **Startup:** initial screen, preferred casting mode, automatic receiver startup,
  standby timeout and boot animation.
- **System:** signed updates, automatic installation, Battery, About and diagnostics.

Media opens JPEG, PNG, WebP, BMP and GIF still images; WAV, MP3, FLAC and Ogg audio; and MP4, MKV and WebM video with supported codecs. F5 refreshes the media list; W makes an image the wallpaper. This is not
a general-purpose video player. Removable media is not automatically mounted.

## Beta 3 changes

- Battery app and corner charge percentage; low and critical battery warnings.
- Default-Cancel confirmation before manual shutdown or restart.
- Refreshed Settings, Network, Wi-Fi, Power, Updates and About.
- Update completion screen appears after the final successful update boot.
- Standalone native KVMCast senders for Windows, macOS and Linux; see native/README.md.
- Automated signed release and catalog activation. See BETA3-NOTES.md.

## Beta 2 interface improvements

- Press F3 on Miracast for connection diagnostics while discovery continues.
  See the adapter, current driver, receiver name, advertisement, discovery,
  and nearby Wi-Fi Direct devices. Press E to export a local report and Esc
  or F3 to return. A successful discovery command does not prove Windows
  can see the receiver.
- The fixed monochrome status bar shows volume/mute, battery percentage,
  network indicators, display count when multiple, casting activity,
  available updates, and the clock. Fullscreen casting stays unobstructed.

## Automatic updates (development)

In builds with automatic installation, installed devices check the signed
update catalog at startup when idle and every six hours thereafter.
Automatic installation defaults to On; open Settings → System → System updates, then press A to
switch it off or on. It runs only on idle Standby after a 30-second warning,
never during casting or media transfers, and waits for external power on
battery-equipped devices. Press any key during the warning to postpone.
Manual checks and installation remain available. Live USB sessions cannot
update. See UPDATE-PROTOCOL.md for the A/B recovery and signing design.

The staged Beta 1 image predates automatic installation. Beta 2 includes it.
Starting with Beta 3, the release workflow publishes the prerelease and activates the signed catalog only after all build, test and signature checks pass.

## External displays and Miracast (0.6)

Connect a TV or monitor by HDMI, VGA or another supported GPU connector.
Casting OS polls connected display status and attempts to select the external
display while leaving the laptop's built-in screen on standby. In Settings → Display,
choose the external display policy to mirror instead; F5 in Display information refreshes. The new DRM/KMS backend supports up to
two active outputs on one GPU with independent display modes (maximum selected
mode 1920x1200). Unsupported hardware falls back to the original framebuffer
backend; independent outputs cannot be provided by that fallback. Physical
dual-display and hot-plug behavior still require hardware testing.

To try experimental Miracast, open Cast, choose Miracast with Up/Down, then
Enter and Enter again to start. Use a spare or disconnected Wi-Fi Direct adapter.
Open Windows wireless display (Windows+K), or a compatible Android device's
wireless display feature, and look for Casting OS. Confirm a request locally
with Enter. Escape stops discovery/casting. This is a development implementation,
not a certified or verified Windows/Android-compatible product. Only push-button
pairing is supported; no HDCP, infrastructure mode or remote input.
See MIRACAST.md and TEST-RESULTS.md.

## New in 0.6.6.5

- Selecting Miracast detects a bound `rtw88_8821au` module and shows the
  Cancel / Use experimental driver warning. Cancel is the default.
- Bundles the actual GPL experimental `8821au.ko` driver for Linux
  7.3.4+deb13-amd64, with corresponding patched source. Switching remains
  explicit, temporary, offline and restricted to a disconnected adapter.
- The P2P capability parser now checks the actual supported interface modes
  section, not the TX/RX frame-type tables.
- See EXPERIMENTAL-DRIVER.md for recovery and build details. The native
  driver remains the automatic default. Actual Miracast interoperability
  on RTL8821AU is not yet verified.

## New in 0.6.6.4

- Use the private supplicant global control socket for `SET wifi_display 1`
  and sink advertisement, with interface fallback for supplicant variants.
- Confirm the P2P device is active before announcing discovery; correct the
  social-channel discovery fallback syntax.
- Monitor connection requests from the dedicated supplicant's global socket
  (falling back to its interface monitor). Keep local approval mandatory.
- Record commands and results in `/run/wfd/radio.log`. For initial service
  startup failures see `/run/wfd/supplicant.log`. No change to KVMCast.

## New in 0.6.6.3

- App/page open and close transitions animate the entire composited screen
  (including returning arrows and Live session label) left-to-right while
  fading in, over 160 ms. The clock stays stationary and at normal brightness.
  Carousel selections retain fixed navigation arrows and label.
- Once Try Casting OS reaches the live launcher, Escape cannot return to the
  boot choice. Other screens still close normally to the launcher. The optional
  compatibility warning can still be cancelled before entering.
- The live launcher has an Install app beside Shutdown. It opens a full-screen
  installer preview with no writable disk selection or installation action;
  the real disk installer is deferred to 0.7. The same preview is accessible
  from the initial boot choices. The Install app is not listed in installed mode.

## New in 0.6.6.2

The carousel arrows, corner clock and Live session label are composited as
fixed-position UI chrome. Arrow brightness and position do not change during
selection or startup animations; arrows appear only on launcher and boot
carousels. The clock remains steady on dialogs. The entire remaining menu
slides left-to-right by 40 logical pixels while fading in (120 ms carousel
selection, 160 ms page/submenu transition). At startup the centered icon
brightens from gray to white over 240 ms as other content slides in. Ordinary
setting values, list selections and countdowns do not animate. Cast entry
fades the previous menu to a black frame (100 ms), then fades in video (150 ms);
the existing native display mode remains unless a change is pending. Reduced
motion/performance mode bypass the animation. No overlay on fullscreen video
or the progress splash. Animations are paced at a maximum of about 30 FPS.

## New in 0.6.2

- Early GRUB and framebuffer splash, keyboard menu slide/fade transitions and cast fade-in. Reduced motion and performance mode disable animations.
- Monochrome UI with amber/red reserved for warning and error states. Confirmation dialogs default to Cancel.
- Network settings allow choosing the advertised receiver name. The setting applies immediately to KVMCast discovery and on the next Miracast start.
- Settings include optional network clock synchronization, manual UTC offset, audio output preference (Auto/HDMI/Analog; applied to the next audio playback), connection/disconnection chimes, and performance mode. Network time uses an unauthenticated public NTP server; disable it for an offline-only appliance.
- Diagnostics: A opens About; E exports a local RAM-only text report to /run/media/diagnostics.txt. The report can contain local network addresses and device information; review before sharing.
- Miracast creates /run/wfd/radio.log even when no compatible adapter is found, reports occupied or incapable adapters, and tries a discovery fallback. Physical compatibility remains experimental.
- Native output resolution is retained to avoid unsupported modes. Existing external-first display policy and fit/fill/stretch remain.
- Settings are RAM-only and reset at reboot. Installation remains unavailable.

## Debug Mode (0.6.2)

Press F12 anywhere in the UI, or select Debug Mode from the launcher. The
screen takes over while receivers keep running. The displayed username
rotates every 25 seconds indefinitely until the first incoming connection.
The listener then closes and a twelve-digit SSH password is shown. Verify the
displayed host fingerprint and enter the password. Remote access is a
restricted diagnostic console, not a root shell. Type help to see available
commands; protected actions require a fresh four-digit on-device approval.
An offline device offers the local terminal. Esc denies a pending approval;
press Esc twice within five seconds to end an active session, or type exit.
See DEBUG-MODE.md for details.

## Controls

| Key | Function |
|---|---|
| Left / Right | Navigate apps / installer options |
| Enter | Select or open the selected app; on Cast, open configuration |
| Up / Down | Change casting protocol in Cast configuration |
| Escape | Back; disconnect when a video stream is fullscreen |
| F / F3 while casting | Cycle fit/fill/stretch / toggle live stats |
| D / F5 in Display | Mirror or external priority / refresh outputs |
| Windows / Super | Toggle between the local launcher and an active stream |
| F12 | Open Debug Mode from any UI screen |
| Ctrl + Alt + F2 | Local development terminal (VT2) |
| Ctrl + Alt + F1 | Return to Casting OS (VT1) |

Alpha now includes the guarded whole-drive installer. Live mode keeps settings in memory; installed settings and media are persistent. See ALPHA-NOTES.md for constraints. Remote keyboard/mouse forwarding, ad-hoc KVMCast, and multistream are not implemented.

## Wi-Fi and automatic driver detection (0.4)

Open **Wi-Fi** in the launcher. A single wireless adapter is automatically
selected; if several are found, choose one. Highlight a network and press Enter.
For secured networks, enter the password (masked; US keyboard layout).
F5 refreshes, F3 selects an adapter, F2 adds a hidden network from the network
list, and Delete disconnects on the connected screen. Esc returns to the launcher;
the receiver and Wi-Fi services continue to run.

Supported kernel drivers and redistributable firmware are bundled offline.
At boot and when USB/SDIO adapters appear, a device-event monitor resolves
hardware modaliases and loads the corresponding kernel driver and dependencies.
The supplied kernel includes native rtw88_8821au for RTL8821AU/RTL8811AU,
including USB ID 2357:0120. This is not an online driver downloader.
The in-tree driver set covers many Intel, Atheros/Qualcomm, Broadcom, Realtek,
MediaTek/Ralink, Marvell, and TI adapters. Unsupported hardware, missing
redistribution-restricted firmware (some Broadcom b43), and out-of-tree
proprietary drivers may still require a different device or a custom image.

Open, WPA/WPA2-Personal, WPA3-Personal and WPA2/WPA3 transition networks are
supported by the connection manager; actual compatibility depends on the
driver and access point. Enterprise, captive portals and ad-hoc KVMCast are not implemented.
Experimental Wi-Fi Direct is separate from the regular station connection manager. DHCP assigns a local IPv4 address, not an internet
default route. The supplicant reconnects and DHCP retries while running.
Live profiles disappear at reboot; installed Wi-Fi profiles are saved in private local state.

### Local terminal and diagnostics

Choose **Debug Mode**, then T, or press Ctrl+Alt+F2. Ctrl+Alt+F1 or typing exit returns
to the graphical receiver. This is a local development root shell. Remote debugging uses a separate opt-in one-shot SSH session. No internal drive is mounted automatically.

```sh
wifi list
wifi usb
wifi rescan
wifi scan wlan0
wifi connect wlan0 "Your network name"
wifi status wlan0
wifi logs wlan0
wifi disconnect wlan0
```

Replace wlan0 with your listed interface. The password prompt is hidden.
For WPA3-only networks append sae to the connect command; for mixed networks
append transition; for open networks append open. The GUI detects the security
type automatically. Association and DHCP have separate timeouts and diagnostic
logs. The system retries DHCP after successful association even if no lease
arrives initially. Use only networks you are authorized to connect to. Do not
share real passwords or unredacted network details.

## Build locally (Debian 13 x86-64)

Use a normal Linux workstation or Linux virtual machine, with an up-to-date signed package repository. Install dependencies:

```sh
sudo apt update
sudo apt install build-essential zlib1g-dev python3 python3-pil busybox-static kmod \
  linux-image-amd64 grub-pc-bin grub-efi-amd64-bin grub-common \
  xorriso mtools zstd libgdk-pixbuf-2.0-0 libopenh264-8 libasound2t64 libasound2-data ffmpeg libdrm-dev libgstreamer1.0-0 \
  libgstreamer-plugins-base1.0-0 gstreamer1.0-plugins-base \
  gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly openssh-server openssh-client libcrypt-dev
```

Use the matching Debian backports kernel packages listed in KERNEL-PACKAGES.txt. Choose the kernel version and matching module directory. The current split kernel packages may place vmlinuz in /usr/lib/modules/VERSION/vmlinuz; copy it to a writable build directory as vmlinuz-VERSION if necessary. The output must be a dedicated build directory.

```sh
KVER=7.3.4+deb13-amd64 # use the matching backports kernel
python3 scripts/build.py \
  --installer-root /path/to/extracted-installer-packages \
  --wifi-root /path/to/wifi-root \
  --kernel "/boot/vmlinuz-$KVER" \
  --modules "/lib/modules/$KVER" \
  --busybox /usr/bin/busybox
```

For the full Wi-Fi release, obtain and extract the Debian packages listed in
WIFI-PACKAGES.txt into one directory (e.g. `dpkg-deb -x package.deb wifi-root` for
each package), using a trusted signed Debian 13 package repository. Add
`--wifi-root /path/to/wifi-root` to the build command. The bundled kernel must
enable CONFIG_FW_LOADER_COMPRESS_ZSTD. The full image builder requires this option for the matching runtime loader. See INSTALLER-PACKAGES.txt for the extracted installer inputs.

To include the optional experimental RTL8821AU driver, first run
./experimental-driver/build.sh after installing matching headers, GCC 14,
pahole, bc and unzip. The source archive and patch are included; the
compiled module is generated locally and is not committed.

If your installed kernel lacks a generated modules.dep, use an unpacked kernel package in a writable directory or generate the index using the distribution's normal kernel package tools before building. The builder produces `build/CastingOS-0.7-beta1-x86_64.iso`; all output directories are regenerated at every run. No elevated privileges are needed for the build itself.

This prototype uses a prebuilt Debian Linux kernel and a custom BusyBox initramfs, rather than Buildroot. It loads a limited selection of Intel/virtual GPU and common wired Ethernet drivers. 0.2 adds VMware SVGA (vmwgfx), vmxnet3, additional legacy wired NICs and common USB Ethernet drivers, plus persistent DHCP lease handling. 0.3 adds the in-tree wireless driver tree and a terminal. On VMware the existing firmware framebuffer is preferred, when available, over loading vmwgfx. Real hardware and VMware itself must still be tested before declaring compatibility; QEMU’s emulated VMware SVGA adapter did not expose a supported framebuffer in the initial BIOS test.

## Tests

```sh
mkdir -p build/tests
make test-beta
```

The builder runs UI state and scaling checks automatically. `make test` also checks sender capture failures, KVC1 and KVC2, UDP discovery, JPEG/H.264 decoder output, paired PCM delivery, malformed-frame rejection, KMS mode selection, and synthetic WFD RTSP/RTP video + AAC playback. See TEST-RESULTS.md for the VM test results from this build.

## Source layout

- `src/casting.c`: monochrome 854x480 grayscale canvas, anti-aliased geometric icons, proportional Noto Sans atlas, bilinear UI scale, framebuffer presentation, keyboard input and launcher state machine.
- `src/kvmcast.c` / `kvmcast.h`: compact single-stream TCP receiver.
- `src/outputs.c`: DRM/KMS connector detection, mode selection and output presentation.
- `src/wfd_radio.c`, `src/wfd_media.c`, `src/wfd_client.c`: Wi-Fi Direct controller, RTSP/RTP decoding worker and UI integration.
- `rootfs/init`: minimal live boot, devtmpfs, hardware loading and DHCP.
- `scripts/build.py`: initramfs and hybrid BIOS/UEFI ISO builder.
- `scripts/kvmcast_sender.py`: optional capture/test sender.
- `PROTOCOL.md`: version 1 wire format, limitations and future security considerations.

The layout atlas is checked in. Make and the ISO builder generate a 2× Noto Sans coverage atlas with Pillow at build time; no runtime font library is required.

The KVMCast receiver currently runs in the graphical event loop; it stays available across ordinary launcher pages but has not yet been moved into its own supervised process. Miracast uses separate radio and media workers. Apps are pages, not separate processes in this milestone.
