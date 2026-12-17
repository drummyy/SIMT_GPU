# TinySIMT custom GPU instructions as GNU as macros.
#
# Source of truth: docs/spec/gpu_isa.md, section 3.2 (ISA-CUST-1..11), the
# encoding table of section 3.3 and the .insn forms of section 3.4. Every macro
# emits exactly one 32-bit instruction with major opcode CUSTOM_0 (0x0B).
#
#   mnemonic                 .insn form                          spec
#   ssy     label            b CUSTOM_0, 0, x0, x0, label        ISA-CUST-1, ISA-CF-1
#   fxmul   rd, rs1, rs2     r CUSTOM_0, 1, 0, rd, rs1, rs2      ISA-CUST-3 (FX-MUL-1)
#   fxsqrt  rd, rs1          r CUSTOM_0, 1, 1, rd, rs1, x0       ISA-CUST-4 (FX-SQRT-1..3)
#   fxrsqrt rd, rs1          r CUSTOM_0, 1, 2, rd, rs1, x0       ISA-CUST-5 (FX-RSQRT-1..3)
#   min     rd, rs1, rs2     r CUSTOM_0, 1, 3, rd, rs1, rs2      ISA-CUST-6 (FX-MIN-1)
#   max     rd, rs1, rs2     r CUSTOM_0, 1, 4, rd, rs1, rs2      ISA-CUST-6 (FX-MAX-1)
#   sreg    rd, id           i CUSTOM_0, 2, rd, x0, id           ISA-CUST-8
#   join                     i CUSTOM_0, 3, x0, x0, 0            ISA-CUST-10, ISA-CF-6
#   exit                     i CUSTOM_0, 3, x0, x0, 1            ISA-CUST-10, ISA-CF-9
#
# TinySIMT min/max are NOT the RISC-V Zbb encodings (gpu_isa.md 3.3). Kernels
# must be assembled without Zbb in -march so the macros, not Zbb, are used.
# There is deliberately no fxdiv macro (FX-DIV-5, FX-DIV-6).

.ifndef TINYSIMT_INC
.equ TINYSIMT_INC, 1

# SREG ids (ISA-CUST-8). Ids 5..4095 are illegal.
.equ SREG_TID,      0   # global thread id, 32*w + l
.equ SREG_LANE,     1   # lane l = tid mod 32
.equ SREG_WARP,     2   # global warp id w
.equ SREG_NTHREADS, 3   # NUM_THREADS latched at START
.equ SREG_ARGPTR,   4   # ARG_PTR latched at START

.macro ssy target
    .insn b CUSTOM_0, 0, x0, x0, \target
.endm

.macro fxmul rd, rs1, rs2
    .insn r CUSTOM_0, 1, 0, \rd, \rs1, \rs2
.endm

.macro fxsqrt rd, rs1
    .insn r CUSTOM_0, 1, 1, \rd, \rs1, x0
.endm

.macro fxrsqrt rd, rs1
    .insn r CUSTOM_0, 1, 2, \rd, \rs1, x0
.endm

.macro min rd, rs1, rs2
    .insn r CUSTOM_0, 1, 3, \rd, \rs1, \rs2
.endm

.macro max rd, rs1, rs2
    .insn r CUSTOM_0, 1, 4, \rd, \rs1, \rs2
.endm

.macro sreg rd, id
    .insn i CUSTOM_0, 2, \rd, x0, \id
.endm

.macro join
    .insn i CUSTOM_0, 3, x0, x0, 0
.endm

.macro exit
    .insn i CUSTOM_0, 3, x0, x0, 1
.endm

.endif
