// Q16.16 fixed-point arithmetic, bit-exact to docs/spec/fixed_point.md.
//
// Every operation is defined in the spec on mathematical integers. Here each
// one is computed exactly in a signed 64-bit integer (all exact intermediate
// values fit, see the per-function notes) and then narrowed with wrap32.
//
// Language guarantees relied on (C++20, enforced by the static_assert below):
//  - [expr.shift]: E1 >> E2 on a negative signed value is floor(E1 / 2^E2).
//  - [conv.integral]: conversion to a signed or unsigned integer type is
//    modular (the unique value congruent mod 2^N).
//  - [expr.mul]: integer division truncates toward zero.
// No signed overflow (undefined behavior) can occur: every int64_t expression
// below is bounded in its comment.
#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

static_assert(__cplusplus >= 202002L,
              "C++20 required: defined arithmetic right shift and modular "
              "integral conversion (fixed_point.md implementer note)");

namespace fx {

using raw = std::int32_t;

inline constexpr std::int64_t kRawMin = -2147483648LL; // -2^31
inline constexpr std::int64_t kRawMax = 2147483647LL;  //  2^31 - 1

// wrap32(n): the unique r in [-2^31, 2^31-1] with r == n (mod 2^32).
constexpr raw wrap32(std::int64_t n) noexcept {
  // int64 -> uint32 is modular (all C++ versions); uint32 -> int32 is modular
  // in C++20.
  return static_cast<raw>(static_cast<std::uint32_t>(n));
}

constexpr bool in_raw_range(std::int64_t n) noexcept {
  return n >= kRawMin && n <= kRawMax;
}

// FX-SHIFT-1: k_eff = k mod 32.
constexpr unsigned shift_eff(std::uint32_t k) noexcept {
  return static_cast<unsigned>(k & 31u);
}

// Exact (pre-wrap32) results, used both by the plain operations and by the
// FX-APP-3 overflow detection in Checked.
namespace exact {
// |a + b|, |a - b| <= 2^32.
constexpr std::int64_t add(raw a, raw b) noexcept {
  return static_cast<std::int64_t>(a) + b;
}
constexpr std::int64_t sub(raw a, raw b) noexcept {
  return static_cast<std::int64_t>(a) - b;
}
// |-a| <= 2^31.
constexpr std::int64_t neg(raw a) noexcept {
  return -static_cast<std::int64_t>(a);
}
constexpr std::int64_t abs(raw a) noexcept {
  return a >= 0 ? static_cast<std::int64_t>(a) : neg(a);
}
// FX-MUL-1 before wrap32: floor(a*b / 2^16). |a*b| <= 2^62.
constexpr std::int64_t mul(raw a, raw b) noexcept {
  return (static_cast<std::int64_t>(a) * static_cast<std::int64_t>(b)) >> 16;
}
// FX-SHL-1 before wrap32: a * 2^k_eff. |a * 2^31| <= 2^62.
constexpr std::int64_t shl(raw a, std::uint32_t k) noexcept {
  return static_cast<std::int64_t>(a) *
         (static_cast<std::int64_t>(1) << shift_eff(k));
}
// FX-CVT-1 before wrap32: n * 2^16. |n * 2^16| <= 2^47.
constexpr std::int64_t fromint(std::int32_t n) noexcept {
  return static_cast<std::int64_t>(n) * 65536;
}
// FX-DIV-1 before wrap32 (b != 0): trunc(a*2^16 / b). |a*2^16| <= 2^47.
constexpr std::int64_t div(raw a, raw b) noexcept {
  return (static_cast<std::int64_t>(a) * 65536) / static_cast<std::int64_t>(b);
}
} // namespace exact

// FX-ADD-1 / FX-SUB-1 / FX-ADD-2.
constexpr raw add(raw a, raw b) noexcept { return wrap32(exact::add(a, b)); }
constexpr raw sub(raw a, raw b) noexcept { return wrap32(exact::sub(a, b)); }
// FX-NEG-1/2, FX-ABS-1/2.
constexpr raw neg(raw a) noexcept { return wrap32(exact::neg(a)); }
constexpr raw abs(raw a) noexcept { return wrap32(exact::abs(a)); }
// FX-MUL-1/2.
constexpr raw mul(raw a, raw b) noexcept { return wrap32(exact::mul(a, b)); }
// FX-DIV-1..4.
constexpr raw div(raw a, raw b) noexcept {
  return b == 0 ? static_cast<raw>(-1) : wrap32(exact::div(a, b));
}

// FX-CMP-1/2: signed comparison of raw values.
constexpr bool eq(raw a, raw b) noexcept { return a == b; }
constexpr bool ne(raw a, raw b) noexcept { return a != b; }
constexpr bool lt(raw a, raw b) noexcept { return a < b; }
constexpr bool le(raw a, raw b) noexcept { return a <= b; }
constexpr bool gt(raw a, raw b) noexcept { return a > b; }
constexpr bool ge(raw a, raw b) noexcept { return a >= b; }

// FX-SHR-1: floor(a / 2^k_eff). Never overflows.
constexpr raw shr(raw a, std::uint32_t k) noexcept {
  return static_cast<raw>(a >> shift_eff(k));
}
// FX-SHL-1.
constexpr raw shl(raw a, std::uint32_t k) noexcept {
  return wrap32(exact::shl(a, k));
}
// FX-CVT-1.
constexpr raw fromint(std::int32_t n) noexcept {
  return wrap32(exact::fromint(n));
}
// FX-CVT-2: floor(a / 2^16), in -32768..32767.
constexpr std::int32_t toint(raw a) noexcept {
  return static_cast<std::int32_t>(a >> 16);
}

// FX-MIN-1, FX-MAX-1, FX-CLAMP-1.
constexpr raw min(raw a, raw b) noexcept { return le(a, b) ? a : b; }
constexpr raw max(raw a, raw b) noexcept { return ge(a, b) ? a : b; }
constexpr raw clamp(raw x, raw lo, raw hi) noexcept {
  return min(max(x, lo), hi);
}

// floor(sqrt(n)) for any 64-bit n (digit-by-digit method, exact).
constexpr std::uint64_t isqrt64(std::uint64_t n) noexcept {
  std::uint64_t res = 0;
  std::uint64_t bit = static_cast<std::uint64_t>(1) << 62;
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
  return res;
}

// FX-SQRT-1..3: largest s >= 0 with s^2 <= a * 2^16 (a > 0); 0 for a <= 0.
// a * 2^16 < 2^47, result <= 0x00B504F3.
constexpr raw sqrt(raw a) noexcept {
  if (a <= 0) {
    return 0;
  }
  return static_cast<raw>(isqrt64(static_cast<std::uint64_t>(a) << 16));
}

// FX-RSQRT-1..3: largest r >= 0 with r^2 * a <= 2^48 (a > 0);
// 0x7FFFFFFF for a <= 0.
// For an integer m = r^2: m * a <= 2^48  <=>  m <= floor(2^48 / a), so
// r = isqrt(floor(2^48 / a)). Result <= 2^24.
constexpr raw rsqrt(raw a) noexcept {
  if (a <= 0) {
    return static_cast<raw>(0x7FFFFFFF);
  }
  const std::uint64_t n =
      (static_cast<std::uint64_t>(1) << 48) / static_cast<std::uint64_t>(a);
  return static_cast<raw>(isqrt64(n));
}

// Self-checks of the language guarantees relied on above.
static_assert((-3 >> 1) == -2, "arithmetic right shift (floor)");
static_assert(wrap32(2147483648LL) == static_cast<raw>(-2147483647 - 1),
              "modular narrowing");
static_assert(-7 / 2 == -3, "division truncates toward zero");

// ---------------------------------------------------------------------------
// Error events for the host reference renderer (FX-APP-2/3/5/6).

enum class EventKind {
  Overflow,     // FX-APP-3
  NegativeRoot, // FX-APP-5
  RsqrtZero     // FX-APP-6
};

const char *event_rule(EventKind k) noexcept;

// Thrown on the first event: the renderer stops (FX-APP-2).
class FxEvent : public std::runtime_error {
public:
  FxEvent(EventKind kind, std::string op, std::int64_t a, std::int64_t b,
          int n_operands, std::int64_t exact, int pixel_i, int pixel_j);

  EventKind kind;
  std::string op;
  std::int64_t a;
  std::int64_t b;
  int n_operands;
  std::int64_t exact_result; // only meaningful for Overflow
  int pixel_i;               // -1 if no pixel context was set
  int pixel_j;
};

// Operations with FX-APP-3/5/6 event detection. Results are identical to the
// plain functions above; on an event, FxEvent is thrown instead of returning.
// fxdiv is excluded from FX-APP-3 (FX-APP-3, FX-DIV-6) and never raises.
class Checked {
public:
  void set_pixel(int i, int j) noexcept {
    pixel_i_ = i;
    pixel_j_ = j;
  }

  raw add(raw a, raw b) const {
    return check2("fxadd", a, b, exact::add(a, b));
  }
  raw sub(raw a, raw b) const {
    return check2("fxsub", a, b, exact::sub(a, b));
  }
  raw mul(raw a, raw b) const {
    return check2("fxmul", a, b, exact::mul(a, b));
  }
  raw neg(raw a) const { return check1("fxneg", a, exact::neg(a)); }
  raw abs(raw a) const { return check1("fxabs", a, exact::abs(a)); }
  raw shl(raw a, std::uint32_t k) const {
    return check2("fxshl", a, k, exact::shl(a, k));
  }
  raw fromint(std::int32_t n) const {
    return check1("fxfromint", n, exact::fromint(n));
  }
  raw sqrt(raw a) const;
  raw rsqrt(raw a) const;

  // Operations that can never raise an event (pass-through).
  static raw div(raw a, raw b) noexcept { return fx::div(a, b); }
  static raw shr(raw a, std::uint32_t k) noexcept { return fx::shr(a, k); }
  static std::int32_t toint(raw a) noexcept { return fx::toint(a); }
  static raw min(raw a, raw b) noexcept { return fx::min(a, b); }
  static raw max(raw a, raw b) noexcept { return fx::max(a, b); }
  static raw clamp(raw x, raw lo, raw hi) noexcept {
    return fx::clamp(x, lo, hi);
  }
  static bool eq(raw a, raw b) noexcept { return fx::eq(a, b); }
  static bool ne(raw a, raw b) noexcept { return fx::ne(a, b); }
  static bool lt(raw a, raw b) noexcept { return fx::lt(a, b); }
  static bool le(raw a, raw b) noexcept { return fx::le(a, b); }
  static bool gt(raw a, raw b) noexcept { return fx::gt(a, b); }
  static bool ge(raw a, raw b) noexcept { return fx::ge(a, b); }

private:
  raw check1(const char *op, std::int64_t a, std::int64_t e) const {
    if (!in_raw_range(e)) {
      throw FxEvent(EventKind::Overflow, op, a, 0, 1, e, pixel_i_, pixel_j_);
    }
    return wrap32(e);
  }
  raw check2(const char *op, std::int64_t a, std::int64_t b,
             std::int64_t e) const {
    if (!in_raw_range(e)) {
      throw FxEvent(EventKind::Overflow, op, a, b, 2, e, pixel_i_, pixel_j_);
    }
    return wrap32(e);
  }

  int pixel_i_ = -1;
  int pixel_j_ = -1;
};

} // namespace fx
