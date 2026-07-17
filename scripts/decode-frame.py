#!/usr/bin/env python3
"""Decode one hexadecimal Aqua telemetry frame without opening any device."""

import argparse
import json

from protocol_codec import decode, to_dict


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("frame", help="23 bytes as hexadecimal; spaces and ':' are allowed")
    args = parser.parse_args()
    raw = bytes.fromhex(args.frame.replace(":", " "))
    print(json.dumps(to_dict(decode(raw)), indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
