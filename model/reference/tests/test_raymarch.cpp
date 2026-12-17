// Tests for the ray marcher (docs/spec/raymarch_app.md).
#include <stdexcept>

#include <gtest/gtest.h>

#include "raymarch.hpp"
#include "sha256.hpp"

namespace {

using fx::raw;
constexpr raw R(std::uint32_t bits) { return static_cast<raw>(bits); }

// RM-CAM-2 example table (RM_DV).
TEST(RmCam, SpecUExamples) {
  fx::Checked c;
  EXPECT_EQ(fx::fromint(2 * 0 + 1 - 32), R(0xFFE10000));
  EXPECT_EQ(screen_u(0, rm::kRmDv, c), R(0xFFFF0800));
  EXPECT_EQ(screen_u(0, rm::kRmDv, c), -63488);
  EXPECT_EQ(fx::fromint(2 * 15 + 1 - 32), R(0xFFFF0000));
  EXPECT_EQ(screen_u(15, rm::kRmDv, c), R(0xFFFFF800));
  EXPECT_EQ(screen_u(15, rm::kRmDv, c), -2048);
  EXPECT_EQ(fx::fromint(2 * 31 + 1 - 32), R(0x001F0000));
  EXPECT_EQ(screen_u(31, rm::kRmDv, c), R(0x0000F800));
  EXPECT_EQ(screen_u(31, rm::kRmDv, c), 63488);
}

TEST(RmCam, VIsMirroredU) {
  fx::Checked c;
  for (const rm::ImageConfig &cfg : {rm::kRmDv, rm::kRmBench}) {
    for (int k = 0; k < cfg.w; ++k) {
      // v(j) = u(W-1-j): H - 2j - 1 = 2(W-1-j) + 1 - W.
      EXPECT_EQ(screen_v(k, cfg, c), screen_u(cfg.w - 1 - k, cfg, c));
      // Notes under RM-CAM-2: u is exact (2i+1-W)*2^16/W.
      EXPECT_EQ(static_cast<std::int64_t>(screen_u(k, cfg, c)) * cfg.w,
                static_cast<std::int64_t>(2 * k + 1 - cfg.w) * 65536);
    }
  }
}

TEST(RmCam, DzEqualsInv) { // informative note under RM-CAM-4
  fx::Checked c;
  for (const rm::ImageConfig &cfg : {rm::kRmDv, rm::kRmBench}) {
    for (int j = 0; j < cfg.w; ++j) {
      for (int i = 0; i < cfg.w; ++i) {
        const raw u = screen_u(i, cfg, c), v = screen_v(j, cfg, c);
        const raw len2 =
            fx::add(fx::add(fx::mul(u, u), fx::mul(v, v)), 0x00010000);
        const rm::Vec3 d = rm::ray_dir(i, j, cfg, c);
        EXPECT_EQ(d.z, fx::rsqrt(len2));
        EXPECT_GT(d.z, 0);
        EXPECT_LE(d.z, 0x00010000);
      }
    }
  }
}

TEST(RmImg, OnlyPermittedSizes) { // RM-IMG-4
  EXPECT_EQ(rm::config_for_width(32).log2w, 5);
  EXPECT_EQ(rm::config_for_width(128).log2w, 7);
  for (int w : {0, 1, 16, 64, 256, 33}) {
    EXPECT_THROW(rm::config_for_width(w), std::invalid_argument) << w;
  }
}

TEST(RmShade, Words) { // RM-SHADE-1/2
  EXPECT_EQ(rm::shade_word(rm::Outcome::Hit, 0), 255u);
  EXPECT_EQ(rm::shade_word(rm::Outcome::Hit, 63), 3u);
  EXPECT_EQ(rm::shade_word(rm::Outcome::Miss, -1), 0u);
  EXPECT_EQ(rm::shade_word(rm::Outcome::Exhausted, -1), 0u);
}

class RmRender : public ::testing::TestWithParam<int> {};

// RM-BND-1: no FX-APP-3/5/6 event for any pixel (render_fixed would throw).
TEST_P(RmRender, NoFxAppEvents) {
  const rm::ImageConfig cfg = rm::config_for_width(GetParam());
  EXPECT_NO_THROW(rm::render_fixed(cfg));
}

// Determinism: two renders give identical bytes.
TEST_P(RmRender, Deterministic) {
  const rm::ImageConfig cfg = rm::config_for_width(GetParam());
  const auto b0 = rm::framebuffer_bytes(rm::render_fixed(cfg));
  const auto b1 = rm::framebuffer_bytes(rm::render_fixed(cfg));
  EXPECT_EQ(b0, b1);
  EXPECT_EQ(sha::sha256(b0), sha::sha256(b1));
}

// RM-FB-1/2, RM-HASH-1: size, bits [31:8] zero, little-endian, gray value.
TEST_P(RmRender, FramebufferFormat) {
  const rm::ImageConfig cfg = rm::config_for_width(GetParam());
  const auto px = rm::render_fixed(cfg);
  const auto bytes = rm::framebuffer_bytes(px);
  ASSERT_EQ(px.size(), static_cast<std::size_t>(cfg.w * cfg.w));
  ASSERT_EQ(bytes.size(), static_cast<std::size_t>(cfg.w * cfg.w * 4));
  for (std::size_t k = 0; k < px.size(); ++k) {
    EXPECT_EQ(px[k].word & 0xFFFFFF00u, 0u) << k;
    EXPECT_EQ(bytes[4 * k], px[k].word & 0xFFu) << k; // bits [7:0] first
    EXPECT_EQ(bytes[4 * k + 1], 0u) << k;
    EXPECT_EQ(bytes[4 * k + 2], 0u) << k;
    EXPECT_EQ(bytes[4 * k + 3], 0u) << k;
    if (px[k].outcome == rm::Outcome::Hit) {
      ASSERT_GE(px[k].step, 0);
      ASSERT_LT(px[k].step, rm::kMaxSteps);
      EXPECT_EQ(px[k].word, static_cast<std::uint32_t>(255 - 4 * px[k].step));
    } else {
      EXPECT_EQ(px[k].word, 0u);
    }
  }
  // Row-major (RM-FB-1): pixel (i, j) at index j*W + i equals march_fixed.
  fx::Checked c;
  for (int j : {0, cfg.w / 2, cfg.w - 1}) {
    for (int i : {0, 3, cfg.w - 1}) {
      const rm::PixelResult r = rm::march_fixed(i, j, cfg, c);
      const auto &p = px[static_cast<std::size_t>(j * cfg.w + i)];
      EXPECT_EQ(r.word, p.word);
      EXPECT_EQ(r.outcome, p.outcome);
    }
  }
}

INSTANTIATE_TEST_SUITE_P(Sizes, RmRender, ::testing::Values(32, 128));

} // namespace
