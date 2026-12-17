/*
 * CPU-only ray marcher (docs/spec/raymarch_app.md) and its results block.
 */
#ifndef TINYSIMT_RM_H
#define TINYSIMT_RM_H

#include <stdint.h>

/* RM-IMG-2: the only permitted configurations (RM-IMG-4). */
#define RM_DV_W 32u
#define RM_DV_LOG2W 5u
#define RM_BENCH_W 128u
#define RM_BENCH_LOG2W 7u

/* Results block at the top of MM-SW-1, just below FB_BASE (see link.ld).
 * Layout is fixed (32-bit words) so the Spike harness and an RTL testbench can
 * decode it from the signature dump or from the ELF symbol rm_results. */
#define RM_RESULTS_MAGIC 0x524D5253u /* "RMRS" */
#define RM_RESULTS_VERSION 1u

#define RM_STATUS_NOT_RUN 0u
#define RM_STATUS_RUNNING 1u
#define RM_STATUS_DONE 2u

struct rm_results {
  uint32_t magic;          /* word 0: RM_RESULTS_MAGIC */
  uint32_t version;        /* word 1 */
  uint32_t width;          /* word 2: W */
  uint32_t log2w;          /* word 3 */
  uint32_t status;         /* word 4: RM_STATUS_* */
  uint32_t counter_source; /* word 5: COUNTER_SRC_* (LP-TIME-0) */
  uint32_t has_mul;    /* word 6: 1 if built for rv32im (__riscv_mul), else 0 */
  uint32_t reserved0;  /* word 7 */
  uint32_t cycles_lo;  /* word 8: LP-TIME-4 interval, low half */
  uint32_t cycles_hi;  /* word 9 */
  uint32_t instret_lo; /* word 10: instructions retired over (almost) the same
                          region */
  uint32_t instret_hi; /* word 11 */
};

/* Gray level of pixel (i, j) for a W x W image (RM-CAM-*, RM-SCN-*, RM-MARCH-*,
 * RM-SHADE-*). Exposed for host tests. */
uint32_t rm_pixel(int32_t i, int32_t j, int32_t W, uint32_t log2W);

/* Renders the whole image into fb (RM-FB-1/2) and stores the LP-TIME-4 cycle
 * interval and the instret interval into *res. */
void rm_render(uint32_t W, uint32_t log2W, volatile uint32_t *fb,
               volatile struct rm_results *res);

#endif /* TINYSIMT_RM_H */
