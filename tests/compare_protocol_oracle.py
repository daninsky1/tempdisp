#!/usr/bin/env python3
"""Compare the C++ CLI against the independently recovered Python oracle."""

import pathlib
import subprocess
import sys


ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from protocol_codec import Telemetry, encode


def main() -> int:
    executable = pathlib.Path(sys.argv[1])
    values = Telemetry(
        fahrenheit=True,
        cpu_temp=61,
        cpu_fan=0x0102,
        cpu_usage=73,
        cpu_clock=0x1234,
        gpu_usage=84,
        gpu_clock=0x5678,
        gpu_vram_used=0x01020304,
        gpu_vram_total=0x12345678,
        gpu_fan=0x3456,
        gpu_temp=67,
        ram_usage=42,
    )
    command = [
        str(executable), "encode", "--fahrenheit",
        "--cpu-temp", "61", "--cpu-fan", "258", "--cpu-usage", "73",
        "--cpu-frequency", "4660", "--gpu-usage", "84",
        "--gpu-frequency", "22136", "--vram-used", "16909060",
        "--vram-total", "305419896", "--gpu-fan", "13398",
        "--gpu-temp", "67", "--ram-usage", "42",
    ]
    actual = bytes.fromhex(subprocess.check_output(command, text=True).strip())
    expected = encode(values)
    if actual != expected:
        print(f"C++:    {actual.hex(' ')}", file=sys.stderr)
        print(f"Python: {expected.hex(' ')}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
