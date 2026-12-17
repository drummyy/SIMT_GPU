// Invariants of the per-pixel counter. No per-pixel expected values are used
// (the model is not a golden source and holds no golden data).
#include <stdexcept>

#include <gtest/gtest.h>

#include "fx.hpp"
#include "raymarch_count.hpp"

namespace {
void check_size(int log2w) {
  const int w = 1 << log2w;
  std::vector<rm::PixelResult> px;
  // No FX-APP-3/5/6 event for any pixel (RM-BND-1).
  ASSERT_NO_THROW(px = rm::count_image(log2w));
  ASSERT_EQ(px.size(), static_cast<std::size_t>(w * w));
  for (const auto &p : px) {
    // Every pixel terminates with 1..64 iterations.
    ASSERT_GE(p.iterations, 1);
    ASSERT_LE(p.iterations, 64);
    if (p.outcome == rm::Outcome::kExhausted) {
      ASSERT_EQ(p.iterations, 64);
    }
  }
}
} // namespace

TEST(RaymarchCount, RmDvInvariants) { check_size(5); }
TEST(RaymarchCount, RmBenchInvariants) { check_size(7); }

TEST(RaymarchCount, OnlyPermittedSizes) {
  EXPECT_THROW(rm::count_pixel(0, 0, 6), std::invalid_argument);
  EXPECT_THROW(rm::count_pixel(0, 0, 8), std::invalid_argument);
}

TEST(RaymarchCount, Deterministic) {
  const auto a = rm::count_image(5);
  const auto b = rm::count_image(5);
  ASSERT_EQ(a.size(), b.size());
  for (std::size_t k = 0; k < a.size(); ++k) {
    EXPECT_EQ(a[k].iterations, b[k].iterations);
    EXPECT_EQ(a[k].outcome, b[k].outcome);
  }
}

// Left-right symmetry is NOT expected (the box at x = -2 breaks it), so it is
// not tested. Detection must be on by default for the counter.
TEST(RaymarchCount, DetectionOnByDefault) { EXPECT_TRUE(fx::g_detect); }
