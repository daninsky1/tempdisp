#!/usr/bin/env python3
"""Create three frame-builder variants with controlled in-memory field loads."""

from __future__ import annotations

import hashlib
import pathlib


ROOT = pathlib.Path(__file__).resolve().parents[2]
BASE = ROOT / "wine/analysis/patched/Lineng Tech/Lineng Tech.exe"
BASE_HASH = "94aacffa1f50a9daab4e08265de5f4de6d3bf22cce0b42915c7dfd74e137ad2e"
CASES = {
    "case-a": (10, 20, 30, 0),
    "case-b": (11, 22, 33, 0),
    "case-c": (11, 22, 33, 1),
}


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def replace(data: bytearray, offset: int, old: bytes, new: bytes) -> None:
    if len(old) != len(new) or data[offset : offset + len(old)] != old:
        raise SystemExit(f"unexpected builder bytes at file offset 0x{offset:x}")
    data[offset : offset + len(new)] = new


def main() -> int:
    original = BASE.read_bytes()
    if sha256(original) != BASE_HASH:
        raise SystemExit("refusing controlled patch: fake-port base hash changed")
    for name, (cpu, gpu, ram, unit) in CASES.items():
        data = bytearray(original)
        # VA 0x140002d71: load unit byte into EBX.
        replace(data, 0x2171, bytes.fromhex("41 0f b6 5d 3f"),
                bytes((0xBB, unit, 0, 0, 0)))
        # VA 0x140002da0: load GPU temperature into AL.
        replace(data, 0x21A0, bytes.fromhex("0f b6 41 34"),
                bytes((0xB0, gpu, 0x90, 0x90)))
        # VA 0x140002da9: load CPU temperature into EDI.
        replace(data, 0x21A9, bytes.fromhex("41 0f b6 7d 1c"),
                bytes((0xBF, cpu, 0, 0, 0)))
        # VA 0x140002db5: load RAM usage into AL.
        replace(data, 0x21B5, bytes.fromhex("0f b6 41 38"),
                bytes((0xB0, ram, 0x90, 0x90)))
        output = BASE.parent.parent / name / "Lineng Tech.exe"
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_bytes(data)
        for entry in BASE.parent.iterdir():
            if entry.name == BASE.name:
                continue
            link = output.parent / entry.name
            if not link.exists() and not link.is_symlink():
                link.symlink_to(entry)
        print(
            f"{name} cpu_temp={cpu} gpu_temp={gpu} ram_usage={ram} "
            f"fahrenheit={unit} sha256={sha256(data)}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
