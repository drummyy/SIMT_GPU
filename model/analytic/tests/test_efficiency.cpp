// Efficiency formulas on small hand-made iteration arrays with answers worked
// out by hand (see comments).
#include <gtest/gtest.h>

#include "efficiency.hpp"

TEST(Order, RowLinearIsIdentity) {
  const auto o = eff::order_tiles(4, 2, 4, 1);
  EXPECT_EQ(o, (std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7}));
}

TEST(Order, Tiles2x2) {
  // 4x4 image, 2x2 tiles: tile (0,0) = 0,1,4,5; (1,0) = 2,3,6,7; ...
  const auto o = eff::order_tiles(4, 4, 2, 2);
  EXPECT_EQ(o, (std::vector<int>{0, 1, 4, 5, 2, 3, 6, 7, 8, 9, 12, 13, 10, 11,
                                 14, 15}));
}

TEST(Order, BadTileThrows) {
  EXPECT_THROW(eff::order_tiles(4, 4, 3, 1), std::invalid_argument);
}

TEST(Baseline, HandExample) {
  // Wt = 2: warps [3,1] and [1,1]. useful = 6, loop slots = 3 + 1 = 4,
  // eff = 6 / (2*4) = 0.75; c_setup = 1 -> total = 4 + 2 = 6.
  const auto r = eff::baseline({3, 1, 1, 1}, 2, 1);
  EXPECT_EQ(r.useful, 6);
  EXPECT_EQ(r.loop_slots, 4);
  EXPECT_EQ(r.setup_slots, 2);
  EXPECT_EQ(r.total_slots(), 6);
  EXPECT_DOUBLE_EQ(r.simd_eff(), 0.75);
  EXPECT_DOUBLE_EQ(r.utilization(), 0.5);
}

TEST(Baseline, UniformIsFullyEfficient) {
  const auto r = eff::baseline(std::vector<int>(64, 5), 32, 2);
  EXPECT_DOUBLE_EQ(r.simd_eff(), 1.0);
  EXPECT_EQ(r.total_slots(), 2 * (5 + 2));
}

TEST(Persistent, HandExample) {
  // Wt = 2, K = 1, c = 1, iters [3,1,1,1]:
  // wi1: fetch 3,1 -> setup 1, loop (2 active) -> rem 2,0
  // wi2: lane1 fetch 1 -> setup 1, loop (2) -> rem 1,0
  // wi3: lane1 fetch 1 -> setup 1, loop (2) -> rem 0,0
  // wi4: nothing left -> done. loop 3, setup 3, useful 6, eff 1.0.
  const auto r = eff::persistent({3, 1, 1, 1}, 2, 1, 1);
  EXPECT_EQ(r.useful, 6);
  EXPECT_EQ(r.loop_slots, 3);
  EXPECT_EQ(r.setup_slots, 3);
  EXPECT_DOUBLE_EQ(r.simd_eff(), 1.0);
  EXPECT_DOUBLE_EQ(r.utilization(), 0.5);
}

TEST(Persistent, RoundRobinTwoWarps) {
  // Wt = 1, K = 2, c = 2, iters [2,1,1]:
  // round 1: w0 fetch 2 (setup 2, loop) rem 1; w1 fetch 1 (setup 2, loop) rem 0
  // round 2: w0 no fetch, loop, rem 0;   w1 fetch 1 (setup 2, loop) rem 0
  // round 3: w0 nothing -> done;          w1 nothing -> done
  // loop = 4, setup = 6, useful = 4.
  const auto r = eff::persistent({2, 1, 1}, 1, 2, 2);
  EXPECT_EQ(r.useful, 4);
  EXPECT_EQ(r.loop_slots, 4);
  EXPECT_EQ(r.setup_slots, 6);
}

TEST(Persistent, NoFetchNoSetup) {
  // Wt = 2, K = 1, c = 1, iters [2,2]: wi1 fetch both (setup 1), wi2 no fetch.
  const auto r = eff::persistent({2, 2}, 2, 1, 1);
  EXPECT_EQ(r.loop_slots, 2);
  EXPECT_EQ(r.setup_slots, 1);
}

TEST(Persistent, RejectsZeroIterations) {
  EXPECT_THROW(eff::persistent({0, 1}, 2, 1, 1), std::invalid_argument);
}

TEST(Compaction, HandExample) {
  // Wt = 2, R = 2, iters [3,1,1,1]: one group of 4 threads.
  // k=0: 4 active -> 2 slots; k=1: 1 -> 1; k=2: 1 -> 1. loop 4, setup 1.
  const auto r = eff::compaction({3, 1, 1, 1}, 2, 2, 1);
  EXPECT_EQ(r.useful, 6);
  EXPECT_EQ(r.loop_slots, 4);
  EXPECT_EQ(r.setup_slots, 1);
  EXPECT_EQ(r.total_slots(), 5);
  EXPECT_DOUBLE_EQ(r.simd_eff(), 0.75);
}

TEST(Compaction, TwoGroups) {
  // Wt = 1, R = 2, iters [2,1,3]: groups [2,1] and [3].
  // g0: k0 2 slots, k1 1 slot -> 3; g1: 3 slots. loop 6, setup 2*c = 4.
  const auto r = eff::compaction({2, 1, 3}, 1, 2, 2);
  EXPECT_EQ(r.loop_slots, 6);
  EXPECT_EQ(r.setup_slots, 4);
  EXPECT_DOUBLE_EQ(r.simd_eff(), 1.0);
}

TEST(Compaction, R1EqualsBaselineLoopSlots) {
  const std::vector<int> v = {5, 1, 9, 2, 2, 7, 3, 3, 1, 64, 4, 8};
  for (int wt : {1, 2, 3, 4}) {
    EXPECT_EQ(eff::compaction(v, wt, 1, 1).loop_slots,
              eff::baseline(v, wt, 1).loop_slots)
        << wt;
  }
}
