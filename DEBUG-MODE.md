# Casting OS 0.6.2 Debug Mode

Use on a trusted local network with physical access to the appliance. Press
F12, or open Debug Mode from the launcher. Debug Mode takes over the screen;
receivers continue running. The IPv4 port 22 listener is available only in
Debug Mode, only on the selected interface and same subnet.

The username rotates every 25 seconds indefinitely; R requests an immediate
refresh. The first incoming connection freezes the username and closes the
listener. Verify the SSH host-key fingerprint shown on the appliance before
accepting it. Enter the twelve-digit one-time password in the SSH prompt.
Authentication expires after about a minute; failed attempts return to a fresh
username. No account or SSH listener is active at normal boot.

The authenticated client runs as unprivileged UID 1500 with a restricted
command console (not an unrestricted SSH shell). Type help for the allowlist.
A separate privileged broker validates commands and arguments:

    id
    iw dev
    iw list
    wifi list
    miracast status
    cat /run/wfd/radio.log
    tail -n 30 /run/wfd/supplicant.log
    diagnostics

Protected commands, such as miracast start/stop, wifi rescan, wifi disconnect,
interface up/down and shutdown/reboot, display a fresh four-digit code locally.
Enter it in the SSH prompt within 30 seconds. Three incorrect codes cancel the
operation. Esc locally denies the operation. Arbitrary shell commands,
redirection, disk writes, SFTP and SSH forwarding are not supported. The
temporary account and listener disappear when the session ends. The broker is
not a formally audited security boundary; keep this development release on a
trusted LAN.

Double Esc within five seconds ends active Debug Mode, or type exit. T before
authentication opens the local VT2 development terminal and closes SSH.
Ctrl+Alt+F1 returns to the UI. The physical local terminal is intentionally
unrestricted; the approval policy applies to the remote SSH console only.
