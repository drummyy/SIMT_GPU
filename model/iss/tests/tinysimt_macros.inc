# TinySIMT custom instruction mnemonics for stock GNU as (gpu_isa.md 3.2-3.4).
# Every macro expands to the .insn form given in gpu_isa.md section 3.4.
# Usage:  .include "tinysimt_macros.inc"
# Register operands are ABI or xN names; ssy takes a label.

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
.macro ssy label
	.insn b CUSTOM_0, 0, x0, x0, \label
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

# SREG ids (ISA-CUST-8)
.equ SREG_TID, 0
.equ SREG_LANE, 1
.equ SREG_WARP, 2
.equ SREG_NTHREADS, 3
.equ SREG_ARGPTR, 4
