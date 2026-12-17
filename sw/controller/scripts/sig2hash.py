#!/usr/bin/env python3
"""Flow script: Spike signature dump -> RM-HASH-1 SHA-256 and results block.

This is image-format conversion and reporting only (CLAUDE.md: Python is a flow
script, never an RTL check). It hashes; it does not compare against any golden.

Input: a Spike signature file written with +signature-granularity=4. Spike prints
one 32-bit word per line as 8 hex digits, most significant digit first, from
begin_signature upward. link.ld places a 128-byte results block (32 words)
immediately below FB_BASE, so the dump is: 32 results words, then the W*W
framebuffer words (RM-FB-1).

RM-HASH-1: SHA-256 over the framebuffer words in memory order, each word
serialized little-endian (bits [7:0] first).

Usage: sig2hash.py <signature-file> <W> [<raw-fb-out>]
"""
import hashlib
import struct
import sys

RESULTS_WORDS = 32  # 0x80 bytes, link.ld RESULTS_BYTES
RM_RESULTS_MAGIC = 0x524D5253  # "RMRS", include/rm.h
RM_STATUS_DONE = 2


def main() -> int:
    if len(sys.argv) not in (3, 4):
        print(__doc__, file=sys.stderr)
        return 2
    sig_path, w = sys.argv[1], int(sys.argv[2])
    if w not in (32, 128):
        print("W must be 32 or 128 (RM-IMG-4)", file=sys.stderr)
        return 2
    with open(sig_path, encoding="ascii") as f:
        lines = [ln.strip() for ln in f if ln.strip()]
    for ln in lines:
        if len(ln) != 8:
            print(f"bad signature line {ln!r}: expected granularity 4", file=sys.stderr)
            return 1
    words = [int(ln, 16) for ln in lines]
    expect = RESULTS_WORDS + w * w
    if len(words) != expect:
        print(f"signature has {len(words)} words, expected {expect}", file=sys.stderr)
        return 1

    res, fb = words[:RESULTS_WORDS], words[RESULTS_WORDS:]
    if res[0] != RM_RESULTS_MAGIC or res[2] != w or res[4] != RM_STATUS_DONE:
        print(f"results block invalid: magic={res[0]:#010x} W={res[2]} status={res[4]}",
              file=sys.stderr)
        return 1
    bad = [k for k, v in enumerate(fb) if v & 0xFFFFFF00]
    if bad:
        k = bad[0]
        print(f"RM-FB-2 violated: word {k} (i={k % w}, j={k // w}) = {fb[k]:#010x}",
              file=sys.stderr)
        return 1

    stream = b"".join(struct.pack("<I", v) for v in fb)
    if len(sys.argv) == 4:
        with open(sys.argv[3], "wb") as f:
            f.write(stream)
    cycles = res[8] | (res[9] << 32)
    instret = res[10] | (res[11] << 32)
    print(f"W={w} has_mul={res[6]} counter_source={res[5]}")
    print(f"cycles(LP-TIME-4)={cycles} instret={instret}")
    print(f"sha256={hashlib.sha256(stream).hexdigest()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
