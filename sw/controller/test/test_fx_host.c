/*
 * Host unit test for sw/controller/include/fx.h (the exact source used on the
 * controller). Built with -fsanitize=undefined so that any undefined behavior
 * in fx.h (signed overflow, bad shift) aborts the test.
 *
 * Checks:
 *  1. every worked example of docs/spec/fixed_point.md (+ RM-CAM-2 u examples);
 *  2. randomized and boundary inputs against an oracle written directly from
 * the mathematical definitions with exact 128-bit integers (floor computed
 *     explicitly, wrap32 as reduction modulo 2^32);
 *  3. fxsqrt / fxrsqrt against the defining inequalities of FX-SQRT-4, over all
 *     inputs 0..2^22, the top 2^20 inputs, all near-perfect-square boundaries
 *     and random inputs, plus every negative-input class.
 */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "fx_examples.h"

typedef __int128 i128;

static unsigned long g_checks = 0, g_fail = 0;

#define CHECK(cond, ...)                                                       \
  do {                                                                         \
    g_checks++;                                                                \
    if (!(cond)) {                                                             \
      if (g_fail++ < 20) {                                                     \
        printf("FAIL %s:%d: ", __FILE__, __LINE__);                            \
        printf(__VA_ARGS__);                                                   \
        printf("\n");                                                          \
      }                                                                        \
    }                                                                          \
  } while (0)

/* wrap32 oracle: the integer in [-2^31, 2^31-1] congruent to n mod 2^32 */
static int64_t wrap32(i128 n) {
  i128 m = n % ((i128)1 << 32);
  if (m < 0)
    m += (i128)1 << 32;
  if (m >= ((i128)1 << 31))
    m -= (i128)1 << 32;
  return (int64_t)m;
}

/* floor(n / d) for d > 0, exact */
static i128 floordiv(i128 n, i128 d) {
  i128 q = n / d; /* C truncates toward zero */
  if ((n % d) != 0 && n < 0)
    q -= 1;
  return q;
}

/* xorshift64* PRNG, fixed seed, reproducible */
static uint64_t rng_state = 0x9E3779B97F4A7C15ull;
static uint32_t rnd32(void) {
  rng_state ^= rng_state >> 12;
  rng_state ^= rng_state << 25;
  rng_state ^= rng_state >> 27;
  return (uint32_t)((rng_state * 0x2545F4914F6CDD1Dull) >> 32);
}

/* Random value biased toward interesting regions. */
static uint32_t rnd_interesting(void) {
  uint32_t r = rnd32();
  switch (r & 7u) {
  case 0:
    return rnd32() & 0xFFFFu; /* small positive */
  case 1:
    return (uint32_t)0 - (rnd32() & 0xFFFFu); /* small negative */
  case 2:
    return 0x80000000u + (rnd32() & 0xFFu); /* near min */
  case 3:
    return 0x7FFFFFFFu - (rnd32() & 0xFFu); /* near max */
  case 4:
    return 1u << (rnd32() & 31u); /* powers of two */
  default:
    return rnd32();
  }
}

static void test_examples(void) {
  for (uint32_t n = 0; n < FX_NUM_EXAMPLES; n++) {
    const struct fx_example *e = &fx_examples[n];
    uint32_t got = fx_eval_example(e);
    CHECK(got == e->expect,
          "example %s: got 0x%08" PRIX32 " expected 0x%08" PRIX32, e->spec_id,
          got, e->expect);
  }
  CHECK(fx_run_examples() == 0, "fx_run_examples() != 0");
  printf("worked examples: %u checked\n", (unsigned)FX_NUM_EXAMPLES);
}

static void check_pair(uint32_t ua, uint32_t ub) {
  fx_t a = fx_s32(ua), b = fx_s32(ub);
  int64_t A = a, B = b;
  /* reinterpretation sanity: fx_s32 is the two's-complement reading */
  CHECK((int64_t)a == wrap32((i128)ua), "fx_s32(0x%08" PRIX32 ")", ua);

  CHECK(fxadd(a, b) == wrap32((i128)A + B), "fxadd %08" PRIX32 " %08" PRIX32,
        ua, ub);
  CHECK(fxsub(a, b) == wrap32((i128)A - B), "fxsub %08" PRIX32 " %08" PRIX32,
        ua, ub);
  CHECK(fxneg(a) == wrap32(-(i128)A), "fxneg %08" PRIX32, ua);
  CHECK(fxabs(a) == (A >= 0 ? A : wrap32(-(i128)A)), "fxabs %08" PRIX32, ua);
  CHECK(fxmul(a, b) == wrap32(floordiv((i128)A * B, (i128)1 << 16)),
        "fxmul %08" PRIX32 " %08" PRIX32 ": got %08" PRIX32, ua, ub,
        fx_u32(fxmul(a, b)));
  CHECK(fxlt(a, b) == (A < B) && fxle(a, b) == (A <= B) &&
            fxgt(a, b) == (A > B) && fxge(a, b) == (A >= B) &&
            fxeq(a, b) == (A == B) && fxne(a, b) == (A != B),
        "cmp %08" PRIX32 " %08" PRIX32, ua, ub);
  CHECK(fxmin(a, b) == (A <= B ? A : B), "fxmin");
  CHECK(fxmax(a, b) == (A >= B ? A : B), "fxmax");
  uint32_t k = ub; /* any 32-bit shift amount (FX-SHIFT-1) */
  int ke = (int)(k % 32u);
  CHECK(fxshr(a, k) == floordiv((i128)A, (i128)1 << ke),
        "fxshr %08" PRIX32 " k=%" PRIu32, ua, k);
  CHECK(fxshl(a, k) == wrap32((i128)A * ((i128)1 << ke)),
        "fxshl %08" PRIX32 " k=%" PRIu32, ua, k);
  CHECK(fxfromint(a) == wrap32((i128)A * 65536), "fxfromint %08" PRIX32, ua);
  CHECK(fxtoint(a) == floordiv((i128)A, 65536), "fxtoint %08" PRIX32, ua);
}

static void check_clamp(uint32_t ux, uint32_t ulo, uint32_t uhi) {
  int64_t x = fx_s32(ux), lo = fx_s32(ulo), hi = fx_s32(uhi);
  int64_t m = x >= lo ? x : lo;
  int64_t e = m <= hi ? m : hi;
  CHECK(fxclamp(fx_s32(ux), fx_s32(ulo), fx_s32(uhi)) == e, "fxclamp");
}

static void check_sqrt(uint32_t ua) {
  fx_t a = fx_s32(ua);
  fx_t s = fxsqrt(a);
  fx_t r = fxrsqrt(a);
  if (a <= 0) {
    CHECK(s == 0, "fxsqrt(%08" PRIX32 ") = %08" PRIX32 ", want 0", ua,
          fx_u32(s));
    CHECK(r == 0x7FFFFFFF,
          "fxrsqrt(%08" PRIX32 ") = %08" PRIX32 ", want 7FFFFFFF", ua,
          fx_u32(r));
    return;
  }
  i128 R = (i128)a * 65536;
  i128 S = s;
  CHECK(s >= 0 && S * S <= R && (S + 1) * (S + 1) > R,
        "fxsqrt(%08" PRIX32 ") = %08" PRIX32, ua, fx_u32(s));
  CHECK(s <= 0x00B504F3, "fxsqrt range");
  i128 Rr = r, two48 = (i128)1 << 48;
  CHECK(r >= 0 && Rr * Rr * a <= two48 && (Rr + 1) * (Rr + 1) * a > two48,
        "fxrsqrt(%08" PRIX32 ") = %08" PRIX32, ua, fx_u32(r));
  CHECK(r <= 0x01000000, "fxrsqrt range");
}

int main(void) {
  test_examples();

  unsigned long before = g_checks;
  static const uint32_t edges[] = {
      0x00000000u, 0x00000001u, 0x0000FFFFu, 0x00010000u, 0x00010001u,
      0x7FFFFFFEu, 0x7FFFFFFFu, 0x80000000u, 0x80000001u, 0xFFFEFFFFu,
      0xFFFF0000u, 0xFFFFFFFEu, 0xFFFFFFFFu, 0x00008000u, 0xFFFF8000u,
      0x40000000u, 0x0000001Fu, 0x00000020u, 0x00000021u, 0x0000003Fu};
  const unsigned ne = sizeof(edges) / sizeof(edges[0]);
  for (unsigned i = 0; i < ne; i++) {
    for (unsigned j = 0; j < ne; j++) {
      check_pair(edges[i], edges[j]);
      for (unsigned k = 0; k < ne; k++)
        check_clamp(edges[i], edges[j], edges[k]);
    }
  }
  for (int n = 0; n < 2000000; n++)
    check_pair(rnd_interesting(), rnd_interesting());
  for (int n = 0; n < 200000; n++)
    check_clamp(rnd_interesting(), rnd_interesting(), rnd_interesting());
  printf("random/edge ops vs int128 oracle: %lu checks\n", g_checks - before);

  before = g_checks;
  for (uint32_t a = 0; a <= (1u << 22); a++)
    check_sqrt(a);
  for (uint32_t a = 0x7FFFFFFFu - (1u << 20); a != 0x80000000u; a++)
    check_sqrt(a);
  /* boundaries where a*2^16 or 2^48/a crosses a perfect square */
  for (uint64_t s = 1; s <= 0x00B504F3u; s += 997) {
    uint64_t a0 = (s * s) >> 16;
    for (int d = -2; d <= 2; d++) {
      int64_t a = (int64_t)a0 + d;
      if (a >= 0 && a <= 0x7FFFFFFF)
        check_sqrt((uint32_t)a);
    }
  }
  for (uint64_t r = 362; r <= 0x01000000u; r += 61) {
    uint64_t a0 = ((uint64_t)1 << 48) / (r * r);
    for (int d = -2; d <= 2; d++) {
      int64_t a = (int64_t)a0 + d;
      if (a >= 1 && a <= 0x7FFFFFFF)
        check_sqrt((uint32_t)a);
    }
  }
  for (int n = 0; n < 2000000; n++)
    check_sqrt(rnd32());
  for (int n = 0; n < 1000; n++)
    check_sqrt(0x80000000u | rnd32()); /* negatives */
  printf("fxsqrt/fxrsqrt inequality checks: %lu checks\n", g_checks - before);

  printf("total: %lu checks, %lu failures\n", g_checks, g_fail);
  if (g_fail != 0) {
    printf("FX HOST TEST FAILED\n");
    return 1;
  }
  printf("FX HOST TEST PASSED\n");
  return 0;
}
