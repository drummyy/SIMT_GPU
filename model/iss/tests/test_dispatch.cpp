// LP-DISP-1..3: a correct kernel's results do not depend on the dispatch
// order; TIMING.md T-0.2: nor on the timing mode or timing parameters.
#include "helpers.hpp"

using namespace tst;

namespace {

constexpr std::uint32_t kThreads = 32 * 40;

struct DRun {
  std::vector<std::uint8_t> ram;
  std::uint64_t warp_insts;
  std::uint64_t thread_insts;
};

DRun run_disp(const Params &p, bool timing, DispatchOrder order,
              std::uint64_t seed, unsigned window) {
  Gpu g(p);
  Cf11Checker chk;
  chk.install(g);
  g.set_timing(timing);
  g.set_dispatch(order, seed, window);
  auto r = launch(g, read_asm("dispatch_kernel"), kThreads, kImemBase, kArgBase,
                  {kOut, kOut2});
  EXPECT_TRUE(r.done() && !r.error()) << r.err_code;
  EXPECT_GT(chk.checked, 0u);
  return {g.dump_ram(kRamBase, p.ram_size), g.exec_stats().warp_insts,
          g.exec_stats().thread_insts};
}

} // namespace

TEST(Dispatch, KernelIsNontrivial) {
  DRun r = run_disp(params(), false, DispatchOrder::kInOrder, 1, 1);
  // Trip counts vary and outputs are nonzero.
  std::uint32_t nonzero = 0;
  for (std::uint32_t t = 1; t < kThreads; ++t) {
    std::uint32_t off = kOut - kRamBase + 4 * t;
    std::uint32_t v = std::uint32_t{r.ram[off]} |
                      (std::uint32_t{r.ram[off + 1]} << 8) |
                      (std::uint32_t{r.ram[off + 2]} << 16) |
                      (std::uint32_t{r.ram[off + 3]} << 24);
    nonzero += v != 0;
  }
  EXPECT_GT(nonzero, kThreads / 2);
  EXPECT_LT(r.thread_insts, 32 * r.warp_insts); // divergence happened
}

TEST(Dispatch, OrderIndependence) {
  const Params p = params();
  DRun ref = run_disp(p, false, DispatchOrder::kInOrder, 1, 1);
  DRun rev = run_disp(p, false, DispatchOrder::kReverse, 1, 1);
  EXPECT_TRUE(rev.ram == ref.ram) << "reverse";
  EXPECT_EQ(rev.warp_insts, ref.warp_insts);
  for (std::uint64_t seed : {1ull, 2ull, 3ull, 42ull, 0xDEADBEEFull})
    for (unsigned window : {1u, 2u, 8u, 40u, 100u}) {
      DRun rr = run_disp(p, false, DispatchOrder::kRandom, seed, window);
      EXPECT_TRUE(rr.ram == ref.ram)
          << "random seed " << seed << " window " << window;
      EXPECT_EQ(rr.warp_insts, ref.warp_insts);
    }
}

TEST(Dispatch, TimingOnOffIdenticalRam) {
  const Params base = params();
  DRun ref = run_disp(base, false, DispatchOrder::kInOrder, 1, 1);
  struct Cfg {
    const char *k1, *v1, *k2, *v2;
  };
  const Cfg cfgs[] = {
      {"LANES", "8", "WARPS_PER_CORE", "4"},
      {"LANES", "32", "WARPS_PER_CORE", "1"},
      {"LANES", "16", "NUM_CORES", "4"},
      {"LANES", "1", "WARPS_PER_CORE", "8"},
      {"SQRT_UNIT", "iterative", "NUM_CORES", "2"},
      {"BURST_CYCLES", "7", "MEM_QUEUE_BURSTS", "0"},
      {"T_DISPATCH", "0", "L_MEM", "0"},
  };
  for (const auto &c : cfgs) {
    Params p = base;
    p.set(c.k1, c.v1);
    p.set(c.k2, c.v2);
    DRun t = run_disp(p, true, DispatchOrder::kInOrder, 1, 1);
    EXPECT_TRUE(t.ram == ref.ram)
        << c.k1 << "=" << c.v1 << " " << c.k2 << "=" << c.v2;
    EXPECT_EQ(t.warp_insts, ref.warp_insts);
    EXPECT_EQ(t.thread_insts, ref.thread_insts);
  }
}
