#!/usr/bin/env python3
"""Create signed sequential Casting OS boot-payload deltas and release catalogs.

The private OpenSSH Ed25519 signing key is read from the release operator's
machine. It must never be stored in the repo or distributed with an image.
"""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import tempfile
import zipfile

REQUIRED = ("vmlinuz", "initramfs.cpio.gz", "release")
OPTIONAL = ("metadata.txt",)
ALLOWED = REQUIRED + OPTIONAL
LIMIT = 240 * 1024 * 1024
LABEL = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,47}\Z")
ASSET = re.compile(r"CastingOS-[A-Za-z0-9._-]+\.update\.zip\Z")

def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def release(path):
    fields = path.read_text(encoding="ascii").split()
    if len(fields) != 2 or not fields[0].isdigit() or not 1 <= int(fields[0]) <= 999999 or not LABEL.fullmatch(fields[1]):
        raise ValueError(f"Invalid release identity: {path}")
    return int(fields[0]), fields[1]

def sign(path, key):
    subprocess.run(["ssh-keygen", "-Y", "sign", "-f", str(key), "-n", "casting-os-update", str(path)], check=True)
    return Path(str(path) + ".sig")

def package(old, new, output, key):
    a, av = release(old / "release")
    b, bv = release(new / "release")
    if b != a + 1:
        raise ValueError("Updates must connect consecutive release sequences")
    if not ASSET.fullmatch(output.name):
        raise ValueError("Use a CastingOS-*.update.zip filename")
    rows = ["CASTING-UPDATE 1", f"from {a} {av}", f"to {b} {bv}"]
    payload = []
    for name in ALLOWED:
        x, y = old / name, new / name
        if name in REQUIRED and not (x.is_file() and y.is_file()):
            raise ValueError(f"Required file missing: {name}")
        for path in (x, y):
            if path.is_symlink() or path.exists() and (not path.is_file() or path.stat().st_size > LIMIT):
                raise ValueError(f"Invalid boot payload: {path}")
        before = digest(x) if x.is_file() else "-"
        after = digest(y) if y.is_file() else "-"
        size = y.stat().st_size if y.is_file() else 0
        if before == after == "-":
            continue
        op = ("keep" if before == after else "add" if before == "-" else
              "delete" if after == "-" else "replace")
        rows.append(f"{op} {name} {before} {after} {size}")
        if op in ("add", "replace"):
            payload.append((name, y))
    if sum((new / n).stat().st_size for n in ALLOWED if (new / n).is_file()) > 240 * 1024 * 1024:
        raise ValueError("Target boot payload exceeds the slot size limit")
    with tempfile.TemporaryDirectory() as tmp:
        manifest = Path(tmp) / "manifest.txt"
        manifest.write_text("\n".join(rows) + "\n", encoding="ascii")
        sig = sign(manifest, key)
        with zipfile.ZipFile(output, "x", compression=zipfile.ZIP_STORED) as z:
            z.write(manifest, "manifest.txt")
            z.write(sig, "manifest.txt.sig")
            for name, path in payload:
                z.write(path, f"files/{name}")
    print(f"{output}: {output.stat().st_size} bytes, SHA256 {digest(output)}")

def catalog(packages, output, key):
    rows = []
    for path in packages:
        if not ASSET.fullmatch(path.name) or path.stat().st_size > LIMIT + 65536:
            raise ValueError(f"Invalid update package: {path}")
        with zipfile.ZipFile(path) as z:
            lines = z.read("manifest.txt").decode("ascii").splitlines()
        if lines[0] != "CASTING-UPDATE 1":
            raise ValueError("Bad manifest")
        _, from_seq, from_label = lines[1].split()
        _, to_seq, to_label = lines[2].split()
        a, b = int(from_seq), int(to_seq)
        if not 1 <= a < b <= 999999 or b != a + 1 or not LABEL.fullmatch(from_label) or not LABEL.fullmatch(to_label):
            raise ValueError("Bad edge")
        rows.append((a, b, from_label, to_label, path.name, path.stat().st_size, digest(path)))
    rows.sort()
    for i, row in enumerate(rows):
        if i and (row[0] != rows[i-1][1] or row[2] != rows[i-1][3]):
            raise ValueError("Catalog has a gap, fork, or identity mismatch")
    if len(rows) > 64:
        raise ValueError("Catalog too long")
    with output.open("x", encoding="ascii") as f:
        f.write("CASTING-CATALOG 1\n")
        for a,b,old,new,name,size,h in rows:
            f.write(f"{a} {b} {old} {new} {name} {size} {h}\n")
    sign(output,key)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="action", required=True)
    d = sub.add_parser("package")
    d.add_argument("old", type=Path)
    d.add_argument("new", type=Path)
    d.add_argument("output", type=Path)
    c = sub.add_parser("catalog")
    c.add_argument("output", type=Path)
    c.add_argument("packages", type=Path, nargs="*")
    for subparser in (d,c):
        subparser.add_argument("--key", required=True, type=Path)
    a = p.parse_args()
    if a.action == "package":
        package(a.old,a.new,a.output,a.key)
    else:
        catalog(a.packages,a.output,a.key)
if __name__ == "__main__":
    main()
