// Q16.16 operations executed by the GPU custom instructions (gpu_isa.md
// ISA-CUST-3..7), exactly per docs/spec/fixed_point.md.
//
// Derived from model/analytic/fx.hpp with the FX-APP event detection removed:
// the GPU instructions never fault or set a flag (ISA-CUST-7, FX-FLAG-1);
// FX-APP events are a property of the host reference renderer only.
//
// C++20 is required: it defines >> on negative signed integers as arithmetic
// (floor division by 2^k) and narrowing integer conversion as modular (wrap32).
// Exact intermediates are computed in 64 bits, where they fit (|a*b| <= 2^62).
#pragma once

#include <cstdint>

#if __cplusplus < 202002L
#error "fxops.hpp requires C++20"
#endif

namespace tinysimt::fx {

static_assert((std::int64_t{-3} >> 1) == -2, "arithmetic right shift");
static_assert(static_cast<std::int32_t>(std::int64_t{1} << 31) == INT32_MIN,
              "modular narrowing");

// floor(sqrt(x)) for any uint64 x, bit-by-bit, exact.
inline std::uint64_t isqrt_u64(std::uint64_t x) {
  std::uint64_t res = 0;
  std::uint64_t bit = std::uint64_t{1} << 62;
  while (bit > x)
    bit >>= 2;
  while (bit != 0) {
    if (x >= res + bit) {
      x -= res + bit;
      res = (res >> 1) + bit;
    } else {
      res >>= 1;
    }
    bit >>= 2;
  }
  return res;
}

// FX-MUL-1 / FX-MUL-2: wrap32(floor(a*b / 2^16)) = bits [47:16] of the product.
inline std::uint32_t fxmul(std::uint32_t a, std::uint32_t b) {
  std::int64_t p = std::int64_t{static_cast<std::int32_t>(a)} *
                   std::int64_t{static_cast<std::int32_t>(b)};
  return static_cast<std::uint32_t>(p >> 16);
}

// FX-SQRT-1..3: floor(sqrt(a * 2^16)) for a >= 0; 0 for a <= 0.
inline std::uint32_t fxsqrt(std::uint32_t a) {
  auto s = static_cast<std::int32_t>(a);
  if (s <= 0)
    return 0;
  return static_cast<std::uint32_t>(
      isqrt_u64(static_cast<std::uint64_t>(s) << 16));
}

// FX-RSQRT-1..3: largest r with r^2 * a <= 2^48 for a > 0; 0x7FFFFFFF for
// a <= 0. r^2 * a <= 2^48 <=> r^2 <= floor(2^48 / a) (r^2 is an integer).
inline std::uint32_t fxrsqrt(std::uint32_t a) {
  auto s = static_cast<std::int32_t>(a);
  if (s <= 0)
    return 0x7FFFFFFFu;
  std::uint64_t q = (std::uint64_t{1} << 48) / static_cast<std::uint64_t>(s);
  return static_cast<std::uint32_t>(isqrt_u64(q));
}

// FX-MIN-1 / FX-MAX-1 (signed comparison, FX-CMP-1).
inline std::uint32_t fxmin(std::uint32_t a, std::uint32_t b) {
  return static_cast<std::int32_t>(a) <= static_cast<std::int32_t>(b) ? a : b;
}
inline std::uint32_t fxmax(std::uint32_t a, std::uint32_t b) {
  return static_cast<std::int32_t>(a) >= static_cast<std::int32_t>(b) ? a : b;
}

} // namespace tinysimt::fx
