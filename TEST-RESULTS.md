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
