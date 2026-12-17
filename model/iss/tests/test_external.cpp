// ADR 0003 section 2.1 (roadmap G2): RAM backend and externally timed mode.
// The gem5 GPU model uses both; these tests pin down that neither changes what
// the ISS computes: every case is compared against the ISS's own functional
// mode with its internal RAM.
#include "helpers.hpp"

#include <algorithm>
#include <memory>

using namespace tst;

namespace {

constexpr std::uint32_t kThreads = 32 * 40;

// A RAM backend over a plain byte array, counting accesses.
struct VecBackend : RamBackend {
  explicit VecBackend(std::uint32_t size) : bytes(size, 0) {}
  std::uint32_t read(std::uint32_t addr, unsigned n) override {
    ++reads;
    std::uint32_t v = 0;
    for (unsigned i = 0; i < n; ++i)
      v |= std::uint32_t{bytes[addr - kRamBase + i]} << (8 * i);
    return v;
  }
  void write(std::uint32_t addr, unsigned n, std::uint32_t v) override {
    ++writes;
    for (unsigned i = 0; i < n; ++i)
      bytes[addr - kRamBase + i] = static_cast<std::uint8_t>(v >> (8 * i));
  }
  std::vector<std::uint8_t> bytes;
  std::uint64_t reads = 0;
  std::uint64_t writes = 0;
};

struct Ref {
  std::vector<std::uint8_t> ram;
  LaunchResult r;
  ExecStats stats;
};

// The reference: functional mode, internal RAM, in-order dispatch.
Ref functional_ref(const std::vector<std::uint8_t> &kernel,
                   std::uint32_t threads,
                   const std::vector<std::uint32_t> &args) {
  const Params p = params();
  Gpu g(p);
  LaunchResult r = launch(g, kernel, threads, kImemBase, kArgBase, args);
  return {g.dump_ram(kRamBase, p.ram_size), r, g.exec_stats()};
}

// Starts a launch in externally timed mode through the register interface
// (LP-STEP-2..5) and returns without stepping.
void start_external(Gpu &g, const std::vector<std::uint8_t> &kernel,
                    std::uint32_t threads,
                    const std::vector<std::uint32_t> &args) {
  auto kw = words(kernel);
  for (std::size_t k = 0; k < kw.size(); ++k)
    g.mmio_write(kImemBase + 4u * static_cast<std::uint32_t>(k), kw[k]);
  for (std::size_t k = 0; k < args.size(); ++k)
    g.mmio_write(kArgBase + 4u * static_cast<std::uint32_t>(k), args[k]);
  g.mmio_write(kGpuBase + reg::kKernelPc, kImemBase);
  g.mmio_write(kGpuBase + reg::kNumThreads, threads);
  g.mmio_write(kGpuBase + reg::kArgPtr, kArgBase);
  g.mmio_write(kGpuBase + reg::kCtrl, 1);
}

// A minimal external timing model: round-robin over all warps, one warp
// instruction per "cycle". Returns the fault, if any, and the cycle count.
struct ExtRun {
  bool faulted = false;
  ExecInfo fault;
  std::uint64_t cycles = 0;
};
ExtRun drive_round_robin(Gpu &g, std::uint32_t threads) {
  Executor *ex = g.executor();
  EXPECT_NE(ex, nullptr);
  ExtRun out;
  if (!ex)
    return out;
  std::vector<std::unique_ptr<Warp>> warps;
  for (std::uint32_t w = 0; w < threads / kWarpSize; ++w)
    warps.push_back(ex->make_warp(w));
  std::size_t live = warps.size();
  while (live > 0) {
    for (auto &w : warps) {
      if (w->exited)
        continue;
      ExecInfo info = ex->step(*w);
      ++out.cycles;
      g.set_external_cycles(out.cycles);
      if (info.fault != Fault::kNone) {
        out.faulted = true;
        out.fault = info;
        return out;
      }
      if (w->exited)
        --live;
    }
  }
  return out;
}

LaunchResult read_regs(Gpu &g) {
  LaunchResult r;
  r.status = g.mmio_read(kGpuBase + reg::kStatus);
  r.err_code = g.mmio_read(kGpuBase + reg::kErrCode);
  r.err_pc = g.mmio_read(kGpuBase + reg::kErrPc);
  r.err_warp = g.mmio_read(kGpuBase + reg::kErrWarp);
  r.cycles = (std::uint64_t{g.mmio_read(kGpuBase + reg::kCyclesHi)} << 32) |
             g.mmio_read(kGpuBase + reg::kCyclesLo);
  return r;
}

} // namespace

TEST(RamBackend, FunctionalRunMatchesInternalRam) {
  const Params p = params();
  const auto kernel = read_asm("dispatch_kernel");
  Ref ref = functional_ref(kernel, kThreads, {kOut, kOut2});
  ASSERT_TRUE(ref.r.done() && !ref.r.error());

  VecBackend be(p.ram_size);
  Gpu g(p);
  g.set_ram_backend(&be);
  LaunchResult r =
      launch(g, kernel, kThreads, kImemBase, kArgBase, {kOut, kOut2});
  ASSERT_TRUE(r.done() && !r.error()) << r.err_code;
  EXPECT_TRUE(be.bytes == ref.ram) << "RAM contents differ";
  EXPECT_TRUE(g.dump_ram(kRamBase, p.ram_size) == ref.ram)
      << "dump_ram does not read the backend";
  EXPECT_GT(be.reads, 0u);
  EXPECT_GT(be.writes, 0u);
  // The internal array is not used while a backend is set.
  const auto &internal = g.memory().ram();
  EXPECT_TRUE(std::all_of(internal.begin(), internal.end(),
                          [](std::uint8_t b) { return b == 0; }));
}

TEST(RamBackend, ControllerBusAndLoaderUseBackend) {
  const Params p = params();
  VecBackend be(p.ram_size);
  Gpu g(p);
  g.set_ram_backend(&be);
  g.bus_write(kOut, 4, 0x11223344u);
  g.bus_write(kOut + 1, 1, 0xABu); // MM-RAM-2 byte write
  EXPECT_EQ(g.bus_read(kOut, 4), 0x1122AB44u);
  EXPECT_EQ(g.bus_read(kOut + 2, 2), 0x1122u);
  EXPECT_EQ(be.bytes[kOut - kRamBase + 1], 0xABu);
  g.load_ram(kInA, {1, 2, 3, 4, 5});
  EXPECT_EQ(be.bytes[kInA - kRamBase + 4], 5u);
  EXPECT_EQ(g.dump_ram(kInA, 5), (std::vector<std::uint8_t>{1, 2, 3, 4, 5}));
}

TEST(External, StepDoesNotAdvance) {
  Gpu g(params());
  g.set_external(true);
  start_external(g, read_asm("dispatch_kernel"), kThreads, {kOut, kOut2});
  ASSERT_TRUE(g.busy());
  for (int i = 0; i < 100; ++i)
    g.step();
  EXPECT_TRUE(g.busy());
  EXPECT_EQ(g.exec_stats().warp_insts, 0u);
  ASSERT_NE(g.executor(), nullptr);
  EXPECT_EQ(g.executor()->stats().warp_insts, 0u);
}

TEST(External, RunMatchesFunctionalAndReportsCycles) {
  const Params p = params();
  const auto kernel = read_asm("dispatch_kernel");
  Ref ref = functional_ref(kernel, kThreads, {kOut, kOut2});

  Gpu g(p);
  g.set_external(true);
  start_external(g, kernel, kThreads, {kOut, kOut2});
  ExtRun run = drive_round_robin(g, kThreads);
  ASSERT_FALSE(run.faulted);
  // REG-CYC-2: CYCLES reads the current count while BUSY.
  EXPECT_EQ(read_regs(g).cycles, run.cycles);
  EXPECT_TRUE(g.busy());
  g.external_finish(nullptr, run.cycles + 7);

  LaunchResult r = read_regs(g);
  EXPECT_TRUE(r.done() && !r.error());
  EXPECT_FALSE(g.busy());
  EXPECT_EQ(r.cycles, run.cycles + 7);
  EXPECT_EQ(g.executor(), nullptr);
  EXPECT_TRUE(g.dump_ram(kRamBase, p.ram_size) == ref.ram);
  EXPECT_EQ(g.exec_stats().warp_insts, ref.stats.warp_insts);
  EXPECT_EQ(g.exec_stats().thread_insts, ref.stats.thread_insts);
}

TEST(External, WithRamBackendMatchesFunctional) {
  const Params p = params();
  const auto kernel = read_asm("dispatch_kernel");
  Ref ref = functional_ref(kernel, kThreads, {kOut, kOut2});

  VecBackend be(p.ram_size);
  Gpu g(p);
  g.set_ram_backend(&be);
  g.set_external(true);
  start_external(g, kernel, kThreads, {kOut, kOut2});
  ExtRun run = drive_round_robin(g, kThreads);
  ASSERT_FALSE(run.faulted);
  g.external_finish(nullptr, run.cycles);
  EXPECT_TRUE(read_regs(g).done());
  EXPECT_TRUE(be.bytes == ref.ram);
}

TEST(External, FaultMatchesFunctional) { // ISA-FAULT-3, REG-ERR-1
  // Two warps; in each, lane 5 stores to a misaligned address (ISA-MEM-2).
  // The address is computed without branching, so no divergence.
  Prog p2;
  p2 << enc::sreg(1, 1) << enc::slli(2, 1, 2) << enc::li(3, kOut)
     << enc::add(3, 3, 2) << enc::addi(4, 1, -5) // x4 = lane - 5
     << enc::sltiu(4, 4, 1)                       // x4 = (lane == 5)
     << enc::add(3, 3, 4)                         // lane 5: +1, misaligned
     << enc::sw(1, 3, 0) << enc::kExit;
  const auto kernel = p2.bytes();
  Ref ref = functional_ref(kernel, 64, {});
  ASSERT_TRUE(ref.r.error());
  ASSERT_EQ(ref.r.err_code, static_cast<std::uint32_t>(Fault::kMisaligned));

  Gpu g(params());
  g.set_external(true);
  start_external(g, kernel, 64, {});
  ExtRun run = drive_round_robin(g, 64);
  ASSERT_TRUE(run.faulted);
  g.external_finish(&run.fault, run.cycles);
  LaunchResult r = read_regs(g);
  EXPECT_EQ(r.status, ref.r.status);
  EXPECT_EQ(r.err_code, ref.r.err_code);
  EXPECT_EQ(r.err_pc, ref.r.err_pc);
  EXPECT_EQ(r.cycles, run.cycles);
}

TEST(External, BadLaunchNeverBusy) { // REG-LAUNCH-2
  Gpu g(params());
  g.set_external(true);
  start_external(g, {}, 0, {});
  LaunchResult r = read_regs(g);
  EXPECT_TRUE(r.done() && r.error());
  EXPECT_EQ(r.err_code, static_cast<std::uint32_t>(Fault::kBadLaunch));
  EXPECT_FALSE(g.busy());
  EXPECT_EQ(g.executor(), nullptr);
  EXPECT_THROW(g.external_finish(nullptr, 0), std::logic_error);
}

TEST(External, OffByDefault) {
  Gpu g(params());
  EXPECT_FALSE(g.external());
  start_external(g, read_asm("dispatch_kernel"), kThreads, {kOut, kOut2});
  EXPECT_EQ(g.executor(), nullptr); // not exposed in the ISS's own modes
}
