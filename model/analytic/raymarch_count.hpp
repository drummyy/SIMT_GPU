// Per-pixel march-loop iteration counter (docs/spec/raymarch_app.md).
//
// NON-NORMATIVE. Computes only the number of march-loop iterations and the
// outcome class per pixel. It computes no gray values, shading, images or
// hashes, and writes nothing to disk. Never a golden source.
#pragma once

#include <cstdint>
#include <vector>

namespace rm {

enum class Outcome : std::uint8_t { kHit, kMiss, kExhausted };

struct PixelResult {
  int iterations; // HIT/MISS at step s -> s + 1; EXHAUSTED -> 64
  Outcome outcome;
};

// RM-IMG-2 / RM-IMG-4: only W = 32 (log2W = 5) and W = 128 (log2W = 7).
// Throws std::invalid_argument for any other log2W.
PixelResult count_pixel(int i, int j, int log2w);

// Row-major (index j*W + i), in memory only. Throws fx::FxAppError on the
// first FX-APP-3/5/6 event.
std::vector<PixelResult> count_image(int log2w);

} // namespace rm
