/*
 * Ray-marcher GPU launch helper (launch_protocol.md LP-RM-1..5).
 * Not runnable on Spike (no GPU device); exercised on the ISS / RTL.
 */
#include "gpu_launch.h"
#include "rm.h"
#include "tinysimt_map.h"

int32_t rm_gpu_launch(uint32_t W, const uint32_t *kernel, uint32_t kernel_words,
                      struct gpu_launch_result *res) {
  uint32_t log2W;
  if (W == RM_DV_W) {
    log2W = RM_DV_LOG2W;
  } else if (W == RM_BENCH_W) {
    log2W = RM_BENCH_LOG2W;
  } else {
    res->rc = GPU_LAUNCH_BAD_PARAMS; /* RM-IMG-4: only RM_DV and RM_BENCH */
    return res->rc;
  }

  /* LP-RM-2: three words at ARG_BASE: FB_BASE, W, log2W. */
  const uint32_t args[3] = {TINYSIMT_FB_BASE, W, log2W};

  struct gpu_launch_params p;
  p.kernel = kernel; /* LP-RM-5: loaded at IMEM offset 0 */
  p.kernel_words = kernel_words;
  p.imem_offset = 0u;
  p.args = args;
  p.num_args = 3u;
  p.kernel_pc = TINYSIMT_IMEM_BASE; /* LP-RM-5: KERNEL_PC = 0x4000_0000 */
  p.num_threads = W * W;            /* LP-RM-1 */
  p.arg_ptr = TINYSIMT_ARG_BASE;    /* LP-RM-2 */
  return gpu_launch(&p, res);
}
