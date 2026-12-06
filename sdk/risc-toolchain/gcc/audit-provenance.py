#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Find version evidence in Vérité ELF files and compare an upstream GCC tree."""

import argparse
from collections import Counter
import io
from pathlib import Path
import re
import struct
import zipfile


ELF32_BE = b"\x7fELF\x01\x02"
VERITE_MACHINE = 0x3D32
PRODUCER = re.compile(
    rb"(?:GCC:|gcc version|GNU C(?:\+\+)? version|GNU assembler|GNU ld|GNU Binutils)"
    rb"[ -~]{0,112}|gcc2_compiled\.", re.IGNORECASE
)
TARGET = re.compile(r"\b(?:verite|3d32|rendition)\b", re.IGNORECASE)


class Audit:
    def __init__(self):
        self.images = 0
        self.sections = Counter()
        self.producers = []
        self.unreadable = Counter()

    def inspect(self, data, name):
        if data.startswith(b"PK\x03\x04"):
            try:
                with zipfile.ZipFile(io.BytesIO(data)) as archive:
                    for entry in archive.infolist():
                        if entry.is_dir():
                            continue
                        try:
                            payload = archive.read(entry)
                        except (NotImplementedError, RuntimeError, zipfile.BadZipFile):
                            self.unreadable[name] += 1
                            continue
                        self.inspect(payload, f"{name}/{entry.filename}")
            except (OSError, zipfile.BadZipFile):
                self.unreadable[name] += 1
            return

        if len(data) < 52 or not data.startswith(ELF32_BE):
            return
        machine, = struct.unpack_from(">H", data, 18)
        if machine != VERITE_MACHINE:
            return

        self.images += 1
        try:
            self.sections.update(section_names(data))
        except ValueError:
            self.unreadable[name] += 1
        for marker in PRODUCER.finditer(data):
            self.producers.append((name, marker.group().decode("ascii")))


def section_names(data):
    start, = struct.unpack_from(">I", data, 32)
    stride, count, string_index = struct.unpack_from(">HHH", data, 46)
    if not count:
        return []
    if stride < 40 or string_index >= count or start + stride * count > len(data):
        raise ValueError("invalid ELF32 section table")
    offset, size = struct.unpack_from(">II", data, start + string_index * stride + 16)
    if offset + size > len(data):
        raise ValueError("invalid ELF32 section names")

    strings = data[offset:offset + size]
    names = []
    for index in range(1, count):
        name, = struct.unpack_from(">I", data, start + index * stride)
        end = strings.find(b"\0", name)
        if end == -1:
            raise ValueError("invalid ELF32 section name")
        names.append(strings[name:end].decode("ascii", errors="replace"))
    return names


def check_gcc_tree(tree):
    version = tree / "version.c"
    configure = tree / "configure"
    content = version.read_text(encoding="latin-1")
    match = re.search(r'version_string\s*=\s*"([^"\n]+)"', content)
    if not match:
        raise ValueError(f"cannot read GCC version from {version}")
    print(f"Upstream GCC version: {match.group(1)}")

    paths = [configure]
    for pattern in ("config.sub", "config/*/*"):
        paths.extend(path for path in tree.glob(pattern) if path.is_file())
    hits = []
    for path in paths:
        for line_num, line in enumerate(path.read_text(encoding="latin-1").splitlines(), 1):
            if TARGET.search(line):
                hits.append(f"{path.relative_to(tree)}:{line_num}")
    print(f"Verite target-name matches in {len(paths)} GCC configuration files: {len(hits)}")
    for hit in hits:
        print(f"  {hit}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("references", nargs="+", type=Path,
                        help="extracted reference directories, ZIP archives or individual files")
    parser.add_argument("--gcc-source", type=Path, help="optional unpacked upstream GCC 2.x tree")
    args = parser.parse_args()
    audit = Audit()
    try:
        for reference in args.references:
            files = sorted(reference.rglob("*")) if reference.is_dir() else [reference]
            for path in files:
                if path.is_file():
                    audit.inspect(path.read_bytes(), str(path))
        print(f"Verite big-endian ELF32 images: {audit.images}")
        print("Section counts:")
        for name, count in sorted(audit.sections.items()):
            print(f"  {name}: {count}")
        print(f"Producer markers: {len(audit.producers)}")
        for name, marker in audit.producers:
            print(f"  {name}: {marker}")
        print(f"Unreadable archive entries or ELF section tables: {sum(audit.unreadable.values())}")
        for name, count in sorted(audit.unreadable.items()):
            print(f"  {name}: {count}")
        if args.gcc_source:
            check_gcc_tree(args.gcc_source)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
