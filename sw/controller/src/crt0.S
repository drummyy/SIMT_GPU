/*
 * TinySIMT controller startup (bare-metal RV32I / RV32IM, machine mode).
 *
 *  - Entry at the reset PC 0x8000_0000 (MM-RST-1): link.ld places .text.init
 *    first at RAM_BASE.
 *  - RAM is preloaded by the loader / testbench / Spike (MM-RST-2), so .data
 *    needs no copy. .bss is zeroed here because a preload need not cover it.
 *  - Stack grows down from the top of RAM, RAM_BASE + RAM_SIZE (MM-SW-4).
 *  - main()'s return value is reported through tohost with the HTIF exit
 *    encoding (MM-SIM-2): 0 -> 1 (pass); n != 0 -> (n << 1) | 1 (fail, code n).
 *    Only the low word of tohost is written; the high word stays 0.
 *  - Any trap (exception) reports fail code TRAP_FAIL_BASE + mcause, so an
 *    illegal instruction (e.g. an unimplemented counter CSR) never looks like a
 *    pass. There are no interrupts (REG-IRQ-1).
 *
 * CSR instructions need Zicsr; the build keeps -march=rv32i / rv32im exactly
 * (so libgcc's rv32i / rv32im multilib is used) and enables Zicsr only locally
 * with .option arch.
 */

#define TRAP_FAIL_BASE 0x100 /* software convention: fail code = 0x100 + mcause */

  .section .text.init, "ax", @progbits
  .globl _start
_start:
  .option push
  .option norelax
  la gp, __global_pointer$
  .option pop
  la sp, __stack_top

  .option push
  .option arch, +zicsr
  la t0, trap_entry
  csrw mtvec, t0
  .option pop

  /* zero .bss (word granular; link.ld aligns both ends to 4) */
  la t0, __bss_start
  la t1, __bss_end
1:
  bgeu t0, t1, 2f
  sw zero, 0(t0)
  addi t0, t0, 4
  j 1b
2:
  call main

  /* a0 = main's return value -> HTIF exit encoding */
  beqz a0, 3f
  slli a0, a0, 1
  ori a0, a0, 1
  j exit_to_host
3:
  li a0, 1

  .globl exit_to_host
exit_to_host:
  la t0, tohost
  sw a0, 0(t0)        /* low word only (MM-SIM-2) */
4:
  j 4b

  .align 2
trap_entry:
  .option push
  .option arch, +zicsr
  csrr a0, mcause
  .option pop
  addi a0, a0, TRAP_FAIL_BASE
  slli a0, a0, 1
  ori a0, a0, 1
  j exit_to_host

/* MM-SIM-1: tohost / fromhost, 64-bit, 8-byte aligned, HTIF-compatible. */
  .section .tohost, "aw", @progbits
  .align 3
  .globl tohost
tohost:
  .dword 0
  .align 3
  .globl fromhost
fromhost:
  .dword 0
