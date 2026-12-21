# Casting OS 0.7 RC1 — Release Candidate 1

This candidate includes the cumulative changes of the unpublished Beta 9.
The last public release was Beta 8, so RC1 is sequence 9 and its signed
package is the exact Beta 8 to RC1 transition. No device needs an unpublished
intermediate release. Earlier public packages remain in the catalog.

- Correct the installed VM test for the Ambient default; test actual Ambient
  controls, wallpaper selection and persistence instead of an obsolete label.
- Retain the existing public-key, signed catalog, A/B boot payload and rollback.
- Retain signed release advisories and manual review for future updates.
- Persistent prerelease watermark with version and days remaining in the
  system UI, plus a 30-day expiry notice on installed, configured systems.
  Expiry is measured from the immutable UTC release-build timestamp, not
  installation. The actual GitHub publication follows CI validation.
  The notice opens signed updates and retains Wi-Fi/time-sync recovery.
  Local-session recovery does not persist across reboots. Invalid/before-build
  clocks do not lock the system; live media stays installable. Casting/video
  pixels remain unmodified. Active casts are not interrupted by a clock sync
  or expiry boundary; the notice appears when returning to idle standby/home.
- No other new feature additions. Real hardware and network performance,
  Miracast compatibility, and accessibility require further testing before stable.
