# Negative test for scripts/check_legal.py: every word below is illegal under
# gpu_isa.md ISA-BASE-3 / ISA-CUST-1..11. `make all` requires the checker to
# reject this image and to report exactly LEGAL_NEG_COUNT (see Makefile)
# illegal words, so the legality check is proven able to fail. Never run.
.include "tinysimt.inc"
    .section .text.entry, "ax"
    .globl _start
_start:
    lb      t0, 0(t1)                       # byte load (ISA-BASE-3)
    sb      t0, 0(t1)                       # byte store
    div     t0, t1, t2                      # RV32M divide
    mulh    t0, t1, t2                      # MULH
    ecall
    fence
    .insn r CUSTOM_0, 1, 5, t0, t1, t2      # reserved FXDIV funct7 = 5 (ISA-CUST-2)
    .insn r CUSTOM_0, 1, 1, t0, t1, t2      # FXSQRT with rs2 != 0 (ISA-CUST-4)
    .insn i CUSTOM_0, 2, t0, x0, 5          # SREG id 5 (ISA-CUST-8)
    .insn i CUSTOM_0, 2, t0, t1, 0          # SREG with rs1 != 0
    .insn i CUSTOM_0, 3, x0, x0, 2          # JOIN/EXIT imm 2 (ISA-CUST-10)
    .insn i CUSTOM_0, 4, t0, x0, 0          # CUSTOM_0 funct3 = 4 (ISA-CUST-11)
    .insn b CUSTOM_0, 0, t0, x0, _start     # SSY with rs1 != 0 (ISA-CUST-1)
    .word   0x02051293                      # SLLI t0, a0 with imm[5] = 1 (shamt[5])
    .word   0x00000000                      # all-zero word
