# KVMCast native senders
MIT-licensed sender source, using the existing KVC2 receiver protocol.

- Windows x64: native Win32/GDI+ executable, no Python or separate SDK/runtime required.
- Linux x86-64: native GTK3/X11 executable, dynamically linked to the system GTK3, X11 and GdkPixbuf libraries. On Debian/Ubuntu install the distribution's GTK3 runtime if absent. Wayland capture is not implemented. Captures the X11 desktop.
- macOS 13+: universal SwiftUI/ScreenCaptureKit application, ad-hoc signed, not notarized. Screen recording permission must be granted normally; includes existing optional system audio.

All three senders offer Fast (up to 480 pixels high) and Detail (up to 1280
pixels wide, 1024 high) quality. The source aspect ratio is preserved and small
screens are not upscaled. Approximately 15 fps is a target, not a guarantee.
Windows and Linux still send JPEG only, without audio or H.264.
macOS retains opt-in system audio.
Use Find to list idle receivers, choose the correct receiver or enter its IPv4
address manually, and type the eight-digit code. Select Start casting or Share
media. The latter accepts JPEG/PNG (up to 4 MiB) and WAV (up to 512 MiB), with
simple filenames, and requires local approval. Stop ends or cancels the session.
Discovery is unauthenticated, and video and pairing are not encrypted: use
only a trusted private LAN. Explicitly check the correct receiver before casting.
No screen capture runs before Start.

Linux build: `g++ -std=c++17 -O2 -pthread native/linux.cpp -o KVMCast $(pkg-config --cflags --libs gtk+-3.0 x11)`.
Windows (x64 Developer Command Prompt): `cl /std:c++17 /EHsc /O2 /MT native\windows.cpp /Fe:KVMCast.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib gdiplus.lib ole32.lib ws2_32.lib comdlg32.lib comctl32.lib`.
macOS: `sh macos/build.sh`.

Run the native protocol check on Linux:
`g++ -std=c++17 -pthread native/test_core.cpp -o native-test && python3 native/test_core.py ./native-test`.
The automated tests cover the casting and media-sharing wire protocols using a disposable loopback mock receiver, not a real desktop
capture or physical Wi-Fi connection.
