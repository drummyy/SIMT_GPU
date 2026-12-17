// Q16.16 fixed-point operations for the analytic model.
//
// Implements docs/spec/fixed_point.md for the operations the ray marcher uses
// (raymarch_app.md): fxadd, fxsub, fxmul, fxabs, fxmin, fxmax, fxshr,
// fxfromint, fxsqrt, fxrsqrt, fxlt, fxgt.
//
// NON-NORMATIVE. This is a fourth implementation used only by the analytic
// performance model. It is never a golden source (ADR 0002, Consequences).
//
// Implementer notes (fixed_point.md section 7 note):
// - Requires C++20. C++20 defines `>>` on negative signed integers as an
//   arithmetic shift (= floor division by 2^k) and defines narrowing integer
//   conversion as modular (= wrap32). Both are relied on below and checked by
//   static_asserts.
// - Exact intermediate results are computed in int64_t, where every one of
//   them fits (|a*b| <= 2^62, |a+b| <= 2^32, |n*2^16| <= 2^47), so no signed
//   overflow (UB) occurs.
// - Every op that can overflow (FX-APP-3), and sqrt/rsqrt with a negative
//   input (FX-APP-5) or rsqrt(0) (FX-APP-6), raises FxAppError carrying the
//   current pixel, the operation and its operands (FX-APP-2 style reporting).
//   The returned value is still the spec value; the event is the abort.
#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

#if __cplusplus < 202002L
#error "fx.hpp requires C++20 (defined arithmetic >> and modular narrowing)"
#endif

namespace fx {

using raw = std::int32_t;

static_assert((std::int64_t{-3} >> 1) == -2, "arithmetic right shift");
static_assert(static_cast<std::int32_t>(std::int64_t{1} << 31) == INT32_MIN,
              "modular narrowing");

enum class EventKind { kOverflow, kNegativeRoot, kRsqrtZero };

// Pixel context for error reports. Set by the per-pixel counter.
struct PixelCtx {
  int i = -1;
  int j = -1;
};
inline thread_local PixelCtx g_pixel;

// Event detection is on by default. Tests of the spec's wrap examples turn it
// off with this scoped guard to observe the wrapped spec value.
inline thread_local bool g_detect = true;
class DetectionOff {
public:
  DetectionOff() : saved_(g_detect) { g_detect = false; }
  ~DetectionOff() { g_detect = saved_; }
  DetectionOff(const DetectionOff &) = delete;
  DetectionOff &operator=(const DetectionOff &) = delete;

private:
  bool saved_;
};

class FxAppError : public std::runtime_error {
public:
  FxAppError(EventKind kind, const std::string &msg)
      : std::runtime_error(msg), kind_(kind) {}
  EventKind kind() const { return kind_; }

private:
  EventKind kind_;
};

namespace detail {
inline std::string hex(raw v) {
  static const char *d = "0123456789ABCDEF";
  std::uint32_t u = static_cast<std::uint32_t>(v);
  std::string s = "0x";
  for (int k = 7; k >= 0; --k)
    s += d[(u >> (4 * k)) & 0xFu];
  return s;
}
// Throws only while detection is on (the default); otherwise the caller
// returns the spec value.
inline void raise(EventKind kind, const char *rule, const char *op,
                  const std::string &operands) {
  if (g_detect)
    throw FxAppError(kind, std::string(rule) + " at pixel (" +
                               std::to_string(g_pixel.i) + ", " +
                               std::to_string(g_pixel.j) + "): " + op + "(" +
                               operands + ")");
}
inline bool in_range(std::int64_t e) {
  return e >= INT32_MIN && e <= INT32_MAX;
}
// wrap32 (fixed_point.md section 1): modular narrowing, defined in C++20.
inline raw wrap32(std::int64_t e) { return static_cast<raw>(e); }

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
} // namespace detail

// FX-ADD-1 / FX-ADD-2.
inline raw fxadd(raw a, raw b) {
  std::int64_t e = std::int64_t{a} + std::int64_t{b};
  if (!detail::in_range(e))
    detail::raise(EventKind::kOverflow, "FX-APP-3 overflow", "fxadd",
                  detail::hex(a) + ", " + detail::hex(b));
  return detail::wrap32(e);
}

// FX-SUB-1.
inline raw fxsub(raw a, raw b) {
  std::int64_t e = std::int64_t{a} - std::int64_t{b};
  if (!detail::in_range(e))
    detail::raise(EventKind::kOverflow, "FX-APP-3 overflow", "fxsub",
                  detail::hex(a) + ", " + detail::hex(b));
  return detail::wrap32(e);
}

// FX-MUL-1: wrap32(floor(a*b / 2^16)). The product fits in int64; C++20 >>
// on a negative int64 is floor division by 2^16.
inline raw fxmul(raw a, raw b) {
  std::int64_t p = std::int64_t{a} * std::int64_t{b};
  std::int64_t q = p >> 16;
  if (!detail::in_range(q))
    detail::raise(EventKind::kOverflow, "FX-APP-3 overflow", "fxmul",
                  detail::hex(a) + ", " + detail::hex(b));
  return detail::wrap32(q);
}

// FX-ABS-1 / FX-ABS-2. fxabs(0x80000000) is an FX-APP-3 event.
inline raw fxabs(raw a) {
  if (a >= 0)
    return a;
  std::int64_t e = -std::int64_t{a};
  if (!detail::in_range(e))
    detail::raise(EventKind::kOverflow, "FX-APP-3 overflow", "fxabs",
                  detail::hex(a));
  return detail::wrap32(e);
}

// FX-MIN-1 / FX-MAX-1 (signed raw comparison, FX-CMP-1).
inline raw fxmin(raw a, raw b) { return a <= b ? a : b; }
inline raw fxmax(raw a, raw b) { return a >= b ? a : b; }

// FX-CMP-1.
inline bool fxlt(raw a, raw b) { return a < b; }
inline bool fxgt(raw a, raw b) { return a > b; }

// FX-SHR-1 with FX-SHIFT-1 (k interpreted as unsigned, low 5 bits used).
// Never overflows. C++20 >> on negative signed is floor.
inline raw fxshr(raw a, std::uint32_t k) {
  unsigned keff = k & 31u;
  return static_cast<raw>(std::int64_t{a} >> keff);
}

// FX-CVT-1: wrap32(n * 2^16). Overflow is an FX-APP-3 event.
inline raw fxfromint(std::int32_t n) {
  std::int64_t e = std::int64_t{n} * 65536;
  if (!detail::in_range(e))
    detail::raise(EventKind::kOverflow, "FX-APP-3 overflow", "fxfromint",
                  std::to_string(n));
  return detail::wrap32(e);
}

// FX-SQRT-1..3. Negative input is an FX-APP-5 event.
inline raw fxsqrt(raw a) {
  if (a < 0) {
    detail::raise(EventKind::kNegativeRoot, "FX-APP-5 negative root", "fxsqrt",
                  detail::hex(a));
    return 0x00000000; // FX-SQRT-3
  }
  // a*2^16 <= 2^47 - 2^16 fits in uint64; result <= 0x00B504F3.
  std::uint64_t r = static_cast<std::uint64_t>(a) << 16;
  return static_cast<raw>(detail::isqrt_u64(r));
}

// FX-RSQRT-1..3. Zero input is FX-APP-6; negative is FX-APP-5.
// For a > 0, the largest r >= 0 with r^2 * a <= 2^48 equals
// isqrt(floor(2^48 / a)), because r^2 is an integer: r^2 * a <= 2^48
// <=> r^2 <= 2^48 / a <=> r^2 <= floor(2^48 / a).
inline raw fxrsqrt(raw a) {
  if (a < 0) {
    detail::raise(EventKind::kNegativeRoot, "FX-APP-5 negative root", "fxrsqrt",
                  detail::hex(a));
    return 0x7FFFFFFF; // FX-RSQRT-3
  }
  if (a == 0) {
    detail::raise(EventKind::kRsqrtZero, "FX-APP-6 rsqrt of zero", "fxrsqrt",
                  detail::hex(a));
    return 0x7FFFFFFF; // FX-RSQRT-2
  }
  std::uint64_t q = (std::uint64_t{1} << 48) / static_cast<std::uint64_t>(a);
  return static_cast<raw>(detail::isqrt_u64(q));
}

} // namespace fx
