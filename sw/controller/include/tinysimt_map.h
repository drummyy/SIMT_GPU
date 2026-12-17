/*
 * TinySIMT memory map constants for the controller software.
 *
 * Every value here mirrors docs/spec/memory_map.md section 1 (parameters) and
 * section 4 (software layout). Do not add values that are not in the spec.
 *
 * RAM_SIZE and IMEM_SIZE are tinysimt_pkg build parameters (MM-RAM-5,
 * MM-IMEM-5); software cannot discover them at run time (CONFIG does not report
 * them, gpu_regs.md REG-CFG-1), so the spec defaults are used unless the build
 * overrides them with -DTINYSIMT_RAM_SIZE=... / -DTINYSIMT_IMEM_SIZE=....
 */
#ifndef TINYSIMT_MAP_H
#define TINYSIMT_MAP_H

/* memory_map.md section 1 */
#define TINYSIMT_RAM_BASE 0x80000000u /* MM-RAM-1, MM-RST-1 */
#ifndef TINYSIMT_RAM_SIZE
#define TINYSIMT_RAM_SIZE 0x00040000u /* default, MM-RAM-5 */
#endif
#define TINYSIMT_GPU_BASE 0x20000000u   /* MM-REG-1 */
#define TINYSIMT_GPU_WINDOW 0x00001000u /* MM-REG-1 */
#define TINYSIMT_IMEM_BASE 0x40000000u  /* MM-IMEM-1 */
#ifndef TINYSIMT_IMEM_SIZE
#define TINYSIMT_IMEM_SIZE 0x00004000u /* default, MM-IMEM-5 */
#endif

/* memory_map.md section 4 (software convention) */
#define TINYSIMT_FB_BASE 0x80020000u  /* MM-SW-2, RM-FB-3 */
#define TINYSIMT_FB_LIMIT 0x80030000u /* MM-SW-2: last byte 0x8002_FFFF */
#define TINYSIMT_ARG_BASE 0x80030000u /* MM-SW-3, LP-RM-2 */

/* memory_map.md section 5: HTIF exit encoding (MM-SIM-2) */
#define TINYSIMT_TOHOST_PASS 1u
#define TINYSIMT_TOHOST_FAIL(code) ((((unsigned)(code)) << 1) | 1u)

#endif /* TINYSIMT_MAP_H */
