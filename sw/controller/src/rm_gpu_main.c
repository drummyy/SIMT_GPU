/*
 * GPU ray-marcher program: launches the ray-marcher kernel (LP-RM-*) via the
 * driver and records the launch timing in the results block.
 *
 * NOT RUNNABLE ON SPIKE (no GPU device). Built here to prove it compiles and
 * links for rv32i and rv32im; it is run later on the ISS / RTL SoC, which
 * provide the GPU registers and IMEM. The kernel image comes from the kernel
 * build (KERNEL_BIN, embedded by rm_kernel_blob.S); this lane never reads or
 * produces it.
 */
#include <stdint.h>

#include "gpu_launch.h"
#include "gpu_regs.h"
#include "rm.h"

#if RM_SIZE == 32
#define RM_W RM_DV_W
#elif RM_SIZE == 128
#define RM_W RM_BENCH_W
#else
#error "RM_SIZE must be 32 (RM_DV) or 128 (RM_BENCH), RM-IMG-4"
#endif

#define RM_GPU_RESULTS_MAGIC 0x524D4752u /* "RMGR" */

/* Fail codes reported through tohost (software convention). */
#define FAIL_GPU_ID 2
#define FAIL_GPU_FAULT 3
#define FAIL_BAD_PARAMS 4
#define FAIL_KERNEL_IMAGE 5

struct rm_gpu_results {
  uint32_t magic, version, width, rc;
  uint32_t status, err_code, err_pc, err_warp;
  uint32_t counter_source, kernel_loaded;
  uint32_t t_load_lo, t_load_hi;
  uint32_t t_gpu_lo, t_gpu_hi;
  uint32_t t_gpu_incl_load_lo, t_gpu_incl_load_hi;
  uint32_t gpu_cycles_lo, gpu_cycles_hi;
  uint32_t reg_id, reg_version, reg_config;
};

__attribute__((section(".rm_results"),
               aligned(8))) volatile struct rm_gpu_results rm_gpu_results;

extern const uint32_t rm_kernel_start[];
extern const uint32_t rm_kernel_end[];

int main(void) {
  volatile struct rm_gpu_results *r = &rm_gpu_results;
  r->magic = RM_GPU_RESULTS_MAGIC;
  r->version = 1u;
  r->width = RM_W;

  /* Identity check before the launch (outside every timed region, REG-ID-1). */
  r->reg_id = *(volatile uint32_t *)(uintptr_t)GPU_REG_ADDR(GPU_REG_ID);
  r->reg_version =
      *(volatile uint32_t *)(uintptr_t)GPU_REG_ADDR(GPU_REG_VERSION);
  r->reg_config = *(volatile uint32_t *)(uintptr_t)GPU_REG_ADDR(GPU_REG_CONFIG);
  if (r->reg_id != GPU_ID_VALUE || r->reg_version != GPU_VERSION_VALUE) {
    return FAIL_GPU_ID;
  }

  uintptr_t bytes = (uintptr_t)rm_kernel_end - (uintptr_t)rm_kernel_start;
  if (bytes == 0 || (bytes & 3u) != 0) {
    return FAIL_KERNEL_IMAGE;
  }

  struct gpu_launch_result res;
  int32_t rc =
      rm_gpu_launch(RM_W, rm_kernel_start, (uint32_t)(bytes / 4u), &res);

  r->rc = (uint32_t)rc;
  r->status = res.status;
  r->err_code = res.err_code;
  r->err_pc = res.err_pc;
  r->err_warp = res.err_warp;
  r->counter_source = res.counter_source;
  r->kernel_loaded = res.kernel_loaded;
  r->t_load_lo = (uint32_t)res.t_load;
  r->t_load_hi = (uint32_t)(res.t_load >> 32);
  r->t_gpu_lo = (uint32_t)res.t_gpu;
  r->t_gpu_hi = (uint32_t)(res.t_gpu >> 32);
  r->t_gpu_incl_load_lo = (uint32_t)res.t_gpu_incl_load;
  r->t_gpu_incl_load_hi = (uint32_t)(res.t_gpu_incl_load >> 32);
  r->gpu_cycles_lo = (uint32_t)res.gpu_cycles;
  r->gpu_cycles_hi = (uint32_t)(res.gpu_cycles >> 32);

  if (rc == GPU_LAUNCH_FAULT)
    return FAIL_GPU_FAULT;
  if (rc != GPU_LAUNCH_OK)
    return FAIL_BAD_PARAMS;
  return 0;
}
