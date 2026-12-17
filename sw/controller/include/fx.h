/*
 * Q16.16 fixed-point library for the TinySIMT controller
 * (docs/spec/fixed_point.md).
 *
 * Header-only, freestanding C99. The same file is compiled for the controller
 * (-march=rv32i / rv32im, -mabi=ilp32, -ffreestanding) and for the host unit
 * test (sw/controller/test/test_fx_host.c), so the tested code is the shipped
 * code.
 *
 * Well-definedness (fixed_point.md implementer note, section 7):
 *  - No right shift of a negative signed value, no left shift of a signed
 * value, no signed overflow, and no conversion of an out-of-range value to a
 * signed type. Wrapping arithmetic is done on uint32_t / uint64_t (modular by
 * the C standard), and the bit pattern is reinterpreted as signed only through
 *    fx_s32(), which is defined for every input.
 *  - fxmul uses the exact signed 64-bit product (|a*b| <= 2^62, no overflow),
 *    reinterprets it as uint64_t (modular, i.e. the two's-complement bits) and
 *    takes bits [47:16] with a logical shift: FX-MUL-2. Bits [47:16] of P equal
 *    floor(P / 2^16) mod 2^32, i.e. FX-MUL-1.
 *
 * fxdiv is deliberately not provided: the ray marcher must not use it
 * (FX-DIV-6).
 */
#ifndef TINYSIMT_FX_H
#define TINYSIMT_FX_H

#include <stdint.h>

typedef int32_t fx_t; /* FX-REP-1: raw value, real = raw / 2^16 */

#define FX_ONE ((fx_t)0x00010000) /* 1.0 */

/* Reinterpret a 32-bit pattern as a signed two's-complement value (wrap32 of
 * the value it represents). Defined for every input; compiles to nothing on
 * GCC. */
static inline fx_t fx_s32(uint32_t x) {
  if (x <= 0x7FFFFFFFu) {
    return (fx_t)x;
  }
  /* x in [2^31, 2^32 - 1]: value x - 2^32 in [-2^31, -1]. */
  return (fx_t)(x - 0x80000000u) - 0x7FFFFFFF - 1;
}

static inline uint32_t fx_u32(fx_t a) { return (uint32_t)a; } /* modular */

/* FX-ADD-1 / FX-SUB-1 / FX-ADD-2: wrap32(a + b), wrap32(a - b) */
static inline fx_t fxadd(fx_t a, fx_t b) {
  return fx_s32(fx_u32(a) + fx_u32(b));
}
static inline fx_t fxsub(fx_t a, fx_t b) {
  return fx_s32(fx_u32(a) - fx_u32(b));
}

/* FX-NEG-1/2, FX-ABS-1/2 */
static inline fx_t fxneg(fx_t a) { return fx_s32(0u - fx_u32(a)); }
static inline fx_t fxabs(fx_t a) { return a >= 0 ? a : fxneg(a); }

/* FX-MUL-1 / FX-MUL-2: bits [47:16] of the exact 64-bit product (floor, wrap).
 */
static inline fx_t fxmul(fx_t a, fx_t b) {
  int64_t p = (int64_t)a * (int64_t)b; /* exact: |p| <= 2^62 */
  uint64_t up = (uint64_t)p;           /* two's-complement bits of p */
  return fx_s32((uint32_t)(up >> 16)); /* bits [47:16] */
}

/* FX-CMP-1 / FX-CMP-2: signed comparison of raw values, returns 0 or 1. */
static inline int fxeq(fx_t a, fx_t b) { return a == b; }
static inline int fxne(fx_t a, fx_t b) { return a != b; }
static inline int fxlt(fx_t a, fx_t b) { return a < b; }
static inline int fxle(fx_t a, fx_t b) { return a <= b; }
static inline int fxgt(fx_t a, fx_t b) { return a > b; }
static inline int fxge(fx_t a, fx_t b) { return a >= b; }

/* FX-SHR-1 with FX-SHIFT-1: floor(a / 2^(k mod 32)).
 * For a < 0, floor(a / 2^k) = ~floor(~a / 2^k), where ~a = -a - 1 >= 0. */
static inline fx_t fxshr(fx_t a, uint32_t k) {
  uint32_t ke = k & 31u;
  uint32_t ua = fx_u32(a);
  if (a >= 0) {
    return fx_s32(ua >> ke);
  }
  return fx_s32(~((~ua) >> ke));
}

/* FX-SHL-1 with FX-SHIFT-1: wrap32(a * 2^(k mod 32)). */
static inline fx_t fxshl(fx_t a, uint32_t k) {
  return fx_s32(fx_u32(a) << (k & 31u));
}

/* FX-CVT-1: wrap32(n * 2^16). */
static inline fx_t fxfromint(int32_t n) { return fx_s32((uint32_t)n << 16); }

/* FX-CVT-2: floor(a / 2^16), an integer in -32768..32767. */
static inline int32_t fxtoint(fx_t a) { return (int32_t)fxshr(a, 16u); }

/* FX-MIN-1, FX-MAX-1, FX-CLAMP-1 */
static inline fx_t fxmin(fx_t a, fx_t b) { return a <= b ? a : b; }
static inline fx_t fxmax(fx_t a, fx_t b) { return a >= b ? a : b; }
static inline fx_t fxclamp(fx_t x, fx_t lo, fx_t hi) {
  return fxmin(fxmax(x, lo), hi);
}

/* floor(sqrt(n)) for any 64-bit n: classic exact digit-by-digit (base 4)
 * method. Invariant: at the end, res^2 <= n < (res + 1)^2. Shared by fxsqrt and
 * fxrsqrt. */
static inline uint32_t fx_isqrt64(uint64_t n) {
  uint64_t res = 0;
  uint64_t bit = (uint64_t)1 << 62;
  while (bit > n) {
    bit >>= 2;
  }
  while (bit != 0) {
    if (n >= res + bit) {
      n -= res + bit;
      res = (res >> 1) + bit;
    } else {
      res >>= 1;
    }
    bit >>= 2;
  }
  return (uint32_t)res; /* res <= 2^32 - 1 for any 64-bit n */
}

/* FX-SQRT-1..3: for a > 0, the largest s with s^2 <= a * 2^16; 0 for a <= 0.
 * a * 2^16 < 2^47, so s <= 0x00B504F3 and the cast is in range. */
static inline fx_t fxsqrt(fx_t a) {
  if (a <= 0) {
    return 0; /* FX-SQRT-2 (a = 0), FX-SQRT-3 (a < 0) */
  }
  return (fx_t)fx_isqrt64((uint64_t)(uint32_t)a << 16);
}

/* FX-RSQRT-1..3: for a > 0, the largest r with r^2 * a <= 2^48.
 * Because r^2 is an integer, r^2 * a <= 2^48  <=>  r^2 <= floor(2^48 / a),
 * so r = isqrt(floor(2^48 / a)). The quotient is <= 2^48 (a >= 1), so
 * r <= 2^24 = 0x01000000 and the cast is in range. The 64-bit unsigned division
 * is a libgcc call (__udivdi3) on both rv32i and rv32im. */
static inline fx_t fxrsqrt(fx_t a) {
  if (a <= 0) {
    return (fx_t)0x7FFFFFFF; /* FX-RSQRT-2 (a = 0), FX-RSQRT-3 (a < 0) */
  }
  uint64_t q = ((uint64_t)1 << 48) / (uint64_t)(uint32_t)a;
  return (fx_t)fx_isqrt64(q);
}

#endif /* TINYSIMT_FX_H */
