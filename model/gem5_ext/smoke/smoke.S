# TinySIMT gem5 smoke test program (ADR 0003, roadmap G1).
# Bare-metal RV32I + Zicsr + Zicntr, entered at RAM_BASE = 0x8000_0000 (MM-RST-1).
# Self-checking: writes the HTIF-style result (MM-SIM-2 encoding) to the
# smoke device's EXIT register: 1 = pass, (code << 1) | 1 = fail with code.
#
# Fail codes:
#   1  RV32 width: (0x80000000 >> 31) != 1
#   2  misa.MXL != 1 (RV32)
#   3  smoke device ID register != 0x54534D4B
#   4  smoke device SCRATCH write/read-back mismatch
#   5  cycle (Zicntr, HI-LO-HI per LP-TIME-0) did not advance across the loop
#   6  instret delta across the counted block != 202
#   7  RAM byte/halfword/word little-endian check failed (MM-AS-1, MM-RAM-2)

    .equ DEV_BASE,  0x20000000      # GPU_BASE (smoke device stands in for gpu_regs)
    .equ DEV_ID,    0x000
    .equ DEV_SCR,   0x004
    .equ DEV_LOG0,  0x010
    .equ DEV_LOG1,  0x014
    .equ DEV_LOG2,  0x018
    .equ DEV_LOG3,  0x01C
    .equ DEV_EXIT,  0x020
    .equ SCRATCH_RAM, 0x80020000    # FB_BASE, unused by this program otherwise
    .equ LOOP_N,    100

# Expected instret delta. The known-failing variant (make smoke) assembles with
# -DSMOKE_INSTRET_EXPECT=203 and must fail with code 6: proof the check can fail.
#ifndef SMOKE_INSTRET_EXPECT
#define SMOKE_INSTRET_EXPECT (2 * LOOP_N + 2)
#endif

    .section .text.start, "ax"
    .globl _start
_start:
    li      s11, DEV_BASE

    # 1: RV32 width
    lui     t0, 0x80000
    srli    t0, t0, 31
    li      t1, 1
    li      a0, 1
    bne     t0, t1, fail

    # 2: misa.MXL == 1
    csrr    t0, misa
    sw      t0, DEV_LOG2(s11)
    srli    t1, t0, 30
    li      t2, 1
    li      a0, 2
    bne     t1, t2, fail

    # 3: device ID
    lw      t0, DEV_ID(s11)
    li      t1, 0x54534D4B
    li      a0, 3
    bne     t0, t1, fail

    # 4: device SCRATCH read-back, two patterns
    li      t0, 0xA5A51234
    sw      t0, DEV_SCR(s11)
    lw      t1, DEV_SCR(s11)
    li      a0, 4
    bne     t0, t1, fail
    li      t0, 0x5A5AEDCB
    sw      t0, DEV_SCR(s11)
    lw      t1, DEV_SCR(s11)
    bne     t0, t1, fail

    # 5 and 6: cycle (HI-LO-HI) and instret across a counted block
    jal     ra, read_cycle          # s2:s3 = cycleh:cycle before
    mv      s2, a1
    mv      s3, a2
    csrr    s0, instret             # A: counts instructions before A
    li      t0, LOOP_N              # 1 instruction (addi)
1:  addi    t0, t0, -1              # 2 * LOOP_N instructions
    bnez    t0, 1b
    csrr    s1, instret             # B: delta = A + li + 2*LOOP_N = 202
    jal     ra, read_cycle          # a1:a2 = cycleh:cycle after

    sub     t0, a2, s3              # low-word cycle delta
    sw      t0, DEV_LOG0(s11)
    sub     t1, s1, s0
    sw      t1, DEV_LOG1(s11)
    li      t2, LOOP_N
    sw      t2, DEV_LOG3(s11)

    li      a0, 5                   # cycle must advance: (hi,lo) after > before
    bltu    s2, a1, 2f
    bne     s2, a1, fail
    bgeu    s3, a2, fail
2:
    li      a0, 6
    li      t2, SMOKE_INSTRET_EXPECT
    bne     t1, t2, fail

    # 7: RAM little-endian byte / halfword / word
    li      t0, SCRATCH_RAM
    li      t1, 0x11223344
    sw      t1, 0(t0)
    lbu     t2, 0(t0)
    li      t3, 0x44
    li      a0, 7
    bne     t2, t3, fail
    lhu     t2, 2(t0)
    li      t3, 0x1122
    bne     t2, t3, fail
    li      t1, 0xAB
    sb      t1, 1(t0)
    lw      t2, 0(t0)
    li      t3, 0x1122AB44
    bne     t2, t3, fail

pass:
    li      t0, 1
    sw      t0, DEV_EXIT(s11)
    j       .

fail:                               # a0 = fail code
    slli    t0, a0, 1
    ori     t0, t0, 1
    sw      t0, DEV_EXIT(s11)
    j       .

# HI-LO-HI cycle read (LP-TIME-0): returns a1 = cycleh, a2 = cycle.
read_cycle:
    csrr    a1, cycleh
    csrr    a2, cycle
    csrr    t6, cycleh
    bne     a1, t6, read_cycle
    ret
