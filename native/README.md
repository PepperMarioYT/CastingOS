# KVMCast native senders
MIT-licensed sender source, using the existing KVC2 receiver protocol.

- Windows x64: native Win32/GDI+ executable, no Python or separate SDK/runtime required.
- Linux x86-64: native GTK3/X11 executable, dynamically linked to the system GTK3, X11 and GdkPixbuf libraries. On Debian/Ubuntu install the distribution's GTK3 runtime if absent. Wayland capture is not implemented. Captures the X11 desktop.
- macOS 13+: universal SwiftUI/ScreenCaptureKit application, ad-hoc signed, not notarized. Screen recording permission must be granted normally; includes existing optional system audio.

Windows and Linux send JPEG video at up to approximately 15 fps scaled to fit
854×480 without changing aspect ratio. No audio or H.264 in these two senders yet.
Find idle receivers on your LAN, enter the correct IPv4 address and the eight
digit code shown by Casting OS, then choose Start casting. Stop ends the session.
Discovery is unauthenticated, and video and pairing are not encrypted: use
only a trusted private LAN. Explicitly check the correct receiver before casting.
No screen capture runs before Start.

Linux build: `g++ -std=c++17 -O2 -pthread native/linux.cpp -o KVMCast $(pkg-config --cflags --libs gtk+-3.0 x11)`.
Windows (x64 Developer Command Prompt): `cl /std:c++17 /EHsc /O2 /MT native\windows.cpp /Fe:KVMCast.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib gdiplus.lib ole32.lib ws2_32.lib`.
macOS: `sh macos/build.sh`.

Run the native protocol check on Linux:
`g++ -std=c++17 -pthread native/test_core.cpp -o native-test && python3 native/test_core.py ./native-test`.
The automated test uses a disposable loopback mock receiver, not a real desktop
capture or physical Wi-Fi connection.
