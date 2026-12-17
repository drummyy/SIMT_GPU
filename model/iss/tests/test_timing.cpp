// Timing mode (model/iss/TIMING.md): hand-computed cycle counts for tiny
// programs, structural-hazard and memory behavior, and accounting identities.
#include "helpers.hpp"

#include <cmath>

using namespace tst;

namespace {

Params tp(std::initializer_list<std::pair<const char *, const char *>> kv) {
  Params p = params();
  // Pin every timing parameter so these tests do not depend on the defaults.
  p.set("NUM_CORES", "1");
  p.set("WARPS_PER_CORE", "4");
  p.set("LANES", "32");
  p.set("L_ALU", "4");
  p.set("L_MUL", "6");
  p.set("L_SQRT", "10");
  p.set("SQRT_UNIT", "pipelined");
  p.set("L_BRANCH", "2");
  p.set("L_MEM", "2");
  p.set("BURST_BYTES", "16");
  p.set("BURST_CYCLES", "1");
  p.set("MEM_QUEUE_BURSTS", "8");
  p.set("T_DISPATCH", "1");
  for (auto [k, v] : kv)
    p.set(k, v);
  return p;
}

struct TRun {
  LaunchResult r;
  TimingStats ts;
  ExecStats es;
};

TRun trun(const Params &p, const Prog &prog, std::uint32_t threads) {
  Gpu g(p);
  g.set_timing(true);
  TRun t;
  t.r = launch(g, prog, threads);
  t.ts = g.timing_stats();
  t.es = g.exec_stats();
  EXPECT_TRUE(t.r.done() && !t.r.error()) << t.r.err_code;
  EXPECT_EQ(t.r.cycles, t.ts.cycles); // CYCLES register = model cycles
  double sum = t.ts.issue + t.ts.busy + t.ts.stall_control +
               t.ts.stall_dependency + t.ts.stall_unit + t.ts.stall_memory +
               t.ts.stall_no_warp;
  EXPECT_NEAR(sum, static_cast<double>(p.num_cores * t.ts.cycles), 1e-6)
      << "T-7.4 identity";
  EXPECT_EQ(t.ts.issue, static_cast<double>(t.es.warp_insts));
  return t;
}

} // namespace

// LANES = 32 (I = 1): addi x1; addi x2 <- x1; exit.
// cycle 0 dispatch (control), 1 issue, 2..4 dependency (L_ALU = 4),
// 5 issue, 6 issue EXIT, done at 7.
TEST(Timing, DependentAluChainOneWarp) {
  Prog p;
  p << enc::addi(1, 0, 1) << enc::addi(2, 1, 1) << enc::kExit;
  TRun t = trun(tp({}), p, 32);
  EXPECT_EQ(t.ts.cycles, 7u);
  EXPECT_EQ(t.ts.issue, 3.0);
  EXPECT_EQ(t.ts.stall_control, 1.0);
  EXPECT_EQ(t.ts.stall_dependency, 3.0);
  EXPECT_EQ(t.ts.busy, 0.0);
}

// LANES = 8 (I = 4) hides L_ALU = 4: issue at 1, 5, 9; EXIT leaves the port
// at 13.
TEST(Timing, LaneGroupsHideAluLatency) {
  Prog p;
  p << enc::addi(1, 0, 1) << enc::addi(2, 1, 1) << enc::kExit;
  TRun t = trun(tp({{"LANES", "8"}}), p, 32);
  EXPECT_EQ(t.ts.cycles, 13u);
  EXPECT_EQ(t.ts.issue, 3.0);
  EXPECT_EQ(t.ts.busy, 9.0);
  EXPECT_EQ(t.ts.stall_dependency, 0.0);
}

// Two warps interleave and hide each other's latency (T-3.2 round robin):
// warp 0 issues at 1, warp 1 at 2, then both stall until 5 / 6.
TEST(Timing, TwoWarpsInterleave) {
  Prog p;
  p << enc::addi(1, 0, 1) << enc::addi(2, 1, 1) << enc::kExit;
  TRun t = trun(tp({}), p, 64);
  // w0: 1, 5, 6 (exit); w1: 2, 6? port taken by w0 at 6 -> w1 at 7, exit 8.
  // Round robin after w0 issued at 6 -> w1 at 7 (addi), w1 exit at 8; done 9.
  EXPECT_EQ(t.ts.cycles, 9u);
  EXPECT_EQ(t.ts.issue, 6.0);
}

// T-3.4: a control instruction delays the warp's next issue by L_BRANCH.
TEST(Timing, BranchLatency) {
  Prog p;
  p << enc::beq(0, 0, 4) << enc::kExit;
  TRun t = trun(tp({{"L_BRANCH", "5"}}), p, 32);
  // beq at 1, exit at 6, done 7.
  EXPECT_EQ(t.ts.cycles, 7u);
  EXPECT_EQ(t.ts.stall_control, 1.0 + 4.0);
}

// T-4.3: an iterative sqrt unit serializes FXSQRT across warps.
TEST(Timing, IterativeSqrtUnitBusy) {
  Prog p;
  p << enc::fxsqrt(1, 0) << enc::kExit;
  TRun pipe = trun(tp({}), p, 64);
  TRun iter = trun(tp({{"SQRT_UNIT", "iterative"}}), p, 64);
  // pipelined: w0 sqrt 1, w1 sqrt 2, w0 exit 3, w1 exit 4 -> 5.
  EXPECT_EQ(pipe.ts.cycles, 5u);
  EXPECT_EQ(pipe.ts.stall_unit, 0.0);
  // iterative (L_SQRT = 10): w0 sqrt at 1, w1 sqrt at 11; w0 exit at 2;
  // w1 exit at 12 -> 13. Cycles 3..10: only w1 resident, blocked on unit.
  EXPECT_EQ(iter.ts.cycles, 13u);
  EXPECT_EQ(iter.ts.stall_unit, 8.0);
}

// T-5.2: coalescing into BURST_BYTES bursts; T-6.1: the port must drain.
TEST(Timing, StoreBurstsAndDrain) {
  Prog p;
  p << enc::sreg(1, 0) << enc::slli(1, 1, 2) << enc::li(2, kOut)
    << enc::add(2, 2, 1) // consecutive words: 32 * 4 / 16 = 8 bursts
    << enc::sw(1, 2, 0) << enc::li(3, kOut2)
    << enc::sw(1, 3, 0) // all lanes same word: 1 burst
    << enc::kExit;
  TRun t = trun(tp({{"BURST_CYCLES", "10"}}), p, 32);
  EXPECT_EQ(t.ts.store_bursts, 9u);
  EXPECT_EQ(t.ts.mem_port_busy, 90u);
  // The second store issues while the port is busy for 80 cycles and the
  // queue allows 8 * 10; the launch cannot end before the port drains.
  EXPECT_GE(t.ts.cycles, 90u);
}

// T-5.3: a full request queue blocks memory instructions.
TEST(Timing, MemoryQueueStall) {
  Prog p;
  p << enc::sreg(1, 0) << enc::slli(1, 1, 2) << enc::li(2, kOut)
    << enc::add(2, 2, 1) << enc::sw(1, 2, 0) << enc::sw(1, 2, 0x200)
    << enc::kExit;
  TRun t = trun(tp({{"BURST_CYCLES", "4"}, {"MEM_QUEUE_BURSTS", "2"}}), p, 32);
  EXPECT_GT(t.ts.stall_memory, 0.0);
  EXPECT_EQ(t.ts.store_bursts, 16u);
}

// T-5.5: load-to-use latency = BURST_CYCLES + L_MEM (uniform load = 1 burst).
TEST(Timing, LoadLatency) {
  Prog p;
  p << enc::li(2, kOut) << enc::lw(1, 2, 0) << enc::addi(3, 1, 1) << enc::kExit;
  // li: 1, 2 (addi depends on lui: L_ALU 4 -> 5); lw at 9 (x2 ready 9);
  // x1 ready at 9 + 1 + 2 = 12; addi at 12; exit 13; done 14.
  TRun t = trun(tp({}), p, 32);
  EXPECT_EQ(t.ts.load_bursts, 1u);
  EXPECT_EQ(t.ts.cycles, 14u);
}

// Multiple cores split warps (T-2.1) and run faster than one core.
TEST(Timing, MoreCoresFewerCycles) {
  Prog p;
  for (int k = 0; k < 20; ++k)
    p << enc::addi(1, 1, 1);
  p << enc::kExit;
  TRun one = trun(tp({{"LANES", "8"}}), p, 32 * 16);
  TRun four = trun(tp({{"LANES", "8"}, {"NUM_CORES", "4"}}), p, 32 * 16);
  EXPECT_LT(four.ts.cycles, one.ts.cycles);
  EXPECT_GT(one.ts.cycles, four.ts.cycles * 3); // roughly 4x, at least 3x
}

// The default parameter file also satisfies the accounting identities on the
// dispatch kernel.
TEST(Timing, DefaultsAccountingOnRealKernel) {
  Gpu g(params());
  g.set_timing(true);
  auto r = launch(g, read_asm("dispatch_kernel"), 32 * 40, kImemBase, kArgBase,
                  {kOut, kOut2});
  ASSERT_TRUE(r.done() && !r.error());
  const auto &ts = g.timing_stats();
  const auto &es = g.exec_stats();
  double sum = ts.issue + ts.busy + ts.stall_control + ts.stall_dependency +
               ts.stall_unit + ts.stall_memory + ts.stall_no_warp;
  EXPECT_NEAR(sum, static_cast<double>(params().num_cores * ts.cycles), 1e-6);
  unsigned ic = (32 + params().lanes - 1) / params().lanes;
  EXPECT_NEAR(ts.issue + ts.busy, static_cast<double>(es.warp_insts * ic),
              static_cast<double>(ic)); // last EXIT may end mid-issue
  EXPECT_EQ(r.cycles, ts.cycles);
}
