#!/usr/bin/env python3
"""Compare a RAM dump with a hand-written .expect file (flow script).

DUMP is the raw little-endian byte image of RAM starting at BASE (hex).
EXPECT lines:
  ADDRESS VALUE        exact 32-bit word compare (hex)
  # @perm ADDR COUNT   the COUNT words from ADDR are a permutation of 0..COUNT-1
  # ...                comment (other @-directives are read by the Makefile)
Exit 0 on match, 1 on the first-reported mismatches (all are listed).

Usage: check_expect.py DUMP BASE EXPECT
"""
import sys


def main():
    if len(sys.argv) != 4:
        print(__doc__)
        return 2
    dump = open(sys.argv[1], "rb").read()
    base = int(sys.argv[2], 16)
    name = sys.argv[3]

    def word(addr):
        off = addr - base
        if off < 0 or off + 4 > len(dump) or addr % 4:
            raise SystemExit(f"check_expect: {name}: address 0x{addr:08x} outside dump")
        return int.from_bytes(dump[off:off + 4], "little")

    bad = checks = 0
    for ln, line in enumerate(open(name), 1):
        s = line.strip()
        if not s:
            continue
        if s.startswith("#"):
            parts = s[1:].split()
            if parts and parts[0] == "@perm":
                addr, count = int(parts[1], 16), int(parts[2], 0)
                vals = sorted(word(addr + 4 * k) for k in range(count))
                checks += 1
                if vals != list(range(count)):
                    missing = sorted(set(range(count)) - set(vals))[:5]
                    print(f"check_expect: {name}:{ln}: @perm 0x{addr:08x} {count} FAILED "
                          f"(first missing values {missing})")
                    bad += 1
            continue
        a, v = s.split()[:2]
        addr, exp = int(a, 16), int(v, 16)
        got = word(addr)
        checks += 1
        if got != exp:
            print(f"check_expect: {name}:{ln}: [0x{addr:08x}] = 0x{got:08x}, expected 0x{exp:08x}")
            bad += 1
    if bad:
        print(f"check_expect: {name}: FAIL ({bad} of {checks} checks)")
        return 1
    print(f"check_expect: {name}: PASS ({checks} checks)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
