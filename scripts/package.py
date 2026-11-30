#!/usr/bin/env python3
"""Put the licence and cheat sheet inside the joanna firmware zip.

Run after the SDK build. The script rebuilds sdk/build/joanna.zip with extra
files: LICENSE, THIRD-PARTY-NOTICES.md, joanna.cheat.html and the full
third-party licence/NOTICE texts. The wasm, manifest, icon and Editor page
produced by the SDK are kept as-is.
"""
import os
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SKIP_PARTS = {".git", "__pycache__", "node_modules", "build", "out", "downloads",
              "test-out", "tools"}


def main():
    fid = "joanna"
    zip_path = ROOT / "sdk" / "build" / f"{fid}.zip"
    if not zip_path.is_file():
        zip_path = ROOT / "build" / f"{fid}.zip"
    if not zip_path.is_file():
        sys.exit("no built joanna.zip found (looked in sdk/build and build)")

    with zipfile.ZipFile(zip_path) as zin:
        entries = [(info, zin.read(info.filename)) for info in zin.infolist()]

    extra = {}

    def add(path, name):
        if path.is_file():
            extra[name] = path.read_bytes()

    add(ROOT / "LICENSE", "LICENSE")
    add(ROOT / "THIRD-PARTY-NOTICES.md", "THIRD-PARTY-NOTICES.md")
    cheat = ROOT / "joanna.cheat.html"
    if not cheat.is_file():
        cheat = ROOT / f"{fid}.cheat.html"
    add(cheat, f"{fid}.cheat.html")

    for path in sorted(ROOT.rglob("*")):
        if not path.is_file() or any(part in SKIP_PARTS for part in path.relative_to(ROOT).parts[:-1]):
            continue
        name = path.name
        if not (name.startswith("LICENSE") or name.startswith("LICENCE") or name.startswith("NOTICE")):
            continue
        if path == ROOT / "LICENSE":
            continue
        add(path, "licenses/" + path.relative_to(ROOT).as_posix())

    for name in ("LICENSE", "NOTICE"):
        add(ROOT / "sdk" / name, "licenses/sdk/" + name)

    if not extra:
        sys.exit("no licence files found to add")

    tmp = zip_path.with_suffix(".zip.tmp")
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as zout:
        for info, payload in entries:
            if info.filename not in extra:
                zout.writestr(info, payload)
        for name in sorted(extra):
            zout.writestr(name, extra[name])
    os.replace(tmp, zip_path)
    print("packaged licences in", zip_path.relative_to(ROOT).as_posix())
    for name in sorted(extra):
        print("  +", name)


if __name__ == "__main__":
    main()
