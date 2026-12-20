# Casting OS 0.7 Beta 5

## Sender applications

The Windows Win32, Linux GTK3 and macOS SwiftUI desktop senders now share a
cleaner layout using platform-native controls: a receiver picker with discovery,
manual IPv4 entry, pairing code, quality selection, Start/Stop, Share media,
and one status region. Screen capture starts only when explicitly requested.
The macOS sender retains optional system audio.

Share media uses the existing KMS1 receiver protocol and requires local
approval on Casting OS. Supported files and size limits are unchanged.
Screen and file transport remain unencrypted; use a trusted LAN only.

## Interface rendering

Settings → Display → Interface resolution selects 480p (default) or the
1280-pixel-wide detail preset. The option is persisted on installed devices.
The raster follows the active output mode, up to 1280 × 480 or 1280 × 1024,
respectively. The compositor retains the established design proportions,
positions status indicators at the screen corners, and fills the raster with
wallpaper. With an independent secondary display, its standby raster follows
that display's ratio. Mirrored output fits the primary composition without
stretching.

For example, the fast raster on a 1280 × 800 display is 768 × 480; on 1280 ×
1024 it is 600 × 480. For 1920 × 1080 the detail preset is 1280 × 720.
Smaller modes are not upscaled internally. Physical scanout remains at the
selected compatible hardware mode; casting and media scaling are unchanged.
The bootloader's early static splash is unchanged.

## Release

The automatic build and signing workflow uses the exact published Beta 4
boot payload and verifies the signed incremental update, complete ISO and
three native sender packages before public catalog activation.
The local tests cover geometry, composition, preference migration, media
approval and the signed release protocol. Native platform builds run in CI;
actual desktop capture and physical output modes still need hardware testing.
