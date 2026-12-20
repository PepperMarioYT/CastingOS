#!/usr/bin/env python3
# Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt.
"""Send a media file to Casting OS 0.7 Beta via an approved local transfer."""
import argparse
import getpass
import os
import re
import socket
import stat
import struct
import threading
from pathlib import Path

PORT = 47569
MAX = 512 * 1024 * 1024
PHOTO_MAX = 16 * 1024 * 1024

def share_media(host, pin, path, *, port=PORT, stop=None, status=print):
    if not re.fullmatch(r"[0-9]{8}", pin):
        raise ValueError("Enter the eight-digit pairing code.")
    path = Path(path)
    name = path.name
    ext = path.suffix.lower()
    if (not re.fullmatch(r"[A-Za-z0-9 _.-]{5,96}", name)
        or name.startswith((".", " ")) or ".." in name
        or ext not in (".jpg", ".jpeg", ".png", ".webp", ".bmp", ".gif", ".wav", ".mp3", ".flac", ".ogg", ".mp4", ".mkv", ".webm")):
        raise ValueError("Choose a supported image, audio or video file with a simple filename (letters, numbers, spaces, dots, underscores, dashes).")
    stop = stop or threading.Event()
    with path.open("rb") as f:
        st = os.fstat(f.fileno())
        if not stat.S_ISREG(st.st_mode) or not 12 <= st.st_size <= (PHOTO_MAX if ext in (".jpg", ".jpeg", ".png", ".webp", ".bmp", ".gif") else MAX):
            raise ValueError("Media file is empty, not a regular file, or too large.")
        size = st.st_size
        with socket.create_connection((host, port), timeout=8) as conn:
            conn.settimeout(1)
            conn.sendall(struct.pack("!4s8sQH", b"KMS1", pin.encode(), size, len(name)) + name.encode("ascii"))
            status("Waiting for approval on the Casting OS screen…")
            def response(seconds):
                import time
                deadline = time.monotonic() + seconds
                while not stop.is_set() and time.monotonic() < deadline:
                    try:
                        value = conn.recv(1)
                        if not value:
                            raise ConnectionError("Receiver disconnected.")
                        return value
                    except socket.timeout:
                        continue
                raise InterruptedError("Transfer cancelled or timed out.")
            reply = response(40)
            if reply != b"A":
                raise RuntimeError("Receiver declined the file, pairing code, format, or storage requirement.")
            conn.settimeout(8)
            sent = 0
            last_percent = -1
            while sent < size:
                if stop.is_set():
                    raise InterruptedError("Transfer cancelled.")
                data = f.read(min(65536, size - sent))
                if not data:
                    raise OSError("File changed during transfer.")
                conn.sendall(data)
                sent += len(data)
                percent = sent * 100 // size
                if percent != last_percent:
                    status(f"Sending {name}: {percent}%")
                    last_percent = percent
            status("Waiting for receiver to save the file…")
            conn.settimeout(1)
            if response(25) != b"S":
                raise RuntimeError("Receiver could not save the file (storage, filename collision, or invalid format).")
            status(f"Saved {name} to Media Player.")

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("host")
    p.add_argument("file", type=Path)
    p.add_argument("--port", type=int, default=PORT)
    a = p.parse_args()
    print("Trusted local network only: the file and pairing code are not encrypted.")
    try:
        share_media(a.host, getpass.getpass("Pairing code: "), a.file, port=a.port)
    except (OSError, ValueError, RuntimeError, KeyboardInterrupt) as exc:
        p.exit(1, f"Transfer stopped: {exc}\n")
if __name__ == "__main__":
    main()
