// Per-instruction semantics (ISA-BASE-1/2/4, ISA-CUST-3..8, ISA-LANE-1..3,
// ISA-MEM-1/5/6), with the fixed_point.md edge values. Expected values are
// computed here from the spec definitions, independently of src/fxops.hpp.
#include "helpers.hpp"

#include <random>

using namespace tst;

namespace {

__extension__ typedef unsigned __int128 u128;
__extension__ typedef __int128 i128;

std::int32_t s32(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// Runs `op` (x3 <- f(x1, x2)) for every input pair: thread k gets a[k], b[k]
// from RAM tables and stores x3. Returns the per-thread results.
std::vector<std::uint32_t> run_op(std::uint32_t op_word,
                                  const std::vector<std::uint32_t> &a,
                                  const std::vector<std::uint32_t> &b,
                                  Cf11Checker *chk = nullptr) {
  Gpu g(params());
  if (chk)
    chk->install(g);
  std::size_t n = a.size();
  std::uint32_t threads = static_cast<std::uint32_t>((n + 31) / 32 * 32);
  EXPECT_LE(threads, 4096u);
  for (std::size_t k = 0; k < n; ++k) {
    wr32(g, kInA + 4 * static_cast<std::uint32_t>(k), a[k]);
    wr32(g, kInB + 4 * static_cast<std::uint32_t>(k), b[k]);
  }
  Prog p;
  p << enc::sreg(5, 0) << enc::slli(6, 5, 2);
  p << enc::li(7, kInA) << enc::add(8, 7, 6) << enc::lw(1, 8, 0);
  p << enc::li(7, kInB) << enc::add(8, 7, 6) << enc::lw(2, 8, 0);
  p << op_word;
  p << enc::li(7, kOut) << enc::add(8, 7, 6) << enc::sw(3, 8, 0);
  p << enc::kExit;
  auto r = launch(g, p, threads);
  EXPECT_TRUE(r.done() && !r.error()) << "err " << r.err_code;
  std::vector<std::uint32_t> out(n);
  for (std::size_t k = 0; k < n; ++k)
    out[k] = rd32(g, kOut + 4 * static_cast<std::uint32_t>(k));
  return out;
}

const std::vector<std::uint32_t> kEdge = {
    0x00000000, 0x00000001, 0xFFFFFFFF, 0x7FFFFFFF, 0x80000000, 0x80000001,
    0x00010000, 0xFFFF0000, 0x00008000, 0xFFFF8000, 0x00018000, 0x00020000,
    0x00C80000, 0x01000000, 0x0000FFFF, 0x12345678, 0xFEDCBA98, 0x00000003,
    0x0000001F, 0x00000020, 0x00000021, 0xFFFFFFE0, 0x40000000, 0x00B504F3};

// All pairs of edge values, then random pairs.
void pairs(std::vector<std::uint32_t> &a, std::vector<std::uint32_t> &b) {
  for (auto x : kEdge)
    for (auto y : kEdge) {
      a.push_back(x);
      b.push_back(y);
    }
  std::mt19937 rng(12345);
  while (a.size() < 2048) {
    a.push_back(rng());
    b.push_back(rng());
  }
}

// FX-MUL-2: bits [47:16] of the exact product (computed in 128 bits).
std::uint32_t ref_fxmul(std::uint32_t a, std::uint32_t b) {
  i128 p = static_cast<i128>(s32(a)) * static_cast<i128>(s32(b));
  return static_cast<std::uint32_t>(static_cast<u128>(p) >> 16);
}

} // namespace

// ------------------------------------------------------- custom (FX-*)

TEST(Insn, FxmulSpecExamples) { // FX-MUL-1/2 example table
  std::vector<std::uint32_t> a = {0x00018000, 0xFFFFFFFF, 0xFFFF8000,
                                  0x00C80000, 0x80000000, 0x01000000};
  std::vector<std::uint32_t> b = {0x00020000, 0x00008000, 0x00000003,
                                  0x00C80000, 0xFFFF0000, 0x01000000};
  std::vector<std::uint32_t> want = {0x00030000, 0xFFFFFFFF, 0xFFFFFFFE,
                                     0x9C400000, 0x80000000, 0x00000000};
  EXPECT_EQ(run_op(enc::fxmul(3, 1, 2), a, b), want);
}

TEST(Insn, FxmulEdgeAndRandom) {
  std::vector<std::uint32_t> a, b;
  pairs(a, b);
  auto got = run_op(enc::fxmul(3, 1, 2), a, b);
  for (std::size_t k = 0; k < a.size(); ++k)
    ASSERT_EQ(got[k], ref_fxmul(a[k], b[k])) << std::hex << a[k] << " " << b[k];
}

TEST(Insn, FxsqrtSpecExamples) { // FX-SQRT-1..3 example table
  std::vector<std::uint32_t> a = {0x00040000, 0x00020000, 0x00000001,
                                  0x7FFFFFFF, 0x00000000, 0xFFFF0000};
  std::vector<std::uint32_t> want = {0x00020000, 0x00016A09, 0x00000100,
                                     0x00B504F3, 0x00000000, 0x00000000};
  EXPECT_EQ(run_op(enc::fxsqrt(3, 1), a, a), want);
}

TEST(Insn, FxsqrtDefiningInequality) { // FX-SQRT-4
  std::vector<std::uint32_t> a, b;
  pairs(a, b);
  auto got = run_op(enc::fxsqrt(3, 1), a, b);
  for (std::size_t k = 0; k < a.size(); ++k) {
    if (s32(a[k]) <= 0) {
      ASSERT_EQ(got[k], 0u) << std::hex << a[k]; // FX-SQRT-2/3
      continue;
    }
    u128 r = static_cast<u128>(static_cast<std::uint64_t>(s32(a[k]))) << 16;
    u128 s = got[k];
    ASSERT_TRUE(s * s <= r && r < (s + 1) * (s + 1)) << std::hex << a[k];
  }
}

TEST(Insn, FxrsqrtSpecExamples) { // FX-RSQRT-1..3 example table
  std::vector<std::uint32_t> a = {0x00040000, 0x00010000, 0x00000001,
                                  0x00020000, 0x7FFFFFFF, 0x00000000,
                                  0xFFFF0000};
  std::vector<std::uint32_t> want = {0x00008000, 0x00010000, 0x01000000,
                                     0x0000B504, 0x0000016A, 0x7FFFFFFF,
                                     0x7FFFFFFF};
  EXPECT_EQ(run_op(enc::fxrsqrt(3, 1), a, a), want);
}

TEST(Insn, FxrsqrtDefiningInequality) { // FX-SQRT-4 (rsqrt form)
  std::vector<std::uint32_t> a, b;
  pairs(a, b);
  auto got = run_op(enc::fxrsqrt(3, 1), a, b);
  const u128 two48 = static_cast<u128>(1) << 48;
  for (std::size_t k = 0; k < a.size(); ++k) {
    if (s32(a[k]) <= 0) {
      ASSERT_EQ(got[k], 0x7FFFFFFFu) << std::hex << a[k]; // FX-RSQRT-2/3
      continue;
    }
    u128 av = static_cast<std::uint32_t>(s32(a[k]));
    u128 r = got[k];
    ASSERT_TRUE(r * r * av <= two48 && two48 < (r + 1) * (r + 1) * av)
        << std::hex << a[k];
  }
}

TEST(Insn, MinMaxSpecExamplesAndEdges) { // FX-MIN-1, FX-MAX-1, FX-CLAMP-1
  std::vector<std::uint32_t> a = {0x00010000, 0x00010000, 0x80000000};
  std::vector<std::uint32_t> b = {0xFFFF0000, 0xFFFF0000, 0x7FFFFFFF};
  auto mn = run_op(enc::min(3, 1, 2), a, b);
  auto mx = run_op(enc::max(3, 1, 2), a, b);
  EXPECT_EQ(mn[0], 0xFFFF0000u);
  EXPECT_EQ(mx[1], 0x00010000u);
  EXPECT_EQ(mx[2], 0x7FFFFFFFu);
  std::vector<std::uint32_t> pa, pb;
  pairs(pa, pb);
  auto gmn = run_op(enc::min(3, 1, 2), pa, pb);
  auto gmx = run_op(enc::max(3, 1, 2), pa, pb);
  for (std::size_t k = 0; k < pa.size(); ++k) {
    ASSERT_EQ(gmn[k], s32(pa[k]) <= s32(pb[k]) ? pa[k] : pb[k]);
    ASSERT_EQ(gmx[k], s32(pa[k]) >= s32(pb[k]) ? pa[k] : pb[k]);
  }
}

// gpu_isa.md 3.5: fxabs(a) = MAX(a, SUB(x0, a)), including FX-ABS-2.
TEST(Insn, FxabsViaMaxEquivalence) {
  std::vector<std::uint32_t> a, b;
  pairs(a, b);
  Gpu g(params());
  for (std::size_t k = 0; k < a.size(); ++k)
    wr32(g, kInA + 4 * static_cast<std::uint32_t>(k), a[k]);
  Prog p;
  p << enc::sreg(5, 0) << enc::slli(6, 5, 2) << enc::li(7, kInA)
    << enc::add(8, 7, 6) << enc::lw(1, 8, 0) << enc::sub(2, 0, 1)
    << enc::max(3, 1, 2) << enc::li(7, kOut) << enc::add(8, 7, 6)
    << enc::sw(3, 8, 0) << enc::kExit;
  auto r = launch(g, p, static_cast<std::uint32_t>(a.size()));
  ASSERT_FALSE(r.error());
  for (std::size_t k = 0; k < a.size(); ++k) {
    std::int64_t x = s32(a[k]);
    std::uint32_t want =
        x >= 0 ? a[k] : static_cast<std::uint32_t>(-x); // FX-ABS-1 (wrap32)
    ASSERT_EQ(rd32(g, kOut + 4 * static_cast<std::uint32_t>(k)), want);
  }
  // FX-ABS-2 explicitly.
  EXPECT_EQ(run_op(enc::max(3, 1, 2), {0x80000000}, {0x80000000})[0],
            0x80000000u);
}

// ------------------------------------------------------- RV32I/M register

TEST(Insn, RegisterRegisterOps) {
  std::vector<std::uint32_t> a, b;
  pairs(a, b);
  struct Case {
    const char *name;
    std::uint32_t word;
    std::uint32_t (*f)(std::uint32_t, std::uint32_t);
  };
  const Case cases[] = {
      {"add", enc::add(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) { return x + y; }},
      {"sub", enc::sub(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) { return x - y; }},
      {"sll", enc::sll(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) { return x << (y % 32); }},
      {"srl", enc::srl(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) { return x >> (y % 32); }},
      {"sra", enc::sra(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) {
         // floor(x / 2^k) (FX-SHR-1), computed by division on int64.
         std::int64_t v = static_cast<std::int32_t>(x);
         std::int64_t d = std::int64_t{1} << (y % 32);
         std::int64_t q = v / d;
         if ((v % d) != 0 && v < 0)
           --q;
         return static_cast<std::uint32_t>(q);
       }},
      {"slt", enc::slt(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) {
         return static_cast<std::uint32_t>(static_cast<std::int32_t>(x) <
                                           static_cast<std::int32_t>(y));
       }},
      {"sltu", enc::sltu(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) {
         return static_cast<std::uint32_t>(x < y);
       }},
      {"xor", enc::xor_(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) { return x ^ y; }},
      {"or", enc::or_(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) { return x | y; }},
      {"and", enc::and_(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) { return x & y; }},
      {"mul", enc::mul(3, 1, 2),
       [](std::uint32_t x, std::uint32_t y) {
         return static_cast<std::uint32_t>(static_cast<std::uint64_t>(x) *
                                           y); // ISA-BASE-2
       }},
  };
  for (const auto &c : cases) {
    auto got = run_op(c.word, a, b);
    for (std::size_t k = 0; k < a.size(); ++k)
      ASSERT_EQ(got[k], c.f(a[k], b[k]))
          << c.name << " " << std::hex << a[k] << " " << b[k];
  }
  // A few MUL edge values written out (low 32 bits of the product).
  auto m = run_op(enc::mul(3, 1, 2), {0x80000000, 0xFFFFFFFF, 0x00010000, 7},
                  {0xFFFFFFFF, 0xFFFFFFFF, 0x00010000, 0xFFFFFFFD});
  EXPECT_EQ(m, (std::vector<std::uint32_t>{0x80000000, 1, 0, 0xFFFFFFEB}));
}

TEST(Insn, RegisterImmediateOps) {
  std::vector<std::uint32_t> a, dummy;
  pairs(a, dummy);
  a.resize(256);
  const std::int32_t imms[] = {0, 1, -1, 2047, -2048, 0x555, -0x556, 16, 31};
  for (std::int32_t imm : imms) {
    auto u = static_cast<std::uint32_t>(imm);
    struct Case {
      const char *name;
      std::uint32_t word;
      std::uint32_t (*f)(std::uint32_t, std::uint32_t);
    };
    const Case cases[] = {
        {"addi", enc::addi(3, 1, imm),
         [](std::uint32_t x, std::uint32_t y) { return x + y; }},
        {"slti", enc::slti(3, 1, imm),
         [](std::uint32_t x, std::uint32_t y) {
           return static_cast<std::uint32_t>(static_cast<std::int32_t>(x) <
                                             static_cast<std::int32_t>(y));
         }},
        {"sltiu", enc::sltiu(3, 1, imm),
         [](std::uint32_t x, std::uint32_t y) {
           return static_cast<std::uint32_t>(x < y);
         }},
        {"xori", enc::xori(3, 1, imm),
         [](std::uint32_t x, std::uint32_t y) { return x ^ y; }},
        {"ori", enc::ori(3, 1, imm),
         [](std::uint32_t x, std::uint32_t y) { return x | y; }},
        {"andi", enc::andi(3, 1, imm),
         [](std::uint32_t x, std::uint32_t y) { return x & y; }},
    };
    for (const auto &c : cases) {
      auto got = run_op(c.word, a, a);
      for (std::size_t k = 0; k < a.size(); ++k)
        ASSERT_EQ(got[k], c.f(a[k], u)) << c.name << " imm " << imm;
    }
  }
  for (unsigned sh = 0; sh < 32; ++sh) {
    auto gl = run_op(enc::slli(3, 1, sh), a, a);
    auto gr = run_op(enc::srli(3, 1, sh), a, a);
    auto ga = run_op(enc::srai(3, 1, sh), a, a);
    for (std::size_t k = 0; k < a.size(); ++k) {
      ASSERT_EQ(gl[k], a[k] << sh);
      ASSERT_EQ(gr[k], a[k] >> sh);
      std::uint32_t sign =
          (a[k] & 0x80000000u) && sh ? ~(0xFFFFFFFFu >> sh) : 0;
      ASSERT_EQ(ga[k], (a[k] >> sh) | sign) << "srai " << sh;
    }
  }
}

// fixed_point.md shift examples through SRA/SLL (gpu_isa.md 3.5).
TEST(Insn, ShiftSpecExamples) {
  EXPECT_EQ(run_op(enc::sll(3, 1, 2), {0x00010000}, {33})[0], 0x00020000u);
  EXPECT_EQ(run_op(enc::sra(3, 1, 2), {0xFFFFFFFD}, {1})[0], 0xFFFFFFFEu);
  EXPECT_EQ(run_op(enc::sra(3, 1, 2), {0xFFFFFFFF}, {1})[0], 0xFFFFFFFFu);
  EXPECT_EQ(run_op(enc::sra(3, 1, 2), {0x80000000}, {31})[0], 0xFFFFFFFFu);
  EXPECT_EQ(run_op(enc::sll(3, 1, 2), {0x40000000}, {1})[0], 0x80000000u);
  EXPECT_EQ(run_op(enc::srai(3, 1, 16), {0xFFFE8000}, {0})[0], 0xFFFFFFFEu);
}

// ------------------------------------------------ LUI, AUIPC, JAL, JALR

TEST(Insn, LuiAuipcJalJalr) {
  Gpu g(params());
  Prog p;
  p << enc::lui(10, 0xABCDE);         // 0x00
  p << enc::auipc(11, 0x00001);       // 0x04: 0x40000004 + 0x1000
  p << enc::auipc(12, 0xFFFFF);       // 0x08: 0x40000008 - 0x1000
  p << enc::jal(13, 8);               // 0x0C -> 0x14, x13 = 0x40000010
  p << enc::kExit;                    // 0x10 (skipped)
  p << enc::li(20, kImemBase + 0x24); // 0x14, 0x18
  p << enc::jalr(14, 20, 5);          // 0x1C -> 0x40000029 & ~1
  p << enc::kExit;                    // 0x20 (skipped)
  p << enc::kExit;                    // 0x24 (skipped)
  p << enc::li(21, kImemBase + 0x34); // 0x28, 0x2C
  p << enc::jalr(21, 21, 0);          // 0x30: rd == rs1 -> 0x34
  p << enc::sreg(5, 0) << enc::slli(5, 5, 2) << enc::li(6, kOut)
    << enc::add(5, 5, 6);
  for (unsigned k = 0; k < 6; ++k)
    p << enc::sw(10 + (k < 5 ? k : 11), 5,
                 static_cast<std::int32_t>(k) * 0x100);
  p << enc::kExit;
  auto r = launch(g, p, 32);
  ASSERT_FALSE(r.error()) << r.err_code << " " << std::hex << r.err_pc;
  for (std::uint32_t l = 0; l < 32; ++l) {
    std::uint32_t b = kOut + 4 * l;
    EXPECT_EQ(rd32(g, b + 0x000), 0xABCDE000u);
    EXPECT_EQ(rd32(g, b + 0x100), 0x40001004u); // ISA-BASE-4
    EXPECT_EQ(rd32(g, b + 0x200), 0x3FFFF008u);
    EXPECT_EQ(rd32(g, b + 0x300), 0x40000010u); // ISA-CF-7
    EXPECT_EQ(rd32(g, b + 0x400), 0x40000020u); // ISA-CF-8 link
    EXPECT_EQ(rd32(g, b + 0x500), 0x40000034u); // rd == rs1 link
  }
}

// ---------------------------------------------------------------- SREG

TEST(Insn, SregAllIdsMultiWarp) { // ISA-CUST-8
  Gpu g(params());
  Prog p;
  p << enc::sreg(5, 0) << enc::slli(6, 5, 2) << enc::li(7, kOut)
    << enc::add(8, 7, 6);
  for (unsigned id = 0; id < 5; ++id) {
    // Each id's table is 0x200 bytes further (immediates are 12-bit signed).
    p << enc::sreg(9, id) << enc::sw(9, 8, 0) << enc::addi(8, 8, 0x200);
  }
  p << enc::kExit;
  const std::uint32_t threads = 128, argp = 0x8003ABC0;
  auto r = launch(g, p.bytes(), threads, kImemBase, argp);
  ASSERT_FALSE(r.error());
  for (std::uint32_t t = 0; t < threads; ++t) {
    std::uint32_t b = kOut + 4 * t;
    EXPECT_EQ(rd32(g, b), t);               // TID
    EXPECT_EQ(rd32(g, b + 0x200), t % 32);  // LANE
    EXPECT_EQ(rd32(g, b + 0x400), t / 32);  // WARP
    EXPECT_EQ(rd32(g, b + 0x600), threads); // NTHREADS
    EXPECT_EQ(rd32(g, b + 0x800), argp);    // ARGPTR
  }
}

// --------------------------------------------------- ISA-LANE-1..3

TEST(Insn, InactiveLanesUnchangedAndX0) {
  Gpu g(params());
  Cf11Checker chk;
  chk.install(g);
  Prog p;
  // x10 = 7 in all lanes; lanes >= 16 park at the branch (break rule) and
  // must keep x10 = 7 while lanes < 16 overwrite it (ISA-LANE-1).
  p << enc::addi(10, 0, 7) << enc::sreg(1, 1) << enc::addi(2, 0, 16);
  p << enc::ssy(5 * 4);       // 0x0C -> 0x20
  p << enc::bge(1, 2, 4 * 4); // 0x10 -> 0x20 (parks lanes >= 16)
  p << enc::addi(10, 0, 99);  // 0x14
  p << enc::sreg(0, 0);       // 0x18 write to x0 (ISA-LANE-2)
  p << enc::addi(0, 0, 5);    // 0x1C
  p << enc::kJoin;            // 0x20
  p << enc::sreg(5, 0) << enc::slli(5, 5, 2) << enc::li(6, kOut)
    << enc::add(5, 5, 6) << enc::sw(10, 5, 0) << enc::sw(0, 5, 0x200)
    << enc::kExit;
  auto r = launch(g, p, 32);
  ASSERT_FALSE(r.error());
  for (std::uint32_t l = 0; l < 32; ++l) {
    EXPECT_EQ(rd32(g, kOut + 4 * l), l < 16 ? 99u : 7u) << l;
    EXPECT_EQ(rd32(g, kOut + 0x200 + 4 * l), 0u) << l;
  }
  EXPECT_GT(chk.checked, 0u);
}

TEST(Insn, InactiveLanesCannotFault) { // ISA-LANE-3
  Gpu g(params());
  Prog p;
  // Lanes >= 16 hold a bad address and a different JALR target, but are
  // inactive when the LW and JALR execute.
  // Values are made branch-free: t = lane >> 4 (0 or 1).
  p << enc::sreg(1, 1) << enc::addi(2, 0, 16); // 0x00, 0x04
  p << enc::srli(9, 1, 4);                     // 0x08 t
  p << enc::li(10, 3u - kInA);                 // 0x0C, 0x10
  p << enc::mul(11, 9, 10);                    // 0x14
  p << enc::li(3, kInA);                       // 0x18, 0x1C
  p << enc::add(3, 3, 11);           // 0x20 lanes >= 16: x3 = 3 (misaligned)
  p << enc::slli(12, 9, 3);          // 0x24
  p << enc::li(4, kImemBase + 0x44); // 0x28, 0x2C
  p << enc::add(4, 4, 12);           // 0x30 lanes >= 16: other JALR target
  p << enc::ssy(0x48 - 0x34);        // 0x34
  p << enc::bge(1, 2, 0x48 - 0x38);  // 0x38 lanes >= 16 park until 0x48
  p << enc::lw(5, 3, 0);             // 0x3C
  p << enc::jalr(0, 4, 0);           // 0x40 -> 0x44
  p << enc::kNop;                    // 0x44
  p << enc::kJoin;                   // 0x48
  p << enc::kExit;                   // 0x4C
  auto r = launch(g, p, 32);
  EXPECT_TRUE(r.done());
  EXPECT_FALSE(r.error()) << r.err_code << " pc " << std::hex << r.err_pc;
}

// ----------------------------------------------------------- LW / SW

TEST(Insn, LoadStoreBasics) { // ISA-MEM-1, ISA-MEM-5, ISA-MEM-6
  Gpu g(params());
  Prog p;
  p << enc::sreg(1, 1) << enc::slli(2, 1, 2) << enc::li(3, kOut + 0x800)
    << enc::add(4, 3, 2);
  p << enc::sw(1, 4, -0x800); // out[l] = l (negative offset)
  p << enc::lw(5, 4, -0x800); // ISA-MEM-6: read own store
  p << enc::addi(5, 5, 100) << enc::sw(5, 4, 0x7FC);
  p << enc::li(6, kOut2) << enc::sw(1, 6, 0); // all lanes, same address
  p << enc::kExit;
  auto r = launch(g, p, 32);
  ASSERT_FALSE(r.error());
  for (std::uint32_t l = 0; l < 32; ++l) {
    EXPECT_EQ(rd32(g, kOut + 4 * l), l);
    EXPECT_EQ(rd32(g, kOut + 0xFFC + 4 * l), l + 100);
  }
  EXPECT_EQ(rd32(g, kOut2), 31u); // ISA-MEM-5: highest lane wins
}

TEST(Insn, LoadStoreRamBoundsAndWrap) { // ISA-MEM-1/3, MM-RAM-1
  Gpu g(params());
  wr32(g, 0x8003FFFC, 0xCAFEF00D);
  wr32(g, 0x80000000, 0x12345678);
  Prog p;
  p << enc::li(1, 0x8003FFFC) << enc::lw(2, 1, 0);   // last RAM word
  p << enc::li(3, 0x80000010) << enc::lw(4, 3, -16); // RAM_BASE via offset
  p << enc::sw(2, 3, 0x100) << enc::sw(4, 3, 0x104) << enc::kExit;
  auto r = launch(g, p, 32);
  ASSERT_FALSE(r.error());
  EXPECT_EQ(rd32(g, 0x80000110), 0xCAFEF00Du);
  EXPECT_EQ(rd32(g, 0x80000114), 0x12345678u);
}
