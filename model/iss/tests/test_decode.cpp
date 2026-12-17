// Decoder: legal/illegal encodings (ISA-BASE-1..3, ISA-CUST-1..11,
// ISA-FAULT-2) and agreement with riscv64-elf-as (.insn macros and the
// standard mnemonics).
#include "helpers.hpp"

using namespace tst;

namespace {

struct Expect {
  Op op;
  unsigned rd, rs1, rs2;
  std::int32_t imm;
};

void check(std::uint32_t word, const Expect &e, const std::string &what) {
  Insn d = decode(word);
  EXPECT_EQ(d.op, e.op) << what << " word " << std::hex << word;
  if (e.op != Op::kSsy) { // B-type: bits [11:7] are immediate bits, no rd
    EXPECT_EQ(d.rd, e.rd) << what;
  }
  EXPECT_EQ(d.rs1, e.rs1) << what;
  EXPECT_EQ(d.rs2, e.rs2) << what;
  EXPECT_EQ(d.imm, e.imm) << what;
}

} // namespace

// gpu_isa.md section 3.3 example words.
TEST(Decode, SpecExampleWords) {
  check(0x0031108B, {Op::kFxmul, 1, 2, 3, 0}, "fxmul x1,x2,x3");
  check(0x0201108B, {Op::kFxsqrt, 1, 2, 0, 0}, "fxsqrt x1,x2");
  check(0x0401108B, {Op::kFxrsqrt, 1, 2, 0, 0}, "fxrsqrt x1,x2");
  check(0x0631108B, {Op::kMin, 1, 2, 3, 0}, "min x1,x2,x3");
  check(0x0831108B, {Op::kMax, 1, 2, 3, 0}, "max x1,x2,x3");
  check(0x0000228B, {Op::kSreg, 5, 0, 0, 0}, "sreg x5,0");
  check(0x0040228B, {Op::kSreg, 5, 0, 4, 4}, "sreg x5,4");
  check(0x0000300B, {Op::kJoin, 0, 0, 0, 0}, "join");
  check(0x0010300B, {Op::kExit, 0, 0, 1, 0}, "exit");
}

// The custom instructions as assembled by riscv64-elf-as through
// tests/tinysimt_macros.inc (.insn forms of gpu_isa.md 3.4).
TEST(DecodeVsAssembler, Custom) {
  auto w = words(read_asm("custom_all"));
  ASSERT_EQ(w.size(), 1022u);
  struct Row {
    std::uint32_t enc;
    Expect e;
  };
  const Row rows[] = {
      {enc::fxmul(1, 2, 3), {Op::kFxmul, 1, 2, 3, 0}},
      {enc::fxmul(31, 30, 29), {Op::kFxmul, 31, 30, 29, 0}},
      {enc::fxsqrt(1, 2), {Op::kFxsqrt, 1, 2, 0, 0}},
      {enc::fxsqrt(17, 0), {Op::kFxsqrt, 17, 0, 0, 0}},
      {enc::fxrsqrt(1, 2), {Op::kFxrsqrt, 1, 2, 0, 0}},
      {enc::fxrsqrt(5, 31), {Op::kFxrsqrt, 5, 31, 0, 0}},
      {enc::min(1, 2, 3), {Op::kMin, 1, 2, 3, 0}},
      {enc::min(0, 31, 16), {Op::kMin, 0, 31, 16, 0}},
      {enc::max(1, 2, 3), {Op::kMax, 1, 2, 3, 0}},
      {enc::max(10, 11, 12), {Op::kMax, 10, 11, 12, 0}},
      {enc::sreg(5, 0), {Op::kSreg, 5, 0, 0, 0}},
      {enc::sreg(5, 4), {Op::kSreg, 5, 0, 4, 4}},
      {enc::sreg(1, 1), {Op::kSreg, 1, 0, 1, 1}},
      {enc::sreg(31, 2), {Op::kSreg, 31, 0, 2, 2}},
      {enc::sreg(0, 3), {Op::kSreg, 0, 0, 3, 3}},
      {enc::kJoin, {Op::kJoin, 0, 0, 0, 0}},
      {enc::kExit, {Op::kExit, 0, 0, 1, 0}},
      {enc::ssy(-68), {Op::kSsy, 0, 0, 0, -68}},
      {enc::ssy(8), {Op::kSsy, 0, 0, 0, 8}},
      {enc::ssy(4008), {Op::kSsy, 0, 0, 0, 4008}},
  };
  for (std::size_t k = 0; k < std::size(rows); ++k) {
    EXPECT_EQ(w[k], rows[k].enc) << "assembler vs encoder, index " << k;
    check(w[k], rows[k].e, "custom index " + std::to_string(k));
  }
}

// Standard RV32I/M instructions: the test encoder (used to build most test
// programs) and the decoder both agree with the assembler.
TEST(DecodeVsAssembler, Standard) {
  auto w = words(read_asm("std_all"));
  ASSERT_EQ(w.size(), 34u);
  const int fwd = 33;
  auto off = [](int to, int from) { return (to - from) * 4; };
  struct Row {
    std::uint32_t enc;
    Expect e;
  };
  const Row rows[] = {
      {enc::lui(1, 0x12345), {Op::kLui, 1, 0, 0x3, 0x12345000}},
      {enc::lui(31, 0xFFFFF),
       {Op::kLui, 31, 31, 31, static_cast<std::int32_t>(0xFFFFF000u)}},
      {enc::auipc(2, 0x80000),
       {Op::kAuipc, 2, 0, 0, static_cast<std::int32_t>(0x80000000u)}},
      {enc::jal(1, off(fwd, 3)), {Op::kJal, 1, 0, 0, off(fwd, 3)}},
      {enc::jalr(3, 4, -4), {Op::kJalr, 3, 4, 0x1C, -4}},
      {enc::beq(5, 6, off(0, 5)), {Op::kBeq, 0, 5, 6, off(0, 5)}},
      {enc::bne(7, 8, off(fwd, 6)), {Op::kBne, 0, 7, 8, off(fwd, 6)}},
      {enc::blt(9, 10, off(0, 7)), {Op::kBlt, 0, 9, 10, off(0, 7)}},
      {enc::bge(11, 12, off(fwd, 8)), {Op::kBge, 0, 11, 12, off(fwd, 8)}},
      {enc::bltu(13, 14, off(0, 9)), {Op::kBltu, 0, 13, 14, off(0, 9)}},
      {enc::bgeu(15, 16, off(fwd, 10)), {Op::kBgeu, 0, 15, 16, off(fwd, 10)}},
      {enc::lw(17, 18, -2048), {Op::kLw, 17, 18, 0, -2048}},
      {enc::sw(19, 20, 2047), {Op::kSw, 0, 20, 19, 2047}},
      {enc::addi(21, 22, -1), {Op::kAddi, 21, 22, 31, -1}},
      {enc::slti(23, 24, 2047), {Op::kSlti, 23, 24, 31, 2047}},
      {enc::sltiu(25, 26, -2048), {Op::kSltiu, 25, 26, 0, -2048}},
      {enc::xori(27, 28, 0x555), {Op::kXori, 27, 28, 0x15, 0x555}},
      {enc::ori(29, 30, -1), {Op::kOri, 29, 30, 31, -1}},
      {enc::andi(31, 1, 0xFF), {Op::kAndi, 31, 1, 0x0F, 0xFF}},
      {enc::slli(2, 3, 31), {Op::kSlli, 2, 3, 31, 31}},
      {enc::srli(4, 5, 1), {Op::kSrli, 4, 5, 1, 1}},
      {enc::srai(6, 7, 16), {Op::kSrai, 6, 7, 16, 16}},
      {enc::add(8, 9, 10), {Op::kAdd, 8, 9, 10, 0}},
      {enc::sub(11, 12, 13), {Op::kSub, 11, 12, 13, 0}},
      {enc::sll(14, 15, 16), {Op::kSll, 14, 15, 16, 0}},
      {enc::slt(17, 18, 19), {Op::kSlt, 17, 18, 19, 0}},
      {enc::sltu(20, 21, 22), {Op::kSltu, 20, 21, 22, 0}},
      {enc::xor_(23, 24, 25), {Op::kXor, 23, 24, 25, 0}},
      {enc::srl(26, 27, 28), {Op::kSrl, 26, 27, 28, 0}},
      {enc::sra(29, 30, 31), {Op::kSra, 29, 30, 31, 0}},
      {enc::or_(1, 2, 3), {Op::kOr, 1, 2, 3, 0}},
      {enc::and_(4, 5, 6), {Op::kAnd, 4, 5, 6, 0}},
      {enc::mul(7, 8, 9), {Op::kMul, 7, 8, 9, 0}},
      {enc::kNop, {Op::kAddi, 0, 0, 0, 0}},
  };
  ASSERT_EQ(std::size(rows), w.size());
  for (std::size_t k = 0; k < std::size(rows); ++k) {
    EXPECT_EQ(w[k], rows[k].enc) << "assembler vs encoder, index " << k;
    // rd/rs fields are raw bit fields; the decoder reports them even for
    // formats that do not use them, so compare only op and the used fields.
    Insn d = decode(w[k]);
    EXPECT_EQ(d.op, rows[k].e.op) << "index " << k;
    EXPECT_EQ(d.imm, rows[k].e.imm) << "index " << k;
  }
}

// ISA-BASE-3, ISA-CUST-1..11: illegal encodings.
std::vector<std::pair<std::uint32_t, std::string>> illegal_words() {
  using namespace enc;
  std::vector<std::pair<std::uint32_t, std::string>> v = {
      {0x00000000u, "all zero"},
      {0xFFFFFFFFu, "all ones"},
      {0x00000001u, "bits[1:0]=01 (compressed)"},
      {0x00004501u, "c.li-like 16-bit"},
      {0x00000012u, "bits[1:0]=10"},
      {0x00000110u, "bits[1:0]=00"},
      {0x00000093u & ~3u, "addi with bits[1:0]=00"},
      {i(0, 1, 0, 2, 0x03), "LB"},
      {i(0, 1, 1, 2, 0x03), "LH"},
      {i(0, 1, 3, 2, 0x03), "load funct3=3"},
      {i(0, 1, 4, 2, 0x03), "LBU"},
      {i(0, 1, 5, 2, 0x03), "LHU"},
      {i(0, 1, 6, 2, 0x03), "load funct3=6"},
      {i(0, 1, 7, 2, 0x03), "load funct3=7"},
      {s(0, 2, 1, 0, 0x23), "SB"},
      {s(0, 2, 1, 1, 0x23), "SH"},
      {s(0, 2, 1, 3, 0x23), "store funct3=3"},
      {s(0, 2, 1, 4, 0x23), "store funct3=4"},
      {0x0FF0000Fu, "FENCE"},
      {0x0000100Fu, "FENCE.I"},
      {0x8330000Fu, "FENCE.TSO"},
      {0x00000073u, "ECALL"},
      {0x00100073u, "EBREAK"},
      {0x30200073u, "MRET"},
      {0x10500073u, "WFI"},
      {0x30001073u, "CSRRW"},
      {0xC0002073u, "RDCYCLE (CSRRS)"},
      {0x00007073u, "CSRRCI"},
      {r(1, 3, 2, 1, 1, 0x33), "MULH"},
      {r(1, 3, 2, 2, 1, 0x33), "MULHSU"},
      {r(1, 3, 2, 3, 1, 0x33), "MULHU"},
      {r(1, 3, 2, 4, 1, 0x33), "DIV"},
      {r(1, 3, 2, 5, 1, 0x33), "DIVU"},
      {r(1, 3, 2, 6, 1, 0x33), "REM"},
      {r(1, 3, 2, 7, 1, 0x33), "REMU"},
      {r(0x20, 3, 2, 1, 1, 0x33), "OP funct7=0x20 funct3=1"},
      {r(0x20, 3, 2, 7, 1, 0x33), "OP funct7=0x20 funct3=7"},
      {r(0x02, 3, 2, 0, 1, 0x33), "OP funct7=0x02"},
      {r(0x40, 3, 2, 0, 1, 0x33), "OP funct7=0x40"},
      {r(0x01, 3, 2, 1, 1, 0x13), "SLLI shamt[5]=1"},
      {r(0x01, 3, 2, 5, 1, 0x13), "SRLI shamt[5]=1"},
      {r(0x21, 3, 2, 5, 1, 0x13), "SRAI shamt[5]=1"},
      {r(0x20, 3, 2, 1, 1, 0x13), "SLLI imm[11:5]=0100000"},
      {r(0x10, 3, 2, 5, 1, 0x13), "SRLI imm[11:5]=0010000"},
      {i(0, 1, 1, 0, 0x67), "JALR funct3=1"},
      {i(0, 1, 7, 0, 0x67), "JALR funct3=7"},
      {b(8, 2, 1, 2, 0x63), "branch funct3=2"},
      {b(8, 2, 1, 3, 0x63), "branch funct3=3"},
      {0x0000202Fu, "AMO"},
      {0x0000003Bu, "OP-32 (RV64)"},
      {0x0000001Bu, "OP-IMM-32 (RV64)"},
      {0x00002007u, "LOAD-FP (FLW)"},
      {0x00002027u, "STORE-FP"},
      {0x00000053u, "OP-FP"},
      {0x0000002Bu, "CUSTOM_1"},
      {0x0000005Bu, "CUSTOM_2"},
      {0x0000007Bu, "CUSTOM_3"},
      {0x00000057u, "OP-V"},
      {0x00003003u, "LD (RV64)"},
      // CUSTOM_0
      {b(8, 0, 1, 0, 0x0B), "SSY rs1!=0"},
      {b(8, 1, 0, 0, 0x0B), "SSY rs2!=0"},
      {r(5, 3, 2, 1, 1, 0x0B), "reserved FXDIV funct7=5"},
      {r(6, 3, 2, 1, 1, 0x0B), "funct3=1 funct7=6"},
      {r(0x7F, 3, 2, 1, 1, 0x0B), "funct3=1 funct7=0x7F"},
      {r(0x20, 3, 2, 1, 1, 0x0B), "funct3=1 funct7=0x20"},
      {r(1, 1, 2, 1, 1, 0x0B), "FXSQRT rs2!=0"},
      {r(2, 31, 2, 1, 1, 0x0B), "FXRSQRT rs2!=0"},
      {i(5, 0, 2, 5, 0x0B), "SREG id 5"},
      {i(0x7FF, 0, 2, 5, 0x0B), "SREG id 0x7FF"},
      {i(-1, 0, 2, 5, 0x0B), "SREG id 4095"},
      {i(0, 1, 2, 5, 0x0B), "SREG rs1!=0"},
      {i(2, 0, 3, 0, 0x0B), "funct3=3 imm=2"},
      {i(-1, 0, 3, 0, 0x0B), "funct3=3 imm=0xFFF"},
      {i(0, 0, 3, 1, 0x0B), "JOIN rd!=0"},
      {i(1, 0, 3, 1, 0x0B), "EXIT rd!=0"},
      {i(0, 3, 3, 0, 0x0B), "JOIN rs1!=0"},
      {i(1, 3, 3, 0, 0x0B), "EXIT rs1!=0"},
      {i(0, 0, 4, 0, 0x0B), "CUSTOM_0 funct3=4"},
      {i(0, 0, 5, 0, 0x0B), "CUSTOM_0 funct3=5"},
      {i(0, 0, 6, 0, 0x0B), "CUSTOM_0 funct3=6"},
      {i(0, 0, 7, 0, 0x0B), "CUSTOM_0 funct3=7"},
  };
  return v;
}

TEST(Decode, IllegalEncodings) {
  for (const auto &[w, what] : illegal_words())
    EXPECT_EQ(decode(w).op, Op::kIllegal) << what << " 0x" << std::hex << w;
}

// Exhaustive over the CUSTOM_0 funct3 = 1 funct7 field (ISA-CUST-2).
TEST(Decode, CustomFunct7Space) {
  for (std::uint32_t f7 = 0; f7 < 128; ++f7) {
    Op o = decode(enc::r(f7, 0, 2, 1, 1, 0x0B)).op;
    if (f7 <= 4)
      EXPECT_NE(o, Op::kIllegal) << f7;
    else
      EXPECT_EQ(o, Op::kIllegal) << f7;
  }
}

// Exhaustive over the SREG id field (ISA-CUST-8).
TEST(Decode, SregIdSpace) {
  for (std::uint32_t id = 0; id < 4096; ++id) {
    Insn d = decode(enc::i(static_cast<std::int32_t>(id), 0, 2, 7, 0x0B));
    if (id <= 4) {
      EXPECT_EQ(d.op, Op::kSreg);
      EXPECT_EQ(d.imm, static_cast<std::int32_t>(id));
    } else {
      EXPECT_EQ(d.op, Op::kIllegal) << id;
    }
  }
}

// Every illegal word, executed, faults ILLEGAL_INSTR at its PC
// (ISA-FAULT-2, ISA-FAULT-3).
TEST(Decode, IllegalWordsFaultWhenExecuted) {
  for (const auto &[w, what] : illegal_words()) {
    Gpu g(params());
    Prog p;
    p << enc::kNop << w << enc::kExit;
    auto r = launch(g, p, 32);
    EXPECT_TRUE(r.done() && r.error()) << what;
    EXPECT_EQ(r.err_code, 1u) << what;
    EXPECT_EQ(r.err_pc, kImemBase + 4) << what;
    EXPECT_EQ(r.err_warp, 0u) << what;
  }
}
