# Beta 1 verification (2026-12-20)

Tested the cumulative Beta 1 source with a Debian 13 x86-64 build environment
and QEMU software virtualization. No physical hardware was accessed.

- make test: PASS — UI self-tests, experimental driver detection, KVMCast
  streaming/discovery/flow, sender, malformed input and Miracast RTSP/RTP.
- Loopback media share: PASS — local approve/deny, exact bytes, collisions,
  bad PIN, traversal, size, unsupported format, invalid header, interruption.
  PNG RGB/RGBA and image bounds: PASS.
- BIOS CD: PASS — experimental module marker/load/USB registration/unload/
  native alias, hwsim Miracast sink advertisement/discovery, local approval,
  PNG playback and wallpaper, JPEG casting, fill/stats.
- UEFI USB: PASS — boot, no-drive installer guard, one-way live session,
  Standby and resumed receiver.
- Disposable 4 GiB VM disk: PASS — default Cancel leaves disk untouched,
  installation, BIOS boot, OOBE, persistent settings and UEFI boot.
- New Wi-Fi pause/resume, actual USB-adapter Miracast, physical brightness
  and audio devices need hardware testing. Persistence of a newly shared file
  across installed boots was not separately verified. No RC/stable claim.

After the ISO tests, the repository source received a small transfer-cleanup
ordering fix (delete temporary file before sending a failure reply). The full
make test-beta suite was rerun and passed; VM boot was not rerun on that change.

Raw logs, transient pairing codes, VM disk images and build outputs are
intentionally excluded from this public source repository.

## Subsequent signed updater development

- Host regression suite (make test-updates): PASS including signed
  consecutive catalog, exact delta staging, add/replace/delete/keep,
  wrong base/version, tampering and traversal rejection.
- Development ISO (temporary test verification key, no experimental
  module): built successfully; BIOS live install/default Cancel and
  installed first boot/OOBE, persistence and UEFI boot passed on a
  disposable 4 GiB VM disk.
- The production key/catalog, GitHub workflow execution, full chained
  device download/reboot and physical hardware validation remain
  pending. The pre-updater matched experimental module is not included
  in this development test ISO. Do not distribute it as Beta 1.

## Production-key Beta 1 candidate

- The owner-provided Ed25519 public verification key was validated and
  committed at updates/release.pub. Its SHA-256 fingerprint is
  `SHA256:Mvp+aOYVTsFadwP8PUFsiaNbbXYg5jlcVzbDhC+jNuM`. No signing
  private key was placed in the build workspace or repository.
- Rebuilt the optional GPL RTL8821AU driver from the repository's exact
  corresponding source, using the matching Debian 7.3.4+deb13-amd64
  header packages, GCC 14 and pahole 1.30. The native driver remains
  the default. The build's ABI/USB alias validation passed.
- Built the candidate ISO and exact boot payload, and verified both
  SHA-256 checksums and the embedded production public verification key.
- Re-ran the disposable 4 GiB VM installation test with the exact candidate:
  default Cancel, BIOS live installation, installed OOBE, persistent
  settings, Standby/Launcher and installed UEFI boot all passed.
  GRUB may report an absent slot B directory on first boot; boot proceeds
  normally.
- Release signing and the signed production catalog are not yet configured.
  Physical hardware validation and the corresponding-source distribution
  review still need to be completed before public release.
- A separate disposable-disk end-to-end test derived two future fixture
  images from the candidate and used a temporary Ed25519 key and private
  local TLS test endpoint (not the production release key or URLs).
  Signed catalog download, two real signed boot-payload ZIP downloads,
  verification, inactive slot staging and journal handling passed.
  The first staged reboot was initiated by the VM harness; the confirmed
  second-version UI automatically installed the next edge and rebooted.
  The final third-version UI returned to KVMCast; the FAT boot environment
  confirmed active slot A and an empty next-slot flag with release sequence
  3. No production release or catalog was published. This tests consecutive
  updates in a VM, not the real HP hardware or GitHub Actions production
  secret. Full hardware failure/rollback validation remains outstanding.
