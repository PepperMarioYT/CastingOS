#!/usr/bin/env python3
"""Pack canonical boot payloads and sign an initial catalog or its next edge.
Never execute code from a downloaded release asset.
"""
import argparse
import re
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path
from make_update import ALLOWED, REQUIRED, LIMIT, LABEL, digest, release, package, sign

ASSET = "CastingOS-boot-payload.zip"

def pack(source, output):
    release(source / "release")
    total = 0
    with zipfile.ZipFile(output, "x", compression=zipfile.ZIP_STORED) as z:
        for name in ALLOWED:
            p = source / name
            if not p.exists() and name not in REQUIRED:
                continue
            if not p.is_file() or p.is_symlink() or not 0 < p.stat().st_size <= LIMIT:
                raise ValueError("Invalid boot payload: " + name)
            total += p.stat().st_size
            if total > LIMIT:
                raise ValueError("Boot payload too large")
            z.write(p, name)

def unpack(archive, destination):
    destination.mkdir()
    with zipfile.ZipFile(archive) as z:
        names = z.namelist()
        if len(names) != len(set(names)) or not set(REQUIRED) <= set(names) <= set(ALLOWED):
            raise ValueError("Unexpected boot archive members")
        if sum(x.file_size for x in z.infolist()) > LIMIT:
            raise ValueError("Boot archive too large")
        for entry in z.infolist():
            if not 0 < entry.file_size <= LIMIT:
                raise ValueError("Invalid boot archive member")
            with z.open(entry) as source, (destination / entry.filename).open("xb") as out:
                shutil.copyfileobj(source, out, 1024 * 1024)
    return release(destination / "release")

def generate(args):
    args.out.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        public = args.pub.read_text().split()
        derived = subprocess.check_output(["ssh-keygen", "-y", "-f", str(args.key)], text=True).split()
        if len(public) < 2 or public[:2] != derived[:2] or public[0] != "ssh-ed25519":
            raise ValueError("Private key does not match the pinned public key")
        seq, label = unpack(args.new, t / "new")
        if args.tag != f"v{label}":
            raise ValueError("New payload does not match its release tag")
        out = args.out / "catalog.txt"
        if args.old is None:
            if seq != 1 or args.previous_tag or args.catalog:
                raise ValueError("Only sequence 1 can initialize the catalog")
            out.write_text("CASTING-CATALOG 1\n")
        else:
            if not args.catalog or not args.previous_tag:
                raise ValueError("Previous signed catalog and tag required")
            old_seq, old_label = unpack(args.old, t / "old")
            if args.previous_tag != f"v{old_label}" or old_seq + 1 != seq:
                raise ValueError("Releases must be consecutive")
            allowed = t / "signers"
            allowed.write_text("casting-os-release " + " ".join(public[:2]) + "\n")
            signature = Path(str(args.catalog) + ".sig")
            with args.catalog.open("rb") as f:
                subprocess.run(["ssh-keygen", "-Y", "verify", "-f", str(allowed), "-I", "casting-os-release",
                                "-n", "casting-os-update", "-s", str(signature)], stdin=f, check=True)
            # Use the same runtime catalog validation before appending.
            subprocess.run(["bash", "-c", 'set -eu; . "$1"; update_catalog_plan "$2" "$3" "$4" "$5"; test ! -s "$5"',
                            "--", str(Path(__file__).resolve().parents[1] / "rootfs/update-engine"),
                            str(args.catalog), str(old_seq), old_label, str(t / "plan")],
                           env={**__import__("os").environ, "UPDATE_SIGNERS": str(allowed)}, check=True)
            rows = args.catalog.read_text(encoding="ascii").splitlines()
            if len(rows) >= 65 or (len(rows) == 1 and old_seq != 1):
                raise ValueError("Missing history or too many update edges")
            if len(rows) > 1 and rows[-1].split()[1:4:2] != [str(old_seq), old_label]:
                raise ValueError("Catalog does not end at the previous release")
            asset = args.out / f"CastingOS-{old_label}-to-{label}.update.zip"
            package(t / "old", t / "new", asset, args.key)
            row = f"{old_seq} {seq} {old_label} {label} {asset.name} {asset.stat().st_size} {digest(asset)}"
            out.write_text("\n".join(rows + [row]) + "\n", encoding="ascii")
        sign(out, args.key)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    cmds = parser.add_subparsers(dest="command", required=True)
    p = cmds.add_parser("pack")
    p.add_argument("source", type=Path)
    p.add_argument("output", type=Path)
    p = cmds.add_parser("sign")
    for option in ("new", "old", "catalog", "key", "pub", "out"):
        p.add_argument("--" + option, type=Path, required=option in ("new", "key", "pub", "out"))
    p.add_argument("--tag", required=True)
    p.add_argument("--previous-tag")
    args = parser.parse_args()
    if args.command == "pack":
        pack(args.source, args.output)
    else:
        generate(args)
