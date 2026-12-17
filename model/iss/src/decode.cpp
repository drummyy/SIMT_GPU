#include "decode.hpp"

namespace tinysimt {

namespace {

constexpr std::uint32_t kOpLui = 0x37;
constexpr std::uint32_t kOpAuipc = 0x17;
constexpr std::uint32_t kOpJal = 0x6F;
constexpr std::uint32_t kOpJalr = 0x67;
constexpr std::uint32_t kOpBranch = 0x63;
constexpr std::uint32_t kOpLoad = 0x03;
constexpr std::uint32_t kOpStore = 0x23;
constexpr std::uint32_t kOpImm = 0x13;
constexpr std::uint32_t kOpReg = 0x33;
constexpr std::uint32_t kOpCustom0 = 0x0B;

std::uint32_t bits(std::uint32_t v, int hi, int lo) {
  return (v >> lo) & ((1u << (hi - lo + 1)) - 1u);
}

// Sign-extend the low n bits of v (C++20 modular conversion).
std::int32_t sext(std::uint32_t v, int n) {
  std::uint32_t m = 1u << (n - 1);
  v &= (n == 32) ? 0xFFFFFFFFu : ((1u << n) - 1u);
  return static_cast<std::int32_t>((v ^ m) - m);
}

std::int32_t imm_i(std::uint32_t w) { return sext(bits(w, 31, 20), 12); }
std::int32_t imm_s(std::uint32_t w) {
  return sext((bits(w, 31, 25) << 5) | bits(w, 11, 7), 12);
}
std::int32_t imm_b(std::uint32_t w) {
  std::uint32_t v = (bits(w, 31, 31) << 12) | (bits(w, 7, 7) << 11) |
                    (bits(w, 30, 25) << 5) | (bits(w, 11, 8) << 1);
  return sext(v, 13);
}
std::int32_t imm_u(std::uint32_t w) {
  return static_cast<std::int32_t>(w & 0xFFFFF000u);
}
std::int32_t imm_j(std::uint32_t w) {
  std::uint32_t v = (bits(w, 31, 31) << 20) | (bits(w, 19, 12) << 12) |
                    (bits(w, 20, 20) << 11) | (bits(w, 30, 21) << 1);
  return sext(v, 21);
}

Insn finish(Insn d, bool r1, bool r2, bool wd) {
  d.reads_rs1 = r1 && d.rs1 != 0;
  d.reads_rs2 = r2 && d.rs2 != 0;
  d.writes_rd = wd && d.rd != 0;
  return d;
}

Insn illegal(std::uint32_t raw) {
  Insn d;
  d.raw = raw;
  d.op = Op::kIllegal;
  return d;
}

} // namespace

Insn decode(std::uint32_t w) {
  Insn d;
  d.raw = w;
  d.rd = static_cast<std::uint8_t>(bits(w, 11, 7));
  d.rs1 = static_cast<std::uint8_t>(bits(w, 19, 15));
  d.rs2 = static_cast<std::uint8_t>(bits(w, 24, 20));
  const std::uint32_t opcode = bits(w, 6, 0);
  const std::uint32_t f3 = bits(w, 14, 12);
  const std::uint32_t f7 = bits(w, 31, 25);

  // ISA-BASE-3: bits [1:0] != 0b11 (including 0x00000000) are illegal; the
  // opcode compare below covers that because every legal opcode ends in 11.
  switch (opcode) {
  case kOpLui:
    d.op = Op::kLui;
    d.imm = imm_u(w);
    return finish(d, false, false, true);
  case kOpAuipc:
    d.op = Op::kAuipc;
    d.imm = imm_u(w);
    return finish(d, false, false, true);
  case kOpJal:
    d.op = Op::kJal;
    d.imm = imm_j(w);
    return finish(d, false, false, true);
  case kOpJalr:
    if (f3 != 0)
      return illegal(w);
    d.op = Op::kJalr;
    d.imm = imm_i(w);
    return finish(d, true, false, true);
  case kOpBranch: {
    static constexpr Op kBr[8] = {Op::kBeq,     Op::kBne, Op::kIllegal,
                                  Op::kIllegal, Op::kBlt, Op::kBge,
                                  Op::kBltu,    Op::kBgeu};
    if (kBr[f3] == Op::kIllegal)
      return illegal(w);
    d.op = kBr[f3];
    d.imm = imm_b(w);
    return finish(d, true, true, false);
  }
  case kOpLoad:
    if (f3 != 2) // only LW (LB, LH, LBU, LHU illegal, ISA-BASE-3)
      return illegal(w);
    d.op = Op::kLw;
    d.imm = imm_i(w);
    return finish(d, true, false, true);
  case kOpStore:
    if (f3 != 2) // only SW (SB, SH illegal)
      return illegal(w);
    d.op = Op::kSw;
    d.imm = imm_s(w);
    return finish(d, true, true, false);
  case kOpImm:
    switch (f3) {
    case 0:
      d.op = Op::kAddi;
      break;
    case 2:
      d.op = Op::kSlti;
      break;
    case 3:
      d.op = Op::kSltiu;
      break;
    case 4:
      d.op = Op::kXori;
      break;
    case 6:
      d.op = Op::kOri;
      break;
    case 7:
      d.op = Op::kAndi;
      break;
    case 1: // SLLI: imm[11:5] must be 0000000 (shamt[5] set is reserved)
      if (f7 != 0x00)
        return illegal(w);
      d.op = Op::kSlli;
      d.imm = static_cast<std::int32_t>(bits(w, 24, 20));
      return finish(d, true, false, true);
    case 5: // SRLI (0000000) / SRAI (0100000)
      if (f7 == 0x00)
        d.op = Op::kSrli;
      else if (f7 == 0x20)
        d.op = Op::kSrai;
      else
        return illegal(w);
      d.imm = static_cast<std::int32_t>(bits(w, 24, 20));
      return finish(d, true, false, true);
    }
    d.imm = imm_i(w);
    return finish(d, true, false, true);
  case kOpReg:
    if (f7 == 0x00) {
      static constexpr Op kR[8] = {Op::kAdd, Op::kSll, Op::kSlt, Op::kSltu,
                                   Op::kXor, Op::kSrl, Op::kOr,  Op::kAnd};
      d.op = kR[f3];
    } else if (f7 == 0x20 && f3 == 0) {
      d.op = Op::kSub;
    } else if (f7 == 0x20 && f3 == 5) {
      d.op = Op::kSra;
    } else if (f7 == 0x01 && f3 == 0) {
      d.op = Op::kMul; // MULH/MULHSU/MULHU/DIV*/REM* are illegal
    } else {
      return illegal(w);
    }
    return finish(d, true, true, true);
  case kOpCustom0:
    switch (f3) {
    case 0: // SSY (ISA-CUST-1): B-type, rs1 and rs2 fields must be 0
      if (d.rs1 != 0 || d.rs2 != 0)
        return illegal(w);
      d.op = Op::kSsy;
      d.imm = imm_b(w);
      return finish(d, false, false, false);
    case 1: // ISA-CUST-2
      switch (f7) {
      case 0:
        d.op = Op::kFxmul;
        return finish(d, true, true, true);
      case 1:
      case 2: // ISA-CUST-4/5: rs2 field must be 0
        if (d.rs2 != 0)
          return illegal(w);
        d.op = f7 == 1 ? Op::kFxsqrt : Op::kFxrsqrt;
        return finish(d, true, false, true);
      case 3:
        d.op = Op::kMin;
        return finish(d, true, true, true);
      case 4:
        d.op = Op::kMax;
        return finish(d, true, true, true);
      default: // 5 = reserved FXDIV, others illegal
        return illegal(w);
      }
    case 2: { // SREG (ISA-CUST-8): rs1 field 0, id 0..4
      std::uint32_t id = bits(w, 31, 20);
      if (d.rs1 != 0 || id > 4)
        return illegal(w);
      d.op = Op::kSreg;
      d.imm = static_cast<std::int32_t>(id);
      return finish(d, false, false, true);
    }
    case 3: { // JOIN / EXIT (ISA-CUST-10)
      std::uint32_t imm = bits(w, 31, 20);
      if (d.rd != 0 || d.rs1 != 0 || imm > 1)
        return illegal(w);
      d.op = imm == 0 ? Op::kJoin : Op::kExit;
      return finish(d, false, false, false);
    }
    default: // ISA-CUST-11
      return illegal(w);
    }
  default:
    return illegal(w);
  }
}

const char *op_name(Op op) {
  static constexpr const char *kNames[] = {
      "illegal", "lui",     "auipc", "jal",  "jalr", "beq",  "bne",
      "blt",     "bge",     "bltu",  "bgeu", "lw",   "sw",   "addi",
      "slti",    "sltiu",   "xori",  "ori",  "andi", "slli", "srli",
      "srai",    "add",     "sub",   "sll",  "slt",  "sltu", "xor",
      "srl",     "sra",     "or",    "and",  "mul",  "ssy",  "fxmul",
      "fxsqrt",  "fxrsqrt", "min",   "max",  "sreg", "join", "exit"};
  static_assert(sizeof(kNames) / sizeof(kNames[0]) ==
                static_cast<std::size_t>(Op::kCount));
  return kNames[static_cast<std::size_t>(op)];
}

UnitClass unit_class(Op op) {
  switch (op) {
  case Op::kIllegal:
    return UnitClass::kNone;
  case Op::kMul:
  case Op::kFxmul:
    return UnitClass::kMul;
  case Op::kFxsqrt:
  case Op::kFxrsqrt:
    return UnitClass::kSqrt;
  case Op::kLw:
    return UnitClass::kLoad;
  case Op::kSw:
    return UnitClass::kStore;
  case Op::kJal:
  case Op::kJalr:
  case Op::kBeq:
  case Op::kBne:
  case Op::kBlt:
  case Op::kBge:
  case Op::kBltu:
  case Op::kBgeu:
  case Op::kSsy:
  case Op::kJoin:
    return UnitClass::kControl;
  case Op::kExit:
    return UnitClass::kExit;
  default:
    return UnitClass::kAlu;
  }
}

} // namespace tinysimt
