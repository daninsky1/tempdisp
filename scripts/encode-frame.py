#!/usr/bin/env python3
"""Encode one Aqua telemetry frame without opening any device."""

import argparse

from protocol_codec import Telemetry, build_plain_frame, encode


def main() -> int:
    parser = argparse.ArgumentParser()
    for name in (
        "cpu-temp", "cpu-fan", "cpu-clock", "cpu-usage", "gpu-usage",
        "gpu-clock", "gpu-vram-used", "gpu-vram-total", "gpu-fan",
        "gpu-temp", "ram-usage",
    ):
        parser.add_argument(f"--{name}", required=True, type=lambda x: int(x, 0))
    parser.add_argument("--disconnected", action="store_true")
    args = parser.parse_args()
    fields = vars(args)
    fields["connected"] = not fields.pop("disconnected")
    values = Telemetry(**fields)
    print(f"plain={build_plain_frame(values).hex(' ')}")
    print(f"transmitted={encode(values).hex(' ')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
