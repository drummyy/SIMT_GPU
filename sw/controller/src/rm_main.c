/*
 * CPU-only ray marcher program (LP-RM-4): renders one image of size RM_SIZE
 * (32 = RM_DV or 128 = RM_BENCH, set by the Makefile) at FB_BASE, records the
 * LP-TIME-4 interval in the results block, and exits with tohost = 1 (pass).
 */
#include <stdint.h>

#include "counters.h"
#include "rm.h"
#include "tinysimt_map.h"

#if RM_SIZE == 32
#define RM_W RM_DV_W
#define RM_LOG2W RM_DV_LOG2W
#elif RM_SIZE == 128
#define RM_W RM_BENCH_W
#define RM_LOG2W RM_BENCH_LOG2W
#else
#error "RM_SIZE must be 32 (RM_DV) or 128 (RM_BENCH), RM-IMG-4"
#endif

__attribute__((section(".rm_results"),
               aligned(8))) volatile struct rm_results rm_results;

int main(void) {
  volatile struct rm_results *r = &rm_results;
  r->magic = RM_RESULTS_MAGIC;
  r->version = RM_RESULTS_VERSION;
  r->width = RM_W;
  r->log2w = RM_LOG2W;
  r->status = RM_STATUS_RUNNING;
  r->counter_source = COUNTER_SRC;
#ifdef __riscv_mul
  r->has_mul = 1u;
#else
  r->has_mul = 0u;
#endif
  r->reserved0 = 0u;
  r->cycles_lo = r->cycles_hi = r->instret_lo = r->instret_hi = 0u;

  rm_render(RM_W, RM_LOG2W, (volatile uint32_t *)(uintptr_t)TINYSIMT_FB_BASE,
            r);

  r->status = RM_STATUS_DONE;
  return 0; /* crt0: tohost = 1 (pass, MM-SIM-2) */
}
