# Kernel test simt_cf: the SIMT control-flow patterns the ray marcher relies on
# (gpu_isa.md section 6) and the SREG ids (ISA-CUST-8).
#
# Launch: 64 threads (2 warps), ARG_PTR -> { word 0: OUT base, ... }.
#
# Part 1, loop with two exits under one SSY (gpu_isa.md 6.2, break rule
# ISA-CF-5(a)): c counts up from 0; a lane leaves when c == lane (exit 1) or
# when c > 20 after the increment (exit 2). Result c = lane for lane <= 20,
# c = 21 for lane >= 21. Lanes 21..31 leave together through exit 2 (uniform,
# ISA-CF-3).
# Part 2, if/else under a second SSY (gpu_isa.md 6.3, DIV path ISA-CF-5(b)):
# odd lanes add 1000, even lanes add 2000.
# Stores: word[tid] = c; word[NTHREADS + tid] = (WARP << 16) | LANE.
# The stack is empty at EXIT (ISA-CF-9), otherwise the launch faults.
.include "tinysimt.inc"
    .section .text.entry, "ax"
    .globl _start
_start:
    sreg    s0, SREG_TID
    sreg    s1, SREG_LANE
    sreg    s2, SREG_WARP
    sreg    s3, SREG_NTHREADS
    sreg    t0, SREG_ARGPTR
    lw      a0, 0(t0)               # OUT
    addi    s4, x0, 20
    addi    a1, x0, 0               # c = 0

    ssy     D1
L1:
    beq     a1, s1, D1              # exit 1: c == lane
    addi    a1, a1, 1
    blt     s4, a1, D1              # exit 2: c > 20
    jal     x0, L1                  # uniform back edge
D1:
    join

    ssy     E2
    andi    t1, s1, 1
    bne     t1, x0, ODD             # divergent: DIV path
    addi    a1, a1, 2000            # even lanes
    jal     x0, E2
ODD:
    addi    a1, a1, 1000            # odd lanes
E2:
    join

    slli    t2, s0, 2
    add     t2, a0, t2
    sw      a1, 0(t2)               # word[tid] = c
    slli    t3, s2, 16
    add     t3, t3, s1              # (WARP << 16) | LANE
    slli    t4, s3, 2
    add     t2, t2, t4
    sw      t3, 0(t2)               # word[NTHREADS + tid]
    exit
