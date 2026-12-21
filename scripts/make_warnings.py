#!/usr/bin/env python3
"""Prepare bounded release notes to be signed with the release key.
The source file contains target-sequence|warning text, oldest first.
A missing warning row means normal automatic installation is allowed.
"""
import hashlib
import sys
from pathlib import Path
catalog, source, out = map(Path, sys.argv[1:])
sequences = {int(row.split()[1]) for row in catalog.read_text().splitlines()[1:]}
rows = []
previous = 0
for row in source.read_text(encoding="ascii").splitlines():
    if not row or row.startswith("#"):
        continue
    seq, sep, message = row.partition("|")
    if not sep or not seq.isdecimal() or not 0 < int(seq) in sequences or str(int(seq)) != seq:
        raise SystemExit("Invalid warning target sequence")
    if int(seq) <= previous or not 1 <= len(message) <= 110 or "|" in message or not all(32 <= ord(c) <= 126 for c in message):
        raise SystemExit("Invalid, repeated, or out-of-order warning")
    previous = int(seq)
    rows.append(row)
out.write_text("CASTING-WARNINGS 1\ncatalog " + hashlib.sha256(catalog.read_bytes()).hexdigest() + "\n" + "".join(row+"\n" for row in rows), encoding="ascii")
