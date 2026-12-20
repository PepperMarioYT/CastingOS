# Experimental RTL8821AU Miracast driver

The native rtw88_8821au driver on TP-Link USB ID 2357:0120 reports only
IBSS, managed, AP, AP/VLAN and monitor as supported operating modes.
P2P names in its TX/RX frame tables do not mean it supports P2P interfaces.

Casting OS 0.6.6.5 offers the alternate driver only with a local opt-in.
Cancel changes nothing. If the component is missing, Use experimental
driver reports the missing component and changes nothing. Disconnect
station Wi-Fi and current casting before a successful switch.

## Bundled driver

The full development image can include the actual kernel-matched GPL module
`experimental-driver/8821au.ko`, plus its patched corresponding source ZIP.
Upstream: https://github.com/morrownr/8821au-20210708 at commit
1a819991f5b75e64dfcf922b96a6681f367cbba0.
The build enables P2P and AP modes. The patch updates the Linux 7.3
remain-on-channel and management-frame TX callback cookie API while
preserving kernel-assigned cookies. Debug symbols are stripped.

The source ZIP contains build instructions and a patch against upstream. Git contains the full corresponding-source ZIP and build script instead of the binary. Run ./experimental-driver/build.sh on the matching Debian build host.
It requires the exact matching Debian headers, common headers and kbuild
packages (7.3.4-1~bpo13+1) and GCC 14. Both artifacts are automatically
included by scripts/build.py when found in experimental-driver/. Explicit
overrides are available via --experimental-driver and
--experimental-driver-source; --without-experimental-driver omits them.

The ISO builder validates architecture, exact vermagic, GPL license, USB
alias 2357:0120 and packaged dependencies. The module is not in automatic
hotplug aliases. No network connection or runtime compiler is needed.

## Runtime safety and recovery

The helper requires that the interface is a USB device bound to
rtw88_8821au, that station Wi-Fi has been safely paused or is stopped, and that the component exists.
It loads the alternate module, unbinds only the chosen USB interface, binds
it to the new driver, and checks the actual P2P-client/P2P-GO capability.
On failure after unbinding it attempts to rebind the original driver.
If recovery fails, replug or reboot. The live session makes no permanent
modifications; reboot restores normal automatic native-driver loading.
Pairing and throughput are not guaranteed even after the capability check.

Read the switch diagnostics with Local or SSH Debug Mode:
    cat /run/wfd/experimental.status
    cat /run/wfd/experimental.log
    cat /run/wfd/radio.log
