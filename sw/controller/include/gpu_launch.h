/*
 * TinySIMT GPU driver: one launch per docs/spec/launch_protocol.md
 * LP-STEP-1..9, with the LP-TIME-1 / LP-TIME-2 measurements and the LP-TIME-3
 * secondary figure.
 *
 * NOT RUNNABLE ON SPIKE: Spike has no TinySIMT GPU device. On Spike the GPU
 * register window is unmapped and accesses fault. This code is built here for
 * rv32i and rv32im only; it is exercised later on the ISS and on the RTL
 * (controller + GPU SoC), where MM-REG-1 / MM-IMEM-1 exist.
 */
#ifndef TINYSIMT_GPU_LAUNCH_H
#define TINYSIMT_GPU_LAUNCH_H

#include <stdint.h>

struct gpu_launch_params {
  /* LP-STEP-2: kernel image (words) to load into IMEM at byte offset
   * imem_offset. kernel == NULL (or kernel_words == 0) skips LP-STEP-2, which
   * the spec allows when IMEM already holds the kernel. */
  const uint32_t *kernel;
  uint32_t kernel_words;
  uint32_t imem_offset;
  /* LP-STEP-3: argument block, args[0 .. num_args-1] written as words at
   * arg_ptr (a RAM address). */
  const uint32_t *args;
  uint32_t num_args;
  /* LP-STEP-4 register values (REG-LAUNCH-1) */
  uint32_t kernel_pc;
  uint32_t num_threads;
  uint32_t arg_ptr;
};

/* Driver return codes (software only; not hardware values). */
#define GPU_LAUNCH_OK 0         /* launch ended with DONE = 1, ERROR = 0 */
#define GPU_LAUNCH_FAULT 1      /* launch ended with ERROR = 1; err_* valid */
#define GPU_LAUNCH_BAD_PARAMS 2 /* rejected by the driver before LP-STEP-1 */
#define GPU_LAUNCH_BAD_IMEM_SIZE                                               \
  3 /* IMEM_SIZE register outside MM-IMEM-5 bounds; nothing written */

struct gpu_launch_result {
  int32_t rc;        /* GPU_LAUNCH_* */
  uint32_t status;   /* STATUS as read by the load that observed DONE */
  uint32_t err_code; /* LP-STEP-8 (valid if rc == GPU_LAUNCH_FAULT) */
  uint32_t err_pc;
  uint32_t err_warp;
  uint32_t counter_source;  /* COUNTER_SRC_* (LP-TIME-0) */
  uint32_t kernel_loaded;   /* 1 if LP-STEP-2 was performed */
  uint32_t imem_size;       /* IMEM_SIZE register value (0 if not read) */
  uint64_t t_load;          /* LP-TIME-2: IMEM load time (0 if not loaded) */
  uint64_t t_gpu;           /* LP-TIME-1: GPU time */
  uint64_t t_gpu_incl_load; /* LP-TIME-2: GPU time including kernel load */
  uint64_t
      gpu_cycles; /* LP-TIME-3: CYCLES_HI:CYCLES_LO after DONE (secondary) */
};

/* Runs one launch. Fills *res; returns res->rc. */
int32_t gpu_launch(const struct gpu_launch_params *p,
                   struct gpu_launch_result *res);

/* Ray-marcher launch helper (LP-RM-1..5): W must be 32 (RM_DV) or 128
 * (RM_BENCH). kernel/kernel_words is the ray-marcher kernel image linked at
 * IMEM_BASE; pass NULL/0 if IMEM already holds it. */
int32_t rm_gpu_launch(uint32_t W, const uint32_t *kernel, uint32_t kernel_words,
                      struct gpu_launch_result *res);

#endif /* TINYSIMT_GPU_LAUNCH_H */
