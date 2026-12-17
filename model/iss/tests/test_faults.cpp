// Faults: ISA-MEM-2/3/9/10/11, MM-ACC-2, ISA-FAULT-1..4, BAD_LAUNCH
// (REG-LAUNCH-2, ISA-EXEC-1). Fault codes of control flow are in
// test_control.cpp, ILLEGAL_INSTR in test_decode.cpp.
#include "helpers.hpp"

using namespace tst;

namespace {

// One warp; lane l uses address base + l*4 except lane `bad_lane`, which uses
// `bad_addr` (and lane `bad_lane2` uses `bad_addr2` if >= 0). Executes LW or
// SW and returns the launch result.
LaunchResult mem_fault(Gpu &g, bool store, int bad_lane, std::uint32_t bad_addr,
                       int bad_lane2 = -1, std::uint32_t bad_addr2 = 0) {
  // Address table in RAM, indexed by lane.
  for (std::uint32_t l = 0; l < 32; ++l) {
    std::uint32_t a = kOut + 4 * l;
    if (static_cast<int>(l) == bad_lane)
      a = bad_addr;
    if (static_cast<int>(l) == bad_lane2)
      a = bad_addr2;
    wr32(g, kInA + 4 * l, a);
    wr32(g, kOut + 4 * l, 0xAAAA0000u + l);
  }
  Prog p;
  p << enc::sreg(1, 1) << enc::slli(2, 1, 2) << enc::li(3, kInA)
    << enc::add(3, 3, 2) << enc::lw(4, 3, 0) // x4 = address
    << enc::addi(5, 0, 0x55);                // value to store / sentinel
  p << enc::addi(6, 0, 0x77);                // rd of the LW keeps 0x77
  p << (store ? enc::sw(5, 4, 0) : enc::lw(6, 4, 0)); // offset 0x20
  p << enc::kExit;
  return launch(g, p, 32);
}

constexpr std::uint32_t kFaultPc = kImemBase + 0x20;

} // namespace

TEST(Faults, MisalignedLoadAndStore) { // ISA-MEM-2
  for (bool st : {false, true}) {
    for (std::uint32_t off : {1u, 2u, 3u}) {
      Gpu g(params());
      auto r = mem_fault(g, st, 7, kOut + 0x100 + off);
      EXPECT_EQ(r.err_code, 2u);
      EXPECT_EQ(r.err_pc, kFaultPc);
      EXPECT_EQ(r.err_warp, 0u);
      EXPECT_TRUE(r.done() && r.error());
    }
  }
}

TEST(Faults, AccessOutsideRam) { // ISA-MEM-3, MM-ACC-2
  const std::uint32_t ram_end = kRamBase + params().ram_size;
  const std::uint32_t bad[] = {
      ram_end,                 // first word past RAM
      kRamBase - 4,            // just below RAM
      kGpuBase,                // GPU registers (ID)
      kGpuBase + reg::kStatus, // GPU registers
      kImemBase,               // IMEM
      kImemBase + 0x100,       // IMEM
      0x00000000u,             // unmapped
      0xFFFFFFFCu,             // unmapped (top)
  };
  for (bool st : {false, true})
    for (std::uint32_t a : bad) {
      Gpu g(params());
      auto r = mem_fault(g, st, 0, a);
      EXPECT_EQ(r.err_code, 3u) << std::hex << a;
      EXPECT_EQ(r.err_pc, kFaultPc);
    }
}

TEST(Faults, MisalignedBeatsAccessInOneLane) { // ISA-MEM-9
  for (bool st : {false, true}) {
    Gpu g(params());
    auto r = mem_fault(g, st, 3, kImemBase + 2); // misaligned and outside RAM
    EXPECT_EQ(r.err_code, 2u);
  }
}

TEST(Faults, LowestFaultingLaneDecides) { // ISA-MEM-10
  for (bool st : {false, true}) {
    {
      Gpu g(params());
      auto r = mem_fault(g, st, 3, kGpuBase /*ACCESS*/, 5, kOut + 1 /*MIS*/);
      EXPECT_EQ(r.err_code, 3u);
    }
    {
      Gpu g(params());
      auto r = mem_fault(g, st, 2, kOut + 2 /*MIS*/, 9, 0 /*ACCESS*/);
      EXPECT_EQ(r.err_code, 2u);
    }
    {
      Gpu g(params());
      auto r = mem_fault(g, st, 31, 0x10 /*ACCESS*/, 30, kOut + 3 /*MIS*/);
      EXPECT_EQ(r.err_code, 2u); // lane 30 is lower
    }
  }
}

// ISA-MEM-11: a faulting SW stores nothing for any lane. (Single warp, so
// RAM is meaningful here; ISA-FAULT-4 concerns other warps.)
TEST(Faults, FaultingStoreHasNoEffect) {
  Gpu g(params());
  auto r = mem_fault(g, true, 31, kOut + 0x81); // only lane 31 bad
  ASSERT_EQ(r.err_code, 2u);
  for (std::uint32_t l = 0; l < 31; ++l)
    EXPECT_EQ(rd32(g, kOut + 4 * l), 0xAAAA0000u + l) << l;
}

// ISA-MEM-11: a faulting LW writes rd in no lane. Observed through the
// observer, since the launch ends.
TEST(Faults, FaultingLoadWritesNoRegister) {
  Gpu g(params());
  bool seen = false;
  g.set_observer([&](const TraceEvent &e) {
    if (e.info->fault == Fault::kNone)
      return;
    seen = true;
    for (unsigned l = 0; l < 32; ++l)
      EXPECT_EQ(e.warp->x[l][6], 0x77u) << l;
    EXPECT_EQ(e.warp->pc, kFaultPc); // instruction had no effect
  });
  auto r = mem_fault(g, false, 0, kGpuBase);
  EXPECT_EQ(r.err_code, 3u);
  EXPECT_TRUE(seen);
}

// ISA-FAULT-3: ERR_WARP is the global id of the faulting warp.
TEST(Faults, ErrWarpIdentifiesFaultingWarp) {
  for (auto order : {DispatchOrder::kInOrder, DispatchOrder::kReverse,
                     DispatchOrder::kRandom}) {
    Gpu g(params());
    g.set_dispatch(order, 7, 4);
    Prog p;
    p << enc::sreg(1, 2) << enc::addi(2, 0, 5) // warp id, 5
      << enc::bne(1, 2, 8)                     // 0x08 warps != 5 skip
      << 0xFFFFFFFFu                           // 0x0C illegal (warp 5 only)
      << enc::kExit;                           // 0x10
    auto r = launch(g, p, 32 * 12);
    EXPECT_EQ(r.err_code, 1u);
    EXPECT_EQ(r.err_pc, kImemBase + 0x0C);
    EXPECT_EQ(r.err_warp, 5u);
  }
}

// REG-LAUNCH-2 / ISA-EXEC-1: every invalid-launch condition.
TEST(Faults, BadLaunch) {
  const std::uint32_t imem_end = kImemBase + params().imem_size;
  struct Case {
    std::uint32_t kpc, nt;
    const char *what;
  };
  const Case cases[] = {
      {kImemBase, 0, "NUM_THREADS == 0"},
      {kImemBase, 33, "NUM_THREADS not a multiple of 32"},
      {kImemBase, 31, "NUM_THREADS < 32"},
      {kImemBase, 0xFFFFFFFF, "NUM_THREADS = 2^32-1"},
      {kImemBase + 2, 32, "KERNEL_PC misaligned"},
      {imem_end, 32, "KERNEL_PC = end of IMEM"},
      {kImemBase - 4, 32, "KERNEL_PC below IMEM"},
      {kRamBase, 32, "KERNEL_PC in RAM"},
      {0, 32, "KERNEL_PC = 0"},
  };
  for (const auto &c : cases) {
    Gpu g(params());
    // A previous good launch leaves CYCLES nonzero; BAD_LAUNCH must set 0.
    Prog ok;
    ok << enc::kExit;
    auto r0 = launch(g, ok, 64);
    ASSERT_TRUE(r0.done() && !r0.error());
    ASSERT_GT(r0.cycles, 0u);
    g.mmio_write(kGpuBase + reg::kKernelPc, c.kpc);
    g.mmio_write(kGpuBase + reg::kNumThreads, c.nt);
    g.mmio_write(kGpuBase + reg::kCtrl, 1);
    // The next STATUS read after START: DONE=1, ERROR=1, BUSY=0.
    EXPECT_EQ(g.mmio_read(kGpuBase + reg::kStatus),
              reg::kStatusDone | reg::kStatusError)
        << c.what;
    EXPECT_EQ(g.mmio_read(kGpuBase + reg::kErrCode), 9u) << c.what;
    EXPECT_EQ(g.mmio_read(kGpuBase + reg::kErrPc), c.kpc) << c.what;
    EXPECT_EQ(g.mmio_read(kGpuBase + reg::kErrWarp), 0u) << c.what;
    EXPECT_EQ(g.mmio_read(kGpuBase + reg::kCyclesLo), 0u) << c.what;
    EXPECT_EQ(g.mmio_read(kGpuBase + reg::kCyclesHi), 0u) << c.what;
    EXPECT_FALSE(g.busy());
    // No warp ran: stepping does nothing.
    g.step();
    EXPECT_EQ(g.exec_stats().warp_insts, 0u);
  }
}

// REG-LAUNCH-2 boundary: the last IMEM word is a valid KERNEL_PC.
TEST(Faults, LastImemWordIsValidKernelPc) {
  Gpu g(params());
  const std::uint32_t last = kImemBase + params().imem_size - 4;
  g.load_imem(params().imem_size - 4, {0x0B, 0x30, 0x10, 0x00}); // exit
  g.mmio_write(kGpuBase + reg::kKernelPc, last);
  g.mmio_write(kGpuBase + reg::kNumThreads, 32);
  g.mmio_write(kGpuBase + reg::kCtrl, 1);
  EXPECT_TRUE(g.busy());
  EXPECT_TRUE(g.run_until_done(100));
  EXPECT_EQ(g.mmio_read(kGpuBase + reg::kStatus), reg::kStatusDone);
}

// REG-LAUNCH-3: large thread counts are valid (only the first steps run).
TEST(Faults, LargeThreadCountIsValid) {
  Gpu g(params());
  Prog p;
  p << enc::kExit;
  auto kw = p.bytes();
  g.load_imem(0, kw);
  g.mmio_write(kGpuBase + reg::kKernelPc, kImemBase);
  g.mmio_write(kGpuBase + reg::kNumThreads, 0xFFFFFFE0u);
  g.mmio_write(kGpuBase + reg::kCtrl, 1);
  EXPECT_TRUE(g.busy());
  g.run_until_done(1000);
  EXPECT_TRUE(g.busy()); // 134M warps: still running
  EXPECT_EQ(g.exec_stats().warp_insts, 1000u);
}
