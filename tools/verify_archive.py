#!/usr/bin/env python3
"""Verify the standalone SDK source and document checksum register."""

import argparse
from hashlib import sha256
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
REGISTER = ROOT / "SHA256SUMS"
DIRECTORIES = ("assets", "compatibility", "evidence", "LICENSES", "measurements",
               "references", "reports", "sdk", "tools")
ROOT_FILES = (".gitattributes", ".gitignore", "PROVENANCE.md", "README.md")
SUFFIXES = {".asm", ".c", ".csv", ".def", ".h", ".md", ".pdf", ".ps1", ".py", ".s", ".sh", ".svg", ".txt"}


def distributable_files():
    files = {ROOT / name for name in ROOT_FILES}
    for folder in DIRECTORIES:
        for path in (ROOT / folder).rglob("*"):
            if not path.is_file() or "__pycache__" in path.parts:
                continue
            if path.suffix.lower() in SUFFIXES or path.name in {"LICENSE", "Makefile"}:
                files.add(path)
    return sorted(files, key=lambda path: path.relative_to(ROOT).as_posix())


def manifest():
    relative = lambda path: path.relative_to(ROOT).as_posix()
    return {relative(path): sha256(path.read_bytes()).hexdigest() for path in distributable_files()}


def read_register():
    entries = {}
    for line in REGISTER.read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([0-9a-f]{64})  (\S.*)", line)
        if not match or match[2] in entries:
            raise ValueError(f"Invalid checksum entry {line!r}")
        entries[match[2]] = match[1]
    return entries


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true", help="Regenerate the register for a new snapshot.")
    args = parser.parse_args()
    current = manifest()
    if args.write:
        entries = "".join(f"{digest}  {path}\n" for path, digest in current.items())
        REGISTER.write_text(entries, encoding="utf-8", newline="\n")
    else:
        expected = read_register()
        for path in sorted(expected.keys() | current.keys()):
            if expected.get(path) != current.get(path):
                raise SystemExit(f"Checksum register differs for {path}")
    print(f"{len(current)} source and document files verified.")


if __name__ == "__main__":
    main()
