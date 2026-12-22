#!/usr/bin/env python3
"""Generate synthetic market-data messages in the project wire format."""
import argparse
import random
import socket
import struct
import time

MAGIC = 0x4D444E31
MSG = struct.Struct("<IIHBBqI")  # 24 bytes, little-endian; see protocol.h


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", default="feed.bin")
    ap.add_argument("--count", type=int, default=10000)
    ap.add_argument("--symbols", type=int, default=8)
    ap.add_argument("--udp", type=int, default=0,
                    help="also send the messages to this localhost UDP port")
    args = ap.parse_args()

    rng = random.Random(42)  # fixed seed: the same arguments give the same feed
    msgs = []
    seq = 1
    gaps = 0
    for i in range(args.count):
        sym = rng.randrange(args.symbols)
        mtype = rng.choice([1, 1, 2, 2, 3, 4])
        flags = rng.randrange(2)  # 0=bid, 1=ask
        price = 1000000 + sym * 100 + rng.randrange(50)  # fixed-point
        qty = rng.randrange(1, 100)
        msgs.append(MSG.pack(MAGIC, seq, sym, mtype, flags, price, qty))
        seq += 1
        # Occasional sequence gap; not after the last message, where it is invisible
        if i < args.count - 1 and rng.random() < 0.002:
            seq += rng.randrange(1, 5)
            gaps += 1

    blob = b"".join(msgs)
    with open(args.out, "wb") as f:
        f.write(blob)
    print(f"wrote {len(blob)} bytes ({len(msgs)} msgs, {gaps} gaps) to {args.out}")

    if args.udp:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            for m in msgs:
                s.sendto(m, ("127.0.0.1", args.udp))
                time.sleep(0.0002)
        print(f"sent {len(msgs)} msgs to udp://127.0.0.1:{args.udp}")


if __name__ == "__main__":
    main()
