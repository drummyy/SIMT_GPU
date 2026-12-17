/*
 * TinySIMT controller linker script (docs/spec/memory_map.md).
 *
 *   0x8000_0000 .. 0x8001_FF7F  code and data (MM-SW-1), entry first (MM-RST-1)
 *   0x8001_FF80 .. 0x8001_FFFF  results block (software convention, inside MM-SW-1)
 *   0x8002_0000 .. 0x8002_FFFF  framebuffer, FB_BASE (MM-SW-2)
 *   0x8003_0000 ..              GPU argument block, ARG_BASE (MM-SW-3)
 *   top of RAM downward         stack (MM-SW-4)
 *
 * The results block sits immediately below FB_BASE so that one Spike signature
 * range [begin_signature, end_signature) covers the results block followed by
 * the framebuffer (MM-SIM-5). The test harness splits the dump at the
 * framebuffer boundary; only the framebuffer bytes enter the RM-HASH-1 hash.
 *
 * Link-time inputs (--defsym), both optional:
 *   TINYSIMT_RAM_SIZE  RAM_SIZE of the build (default 0x0004_0000, MM-RAM-5)
 *   RM_FB_BYTES        framebuffer bytes of the image (W*W*4); 0 if no image
 */
OUTPUT_ARCH(riscv)
ENTRY(_start)

TINYSIMT_RAM_BASE = 0x80000000;  /* MM-RAM-1 */
TINYSIMT_RAM_SIZE = DEFINED(TINYSIMT_RAM_SIZE) ? TINYSIMT_RAM_SIZE : 0x00040000;
TINYSIMT_FB_BASE = 0x80020000;   /* MM-SW-2 */
TINYSIMT_FB_LIMIT = 0x80030000;  /* MM-SW-2 end (exclusive) */
TINYSIMT_ARG_BASE = 0x80030000;  /* MM-SW-3 */
RM_FB_BYTES = DEFINED(RM_FB_BYTES) ? RM_FB_BYTES : 0;
RESULTS_BYTES = 0x80;            /* software convention: results block size */

MEMORY
{
  SW (rwx)      : ORIGIN = 0x80000000, LENGTH = 0x0001FF80  /* MM-SW-1 minus results */
  RESULTS (rw)  : ORIGIN = 0x8001FF80, LENGTH = 0x00000080  /* top of MM-SW-1 */
}

SECTIONS
{
  .text : {
    KEEP(*(.text.init))
    *(.text .text.*)
  } > SW

  .rodata : ALIGN(4) {
    *(.rodata .rodata.*)
    *(.srodata .srodata.*)
  } > SW

  .data : ALIGN(8) {
    *(.data .data.*)
    . = ALIGN(8);
    KEEP(*(.tohost))           /* tohost, fromhost: 8-byte aligned (MM-SIM-1) */
    . = ALIGN(8);
    __global_pointer$ = . + 0x800;
    *(.sdata .sdata.*)
  } > SW

  .bss (NOLOAD) : ALIGN(4) {
    __bss_start = .;
    *(.sbss .sbss.*)
    *(.bss .bss.*)
    *(COMMON)
    . = ALIGN(4);
    __bss_end = .;
  } > SW

  .rm_results (NOLOAD) : {
    __results_start = .;
    KEEP(*(.rm_results))
  } > RESULTS

  /DISCARD/ : { *(.comment) *(.note .note.*) *(.riscv.attributes.discarded) }
}

__stack_top = TINYSIMT_RAM_BASE + TINYSIMT_RAM_SIZE;    /* MM-SW-4 */

/* MM-SIM-5 (simulation only): results block + framebuffer of this image */
begin_signature = __results_start;
end_signature = TINYSIMT_FB_BASE + RM_FB_BYTES;

ASSERT(_start == TINYSIMT_RAM_BASE, "entry must be at the reset PC (MM-RST-1)")
ASSERT(__results_start + RESULTS_BYTES == TINYSIMT_FB_BASE, "results block must end at FB_BASE")
ASSERT(RM_FB_BYTES <= TINYSIMT_FB_LIMIT - TINYSIMT_FB_BASE, "framebuffer exceeds MM-SW-2")
ASSERT(TINYSIMT_RAM_SIZE >= 0x00040000, "RAM_SIZE below MM-RAM-5 minimum")
ASSERT((tohost & 7) == 0 && (fromhost & 7) == 0, "tohost/fromhost must be 8-aligned (MM-SIM-1)")
