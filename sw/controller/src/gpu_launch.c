/*
 * TinySIMT GPU driver (docs/spec/launch_protocol.md). See gpu_launch.h.
 *
 * Every register, address and field comes from gpu_regs.h (gpu_regs.md) and
 * tinysimt_map.h (memory_map.md). The function body is the LP-STEP sequence in
 * order; nothing else touches the GPU between LP-STEP-1 and LP-STEP-9.
 */
#include "gpu_launch.h"

#include "counters.h"
#include "gpu_regs.h"
#include "tinysimt_map.h"

static inline void reg_wr(uint32_t off, uint32_t v) {
  *(volatile uint32_t *)(uintptr_t)GPU_REG_ADDR(off) =
      v; /* REG-ACC-1: word access */
}

static inline uint32_t reg_rd(uint32_t off) {
  return *(volatile uint32_t *)(uintptr_t)GPU_REG_ADDR(off);
}

/* LP-STEP-5 / LP-ORD-1: FENCE (fence iorw, iorw). The "memory" clobber also
 * stops the compiler from moving memory accesses across it. */
static inline void fence_all(void) {
  __asm__ volatile("fence iorw, iorw" ::: "memory");
}

int32_t gpu_launch(const struct gpu_launch_params *p,
                   struct gpu_launch_result *res) {
  res->status = 0;
  res->err_code = res->err_pc = res->err_warp = 0;
  res->counter_source = COUNTER_SRC;
  res->kernel_loaded = 0;
  res->imem_size = 0;
  res->t_load = res->t_gpu = res->t_gpu_incl_load = res->gpu_cycles = 0;

  const int load = (p->kernel != 0) && (p->kernel_words != 0);

  /* Driver-side parameter checks, all before LP-STEP-1 and outside every timed
   * region: the kernel must fit in IMEM (MM-IMEM-1) at an aligned offset, and
   * IMEM / argument writes must be aligned words (MM-IMEM-3, MM-RAM-2).
   * REG-LAUNCH-2 validity of KERNEL_PC / NUM_THREADS is deliberately left to
   * the hardware, which reports BAD_LAUNCH; the driver does not pre-empt it. */
  if (p->num_args != 0 && (p->args == 0 || (p->arg_ptr & 3u) != 0)) {
    res->rc = GPU_LAUNCH_BAD_PARAMS;
    return res->rc;
  }
  if (load) {
    /* REG-IMEM-1: the IMEM size is read from the GPU at run time. Sanity bound
     * per MM-IMEM-5 (power of two, >= 0x1000); a value outside it means the
     * register block is absent or broken, and nothing is written to IMEM. */
    uint32_t imem_size = reg_rd(GPU_REG_IMEM_SIZE);
    res->imem_size = imem_size;
    if (imem_size < GPU_IMEM_SIZE_MIN || (imem_size & (imem_size - 1u)) != 0) {
      res->rc = GPU_LAUNCH_BAD_IMEM_SIZE;
      return res->rc;
    }
    if ((p->imem_offset & 3u) != 0 || p->imem_offset > imem_size ||
        p->kernel_words > (imem_size - p->imem_offset) / 4u) {
      res->rc = GPU_LAUNCH_BAD_PARAMS;
      return res->rc;
    }
  }

  /* LP-STEP-1: wait until STATUS.BUSY = 0. */
  while ((reg_rd(GPU_REG_STATUS) & GPU_STATUS_BUSY) != 0) {
  }

  /* LP-STEP-2: kernel into IMEM with aligned word stores.
   * LP-TIME-2: one read serves as both the IMEM-load "before" (immediately
   * before the first IMEM store) and the "GPU time including kernel load"
   * "before" (immediately before LP-STEP-2). When the step is skipped, the read
   * is still taken here so that t_gpu_incl_load is defined. */
  uint64_t c_load0 = rd_cycle64();
  if (load) {
    volatile uint32_t *imem =
        (volatile uint32_t *)(uintptr_t)(TINYSIMT_IMEM_BASE + p->imem_offset);
    for (uint32_t k = 0; k < p->kernel_words; k++) {
      imem[k] = p->kernel[k];
    }
  }
  uint64_t c_load1 = rd_cycle64(); /* immediately after the last IMEM store */

  /* LP-TIME-1 "before": immediately before the first store of LP-STEP-3. */
  uint64_t c_gpu0 = rd_cycle64();

  /* LP-STEP-3: argument block into RAM. */
  volatile uint32_t *argblk = (volatile uint32_t *)(uintptr_t)p->arg_ptr;
  for (uint32_t k = 0; k < p->num_args; k++) {
    argblk[k] = p->args[k];
  }

  /* LP-STEP-4: KERNEL_PC, NUM_THREADS, ARG_PTR. */
  reg_wr(GPU_REG_KERNEL_PC, p->kernel_pc);
  reg_wr(GPU_REG_NUM_THREADS, p->num_threads);
  reg_wr(GPU_REG_ARG_PTR, p->arg_ptr);

  /* LP-STEP-5: FENCE. */
  fence_all();

  /* LP-STEP-6: START. */
  reg_wr(GPU_REG_CTRL, GPU_CTRL_START);

  /* LP-STEP-7: poll STATUS until DONE = 1. */
  uint32_t st;
  do {
    st = reg_rd(GPU_REG_STATUS);
  } while ((st & GPU_STATUS_DONE) == 0);
  /* LP-TIME-1 "after": immediately after the load that observed DONE = 1
   * (only the DONE test and loop-exit branch lie in between). */
  uint64_t c_gpu1 = rd_cycle64();

  res->status = st;
  res->kernel_loaded = load ? 1u : 0u;
  res->t_load = load ? (c_load1 - c_load0) : 0u;
  res->t_gpu = c_gpu1 - c_gpu0;
  res->t_gpu_incl_load = c_gpu1 - c_load0;

  /* LP-STEP-8: on ERROR, read ERR_CODE, ERR_PC, ERR_WARP. RAM results of a
   * faulted launch are undefined (ISA-FAULT-4). ERROR is taken from the same
   * STATUS read that observed DONE (REG-STATUS-2: ERROR is set together with
   * DONE). */
  if ((st & GPU_STATUS_ERROR) != 0) {
    res->err_code = reg_rd(GPU_REG_ERR_CODE);
    res->err_pc = reg_rd(GPU_REG_ERR_PC);
    res->err_warp = reg_rd(GPU_REG_ERR_WARP);
    res->rc = GPU_LAUNCH_FAULT;
  } else {
    res->rc = GPU_LAUNCH_OK;
  }

  /* LP-TIME-3 (secondary): CYCLES is stable after DONE (REG-CYC-2), no retry.
   */
  uint32_t cyc_lo = reg_rd(GPU_REG_CYCLES_LO);
  uint32_t cyc_hi = reg_rd(GPU_REG_CYCLES_HI);
  res->gpu_cycles = ((uint64_t)cyc_hi << 32) | cyc_lo;

  /* LP-STEP-9: the caller reads results from RAM only after this returns. */
  return res->rc;
}
