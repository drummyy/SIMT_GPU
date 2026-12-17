# TinySIMT gem5 platform test: controller bus rules in soc mode (roadmap G3).
# Self-checking; ends through tohost (MM-SIM-2): 1 = pass, (c << 1) | 1 = fail c.
#   1  MM-ACC-1: unmapped word read != 0
#   2  MM-ACC-1: unmapped read after a write != 0 (write not ignored)
#   3  REG-ID-1: GPU ID register != 0x54534D54 (GPU reached on the shared bus)
#   4  REG-IMEM-1: IMEM_SIZE register != 0x4000 (default parameter file)
#   5  MM-IMEM-2/3: IMEM word write/read-back mismatch while not BUSY
#   6  MM-IMEM-4: IMEM byte read != 0
#   7  MM-IMEM-4: IMEM byte write changed IMEM
# The known-failing variant (-DSOC_BUS_EXPECT_ID=0x54534D55) must fail with 3.
#ifndef SOC_BUS_EXPECT_ID
#define SOC_BUS_EXPECT_ID 0x54534D54
#endif
    .equ UNMAPPED,  0x10000000
    .equ GPU_BASE,  0x20000000
    .equ IMEM_BASE, 0x40000000

    .section .text.start, "ax"
    .globl _start
_start:
    li      s0, UNMAPPED
    lw      t0, 0(s0)
    li      a0, 1
    bnez    t0, fail
    li      t1, 0x12345678
    sw      t1, 0(s0)
    lw      t0, 0(s0)
    li      a0, 2
    bnez    t0, fail

    li      s1, GPU_BASE
    lw      t0, 0x000(s1)
    li      t1, SOC_BUS_EXPECT_ID
    li      a0, 3
    bne     t0, t1, fail
    lw      t0, 0x00C(s1)
    li      t1, 0x4000
    li      a0, 4
    bne     t0, t1, fail

    li      s2, IMEM_BASE + 0x100
    li      t1, 0xCAFEF00D
    sw      t1, 0(s2)
    lw      t0, 0(s2)
    li      a0, 5
    bne     t0, t1, fail
    lbu     t0, 0(s2)
    li      a0, 6
    bnez    t0, fail
    li      t2, 0x55
    sb      t2, 1(s2)
    lw      t0, 0(s2)
    li      a0, 7
    bne     t0, t1, fail

    li      t0, 1
    j       done
fail:
    slli    t0, a0, 1
    ori     t0, t0, 1
done:
    la      t1, tohost
    sw      t0, 0(t1)
1:  j       1b

    .section .data
    .balign 8
    .globl tohost
tohost:   .dword 0
    .globl fromhost
fromhost: .dword 0
    .globl begin_signature
begin_signature:
    .globl end_signature
end_signature:
