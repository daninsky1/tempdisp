#!/usr/bin/env python3
"""Create the fake-port selection build; never modifies the installed PE."""

from __future__ import annotations

import hashlib
import pathlib
import shutil


ROOT = pathlib.Path(__file__).resolve().parents[2]
SOURCE = ROOT / "wine/prefix/drive_c/Program Files/Lineng Tech/Lineng Tech.exe"
DEST_DIR = ROOT / "wine/analysis/patched/Lineng Tech"
DEST = DEST_DIR / "Lineng Tech.exe"
EXPECTED_SHA256 = "e3987d7d353474c71aa2a4a0177a94a42f256cb0893bb401c32faddac8e045cd"
PATCHES = (
    (0x438D, bytes.fromhex("75 0e"), bytes.fromhex("eb 1e"),
     "accept first enumerated serial port"),
    (0x44D9, bytes.fromhex("74 3b"), bytes.fromhex("90 90"),
     "ignore PTY-only setFlowControl return failure"),
    (0x45B0, bytes.fromhex("85 d2"), bytes.fromhex("c3 90"),
     "ignore PTY-only asynchronous modem-status error"),
)


def digest(path: pathlib.Path) -> str:
    hasher = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            hasher.update(chunk)
    return hasher.hexdigest()


def main() -> int:
    if digest(SOURCE) != EXPECTED_SHA256:
        raise SystemExit("refusing to patch: installed executable hash changed")
    data = bytearray(SOURCE.read_bytes())
    for offset, original, replacement, description in PATCHES:
        if data[offset : offset + len(original)] != original:
            raise SystemExit(
                f"refusing to patch: unexpected bytes at 0x{offset:x} ({description})"
            )
        data[offset : offset + len(replacement)] = replacement

    DEST_DIR.mkdir(parents=True, exist_ok=True)
    DEST.write_bytes(data)

    # Keep the patched application directory lightweight while preserving Qt's
    # applicationDirPath-based lookup. All dependencies remain read-only originals.
    for entry in SOURCE.parent.iterdir():
        if entry.name == SOURCE.name:
            continue
        link = DEST_DIR / entry.name
        if link.exists() or link.is_symlink():
            continue
        link.symlink_to(entry)

    print(f"source_sha256={EXPECTED_SHA256}")
    print(f"patched_sha256={digest(DEST)}")
    for offset, original, replacement, description in PATCHES:
        print(
            f"offset=0x{offset:x} original={original.hex(' ')} "
            f"new={replacement.hex(' ')} effect={description}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
