/* TinySIMT GPU kernel linker script.
 * Kernels are linked at IMEM_BASE = 0x4000_0000 and loaded at IMEM offset 0
 * (LP-RM-5, MM-SW-5). The entry section is placed first so the first
 * instruction of the image is the entry point (KERNEL_PC = 0x4000_0000).
 * Kernels have no data sections: the GPU cannot load from IMEM (MM-IMEM-1),
 * so any .data/.rodata/.bss would be unreachable; they are rejected here. */
OUTPUT_ARCH(riscv)
ENTRY(_start)

MEMORY
{
  IMEM (rx) : ORIGIN = 0x40000000, LENGTH = 0x4000  /* IMEM_SIZE default 16 KiB */
}

SECTIONS
{
  .text : {
    KEEP(*(.text.entry))
    *(.text .text.*)
  } > IMEM

  /DISCARD/ : { *(.riscv.attributes) *(.comment) *(.note*) }
}

ASSERT(SIZEOF(.text) > 0, "empty kernel")
ASSERT(_start == 0x40000000, "kernel entry must be the first instruction at 0x40000000 (LP-RM-5)")
