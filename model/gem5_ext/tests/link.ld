/* TinySIMT gem5 platform tests: everything in RAM at RAM_BASE (MM-RST-1). */
ENTRY(_start)
SECTIONS
{
    . = 0x80000000;
    .text : { *(.text.start) *(.text*) }
    .data : { *(.data*) }
}
