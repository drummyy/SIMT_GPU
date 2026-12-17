// Test helpers: a small instruction encoder (checked against riscv64-elf-as in
// test_decode.cpp), launch through the register interface, and an observer that
// asserts the ISA-CF-11 invariant on every executed instruction.
#pragma once

#include "gpu.hpp"
#include "params.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace tst {

using namespace tinysimt;

inline Params params() { return Params::load(Params::default_path()); }

// ------------------------------------------------------------- encoder
namespace enc {
inline std::uint32_t r(std::uint32_t f7, std::uint32_t rs2, std::uint32_t rs1,
                       std::uint32_t f3, std::uint32_t rd, std::uint32_t op) {
  return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}
inline std::uint32_t i(std::int32_t imm, std::uint32_t rs1, std::uint32_t f3,
                       std::uint32_t rd, std::uint32_t op) {
  return ((static_cast<std::uint32_t>(imm) & 0xFFFu) << 20) | (rs1 << 15) |
         (f3 << 12) | (rd << 7) | op;
}
inline std::uint32_t s(std::int32_t imm, std::uint32_t rs2, std::uint32_t rs1,
                       std::uint32_t f3, std::uint32_t op) {
  auto u = static_cast<std::uint32_t>(imm);
  return (((u >> 5) & 0x7Fu) << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) |
         ((u & 0x1Fu) << 7) | op;
}
inline std::uint32_t b(std::int32_t imm, std::uint32_t rs2, std::uint32_t rs1,
                       std::uint32_t f3, std::uint32_t op) {
  auto u = static_cast<std::uint32_t>(imm);
  return (((u >> 12) & 1u) << 31) | (((u >> 5) & 0x3Fu) << 25) | (rs2 << 20) |
         (rs1 << 15) | (f3 << 12) | (((u >> 1) & 0xFu) << 8) |
         (((u >> 11) & 1u) << 7) | op;
}
inline std::uint32_t u(std::uint32_t imm20, std::uint32_t rd,
                       std::uint32_t op) {
  return (imm20 << 12) | (rd << 7) | op;
}
inline std::uint32_t j(std::int32_t imm, std::uint32_t rd) {
  auto v = static_cast<std::uint32_t>(imm);
  return (((v >> 20) & 1u) << 31) | (((v >> 1) & 0x3FFu) << 21) |
         (((v >> 11) & 1u) << 20) | (((v >> 12) & 0xFFu) << 12) | (rd << 7) |
         0x6Fu;
}
// RV32I/M
inline std::uint32_t lui(unsigned rd, std::uint32_t imm20) {
  return u(imm20, rd, 0x37);
}
inline std::uint32_t auipc(unsigned rd, std::uint32_t imm20) {
  return u(imm20, rd, 0x17);
}
inline std::uint32_t jal(unsigned rd, std::int32_t off) { return j(off, rd); }
inline std::uint32_t jalr(unsigned rd, unsigned rs1, std::int32_t imm) {
  return i(imm, rs1, 0, rd, 0x67);
}
inline std::uint32_t beq(unsigned a, unsigned c, std::int32_t off) {
  return b(off, c, a, 0, 0x63);
}
inline std::uint32_t bne(unsigned a, unsigned c, std::int32_t off) {
  return b(off, c, a, 1, 0x63);
}
inline std::uint32_t blt(unsigned a, unsigned c, std::int32_t off) {
  return b(off, c, a, 4, 0x63);
}
inline std::uint32_t bge(unsigned a, unsigned c, std::int32_t off) {
  return b(off, c, a, 5, 0x63);
}
inline std::uint32_t bltu(unsigned a, unsigned c, std::int32_t off) {
  return b(off, c, a, 6, 0x63);
}
inline std::uint32_t bgeu(unsigned a, unsigned c, std::int32_t off) {
  return b(off, c, a, 7, 0x63);
}
inline std::uint32_t lw(unsigned rd, unsigned rs1, std::int32_t imm) {
  return i(imm, rs1, 2, rd, 0x03);
}
inline std::uint32_t sw(unsigned rs2, unsigned rs1, std::int32_t imm) {
  return s(imm, rs2, rs1, 2, 0x23);
}
inline std::uint32_t addi(unsigned rd, unsigned rs1, std::int32_t imm) {
  return i(imm, rs1, 0, rd, 0x13);
}
inline std::uint32_t slti(unsigned rd, unsigned rs1, std::int32_t imm) {
  return i(imm, rs1, 2, rd, 0x13);
}
inline std::uint32_t sltiu(unsigned rd, unsigned rs1, std::int32_t imm) {
  return i(imm, rs1, 3, rd, 0x13);
}
inline std::uint32_t xori(unsigned rd, unsigned rs1, std::int32_t imm) {
  return i(imm, rs1, 4, rd, 0x13);
}
inline std::uint32_t ori(unsigned rd, unsigned rs1, std::int32_t imm) {
  return i(imm, rs1, 6, rd, 0x13);
}
inline std::uint32_t andi(unsigned rd, unsigned rs1, std::int32_t imm) {
  return i(imm, rs1, 7, rd, 0x13);
}
inline std::uint32_t slli(unsigned rd, unsigned rs1, unsigned sh) {
  return r(0, sh, rs1, 1, rd, 0x13);
}
inline std::uint32_t srli(unsigned rd, unsigned rs1, unsigned sh) {
  return r(0, sh, rs1, 5, rd, 0x13);
}
inline std::uint32_t srai(unsigned rd, unsigned rs1, unsigned sh) {
  return r(0x20, sh, rs1, 5, rd, 0x13);
}
#define TST_R(name, f7, f3)                                                    \
  inline std::uint32_t name(unsigned rd, unsigned rs1, unsigned rs2) {         \
    return r(f7, rs2, rs1, f3, rd, 0x33);                                      \
  }
TST_R(add, 0, 0)
TST_R(sub, 0x20, 0)
TST_R(sll, 0, 1)
TST_R(slt, 0, 2)
TST_R(sltu, 0, 3)
TST_R(xor_, 0, 4)
TST_R(srl, 0, 5)
TST_R(sra, 0x20, 5)
TST_R(or_, 0, 6)
TST_R(and_, 0, 7)
TST_R(mul, 1, 0)
#undef TST_R
// Custom (gpu_isa.md 3.3)
inline std::uint32_t fxmul(unsigned rd, unsigned rs1, unsigned rs2) {
  return r(0, rs2, rs1, 1, rd, 0x0B);
}
inline std::uint32_t fxsqrt(unsigned rd, unsigned rs1) {
  return r(1, 0, rs1, 1, rd, 0x0B);
}
inline std::uint32_t fxrsqrt(unsigned rd, unsigned rs1) {
  return r(2, 0, rs1, 1, rd, 0x0B);
}
inline std::uint32_t min(unsigned rd, unsigned rs1, unsigned rs2) {
  return r(3, rs2, rs1, 1, rd, 0x0B);
}
inline std::uint32_t max(unsigned rd, unsigned rs1, unsigned rs2) {
  return r(4, rs2, rs1, 1, rd, 0x0B);
}
inline std::uint32_t ssy(std::int32_t off) { return b(off, 0, 0, 0, 0x0B); }
inline std::uint32_t sreg(unsigned rd, unsigned id) {
  return i(static_cast<std::int32_t>(id), 0, 2, rd, 0x0B);
}
inline constexpr std::uint32_t kJoin = 0x0000300Bu;
inline constexpr std::uint32_t kExit = 0x0010300Bu;
inline constexpr std::uint32_t kNop = 0x00000013u;
// Load a full 32-bit constant: lui + addi (2 words).
inline std::vector<std::uint32_t> li(unsigned rd, std::uint32_t v) {
  std::uint32_t lo = v & 0xFFFu;
  std::uint32_t hi = (v >> 12) + ((lo & 0x800u) ? 1u : 0u);
  std::int32_t slo = static_cast<std::int32_t>(lo << 20) >> 20;
  return {lui(rd, hi & 0xFFFFFu), addi(rd, rd, slo)};
}
} // namespace enc

// A program is a list of words placed at IMEM offset 0.
struct Prog {
  std::vector<std::uint32_t> w;
  Prog &operator<<(std::uint32_t x) {
    w.push_back(x);
    return *this;
  }
  Prog &operator<<(const std::vector<std::uint32_t> &xs) {
    w.insert(w.end(), xs.begin(), xs.end());
    return *this;
  }
  std::uint32_t pc() const {
    return kImemBase + 4u * static_cast<std::uint32_t>(w.size());
  }
  std::vector<std::uint8_t> bytes() const {
    std::vector<std::uint8_t> b;
    for (auto x : w)
      for (int k = 0; k < 4; ++k)
        b.push_back(static_cast<std::uint8_t>(x >> (8 * k)));
    return b;
  }
};

inline std::vector<std::uint8_t> read_asm(const std::string &name) {
  std::string path = std::string(TINYSIMT_ASM_DIR) + "/" + name + ".bin";
  std::ifstream f(path, std::ios::binary);
  if (!f)
    ADD_FAILURE() << "missing assembled kernel " << path;
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
}

inline std::vector<std::uint32_t> words(const std::vector<std::uint8_t> &b) {
  std::vector<std::uint32_t> w;
  for (std::size_t k = 0; k + 3 < b.size(); k += 4)
    w.push_back(std::uint32_t{b[k]} | (std::uint32_t{b[k + 1]} << 8) |
                (std::uint32_t{b[k + 2]} << 16) |
                (std::uint32_t{b[k + 3]} << 24));
  return w;
}

// Installs an observer that checks ISA-CF-11 after every instruction of a
// running warp and counts instructions. Independent of the Executor's own
// internal check.
struct Cf11Checker {
  std::uint64_t checked = 0;
  void install(Gpu &g) {
    g.set_observer([this](const TraceEvent &e) {
      if (e.info->fault != Fault::kNone || e.warp->exited)
        return;
      ++checked;
      EXPECT_NE(e.warp->active, 0u) << "ISA-CF-11: empty active mask";
      for (const auto &s : e.warp->stack)
        EXPECT_NE(s.mask, 0u) << "ISA-CF-11: empty stack mask";
    });
  }
};

struct LaunchResult {
  std::uint32_t status = 0;
  std::uint32_t err_code = 0;
  std::uint32_t err_pc = 0;
  std::uint32_t err_warp = 0;
  std::uint64_t cycles = 0;
  bool done() const { return status & reg::kStatusDone; }
  bool error() const { return status & reg::kStatusError; }
};

// Runs one launch through the register interface (LP-STEP-1..8). The kernel
// is written to IMEM with controller word stores (LP-STEP-2).
inline LaunchResult launch(Gpu &g, const std::vector<std::uint8_t> &kernel,
                           std::uint32_t threads,
                           std::uint32_t kernel_pc = kImemBase,
                           std::uint32_t arg_ptr = kArgBase,
                           const std::vector<std::uint32_t> &args = {},
                           std::uint64_t max_steps = 50'000'000) {
  auto kw = words(kernel);
  for (std::size_t k = 0; k < kw.size(); ++k)
    g.mmio_write(kImemBase + 4u * static_cast<std::uint32_t>(k), kw[k]);
  for (std::size_t k = 0; k < args.size(); ++k)
    g.mmio_write(kArgBase + 4u * static_cast<std::uint32_t>(k), args[k]);
  g.mmio_write(kGpuBase + reg::kKernelPc, kernel_pc);
  g.mmio_write(kGpuBase + reg::kNumThreads, threads);
  g.mmio_write(kGpuBase + reg::kArgPtr, arg_ptr);
  g.mmio_write(kGpuBase + reg::kCtrl, 1);
  std::uint64_t n = 0;
  while (!(g.mmio_read(kGpuBase + reg::kStatus) & reg::kStatusDone) &&
         n++ < max_steps)
    g.step();
  LaunchResult r;
  r.status = g.mmio_read(kGpuBase + reg::kStatus);
  r.err_code = g.mmio_read(kGpuBase + reg::kErrCode);
  r.err_pc = g.mmio_read(kGpuBase + reg::kErrPc);
  r.err_warp = g.mmio_read(kGpuBase + reg::kErrWarp);
  r.cycles = (std::uint64_t{g.mmio_read(kGpuBase + reg::kCyclesHi)} << 32) |
             g.mmio_read(kGpuBase + reg::kCyclesLo);
  return r;
}

inline LaunchResult launch(Gpu &g, const Prog &p, std::uint32_t threads,
                           std::uint32_t kernel_pc = kImemBase) {
  return launch(g, p.bytes(), threads, kernel_pc);
}

inline std::uint32_t rd32(Gpu &g, std::uint32_t addr) {
  return g.bus_read(addr, 4);
}
inline void wr32(Gpu &g, std::uint32_t addr, std::uint32_t v) {
  g.bus_write(addr, 4, v);
}

// Base addresses used by test kernels (inside RAM, away from FB/ARG).
inline constexpr std::uint32_t kInA = 0x80001000u;
inline constexpr std::uint32_t kInB = 0x80005000u;
inline constexpr std::uint32_t kOut = 0x80009000u;
inline constexpr std::uint32_t kOut2 = 0x8000D000u;

} // namespace tst
