# Experimental Wi-Fi Display receiver

Casting OS 0.6 includes a separate Wi-Fi Direct controller, a local approval
prompt, and an RTSP/RTP receiving pipeline using GStreamer. This is not a
Wi-Fi Alliance-certified implementation and no real Windows or Android sender
has been verified yet.

- Use a disconnected P2P-capable wireless interface or a spare adapter. The
  regular Wi-Fi connection is intentionally not disconnected automatically.
- Enter starts discovery; an incoming push-button pairing request needs local
  approval. Reject or stop with Escape. One stream at a time.
- The controller negotiates a private P2P group and configures its IPv4 link.
  The media worker connects to the source's RTSP control port on that interface
  and accepts RTP from that source only.
- The initial software-decoded profile supports 640x480 and 720p30 video,
  AAC/LPCM stereo at 48 kHz, and MPEG-TS over RTP/UDP. Capability negotiation
  is deliberately conservative for older CPUs. No HDCP, infrastructure mode,
  UIBC, Bluetooth, PIN pairing, or guaranteed lip sync. LPCM has not been
  tested end to end. No guarantee of a smooth 720p experience on old hardware.
- Do not cast sensitive content or protected media in this preview.

See TEST-RESULTS.md for the specific test coverage and remaining failures.


## 0.6.6.4 startup repair

Wi-Fi Display is enabled through the dedicated supplicant's private global
control socket; per-interface fallback supports additional supplicant builds.
The controller now logs enable, advertisement and discovery commands and
their replies. If startup fails, open Local Debug Mode and run:

    cat /run/wfd/radio.log
    tail -60 /run/wfd/supplicant.log

The adapter still needs a free P2P-capable radio. Do not change driver or
network settings just to hide a rejected command. Hardware interoperability
with a real Windows or Android source must still be verified.

## 0.6.6.5 bundled experimental driver

On a disconnected RTL8821AU adapter using rtw88_8821au, select Miracast and
choose Use experimental driver in the warning. The included kernel-matched
8821au module is loaded and probed locally. If the switch fails, the helper
attempts recovery; reboot restores the native default. See
EXPERIMENTAL-DRIVER.md. Physical Windows/Android casting remains unverified.

## Beta 2 connection diagnostics

While the Miracast screen is open, press **F3** for a live read-only view.
The controller records the selected adapter, bound driver, receiver name,
Wi-Fi Direct capability, advertisement command/readback, discovery command
and nearby peers reported by supplicant. Accepted commands and peer counts
are not proof of over-the-air receiver visibility or Windows interoperability.
The view does not start, stop or scan the radio; the existing discovery
session continues. Esc or F3 returns; an incoming approval takes precedence
and still requires explicit local confirmation. E exports the local
diagnostic report (which may contain nearby device names and local network
details; review it before sharing).
