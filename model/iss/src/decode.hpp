// TinySIMT GPU instruction decoder (gpu_isa.md section 3).
#pragma once

#include <cstdint>

namespace tinysimt {

enum class Op : std::uint8_t {
  kIllegal,
  // RV32I / RV32M subset (ISA-BASE-1)
  kLui,
  kAuipc,
  kJal,
  kJalr,
  kBeq,
  kBne,
  kBlt,
  kBge,
  kBltu,
  kBgeu,
  kLw,
  kSw,
  kAddi,
  kSlti,
  kSltiu,
  kXori,
  kOri,
  kAndi,
  kSlli,
  kSrli,
  kSrai,
  kAdd,
  kSub,
  kSll,
  kSlt,
  kSltu,
  kXor,
  kSrl,
  kSra,
  kOr,
  kAnd,
  kMul,
  // CUSTOM_0 (ISA-CUST-1..11)
  kSsy,
  kFxmul,
  kFxsqrt,
  kFxrsqrt,
  kMin,
  kMax,
  kSreg,
  kJoin,
  kExit,
  kCount
};

// Functional unit class, used by the timing model and statistics.
enum class UnitClass : std::uint8_t {
  kAlu,     // integer ALU, LUI/AUIPC, SREG, MIN/MAX
  kMul,     // MUL, FXMUL
  kSqrt,    // FXSQRT, FXRSQRT
  kLoad,    // LW
  kStore,   // SW
  kControl, // branches, JAL, JALR, SSY, JOIN
  kExit,    // EXIT
  kNone     // illegal
};

struct Insn {
  std::uint32_t raw = 0;
  Op op = Op::kIllegal;
  std::uint8_t rd = 0;
  std::uint8_t rs1 = 0;
  std::uint8_t rs2 = 0;
  std::int32_t imm = 0; // sign-extended immediate; SREG id; shamt for shifts
  bool reads_rs1 = false;
  bool reads_rs2 = false;
  bool writes_rd = false; // false if rd == x0 (ISA-LANE-2)
};

// Decodes one 32-bit instruction word. Every encoding that ISA-BASE-3 or
// ISA-CUST-1..11 call illegal decodes to Op::kIllegal.
Insn decode(std::uint32_t raw);

const char *op_name(Op op);
UnitClass unit_class(Op op);

} // namespace tinysimt
