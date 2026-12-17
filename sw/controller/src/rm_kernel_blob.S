/*
 * Embeds the GPU ray-marcher kernel image (raw little-endian words, linked at
 * IMEM_BASE, LP-RM-5) produced by the kernel build. KERNEL_BIN_PATH is a quoted
 * path passed by the Makefile. The controller copies it into IMEM (LP-STEP-2).
 */
  .section .rodata.rm_kernel, "a", @progbits
  .align 2
  .globl rm_kernel_start
rm_kernel_start:
  .incbin KERNEL_BIN_PATH
  .align 2
  .globl rm_kernel_end
rm_kernel_end:
