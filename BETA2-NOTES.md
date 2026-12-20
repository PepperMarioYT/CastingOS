# Casting OS 0.7 Beta 2 — unpublished candidate

- F3 from Miracast opens a read-only connection diagnostics screen while the
  receiver continues discovering. Esc or F3 returns, E exports a report.
  Incoming requests still require explicit approval. Advertisement command
  success is not proof of Windows visibility. The nearby list tracks up to
  32 peers reported by the existing supplicant event stream.
- Expanded monochrome, stationary status bar: volume/mute, battery percentage
  and external power, Wi-Fi and Ethernet, receiver status, multiple displays,
  update availability and the clock. Fullscreen video is unchanged.
- Default-on automatic installation on idle Standby, with a 30-second
  countdown, cancellation, external power requirement for battery-equipped
  hardware and persistent failure/rollback hold. A toggles automatic
  installation on the System Updates screen. See UPDATE-PROTOCOL.md.

The draft Actions workflow uses the exact previously verified Beta 1 boot
archive and signed initial catalog, constructs and signs the sequence 1 to 2
update ZIP, verifies reconstruction of the new boot files using the runtime
update engine, and verifies all uploaded draft attachments after download.
It never changes Beta 1, publishes a release, or activates the update catalog.

Host regression tests and the disposable signing fixture passed locally.
The Actions workflow separately gates staging on the fresh ISO's BIOS/UEFI
installer and OOBE checks. Actual Windows/Android discovery, physical
hardware upgrades and licensing/corresponding-source checks remain pending.
