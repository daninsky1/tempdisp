#!/usr/bin/env python3
"""Pure buffer codec for the recovered Lineng Tech telemetry frame.

This module deliberately contains no serial, HID, USB, or filesystem device I/O.
"""

from __future__ import annotations

from dataclasses import asdict, dataclass


FRAME_SIZE = 23
COMMAND = 0x74
XOR_MASK = 0x02


@dataclass(frozen=True)
class Telemetry:
    cpu_temp: int
    cpu_fan: int
    cpu_usage: int
    cpu_clock: int
    gpu_usage: int
    gpu_clock: int
    gpu_vram_used: int
    gpu_vram_total: int
    gpu_fan: int
    gpu_temp: int
    ram_usage: int
    fahrenheit: bool = False


_WIDTHS = {
    "cpu_temp": 1,
    "cpu_fan": 2,
    "cpu_usage": 1,
    "cpu_clock": 2,
    "gpu_usage": 1,
    "gpu_clock": 2,
    "gpu_vram_used": 4,
    "gpu_vram_total": 4,
    "gpu_fan": 2,
    "gpu_temp": 1,
    "ram_usage": 1,
}


def _checked(value: int, width: int, name: str) -> int:
    maximum = (1 << (width * 8)) - 1
    if not isinstance(value, int) or isinstance(value, bool):
        raise TypeError(f"{name} must be an integer")
    if not 0 <= value <= maximum:
        raise ValueError(f"{name} must be in 0..{maximum}")
    return value


def build_plain_frame(values: Telemetry) -> bytes:
    for name, width in _WIDTHS.items():
        _checked(getattr(values, name), width, name)

    frame = bytearray((COMMAND, int(values.fahrenheit)))
    frame.append(values.cpu_temp)
    frame.extend(values.cpu_fan.to_bytes(2, "big"))
    frame.append(values.cpu_usage)
    frame.extend(values.cpu_clock.to_bytes(2, "big"))
    frame.append(values.gpu_usage)
    frame.extend(values.gpu_clock.to_bytes(2, "big"))
    frame.extend(values.gpu_vram_used.to_bytes(4, "big"))
    frame.extend(values.gpu_vram_total.to_bytes(4, "big"))
    frame.extend(values.gpu_fan.to_bytes(2, "big"))
    frame.append(values.gpu_temp)
    frame.append(values.ram_usage)
    assert len(frame) == FRAME_SIZE
    return bytes(frame)


def apply_transform(frame: bytes) -> bytes:
    if len(frame) != FRAME_SIZE:
        raise ValueError(f"frame must contain exactly {FRAME_SIZE} bytes")
    transformed = bytearray(frame)
    for index in range(2, FRAME_SIZE):
        transformed[index] ^= XOR_MASK
    return bytes(transformed)


def encode(values: Telemetry) -> bytes:
    return apply_transform(build_plain_frame(values))


def decode(transmitted: bytes) -> Telemetry:
    if len(transmitted) != FRAME_SIZE:
        raise ValueError(f"frame must contain exactly {FRAME_SIZE} bytes")
    if transmitted[0] != COMMAND:
        raise ValueError(f"unexpected command 0x{transmitted[0]:02x}")
    if transmitted[1] not in (0, 1):
        raise ValueError("unit flag must be 0 or 1")

    plain = apply_transform(transmitted)
    return Telemetry(
        cpu_temp=plain[2],
        cpu_fan=int.from_bytes(plain[3:5], "big"),
        cpu_usage=plain[5],
        cpu_clock=int.from_bytes(plain[6:8], "big"),
        gpu_usage=plain[8],
        gpu_clock=int.from_bytes(plain[9:11], "big"),
        gpu_vram_used=int.from_bytes(plain[11:15], "big"),
        gpu_vram_total=int.from_bytes(plain[15:19], "big"),
        gpu_fan=int.from_bytes(plain[19:21], "big"),
        gpu_temp=plain[21],
        ram_usage=plain[22],
        fahrenheit=bool(plain[1]),
    )


def to_dict(values: Telemetry) -> dict[str, int | bool]:
    return asdict(values)
