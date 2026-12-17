#!/usr/bin/env python3
"""Flow script: gem5 soc-mode signature -> framebuffer hash and results block.

Reporting only (CLAUDE.md: Python is a flow script, never a check of RTL). It
hashes; the comparison with the golden is done by the caller.

The signature covers begin_signature..end_signature of a controller image from
sw/controller: a 128-byte results block (32 words) directly below FB_BASE, then
the W*W framebuffer words (RM-FB-1). Two results layouts exist:
  "RMRS" (CPU-only ray marcher, include/rm.h): cycles = LP-TIME-4 interval.
  "RMGR" (GPU launch program, src/rm_gpu_main.c): LP-TIME-1/2 figures and
         the GPU's CYCLES register (LP-TIME-3).
RM-HASH-1: SHA-256 over the framebuffer words, each little-endian.

Usage: sig_report.py SIGNATURE W OUT_JSON
"""
import hashlib
import json
import struct
import sys

RESULTS_WORDS = 32


def u64(lo, hi):
    return lo | (hi << 32)


def main():
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    path, w, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    with open(path, encoding="ascii") as f:
        words = [int(ln, 16) for ln in f if ln.strip()]
    if len(words) != RESULTS_WORDS + w * w:
        print(f"signature has {len(words)} words, expected "
              f"{RESULTS_WORDS + w * w}", file=sys.stderr)
        return 1
    res, fb = words[:RESULTS_WORDS], words[RESULTS_WORDS:]
    report = {"width": w}
    if res[0] == 0x524D5253:  # "RMRS"
        report.update(kind="cpu", status=res[4], counter_source=res[5],
                      has_mul=res[6], cycles_lp_time_4=u64(res[8], res[9]),
                      instret=u64(res[10], res[11]))
        ok = res[2] == w and res[4] == 2
    elif res[0] == 0x524D4752:  # "RMGR"
        report.update(kind="gpu", rc=res[3], status=res[4], err_code=res[5],
                      err_pc=res[6], err_warp=res[7], counter_source=res[8],
                      kernel_loaded=res[9], t_load_lp_time_2=u64(res[10], res[11]),
                      t_gpu_lp_time_1=u64(res[12], res[13]),
                      t_gpu_incl_load=u64(res[14], res[15]),
                      gpu_cycles_reg=u64(res[16], res[17]),
                      reg_id=res[18], reg_version=res[19], reg_config=res[20])
        ok = res[2] == w and res[3] == 0
    else:
        print(f"unknown results magic {res[0]:#010x}", file=sys.stderr)
        return 1
    stream = b"".join(struct.pack("<I", v) for v in fb)
    report["sha256"] = hashlib.sha256(stream).hexdigest()
    report["results_valid"] = ok
    with open(out, "w") as f:
        json.dump(report, f, indent=2, sort_keys=True)
        f.write("\n")
    print(json.dumps(report, sort_keys=True))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
