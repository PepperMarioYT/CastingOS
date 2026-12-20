# Casting OS 0.7 Beta 3

Release sequence 3. Beta 2 remains unchanged, and installed Beta 1 devices use
the existing Beta 1 → Beta 2 edge before the new Beta 2 → Beta 3 edge.

## Device experience

- Battery app in the launcher (also in Settings): current charge, power source,
  charging status and device-reported full-charge/design-capacity ratio when
  available. No fabricated readings; desktops without batteries omit the icon.
- Fixed battery icon and percentage on the status bar. Low (15%) and critical
  (5%) charge warnings while unplugged. No forced shutdown is introduced.
- Manual power-off/restart requires confirmation, initially on Cancel.
  Automatically scheduled update restarts retain their existing warning flow.
- Settings, Network, Wi-Fi, Power, Updates and About have consistent monochrome
  headings, readable rows and a fixed status bar. The launcher still uses arrows.
- The one-time “Your device has been updated” screen displays the installed
  version after successful final boot confirmation, not on an intermediate
  version in a multi-step update. Enter or Escape acknowledges it.

## Native KVMCast sender downloads

The release contains Windows x64 ZIP (Win32 executable), macOS universal ZIP
(SwiftUI app for macOS 13+), and Linux x86-64 tar.gz (GTK3/X11 executable).
Windows/Linux use JPEG video only; macOS has optional system audio. Linux
requires a compatible X11 desktop and GTK3 runtime; Wayland is not supported.
macOS is ad-hoc signed and not notarized. All use the existing trusted-LAN
plaintext pairing protocol. See native/README.md for build instructions.

## Release and update automation

The stage-beta3 workflow builds the ISO in Debian, verifies the host tests and
disposable BIOS/UEFI install, retrieves the exact published Beta 2 payload,
creates and signs the next update edge, and validates reconstructed boot
files. It attaches the OS assets to an unpublished draft. Platform jobs then
build and attach the native senders, without access to the production key.
The final job independently downloads and verifies the OS assets, signs
the sender checksum file, publishes the prerelease, checks the public assets,
and commits the catalog and matching signature together to main. A failed
build or validation blocks activation. A failure after publication but before
catalog activation can be retried using the failed job; the existing draft
or public release is never overwritten. No device downloads a package before
the prerelease is publicly available.

The release owner has cleared the earlier hardware/licensing publication
gate. Automated tests cover state transitions, update-package reconstruction
and sender protocol framing; they do not establish interoperability on
every physical device or actual capture on each platform.

For future releases, advance the release sequence and tag, pin the exact
previous published boot archive and commit, preserve the signed catalog
history, and reuse the same staged-build/publication gates. Do not rebuild
or replace a released version under the same tag.
