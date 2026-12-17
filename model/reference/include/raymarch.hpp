// Ray marcher per docs/spec/raymarch_app.md.
//
// render_fixed: the normative Q16.16 renderer (RM-ROLE-2), with FX-APP-2/5/6
//   event detection (throws fx::FxEvent on the first event).
// render_float: the non-normative IEEE double renderer (RM-ROLE-3). Never a
//   golden source and never compared bit-for-bit.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "fx.hpp"

namespace rm {

// RM-IMG-2 / RM-IMG-4: the only permitted sizes.
struct ImageConfig {
  const char *name;
  int w; // W = H
  int log2w;
};
inline constexpr ImageConfig kRmDv{"RM_DV", 32, 5};
inline constexpr ImageConfig kRmBench{"RM_BENCH", 128, 7};

// Returns kRmDv or kRmBench for w = 32 or 128; throws std::invalid_argument
// for any other size (RM-IMG-4).
ImageConfig config_for_width(int w);

enum class Outcome { Hit, Miss, Exhausted };
const char *outcome_name(Outcome o) noexcept;

struct PixelResult {
  Outcome outcome;
  int step;           // HIT step s (0..63); -1 for MISS/EXHAUSTED
  std::uint32_t word; // RM-FB-2 framebuffer word
};

// RM-MARCH-1 constants (raw Q16.16).
inline constexpr int kMaxSteps = 64;
inline constexpr fx::raw kEps = 0x00000040;  /* 2^-10 */
inline constexpr fx::raw kTmax = 0x00140000; /* 20.0 */

// --- Fixed point (normative) ---

// RM-CAM-2.
fx::raw screen_u(int i, const ImageConfig &cfg, const fx::Checked &c);
fx::raw screen_v(int j, const ImageConfig &cfg, const fx::Checked &c);

struct Vec3 {
  fx::raw x, y, z;
};
// RM-CAM-3/4.
Vec3 ray_dir(int i, int j, const ImageConfig &cfg, const fx::Checked &c);
// RM-SCN-1..4.
fx::raw scene(const Vec3 &p, const fx::Checked &c);
// RM-MARCH-2/3 + RM-SHADE-1/2 for one pixel.
PixelResult march_fixed(int i, int j, const ImageConfig &cfg,
                        const fx::Checked &c);

// Whole image, row-major (index j*W + i, RM-FB-1). Throws fx::FxEvent on the
// first FX-APP-3/5/6 event (pixels are processed in row-major order).
std::vector<PixelResult> render_fixed(const ImageConfig &cfg);

// --- Float (non-normative, RM-ROLE-3) ---
std::vector<PixelResult> render_float(const ImageConfig &cfg);

// --- Framebuffer ---

// RM-SHADE-1/2 -> RM-FB-2 word.
std::uint32_t shade_word(Outcome o, int step);

// RM-HASH-1 byte stream: words in order, each little-endian.
std::vector<std::uint8_t>
framebuffer_bytes(const std::vector<PixelResult> &pixels);

} // namespace rm
