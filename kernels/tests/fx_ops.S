# Kernel test fx_ops: the custom Q16.16 instructions (as emitted by
# include/tinysimt.inc) and the RV32I equivalences of gpu_isa.md 3.5, on the
# worked examples of docs/spec/fixed_point.md. Expected results are copied from
# the spec's example tables into fx_ops.expect.
#
# Launch: 32 threads (one warp), ARG_PTR -> { word 0: OUT base, ... } (LP-RM-2
# layout; only word 0 is used). Every lane computes the same values, so the
# stores of all lanes to one address agree (ISA-MEM-5 makes this well defined).
# Result k is stored at OUT + 4*k.
.include "tinysimt.inc"
    .section .text.entry, "ax"
    .globl _start
_start:
    sreg    t0, SREG_ARGPTR
    lw      a0, 0(t0)               # a0 = OUT

.macro BIN op, a, b, k
    li      t1, \a
    li      t2, \b
    \op     t3, t1, t2
    sw      t3, (4*\k)(a0)
.endm
.macro UN op, a, k
    li      t1, \a
    \op     t3, t1
    sw      t3, (4*\k)(a0)
.endm
.macro ABS a, k                     # fxabs(a) = MAX(a, SUB(x0, a))
    li      t1, \a
    sub     t2, x0, t1
    max     t3, t1, t2
    sw      t3, (4*\k)(a0)
.endm
.macro SHR a, n, k                  # fxshr(a, n) = SRAI
    li      t1, \a
    srai    t3, t1, \n
    sw      t3, (4*\k)(a0)
.endm

    # fxmul, FX-MUL-1 examples
    BIN fxmul, 0x00018000, 0x00020000, 0
    BIN fxmul, 0xFFFFFFFF, 0x00008000, 1
    BIN fxmul, 0xFFFF8000, 0x00000003, 2
    BIN fxmul, 0x00C80000, 0x00C80000, 3
    BIN fxmul, 0x80000000, 0xFFFF0000, 4
    BIN fxmul, 0x01000000, 0x01000000, 5
    # fxsqrt, FX-SQRT-1..3 examples
    UN  fxsqrt, 0x00040000, 6
    UN  fxsqrt, 0x00020000, 7
    UN  fxsqrt, 0x00000001, 8
    UN  fxsqrt, 0x7FFFFFFF, 9
    UN  fxsqrt, 0x00000000, 10
    UN  fxsqrt, 0xFFFF0000, 11
    # fxrsqrt, FX-RSQRT-1..3 examples
    UN  fxrsqrt, 0x00040000, 12
    UN  fxrsqrt, 0x00010000, 13
    UN  fxrsqrt, 0x00000001, 14
    UN  fxrsqrt, 0x00020000, 15
    UN  fxrsqrt, 0x7FFFFFFF, 16
    UN  fxrsqrt, 0x00000000, 17
    UN  fxrsqrt, 0xFFFF0000, 18
    # fxmin / fxmax, FX-MIN-1 / FX-MAX-1 examples
    BIN min, 0x00010000, 0xFFFF0000, 19
    BIN max, 0x00010000, 0xFFFF0000, 20
    BIN max, 0x80000000, 0x7FFFFFFF, 21
    # fxabs, FX-ABS-1/2 examples (gpu_isa.md 3.5 mapping)
    ABS 0xFFFF0000, 22
    ABS 0x80000000, 23
    # fxshr, FX-SHR-1 examples (SRAI)
    SHR 0xFFFFFFFD, 1, 24
    SHR 0x80000000, 31, 25
    exit
