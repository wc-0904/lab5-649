#!/usr/bin/env python3
"""Send one malformed wheel input to the cockpit's real UDP receiver."""
import argparse
import socket
import struct

OFFSETS = {"steer": 4, "throttle": 8, "brake": 24}


def packet(field, side):
    data = bytearray(276)
    for axis, offset in OFFSETS.items():
        value = 0 if axis == "steer" else 32767
        if axis == field:
            value = 32768 if side == "high" else -32769
        struct.pack_into("<i", data, offset, value)
    return data


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("host", nargs="?", default="127.0.0.1")
    p.add_argument("--field", choices=OFFSETS, default="throttle")
    p.add_argument("--side", choices=("high", "low"), default="high")
    p.add_argument("--port", type=int, default=8000)
    args = p.parse_args()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.sendto(packet(args.field, args.side), (args.host, args.port))
    print(f"Sent one {args.field} {args.side} fault to {args.host}:{args.port}")
