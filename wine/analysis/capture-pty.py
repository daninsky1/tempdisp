#!/usr/bin/env python3
"""Timestamp bytes received from the disposable PTY peer."""

from __future__ import annotations

import argparse
import os
import pathlib
import select
import time


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("pty_link")
    parser.add_argument("log")
    parser.add_argument("--duration", type=float, default=20.0)
    args = parser.parse_args()

    link = pathlib.Path(args.pty_link).resolve(strict=True)
    if not str(link).startswith("/dev/pts/"):
        raise SystemExit(f"refusing non-PTY input: {link}")
    output = pathlib.Path(args.log)
    output.parent.mkdir(parents=True, exist_ok=True)
    fd = os.open(link, os.O_RDONLY | os.O_NONBLOCK | os.O_NOCTTY)
    start = time.monotonic()
    with output.open("x", encoding="utf-8") as stream:
        stream.write(f"start_monotonic={start:.9f} pty={link}\n")
        while time.monotonic() - start < args.duration:
            readable, _, _ = select.select([fd], [], [], 0.1)
            if not readable:
                continue
            try:
                data = os.read(fd, 4096)
            except BlockingIOError:
                continue
            if data:
                stream.write(f"{time.time_ns()} {len(data)} {data.hex(' ')}\n")
                stream.flush()
        stream.write(f"end_monotonic={time.monotonic():.9f}\n")
    os.close(fd)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
