/*
 * CPU-only Q16.16 SDF ray marcher, implementing docs/spec/raymarch_app.md.
 *
 * Every Q16.16 operation is an fx.h call; each rounds and wraps on its own
 * (FX-EXPR-1), and the grouping of every compound expression is exactly the one
 * written in the spec (FX-EXPR-2). No fused or reassociated form (FX-EXPR-3).
 * fxdiv is not used (FX-DIV-6). Constants are the spec's raw hex
 * (FX-CONST-1/2).
 *
 * Fairness note: the algorithm is the per-pixel one of the spec with no
 * algorithmic shortcuts (no hoisting by hand, no early-outs beyond RM-MARCH-2).
 * W and log2W are run-time arguments, as on the GPU (LP-RM-2).
 */
#include "rm.h"

#include "counters.h"
#include "fx.h"

/* RM-CAM-1: ray origin */
#define O_X ((fx_t)0x00000000)  /* 0.0 */
#define O_Y ((fx_t)0x00010000)  /* 1.0 */
#define O_Z fx_s32(0xFFFD0000u) /* -3.0 */

/* RM-SCN-2: sphere */
#define CS_X ((fx_t)0x00000000) /* 0.0 */
#define CS_Y ((fx_t)0x00010000) /* 1.0 */
#define CS_Z ((fx_t)0x00010000) /* 1.0 */
#define RS ((fx_t)0x00010000)   /* 1.0 */

/* RM-SCN-3: box */
#define CB_X fx_s32(0xFFFE0000u) /* -2.0 */
#define CB_Y ((fx_t)0x00008000)  /* 0.5 */
#define CB_Z ((fx_t)0x00010000)  /* 1.0 */
#define HB_X ((fx_t)0x00008000)  /* 0.5 */
#define HB_Y ((fx_t)0x00008000)  /* 0.5 */
#define HB_Z ((fx_t)0x00008000)  /* 0.5 */

/* RM-MARCH-1 */
#define RM_MAX_STEPS 64
#define RM_EPS ((fx_t)0x00000040)  /* 2^-10 */
#define RM_TMAX ((fx_t)0x00140000) /* 20.0 */

#define FX_ZERO ((fx_t)0x00000000)

/* RM-SCN-4: scene(p) = fxmin(fxmin(d_plane, d_sphere), d_box) */
static inline fx_t rm_scene(fx_t px, fx_t py, fx_t pz) {
  /* RM-SCN-1 */
  fx_t d_plane = py;

  /* RM-SCN-2 */
  fx_t ex = fxsub(px, CS_X);
  fx_t ey = fxsub(py, CS_Y);
  fx_t ez = fxsub(pz, CS_Z);
  fx_t d_sphere = fxsub(
      fxsqrt(fxadd(fxadd(fxmul(ex, ex), fxmul(ey, ey)), fxmul(ez, ez))), RS);

  /* RM-SCN-3 */
  fx_t q_x = fxsub(fxabs(fxsub(px, CB_X)), HB_X);
  fx_t q_y = fxsub(fxabs(fxsub(py, CB_Y)), HB_Y);
  fx_t q_z = fxsub(fxabs(fxsub(pz, CB_Z)), HB_Z);
  fx_t m_x = fxmax(q_x, FX_ZERO);
  fx_t m_y = fxmax(q_y, FX_ZERO);
  fx_t m_z = fxmax(q_z, FX_ZERO);
  fx_t outside =
      fxsqrt(fxadd(fxadd(fxmul(m_x, m_x), fxmul(m_y, m_y)), fxmul(m_z, m_z)));
  fx_t inside = fxmin(fxmax(q_x, fxmax(q_y, q_z)), FX_ZERO);
  fx_t d_box = fxadd(outside, inside);

  return fxmin(fxmin(d_plane, d_sphere), d_box);
}

uint32_t rm_pixel(int32_t i, int32_t j, int32_t W, uint32_t log2W) {
  const int32_t H = W; /* RM-IMG-1 */

  /* RM-CAM-2 (integer expressions in signed 32-bit integer arithmetic, B9) */
  fx_t u = fxshr(fxfromint(2 * i + 1 - W), log2W);
  fx_t v = fxshr(fxfromint(H - 2 * j - 1), log2W);

  /* RM-CAM-3 */
  fx_t len2 = fxadd(fxadd(fxmul(u, u), fxmul(v, v)),
                    fxmul((fx_t)0x00010000, (fx_t)0x00010000));

  /* RM-CAM-4 */
  fx_t inv = fxrsqrt(len2);
  fx_t d_x = fxmul(u, inv);
  fx_t d_y = fxmul(v, inv);
  fx_t d_z = fxmul((fx_t)0x00010000, inv);

  /* RM-MARCH-2 / RM-MARCH-3 */
  fx_t t = FX_ZERO;
  for (int32_t s = 0; s < RM_MAX_STEPS; s++) {
    fx_t px = fxadd(O_X, fxmul(d_x, t));
    fx_t py = fxadd(O_Y, fxmul(d_y, t));
    fx_t pz = fxadd(O_Z, fxmul(d_z, t));
    fx_t dist = rm_scene(px, py, pz);
    if (fxlt(dist, RM_EPS)) {
      return (uint32_t)(255 - 4 * s); /* HIT, RM-SHADE-1 */
    }
    t = fxadd(t, dist);
    if (fxgt(t, RM_TMAX)) {
      return 0u; /* MISS, RM-SHADE-2 */
    }
  }
  return 0u; /* EXHAUSTED, RM-SHADE-2 */
}

__attribute__((noinline)) void rm_render(uint32_t W, uint32_t log2W,
                                         volatile uint32_t *fb,
                                         volatile struct rm_results *res) {
  const int32_t w = (int32_t)W; /* W <= 128 (RM-IMG-4) */

  /* LP-TIME-4: the cycle "before" read is immediately before the first pixel's
   * computation and the "after" read immediately after the last framebuffer
   * store. instret is read just outside the cycle reads, so the cycle interval
   * contains nothing but the render; the instret interval additionally contains
   * the cycle reads (a few instructions). */
  uint64_t i0 = rd_instret64();
  uint64_t c0 = rd_cycle64();
  for (int32_t j = 0; j < w; j++) {
    for (int32_t i = 0; i < w; i++) {
      /* RM-FB-1/2/3: word j*W + i, gray in bits [7:0], bits [31:8] zero */
      fb[j * w + i] = rm_pixel(i, j, w, log2W);
    }
  }
  uint64_t c1 = rd_cycle64();
  uint64_t i1 = rd_instret64();

  uint64_t dc = c1 - c0;
  uint64_t di = i1 - i0;
  res->cycles_lo = (uint32_t)dc;
  res->cycles_hi = (uint32_t)(dc >> 32);
  res->instret_lo = (uint32_t)di;
  res->instret_hi = (uint32_t)(di >> 32);
}
