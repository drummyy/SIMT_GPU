# Encoding self-check of kernels/include/tinysimt.inc against the example words
# of docs/spec/gpu_isa.md section 3.3. Assembled only (never run); the Makefile
# compares the flat binary word by word with tests/enc_check.expect.
.include "tinysimt.inc"
    fxmul   x1, x2, x3          # 0x0031108B
    fxsqrt  x1, x2              # 0x0201108B
    fxrsqrt x1, x2              # 0x0401108B
    min     x1, x2, x3          # 0x0631108B
    max     x1, x2, x3          # 0x0831108B
    sreg    x5, SREG_TID        # 0x0000228B
    sreg    x5, SREG_ARGPTR     # 0x0040228B
    join                        # 0x0000300B
    exit                        # 0x0010300B
