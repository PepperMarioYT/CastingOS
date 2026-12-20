# Casting OS 0.7 Beta 4

## Interface

- Retains the monochrome carousel, with fixed clock, status bar and arrows,
  refined spacing, and configurable slide-and-fade, fade-only or no transitions.
- Consolidates Wi-Fi, Network, Display, Audio, Clock, Battery, About and Updates
  under one Settings app. Eight categories contain 45 controls and detail links.
- The installed launcher contains Cast, Settings, Standby, Media, Power and
  Debug Mode. Install is available in the live session only.
- Six Standby styles: Classic, Clock, Ambient, Minimal, Receiver and Blank.
  Ambient can use a shared photo as a grayscale wallpaper. Brightness and status
  indicator visibility are configurable. Pairing details are optional.
- Startup screen, preferred casting mode, automatically starting the receiver,
  standby timeout and intro animation are independent settings. Defaults retain
  the existing behavior. A receiver using the experimental Realtek driver still
  requires explicit consent when switching drivers.

## Clock and updates

Network time synchronization is prioritized when an address becomes available,
and manual update checks wait for an in-progress automatic clock sync. If the
clock is too far behind or certificate validity fails, the updater explains
the clock problem rather than bypassing TLS verification. A successful sync
allows a failed update check to retry.

Settings → Date and time → Synchronize hardware clock is enabled by default.
After a successful network time sync the system attempts to write UTC to the
RTC when it differs by more than five seconds. Failure to access or write the
RTC does not invalidate the successful network sync. A missing or depleted
RTC battery can still cause time loss while the machine is unpowered. Machines
whose other installed operating systems interpret their hardware clock as local
time may need this option disabled. This uses the existing network-time client,
not authenticated NTP; signed update and HTTPS verification remain mandatory.

Installed preferences are retained through signed slot updates. Legacy settings
files remain readable; absent new options keep their defaults. Live-session
preferences are not persisted.

## Release verification

The automated Beta 4 release builds an ISO and native KVMCast senders, tests
the image in virtual machines, signs the exact Beta 3-to-Beta 4 transition,
verifies reconstruction and downloads the draft artifacts to verify them
before publishing. A signed, cumulative catalog is activated only after all
release jobs succeed. Earlier published assets are not modified.

The physical laptop RTC, actual wireless display interoperability, hardware
display switching and audio still require physical testing. The boot-animation
toggle affects the UI intro, not the bootloader's earliest splash.
