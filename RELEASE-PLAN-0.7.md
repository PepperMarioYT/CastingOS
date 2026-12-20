# Casting OS 0.7 — Foundation

## Development order
Do not promote a build to a later stage merely because it compiled. Maintain
a single cumulative source tree, versioned images and evidence for each gate.

### Alpha — installable foundation (current implementation)
- Keep 0.6.6.5 receiver, experimental RTL8821AU driver and rollback path.
- Live Try/Install/Power; installed BIOS and UEFI boot; whole-disk install
  only, with explicit local confirmation and no automatic writes.
- Persistent settings and media directory; installed first-boot greeting,
  language choice, region, city time zone, Wi-Fi, name, casting preference,
  finish. First-time UI supports Latin-script greeting/heading examples;
  full translations and all scripts are not complete.
- Launcher remains default; separate Standby on Escape or inactivity.
- Fixed monochrome status row: Wi-Fi bars, wired connection, volume, battery
  and clock where available. No dBm in the network list.
- Power application, volume OSD and initial Linux infrared input mapping.
- Validate disk eligibility, reject removable/source/mounted/unsupported
  drives; default Cancel; bind settings only to the selected storage UUID.
- Test with disposable virtual disks before permitting a physical install.

### Beta — feature-complete
- Fix Alpha findings on the physical HP Pavilion and at least one other PC.
- Full language/region/time-zone UI localization, keyboard layouts, Wi-Fi
  provisioning and automatic mode switching with reversible suspension.
- Implement KVMCast Ad-hoc and Wi-Fi Direct sender/receiver transports with
  capability checks, pairing and coexistence. Preserve Middleman.
- Persistent media sharing with local approval, bounded size, free-space
  validation, collision-safe names, atomic temporary files, supported format
  validation and no execution. Expand Media Player with video and audio.
- Personalization: cached wallpapers from the media library, safe contrast,
  standby modes, UI scale, motion, sounds, clock, timeout; brightness control.
- Actual per-output audio selection with friendly labels; HDMI routing;
  CIR device/remote mapping; input hotplug; brightness and volume OSD.
- System update URL/configuration, authenticated signed manifests and
  verified payloads, atomic/inactive system slot, rollback and recovery.
  No arbitrary unsigned update URLs or executing downloaded scripts.
- Storage manager, recovery/factory reset, device info, accessibility,
  notifications and power modes. Hide unsupported operations.
- Friendly error/status copy; debug details remain available.

### RC1 — feature freeze
- Run every Alpha/Beta functional and negative test.
- Verify boot from USB, disk and CD in legacy BIOS and UEFI; protect other
  disks; test cancellation, interrupted installation, disk-full, missing
  state partition, update signature failure, interrupted update, rollback.
- Verify real Windows and Android Miracast; both native and experimental
  Wi-Fi driver paths. Verify KVMCast all transports on supported sender OSes.
- Verify video/audio, aspect ratios, display hotplug, remote support.
- Perform independent regression, accessibility and security review.

### RC2 — final validation
- Fix RC1 defects only. No added features.
- Repeat installation, update/recovery, networking, media and hardware tests.
- Record real HP Pavilion CPU, RAM, frame rate, latency, idle use, boot time
  and storage use. Compare with 0.6.6.5 and disclose regressions.
- Confirm all release package checksums and complete source/license notices.

### Stable — release gate
Promote only after RC2 passes functional, safety, hardware and performance
checks, all supported features are documented, and known limitations are
disclosed. A virtual machine cannot verify physical Wi-Fi/IR/display/audio.
Do not assert beta, RC or stable readiness until those steps actually pass.
