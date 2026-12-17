/*
 * Worked examples from docs/spec/fixed_point.md (sections 5 to 13) and the u
 * examples of docs/spec/raymarch_app.md RM-CAM-2, transcribed as raw hex.
 *
 * Freestanding (no libc), so the same table runs on the host (test_fx_host.c)
 * and on Spike for rv32i and rv32im (fx_selftest_main.c).
 */
#ifndef TINYSIMT_FX_EXAMPLES_H
#define TINYSIMT_FX_EXAMPLES_H

#include <stdint.h>

#include "fx.h"

enum fx_op {
  OP_ADD,
  OP_SUB,
  OP_NEG,
  OP_ABS,
  OP_MUL,
  OP_LT,
  OP_GE,
  OP_GT,
  OP_SHR,
  OP_SHL,
  OP_FROMINT,
  OP_TOINT,
  OP_MIN,
  OP_MAX,
  OP_CLAMP,
  OP_SQRT,
  OP_RSQRT,
  OP_RM_U /* raymarch_app.md RM-CAM-2: a = i, b = W, c = log2W */
};

struct fx_example {
  enum fx_op op;
  uint32_t a, b, c;
  uint32_t expect;
  const char *spec_id;
};

static const struct fx_example fx_examples[] = {
    /* section 5: add and subtract */
    {OP_ADD, 0x00018000u, 0x00028000u, 0, 0x00040000u, "FX-ADD-1 ex1"},
    {OP_ADD, 0x00010000u, 0xFFFE0000u, 0, 0xFFFF0000u, "FX-ADD-1 ex2"},
    {OP_SUB, 0x00010000u, 0x00028000u, 0, 0xFFFE8000u, "FX-SUB-1 ex3"},
    {OP_ADD, 0x7FFFFFFFu, 0x00000001u, 0, 0x80000000u, "FX-ADD-2 overflow"},
    {OP_SUB, 0x80000000u, 0x00000001u, 0, 0x7FFFFFFFu, "FX-ADD-2 sub overflow"},
    /* section 6: negate and absolute value */
    {OP_NEG, 0x00010000u, 0, 0, 0xFFFF0000u, "FX-NEG-1 ex1"},
    {OP_NEG, 0x00000000u, 0, 0, 0x00000000u, "FX-NEG-1 ex2"},
    {OP_NEG, 0x80000000u, 0, 0, 0x80000000u, "FX-NEG-2"},
    {OP_ABS, 0xFFFF0000u, 0, 0, 0x00010000u, "FX-ABS-1"},
    {OP_ABS, 0x80000000u, 0, 0, 0x80000000u, "FX-ABS-2"},
    /* section 7: fxmul */
    {OP_MUL, 0x00018000u, 0x00020000u, 0, 0x00030000u, "FX-MUL-1 ex1"},
    {OP_MUL, 0xFFFFFFFFu, 0x00008000u, 0, 0xFFFFFFFFu, "FX-MUL-1 ex2 floor"},
    {OP_MUL, 0xFFFF8000u, 0x00000003u, 0, 0xFFFFFFFEu, "FX-MUL-1 ex3 floor"},
    {OP_MUL, 0x00C80000u, 0x00C80000u, 0, 0x9C400000u, "FX-MUL-2 ex4 overflow"},
    {OP_MUL, 0x80000000u, 0xFFFF0000u, 0, 0x80000000u, "FX-MUL-2 ex5 overflow"},
    {OP_MUL, 0x01000000u, 0x01000000u, 0, 0x00000000u, "FX-MUL-2 ex6 overflow"},
    /* section 9: comparisons (expect 1 = true, 0 = false) */
    {OP_LT, 0xFFFF0000u, 0x00010000u, 0, 1u, "FX-CMP-1 ex1"},
    {OP_LT, 0x80000000u, 0x7FFFFFFFu, 0, 1u, "FX-CMP-1 ex2"},
    {OP_GE, 0x00008000u, 0x00008000u, 0, 1u, "FX-CMP-1 ex3"},
    {OP_GT, 0xFFFFFFFFu, 0x00000000u, 0, 0u, "FX-CMP-1 ex4"},
    /* section 10: shifts */
    {OP_SHL, 0x00010000u, 33u, 0, 0x00020000u, "FX-SHIFT-1 k>=32"},
    {OP_SHR, 0x00030000u, 1u, 0, 0x00018000u, "FX-SHR-1 ex1"},
    {OP_SHR, 0xFFFFFFFDu, 1u, 0, 0xFFFFFFFEu, "FX-SHR-1 ex2 floor"},
    {OP_SHR, 0xFFFFFFFFu, 1u, 0, 0xFFFFFFFFu, "FX-SHR-1 ex3 floor"},
    {OP_SHR, 0x80000000u, 31u, 0, 0xFFFFFFFFu, "FX-SHR-1 ex4"},
    {OP_SHL, 0x00018000u, 2u, 0, 0x00060000u, "FX-SHL-1 ex1"},
    {OP_SHL, 0xFFFF0000u, 4u, 0, 0xFFF00000u, "FX-SHL-1 ex2"},
    {OP_SHL, 0x40000000u, 1u, 0, 0x80000000u, "FX-SHL-1 overflow1"},
    {OP_SHL, 0x00010000u, 16u, 0, 0x00000000u, "FX-SHL-1 overflow2"},
    /* section 11: conversions */
    {OP_FROMINT, 0x00000003u, 0, 0, 0x00030000u, "FX-CVT-1 ex1"},
    {OP_FROMINT, 0xFFFFFFFEu, 0, 0, 0xFFFE0000u, "FX-CVT-1 ex2"},
    {OP_FROMINT, 0x00008000u, 0, 0, 0x80000000u, "FX-CVT-1 overflow1"},
    {OP_FROMINT, 0x00010000u, 0, 0, 0x00000000u, "FX-CVT-1 overflow2"},
    {OP_TOINT, 0x00018000u, 0, 0, 0x00000001u, "FX-CVT-2 ex1"},
    {OP_TOINT, 0xFFFE8000u, 0, 0, 0xFFFFFFFEu, "FX-CVT-2 ex2 floor"},
    {OP_TOINT, 0xFFFFFFFFu, 0, 0, 0xFFFFFFFFu, "FX-CVT-2 ex3 floor"},
    {OP_TOINT, 0x80000000u, 0, 0, 0xFFFF8000u, "FX-CVT-2 ex4"},
    /* section 12: min, max, clamp (clamp: a = x, b = lo, c = hi) */
    {OP_MIN, 0x00010000u, 0xFFFF0000u, 0, 0xFFFF0000u, "FX-MIN-1"},
    {OP_MAX, 0x00010000u, 0xFFFF0000u, 0, 0x00010000u, "FX-MAX-1 ex1"},
    {OP_MAX, 0x80000000u, 0x7FFFFFFFu, 0, 0x7FFFFFFFu, "FX-MAX-1 ex2"},
    {OP_CLAMP, 0x00028000u, 0x00000000u, 0x00010000u, 0x00010000u,
     "FX-CLAMP-1 ex1"},
    {OP_CLAMP, 0xFFFF0000u, 0x00000000u, 0x00010000u, 0x00000000u,
     "FX-CLAMP-1 ex2"},
    {OP_CLAMP, 0x00008000u, 0x00000000u, 0x00010000u, 0x00008000u,
     "FX-CLAMP-1 ex3"},
    {OP_CLAMP, 0x00008000u, 0x00020000u, 0x00010000u, 0x00010000u,
     "FX-CLAMP-1 lo>hi"},
    /* section 13: fxsqrt */
    {OP_SQRT, 0x00040000u, 0, 0, 0x00020000u, "FX-SQRT-1 ex1"},
    {OP_SQRT, 0x00020000u, 0, 0, 0x00016A09u, "FX-SQRT-1 ex2"},
    {OP_SQRT, 0x00000001u, 0, 0, 0x00000100u, "FX-SQRT-1 ex3"},
    {OP_SQRT, 0x7FFFFFFFu, 0, 0, 0x00B504F3u, "FX-SQRT-1 ex4 max"},
    {OP_SQRT, 0x00000000u, 0, 0, 0x00000000u, "FX-SQRT-2"},
    {OP_SQRT, 0xFFFF0000u, 0, 0, 0x00000000u, "FX-SQRT-3"},
    /* section 13: fxrsqrt */
    {OP_RSQRT, 0x00040000u, 0, 0, 0x00008000u, "FX-RSQRT-1 ex1"},
    {OP_RSQRT, 0x00010000u, 0, 0, 0x00010000u, "FX-RSQRT-1 ex2"},
    {OP_RSQRT, 0x00000001u, 0, 0, 0x01000000u, "FX-RSQRT-1 ex3 max"},
    {OP_RSQRT, 0x00020000u, 0, 0, 0x0000B504u, "FX-RSQRT-1 ex4"},
    {OP_RSQRT, 0x7FFFFFFFu, 0, 0, 0x0000016Au, "FX-RSQRT-1 ex5"},
    {OP_RSQRT, 0x00000000u, 0, 0, 0x7FFFFFFFu, "FX-RSQRT-2"},
    {OP_RSQRT, 0xFFFF0000u, 0, 0, 0x7FFFFFFFu, "FX-RSQRT-3"},
    /* raymarch_app.md RM-CAM-2, u examples for RM_DV (W = 32, log2W = 5) */
    {OP_RM_U, 0u, 32u, 5u, 0xFFFF0800u, "RM-CAM-2 u i=0"},
    {OP_RM_U, 15u, 32u, 5u, 0xFFFFF800u, "RM-CAM-2 u i=15"},
    {OP_RM_U, 31u, 32u, 5u, 0x0000F800u, "RM-CAM-2 u i=31"},
};

#define FX_NUM_EXAMPLES (sizeof(fx_examples) / sizeof(fx_examples[0]))

static inline uint32_t fx_eval_example(const struct fx_example *e) {
  fx_t a = fx_s32(e->a), b = fx_s32(e->b), c = fx_s32(e->c);
  switch (e->op) {
  case OP_ADD:
    return fx_u32(fxadd(a, b));
  case OP_SUB:
    return fx_u32(fxsub(a, b));
  case OP_NEG:
    return fx_u32(fxneg(a));
  case OP_ABS:
    return fx_u32(fxabs(a));
  case OP_MUL:
    return fx_u32(fxmul(a, b));
  case OP_LT:
    return (uint32_t)fxlt(a, b);
  case OP_GE:
    return (uint32_t)fxge(a, b);
  case OP_GT:
    return (uint32_t)fxgt(a, b);
  case OP_SHR:
    return fx_u32(fxshr(a, e->b));
  case OP_SHL:
    return fx_u32(fxshl(a, e->b));
  case OP_FROMINT:
    return fx_u32(fxfromint(a));
  case OP_TOINT:
    return (uint32_t)fxtoint(a);
  case OP_MIN:
    return fx_u32(fxmin(a, b));
  case OP_MAX:
    return fx_u32(fxmax(a, b));
  case OP_CLAMP:
    return fx_u32(fxclamp(a, b, c));
  case OP_SQRT:
    return fx_u32(fxsqrt(a));
  case OP_RSQRT:
    return fx_u32(fxrsqrt(a));
  case OP_RM_U:
    return fx_u32(fxshr(fxfromint(2 * a + 1 - b), e->c));
  }
  return 0xDEADBEEFu; /* unreachable for a valid table */
}

/* Returns 0 if every example matches, else the 1-based index of the first
 * mismatch. */
static inline uint32_t fx_run_examples(void) {
  for (uint32_t n = 0; n < FX_NUM_EXAMPLES; n++) {
    if (fx_eval_example(&fx_examples[n]) != fx_examples[n].expect) {
      return n + 1;
    }
  }
  return 0;
}

#endif /* TINYSIMT_FX_EXAMPLES_H */
