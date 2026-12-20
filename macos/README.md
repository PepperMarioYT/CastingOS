# Native macOS sender preview

This SwiftUI source uses ScreenCaptureKit for native screen and (when selected)
system audio capture, receiver discovery and PIN pairing. It sends JPEG using
KVMCast 2. The Python sender supports H.264; this native preview does not yet
implement VideoToolbox H.264. It requires macOS 13+ and Xcode Command Line Tools.
The macOS SDK is not available in the Linux build environment: this source is
not a prebuilt, tested or notarized app.

Run from this directory on a Mac:
```sh
./build.sh
open build/KVMCast.app
```

Use the normal macOS screen recording permission prompt only if you choose to
cast the display. System audio sharing is opt-in. Use only a private, trusted
LAN; video/audio and the PIN are not encrypted. If the local app cannot be built,
use the tested Python command-line sender and GUI instead.
