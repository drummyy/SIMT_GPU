// Tests for the Q16.16 library against docs/spec/fixed_point.md.
// Every worked-example table in the spec appears here row by row.
#include <cstdint>
#include <random>

#include <gtest/gtest.h>

#include "fx.hpp"

namespace {

using fx::raw;

constexpr raw R(std::uint32_t bits) { return static_cast<raw>(bits); }

// ---------------------------------------------------------------- section 5
TEST(FxAdd, SpecExamples) {
  EXPECT_EQ(fx::add(R(0x00018000), R(0x00028000)), R(0x00040000));
  EXPECT_EQ(fx::add(R(0x00010000), R(0xFFFE0000)), R(0xFFFF0000));
  EXPECT_EQ(fx::sub(R(0x00010000), R(0x00028000)), R(0xFFFE8000));
  EXPECT_EQ(fx::add(R(0x7FFFFFFF), R(0x00000001)), R(0x80000000));
  EXPECT_EQ(fx::sub(R(0x80000000), R(0x00000001)), R(0x7FFFFFFF));
  // Exact column.
  EXPECT_EQ(fx::exact::add(R(0x00018000), R(0x00028000)), 262144);
  EXPECT_EQ(fx::exact::add(R(0x00010000), R(0xFFFE0000)), -65536);
  EXPECT_EQ(fx::exact::sub(R(0x00010000), R(0x00028000)), -98304);
  EXPECT_EQ(fx::exact::add(R(0x7FFFFFFF), R(0x00000001)), 2147483648LL);
  EXPECT_EQ(fx::exact::sub(R(0x80000000), R(0x00000001)), -2147483649LL);
}

// ---------------------------------------------------------------- section 6
TEST(FxNegAbs, SpecExamples) {
  EXPECT_EQ(fx::neg(R(0x00010000)), R(0xFFFF0000));
  EXPECT_EQ(fx::neg(R(0x00000000)), R(0x00000000));
  EXPECT_EQ(fx::neg(R(0x80000000)), R(0x80000000)); // FX-NEG-2
  EXPECT_EQ(fx::abs(R(0xFFFF0000)), R(0x00010000));
  EXPECT_EQ(fx::abs(R(0x80000000)), R(0x80000000)); // FX-ABS-2
  EXPECT_EQ(fx::exact::neg(R(0x80000000)), 2147483648LL);
  EXPECT_EQ(fx::exact::abs(R(0x80000000)), 2147483648LL);
}

// ---------------------------------------------------------------- section 7
TEST(FxMul, SpecExamples) {
  struct Row {
    std::uint32_t a, b;
    std::int64_t q;
    std::uint32_t result;
  };
  const Row rows[] = {
      {0x00018000, 0x00020000, 196608, 0x00030000},
      {0xFFFFFFFF, 0x00008000, -1, 0xFFFFFFFF},
      {0xFFFF8000, 0x00000003, -2, 0xFFFFFFFE},
      {0x00C80000, 0x00C80000, 2621440000LL, 0x9C400000},
      {0x80000000, 0xFFFF0000, 2147483648LL, 0x80000000},
      {0x01000000, 0x01000000, 4294967296LL, 0x00000000},
  };
  for (const Row &r : rows) {
    EXPECT_EQ(fx::exact::mul(R(r.a), R(r.b)), r.q) << std::hex << r.a;
    EXPECT_EQ(fx::mul(R(r.a), R(r.b)), R(r.result)) << std::hex << r.a;
  }
}

// ---------------------------------------------------------------- section 8
TEST(FxDiv, SpecExamples) {
  EXPECT_EQ(fx::div(R(0x00030000), R(0x00020000)), R(0x00018000));
  EXPECT_EQ(fx::div(R(0x00010000), R(0x00030000)), R(0x00005555));
  EXPECT_EQ(fx::div(R(0xFFFF0000), R(0x00030000)), R(0xFFFFAAAB));
  EXPECT_EQ(fx::div(R(0x00010000), R(0x00000000)), R(0xFFFFFFFF)); // FX-DIV-2
  EXPECT_EQ(fx::div(R(0x80000000), R(0x00000000)), R(0xFFFFFFFF)); // FX-DIV-2
  EXPECT_EQ(fx::div(R(0x40000000), R(0x00008000)), R(0x80000000));
  EXPECT_EQ(fx::div(R(0x80000000), R(0xFFFFFFFF)), R(0x00000000)); // FX-DIV-3
  EXPECT_EQ(fx::exact::div(R(0x80000000), R(0xFFFFFFFF)), 140737488355328LL);
  EXPECT_EQ(fx::exact::div(R(0xFFFF0000), R(0x00030000)), -21845);
}

// ---------------------------------------------------------------- section 9
TEST(FxCmp, SpecExamples) {
  EXPECT_TRUE(fx::lt(R(0xFFFF0000), R(0x00010000)));
  EXPECT_TRUE(fx::lt(R(0x80000000), R(0x7FFFFFFF)));
  EXPECT_TRUE(fx::ge(R(0x00008000), R(0x00008000)));
  EXPECT_FALSE(fx::gt(R(0xFFFFFFFF), R(0x00000000)));
}

TEST(FxCmp, AllSixAreSigned) {
  const raw neg1 = R(0xFFFF0000), pos1 = R(0x00010000);
  EXPECT_FALSE(fx::eq(neg1, pos1));
  EXPECT_TRUE(fx::eq(pos1, pos1));
  EXPECT_TRUE(fx::ne(neg1, pos1));
  EXPECT_FALSE(fx::ne(pos1, pos1));
  EXPECT_TRUE(fx::lt(neg1, pos1));
  EXPECT_FALSE(fx::lt(pos1, pos1));
  EXPECT_TRUE(fx::le(neg1, pos1));
  EXPECT_TRUE(fx::le(pos1, pos1));
  EXPECT_FALSE(fx::le(pos1, neg1));
  EXPECT_TRUE(fx::gt(pos1, neg1));
  EXPECT_FALSE(fx::gt(neg1, pos1));
  EXPECT_TRUE(fx::ge(pos1, neg1));
  EXPECT_FALSE(fx::ge(neg1, pos1));
}

// --------------------------------------------------------------- section 10
TEST(FxShift, SpecExamples) {
  EXPECT_EQ(fx::shl(R(0x00010000), 33), R(0x00020000));
  EXPECT_EQ(fx::shl(R(0x00010000), 33), fx::shl(R(0x00010000), 1));
  EXPECT_EQ(fx::shr(R(0x00030000), 1), R(0x00018000));
  EXPECT_EQ(fx::shr(R(0xFFFFFFFD), 1), R(0xFFFFFFFE));
  EXPECT_EQ(fx::shr(R(0xFFFFFFFF), 1), R(0xFFFFFFFF));
  EXPECT_EQ(fx::shr(R(0x80000000), 31), R(0xFFFFFFFF));
  EXPECT_EQ(fx::shl(R(0x00018000), 2), R(0x00060000));
  EXPECT_EQ(fx::shl(R(0xFFFF0000), 4), R(0xFFF00000));
  EXPECT_EQ(fx::shl(R(0x40000000), 1), R(0x80000000));
  EXPECT_EQ(fx::shl(R(0x00010000), 16), R(0x00000000));
}

TEST(FxShift, AmountUsesLowFiveBitsOnly) { // FX-SHIFT-1
  for (std::uint32_t k : {32u, 64u, 0xFFFFFFE0u}) {
    EXPECT_EQ(fx::shl(R(0x12345678), k), R(0x12345678));
    EXPECT_EQ(fx::shr(R(0x87654321), k), R(0x87654321));
  }
  EXPECT_EQ(fx::shr(R(0x80000000), 0xFFFFFFFFu), R(0xFFFFFFFF)); // k_eff 31
  EXPECT_EQ(fx::shl(R(0x00000001), 0xFFFFFFFFu), R(0x80000000)); // k_eff 31
}

// --------------------------------------------------------------- section 11
TEST(FxCvt, SpecExamples) {
  EXPECT_EQ(fx::fromint(3), R(0x00030000));
  EXPECT_EQ(fx::fromint(-2), R(0xFFFE0000));
  EXPECT_EQ(fx::fromint(32768), R(0x80000000));
  EXPECT_EQ(fx::fromint(65536), R(0x00000000));
  EXPECT_EQ(fx::toint(R(0x00018000)), 1);
  EXPECT_EQ(fx::toint(R(0xFFFE8000)), -2);
  EXPECT_EQ(fx::toint(R(0xFFFFFFFF)), -1);
  EXPECT_EQ(fx::toint(R(0x80000000)), -32768);
  EXPECT_EQ(fx::toint(R(0x7FFFFFFF)), 32767);
}

// --------------------------------------------------------------- section 12
TEST(FxMinMaxClamp, SpecExamples) {
  EXPECT_EQ(fx::min(R(0x00010000), R(0xFFFF0000)), R(0xFFFF0000));
  EXPECT_EQ(fx::max(R(0x00010000), R(0xFFFF0000)), R(0x00010000));
  EXPECT_EQ(fx::max(R(0x80000000), R(0x7FFFFFFF)), R(0x7FFFFFFF));
  EXPECT_EQ(fx::clamp(R(0x00028000), R(0x00000000), R(0x00010000)),
            R(0x00010000));
  EXPECT_EQ(fx::clamp(R(0xFFFF0000), R(0x00000000), R(0x00010000)),
            R(0x00000000));
  EXPECT_EQ(fx::clamp(R(0x00008000), R(0x00000000), R(0x00010000)),
            R(0x00008000));
  EXPECT_EQ(fx::clamp(R(0x00008000), R(0x00020000), R(0x00010000)),
            R(0x00010000)); // lo > hi -> hi
}

// --------------------------------------------------------------- section 13
TEST(FxSqrt, SpecExamples) {
  EXPECT_EQ(fx::sqrt(R(0x00040000)), R(0x00020000));
  EXPECT_EQ(fx::sqrt(R(0x00020000)), R(0x00016A09));
  EXPECT_EQ(fx::sqrt(R(0x00000001)), R(0x00000100));
  EXPECT_EQ(fx::sqrt(R(0x7FFFFFFF)), R(0x00B504F3));
  EXPECT_EQ(fx::sqrt(R(0x00000000)), R(0x00000000)); // FX-SQRT-2
  EXPECT_EQ(fx::sqrt(R(0xFFFF0000)), R(0x00000000)); // FX-SQRT-3
  EXPECT_EQ(fx::sqrt(R(0x80000000)), R(0x00000000)); // FX-SQRT-3
}

TEST(FxRsqrt, SpecExamples) {
  EXPECT_EQ(fx::rsqrt(R(0x00040000)), R(0x00008000));
  EXPECT_EQ(fx::rsqrt(R(0x00010000)), R(0x00010000));
  EXPECT_EQ(fx::rsqrt(R(0x00000001)), R(0x01000000));
  EXPECT_EQ(fx::rsqrt(R(0x00020000)), R(0x0000B504));
  EXPECT_EQ(fx::rsqrt(R(0x7FFFFFFF)), R(0x0000016A));
  EXPECT_EQ(fx::rsqrt(R(0x00000000)), R(0x7FFFFFFF)); // FX-RSQRT-2
  EXPECT_EQ(fx::rsqrt(R(0xFFFF0000)), R(0x7FFFFFFF)); // FX-RSQRT-3
  EXPECT_EQ(fx::rsqrt(R(0x80000000)), R(0x7FFFFFFF)); // FX-RSQRT-3
}

// FX-SQRT-4 defining inequalities, computed independently of the library's
// algorithm. 128-bit products are formed from 32-bit halves (no extensions).
struct U128 {
  std::uint64_t hi, lo;
};
U128 mul64(std::uint64_t x, std::uint64_t y) {
  const std::uint64_t xl = x & 0xFFFFFFFFu, xh = x >> 32;
  const std::uint64_t yl = y & 0xFFFFFFFFu, yh = y >> 32;
  const std::uint64_t ll = xl * yl, lh = xl * yh, hl = xh * yl, hh = xh * yh;
  const std::uint64_t mid =
      (ll >> 32) + (lh & 0xFFFFFFFFu) + (hl & 0xFFFFFFFFu);
  return U128{hh + (lh >> 32) + (hl >> 32) + (mid >> 32),
              (mid << 32) | (ll & 0xFFFFFFFFu)};
}
bool le128(U128 a, U128 b) {
  return a.hi < b.hi || (a.hi == b.hi && a.lo <= b.lo);
}
constexpr U128 kTwo48{0, std::uint64_t{1} << 48};

void check_sqrt(raw a) {
  const raw s = fx::sqrt(a);
  if (a <= 0) {
    ASSERT_EQ(s, 0) << "a=" << a;
    return;
  }
  ASSERT_GE(s, 0);
  const std::uint64_t rr = static_cast<std::uint64_t>(a) * 65536u;
  const std::uint64_t su = static_cast<std::uint64_t>(s);
  ASSERT_LE(su * su, rr) << "a=" << a;
  ASSERT_LT(rr, (su + 1) * (su + 1)) << "a=" << a;
  ASSERT_LE(s, R(0x00B504F3));
}

void check_rsqrt(raw a) {
  const raw r = fx::rsqrt(a);
  if (a <= 0) {
    ASSERT_EQ(r, R(0x7FFFFFFF)) << "a=" << a;
    return;
  }
  ASSERT_GE(r, 0);
  ASSERT_LE(r, R(0x01000000));
  const std::uint64_t ru = static_cast<std::uint64_t>(r);
  const std::uint64_t au = static_cast<std::uint64_t>(a);
  ASSERT_TRUE(le128(mul64(ru * ru, au), kTwo48)) << "a=" << a;
  const U128 next = mul64((ru + 1) * (ru + 1), au);
  ASSERT_FALSE(le128(next, kTwo48)) << "a=" << a; // 2^48 < (r+1)^2 * a
}

TEST(FxSqrt4, Edges) {
  std::vector<raw> edges = {0,
                            1,
                            2,
                            3,
                            4,
                            5,
                            0x7FFFFFFE,
                            0x7FFFFFFF,
                            R(0x80000000),
                            R(0x80000001),
                            -1,
                            -65536};
  // Around perfect squares of a*2^16 and around a where 2^48/a is a square.
  for (std::int64_t s = 1; s < 0x00B504F3; s = s * 3 / 2 + 1) {
    const std::int64_t a0 = (s * s) >> 16;
    for (std::int64_t d = -2; d <= 2; ++d) {
      if (a0 + d > 0 && a0 + d <= 0x7FFFFFFF) {
        edges.push_back(static_cast<raw>(a0 + d));
      }
    }
  }
  for (std::int64_t r = 1; r <= (1 << 24); r = r * 3 / 2 + 1) {
    const std::int64_t a0 = (std::int64_t{1} << 48) / (r * r);
    for (std::int64_t d = -2; d <= 2; ++d) {
      if (a0 + d > 0 && a0 + d <= 0x7FFFFFFF) {
        edges.push_back(static_cast<raw>(a0 + d));
      }
    }
  }
  for (int k = 0; k < 31; ++k) {
    const std::int64_t p = std::int64_t{1} << k;
    edges.push_back(static_cast<raw>(p));
    edges.push_back(static_cast<raw>(p - 1 > 0 ? p - 1 : 1));
    edges.push_back(static_cast<raw>(p + 1));
  }
  for (raw a : edges) {
    check_sqrt(a);
    check_rsqrt(a);
  }
}

TEST(FxSqrt4, ExhaustiveSmall) {
  for (raw a = -70000; a <= 1 << 20; ++a) {
    check_sqrt(a);
    check_rsqrt(a);
  }
}

TEST(FxSqrt4, RandomSample) {
  // mt19937_64's raw output sequence is fully specified by the standard,
  // so the sample is identical on every platform.
  std::mt19937_64 rng(0x5153'5154'0001ULL);
  for (int n = 0; n < 16'000'000; ++n) {
    const raw a = static_cast<raw>(static_cast<std::uint32_t>(rng()));
    check_sqrt(a);
    check_rsqrt(a);
  }
}

// Random cross-checks of the rounding rules by a second, independent formula.
TEST(FxRandom, FloorTruncAndWrap) {
  std::mt19937_64 rng(0x5153'5154'0002ULL);
  for (int n = 0; n < 2'000'000; ++n) {
    const std::uint64_t bits = rng();
    const raw a = static_cast<raw>(static_cast<std::uint32_t>(bits));
    const raw b = static_cast<raw>(static_cast<std::uint32_t>(bits >> 32));
    // FX-MUL-1: floor by truncating division plus correction.
    const std::int64_t p = std::int64_t{a} * b;
    std::int64_t q = p / 65536;
    if (q * 65536 > p) {
      --q;
    }
    const std::uint32_t low =
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(q) & 0xFFFFFFFFu);
    EXPECT_EQ(static_cast<std::uint32_t>(fx::mul(a, b)), low);
    // FX-SHR-1 / FX-CVT-2: floor.
    const unsigned k = static_cast<unsigned>(bits >> 59); // 0..31
    std::int64_t f = std::int64_t{a} / (std::int64_t{1} << k);
    if (f * (std::int64_t{1} << k) > a) {
      --f;
    }
    EXPECT_EQ(fx::shr(a, k), f);
    std::int64_t ti = std::int64_t{a} / 65536;
    if (ti * 65536 > a) {
      --ti;
    }
    EXPECT_EQ(fx::toint(a), ti);
    // FX-ADD-1 / FX-SUB-1 wrap: low 32 bits of the exact result.
    EXPECT_EQ(static_cast<std::uint32_t>(fx::add(a, b)),
              static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
    EXPECT_EQ(static_cast<std::uint32_t>(fx::sub(a, b)),
              static_cast<std::uint32_t>(a) - static_cast<std::uint32_t>(b));
    // FX-DIV-1: trunc, checked by |T*b| <= |D| < |(T+-1)*b| bracketing.
    if (b != 0) {
      const std::int64_t D = std::int64_t{a} * 65536;
      const std::int64_t T = fx::exact::div(a, b);
      const std::int64_t rem = D - T * b;
      EXPECT_TRUE(rem == 0 || (rem > 0) == (D > 0));
      EXPECT_LT(rem < 0 ? -rem : rem, b < 0 ? -std::int64_t{b} : b);
      EXPECT_EQ(fx::div(a, b), fx::wrap32(T));
    }
  }
}

// ------------------------------------------------- FX-APP-3/5/6 detection
template <class F> fx::FxEvent expect_event(F f) {
  try {
    f();
  } catch (const fx::FxEvent &e) {
    return e;
  }
  ADD_FAILURE() << "expected FxEvent";
  return fx::FxEvent(fx::EventKind::Overflow, "none", 0, 0, 0, 0, -1, -1);
}

TEST(FxChecked, OverflowEventsReportOpAndOperands) {
  fx::Checked c;
  c.set_pixel(7, 3);
  auto e = expect_event([&] { c.mul(R(0x00C80000), R(0x00C80000)); });
  EXPECT_EQ(e.kind, fx::EventKind::Overflow);
  EXPECT_EQ(e.op, "fxmul");
  EXPECT_EQ(e.a, 0x00C80000);
  EXPECT_EQ(e.b, 0x00C80000);
  EXPECT_EQ(e.exact_result, 2621440000LL);
  EXPECT_EQ(e.pixel_i, 7);
  EXPECT_EQ(e.pixel_j, 3);
  EXPECT_NE(std::string(e.what()).find("i=7, j=3"), std::string::npos);

  EXPECT_EQ(expect_event([&] { c.add(R(0x7FFFFFFF), 1); }).op, "fxadd");
  EXPECT_EQ(expect_event([&] { c.sub(R(0x80000000), 1); }).op, "fxsub");
  EXPECT_EQ(expect_event([&] { c.neg(R(0x80000000)); }).op, "fxneg");
  EXPECT_EQ(expect_event([&] { c.abs(R(0x80000000)); }).op, "fxabs");
  EXPECT_EQ(expect_event([&] { c.shl(R(0x40000000), 1); }).op, "fxshl");
  EXPECT_EQ(expect_event([&] { c.fromint(32768); }).op, "fxfromint");
  EXPECT_EQ(expect_event([&] { c.fromint(-32769); }).op, "fxfromint");
}

TEST(FxChecked, NoEventAtTheRangeLimits) {
  fx::Checked c;
  EXPECT_EQ(c.add(R(0x7FFFFFFE), 1), R(0x7FFFFFFF));
  EXPECT_EQ(c.sub(R(0x80000001), 1), R(0x80000000));
  EXPECT_EQ(c.neg(R(0x80000001)), R(0x7FFFFFFF));
  EXPECT_EQ(c.abs(R(0x80000001)), R(0x7FFFFFFF));
  EXPECT_EQ(c.mul(R(0x80000000), R(0x00010000)), R(0x80000000));
  EXPECT_EQ(c.shl(R(0xC0000000), 1), R(0x80000000));
  EXPECT_EQ(c.fromint(-32768), R(0x80000000));
  EXPECT_EQ(c.fromint(32767), R(0x7FFF0000));
  EXPECT_EQ(c.shl(R(0x00010000), 33), R(0x00020000)); // k_eff = 1
  // fxdiv is excluded from FX-APP-3 (it wraps silently).
  EXPECT_EQ(c.div(R(0x80000000), R(0xFFFFFFFF)), 0);
  EXPECT_EQ(c.sqrt(0), 0);
}

TEST(FxChecked, RootEvents) {
  fx::Checked c;
  c.set_pixel(1, 2);
  auto e = expect_event([&] { c.sqrt(-1); });
  EXPECT_EQ(e.kind, fx::EventKind::NegativeRoot);
  EXPECT_EQ(e.op, "fxsqrt");
  EXPECT_EQ(e.a, -1);
  e = expect_event([&] { c.rsqrt(R(0x80000000)); });
  EXPECT_EQ(e.kind, fx::EventKind::NegativeRoot);
  EXPECT_EQ(e.op, "fxrsqrt");
  e = expect_event([&] { c.rsqrt(0); });
  EXPECT_EQ(e.kind, fx::EventKind::RsqrtZero); // FX-APP-6
  EXPECT_EQ(e.op, "fxrsqrt");
  EXPECT_EQ(e.pixel_i, 1);
  EXPECT_EQ(e.pixel_j, 2);
}

} // namespace
