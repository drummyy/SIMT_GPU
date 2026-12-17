// fx library vs. the worked examples of docs/spec/fixed_point.md (for the
// operations the ray marcher uses), plus FX-APP-3/5/6 event detection and the
// FX-SQRT-4 defining inequalities on many inputs.
#include <cstdint>
#include <random>

#include <gtest/gtest.h>

#include "fx.hpp"

using fx::raw;

namespace {
raw R(std::uint32_t bits) { return static_cast<raw>(bits); }
} // namespace

// Section 5 examples.
TEST(FxAdd, SpecExamples) {
  EXPECT_EQ(fx::fxadd(R(0x00018000), R(0x00028000)), R(0x00040000));
  EXPECT_EQ(fx::fxadd(R(0x00010000), R(0xFFFE0000)), R(0xFFFF0000));
  EXPECT_EQ(fx::fxsub(R(0x00010000), R(0x00028000)), R(0xFFFE8000));
  fx::DetectionOff off;
  EXPECT_EQ(fx::fxadd(R(0x7FFFFFFF), R(0x00000001)), R(0x80000000));
  EXPECT_EQ(fx::fxsub(R(0x80000000), R(0x00000001)), R(0x7FFFFFFF));
}

TEST(FxAdd, OverflowIsAppEvent) {
  EXPECT_THROW(fx::fxadd(R(0x7FFFFFFF), R(0x00000001)), fx::FxAppError);
  EXPECT_THROW(fx::fxsub(R(0x80000000), R(0x00000001)), fx::FxAppError);
}

// Section 6 examples (fxabs).
TEST(FxAbs, SpecExamples) {
  EXPECT_EQ(fx::fxabs(R(0xFFFF0000)), R(0x00010000));
  {
    fx::DetectionOff off;
    EXPECT_EQ(fx::fxabs(R(0x80000000)), R(0x80000000)); // FX-ABS-2
  }
  EXPECT_THROW(fx::fxabs(R(0x80000000)), fx::FxAppError); // FX-APP-3
}

// Section 7 examples.
TEST(FxMul, SpecExamples) {
  EXPECT_EQ(fx::fxmul(R(0x00018000), R(0x00020000)), R(0x00030000));
  EXPECT_EQ(fx::fxmul(R(0xFFFFFFFF), R(0x00008000)), R(0xFFFFFFFF));
  EXPECT_EQ(fx::fxmul(R(0xFFFF8000), R(0x00000003)), R(0xFFFFFFFE));
  fx::DetectionOff off;
  EXPECT_EQ(fx::fxmul(R(0x00C80000), R(0x00C80000)), R(0x9C400000));
  EXPECT_EQ(fx::fxmul(R(0x80000000), R(0xFFFF0000)), R(0x80000000));
  EXPECT_EQ(fx::fxmul(R(0x01000000), R(0x01000000)), R(0x00000000));
}

TEST(FxMul, OverflowIsAppEvent) {
  EXPECT_THROW(fx::fxmul(R(0x00C80000), R(0x00C80000)), fx::FxAppError);
  EXPECT_THROW(fx::fxmul(R(0x80000000), R(0xFFFF0000)), fx::FxAppError);
  EXPECT_THROW(fx::fxmul(R(0x01000000), R(0x01000000)), fx::FxAppError);
}

// Section 9 examples (the comparisons the ray marcher uses).
TEST(FxCmp, SpecExamples) {
  EXPECT_TRUE(fx::fxlt(R(0xFFFF0000), R(0x00010000)));
  EXPECT_TRUE(fx::fxlt(R(0x80000000), R(0x7FFFFFFF)));
  EXPECT_FALSE(fx::fxgt(R(0xFFFFFFFF), R(0x00000000)));
}

// Section 10 examples (fxshr).
TEST(FxShr, SpecExamples) {
  EXPECT_EQ(fx::fxshr(R(0x00030000), 1), R(0x00018000));
  EXPECT_EQ(fx::fxshr(R(0xFFFFFFFD), 1), R(0xFFFFFFFE));
  EXPECT_EQ(fx::fxshr(R(0xFFFFFFFF), 1), R(0xFFFFFFFF));
  EXPECT_EQ(fx::fxshr(R(0x80000000), 31), R(0xFFFFFFFF));
  // FX-SHIFT-1: only the low 5 bits of k are used.
  EXPECT_EQ(fx::fxshr(R(0x00030000), 33), R(0x00018000));
}

// Section 11 examples (fxfromint).
TEST(FxFromInt, SpecExamples) {
  EXPECT_EQ(fx::fxfromint(3), R(0x00030000));
  EXPECT_EQ(fx::fxfromint(-2), R(0xFFFE0000));
  {
    fx::DetectionOff off;
    EXPECT_EQ(fx::fxfromint(32768), R(0x80000000));
    EXPECT_EQ(fx::fxfromint(65536), R(0x00000000));
  }
  EXPECT_THROW(fx::fxfromint(32768), fx::FxAppError);
  EXPECT_THROW(fx::fxfromint(65536), fx::FxAppError);
  EXPECT_EQ(fx::fxfromint(-32768), R(0x80000000)); // in range, no event
}

// Section 12 examples (fxmin/fxmax).
TEST(FxMinMax, SpecExamples) {
  EXPECT_EQ(fx::fxmin(R(0x00010000), R(0xFFFF0000)), R(0xFFFF0000));
  EXPECT_EQ(fx::fxmax(R(0x00010000), R(0xFFFF0000)), R(0x00010000));
  EXPECT_EQ(fx::fxmax(R(0x80000000), R(0x7FFFFFFF)), R(0x7FFFFFFF));
}

// Section 13 examples.
TEST(FxSqrt, SpecExamples) {
  EXPECT_EQ(fx::fxsqrt(R(0x00040000)), R(0x00020000));
  EXPECT_EQ(fx::fxsqrt(R(0x00020000)), R(0x00016A09));
  EXPECT_EQ(fx::fxsqrt(R(0x00000001)), R(0x00000100));
  EXPECT_EQ(fx::fxsqrt(R(0x7FFFFFFF)), R(0x00B504F3));
  EXPECT_EQ(fx::fxsqrt(R(0x00000000)), R(0x00000000)); // FX-SQRT-2, no event
  {
    fx::DetectionOff off;
    EXPECT_EQ(fx::fxsqrt(R(0xFFFF0000)), R(0x00000000)); // FX-SQRT-3
  }
  try {
    fx::fxsqrt(R(0xFFFF0000));
    FAIL() << "expected FX-APP-5 event";
  } catch (const fx::FxAppError &e) {
    EXPECT_EQ(e.kind(), fx::EventKind::kNegativeRoot);
  }
}

TEST(FxRsqrt, SpecExamples) {
  EXPECT_EQ(fx::fxrsqrt(R(0x00040000)), R(0x00008000));
  EXPECT_EQ(fx::fxrsqrt(R(0x00010000)), R(0x00010000));
  EXPECT_EQ(fx::fxrsqrt(R(0x00000001)), R(0x01000000));
  EXPECT_EQ(fx::fxrsqrt(R(0x00020000)), R(0x0000B504));
  EXPECT_EQ(fx::fxrsqrt(R(0x7FFFFFFF)), R(0x0000016A));
  {
    fx::DetectionOff off;
    EXPECT_EQ(fx::fxrsqrt(R(0x00000000)), R(0x7FFFFFFF)); // FX-RSQRT-2
    EXPECT_EQ(fx::fxrsqrt(R(0xFFFF0000)), R(0x7FFFFFFF)); // FX-RSQRT-3
  }
  try {
    fx::fxrsqrt(R(0x00000000));
    FAIL() << "expected FX-APP-6 event";
  } catch (const fx::FxAppError &e) {
    EXPECT_EQ(e.kind(), fx::EventKind::kRsqrtZero);
  }
  try {
    fx::fxrsqrt(R(0xFFFF0000));
    FAIL() << "expected FX-APP-5 event";
  } catch (const fx::FxAppError &e) {
    EXPECT_EQ(e.kind(), fx::EventKind::kNegativeRoot);
  }
}

// FX-SQRT-4 defining inequalities, on edge values and random inputs.
TEST(FxRoots, DefiningInequalities) {
  using i128 = __int128;
  std::mt19937 rng(12345);
  std::uniform_int_distribution<std::uint32_t> dist(1u, 0x7FFFFFFFu);
  std::vector<raw> in = {1,       2,       3,          4,         0xFFFF,
                         0x10000, 0x10001, 0x7FFFFFFE, 0x7FFFFFFF};
  for (int k = 0; k < 200000; ++k)
    in.push_back(static_cast<raw>(dist(rng)));
  for (raw a : in) {
    const i128 s = fx::fxsqrt(a);
    const i128 rv = static_cast<i128>(a) << 16;
    ASSERT_TRUE(s * s <= rv && rv < (s + 1) * (s + 1)) << a;
    const i128 r = fx::fxrsqrt(a);
    const i128 two48 = static_cast<i128>(1) << 48;
    ASSERT_TRUE(r * r * a <= two48 && two48 < (r + 1) * (r + 1) * a) << a;
  }
}

// Error report carries the pixel, operation and operands (FX-APP-2 style).
TEST(FxEvents, ReportContainsPixelOpAndOperands) {
  fx::g_pixel = fx::PixelCtx{7, 9};
  try {
    fx::fxmul(R(0x01000000), R(0x01000000));
    FAIL();
  } catch (const fx::FxAppError &e) {
    const std::string m = e.what();
    EXPECT_NE(m.find("(7, 9)"), std::string::npos) << m;
    EXPECT_NE(m.find("fxmul(0x01000000, 0x01000000)"), std::string::npos) << m;
  }
}

// raymarch_app.md RM-CAM-2 examples of u for RM_DV.
TEST(FxRaymarchSpec, UExamplesW32) {
  auto u = [](int i) { return fx::fxshr(fx::fxfromint(2 * i + 1 - 32), 5); };
  EXPECT_EQ(u(0), R(0xFFFF0800));
  EXPECT_EQ(u(15), R(0xFFFFF800));
  EXPECT_EQ(u(31), R(0x0000F800));
}
