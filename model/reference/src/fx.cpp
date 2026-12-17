#include "fx.hpp"

#include <cstdio>
#include <string>

namespace fx {

const char *event_rule(EventKind k) noexcept {
  switch (k) {
  case EventKind::Overflow:
    return "FX-APP-3 overflow";
  case EventKind::NegativeRoot:
    return "FX-APP-5 negative root input";
  case EventKind::RsqrtZero:
    return "FX-APP-6 rsqrt of zero";
  }
  return "unknown event";
}

namespace {

std::string hex32(std::int64_t v) {
  char buf[16];
  std::snprintf(buf, sizeof buf, "0x%08X",
                static_cast<unsigned>(static_cast<std::uint32_t>(v)));
  return buf;
}

std::string operand(const std::string &op, std::int64_t v) {
  // Integer operands (fxfromint n, fxshl k) are printed in decimal as well.
  std::string s = hex32(v);
  if (op == "fxfromint" || op == "fxshl") {
    s += " (" + std::to_string(v) + ")";
  }
  return s;
}

std::string make_message(EventKind kind, const std::string &op, std::int64_t a,
                         std::int64_t b, int n, std::int64_t exact, int pi,
                         int pj) {
  std::string m = event_rule(kind);
  m += " at pixel ";
  if (pi < 0) {
    m += "(none)";
  } else {
    m += "(i=" + std::to_string(pi) + ", j=" + std::to_string(pj) + ")";
  }
  m += ": " + op + "(";
  if (op == "fxshl") {
    m += hex32(a) + ", k=" + std::to_string(b);
  } else {
    m += operand(op, a);
    if (n == 2) {
      m += ", " + operand(op, b);
    }
  }
  m += ")";
  if (kind == EventKind::Overflow) {
    m += ", exact result before wrap32 = " + std::to_string(exact);
  }
  return m;
}

} // namespace

FxEvent::FxEvent(EventKind kind_, std::string op_, std::int64_t a_,
                 std::int64_t b_, int n_operands_, std::int64_t exact_,
                 int pixel_i_, int pixel_j_)
    : std::runtime_error(make_message(kind_, op_, a_, b_, n_operands_, exact_,
                                      pixel_i_, pixel_j_)),
      kind(kind_), op(std::move(op_)), a(a_), b(b_), n_operands(n_operands_),
      exact_result(exact_), pixel_i(pixel_i_), pixel_j(pixel_j_) {}

raw Checked::sqrt(raw a) const {
  if (a < 0) {
    throw FxEvent(EventKind::NegativeRoot, "fxsqrt", a, 0, 1, 0, pixel_i_,
                  pixel_j_);
  }
  return fx::sqrt(a);
}

raw Checked::rsqrt(raw a) const {
  if (a < 0) {
    throw FxEvent(EventKind::NegativeRoot, "fxrsqrt", a, 0, 1, 0, pixel_i_,
                  pixel_j_);
  }
  if (a == 0) {
    throw FxEvent(EventKind::RsqrtZero, "fxrsqrt", a, 0, 1, 0, pixel_i_,
                  pixel_j_);
  }
  return fx::rsqrt(a);
}

} // namespace fx
