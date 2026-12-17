// Batched-refill persistent threads (README.md, P-006).
#include <gtest/gtest.h>

#include "efficiency.hpp"
#include "raymarch_count.hpp"

TEST(Batched, HandExampleN2) {
  // Wt = 4, K = 1, c = 1, N = 2, iters [1,3,3,3,1,1,1]:
  // wi1: 4 idle, 0 busy -> refill #1: 1,3,3,3; loop (4) -> rem 0,2,2,2
  // wi2: idle 1 < 2, busy 3, 3 left >= 2 -> no refill; loop (3) -> 0,1,1,1
  // wi3: same, no refill; loop (3) -> 0,0,0,0
  // wi4: 4 idle -> refill #2: lanes 0..2 get 1,1,1 (counter empty); loop (3)
  // wi5: nothing left, no active lane -> retire.
  // loop 4, refill events 2, setup 2, useful 13.
  const auto r = eff::persistent({1, 3, 3, 3, 1, 1, 1}, 4, 1, 1, 2);
  EXPECT_EQ(r.useful, 13);
  EXPECT_EQ(r.loop_slots, 4);
  EXPECT_EQ(r.refill_events, 2);
  EXPECT_EQ(r.setup_slots, 2);
}

TEST(Batched, SameArrayUnbatched) {
  // N = 1 on the same array: a refill on every visit with an idle lane.
  // wi1: refill 1,3,3,3 -> 0,2,2,2; wi2: refill lane0=1 -> 0,1,1,1;
  // wi3: refill lane0=1 -> 0,0,0,0; wi4: refill lane0=1 (last) -> 0;
  // wi5: retire. loop 4, refill events 4.
  const auto r = eff::persistent({1, 3, 3, 3, 1, 1, 1}, 4, 1, 1, 1);
  EXPECT_EQ(r.useful, 13);
  EXPECT_EQ(r.loop_slots, 4);
  EXPECT_EQ(r.refill_events, 4);
  EXPECT_EQ(r.setup_slots, 4);
}

TEST(Batched, TailDrainRule) {
  // Wt = 4, K = 1, c = 2, N = 4, iters [2,2,2,1,5]:
  // wi1: refill #1: 2,2,2,1 -> 1,1,1,0
  // wi2: idle 1 < 4, busy 3, but 1 pixel left < N -> refill #2: lane3 = 5;
  //      loop (4) -> 0,0,0,4
  // wi3..wi6: no pixels left; lane3 runs 4 more -> 0. wi7: retire.
  // loop 6, refill events 2, setup 4. (Without the tail rule lane3 would wait
  // for 4 idle lanes and loop slots would be 7.)
  const auto r = eff::persistent({2, 2, 2, 1, 5}, 4, 1, 2, 4);
  EXPECT_EQ(r.loop_slots, 6);
  EXPECT_EQ(r.refill_events, 2);
  EXPECT_EQ(r.setup_slots, 4);
  EXPECT_EQ(r.useful, 12);
}

TEST(Batched, RejectsBadN) {
  EXPECT_THROW(eff::persistent({1}, 4, 1, 1, 0), std::invalid_argument);
}

namespace {
struct P004 {
  int log2w, tw, th, c;
  std::int64_t loop, setup;
};
} // namespace

// N = 1 reproduces the P-004 numbers (analytic-0.1.0, committed in
// model/results/analytic_2026-12-17/metrics.csv) exactly.
TEST(Batched, N1ReproducesP004) {
  const P004 cases[] = {
      {7, 32, 1, 1, 7281, 3342}, {7, 8, 4, 1, 7279, 3432},
      {7, 32, 1, 2, 7281, 6684}, {7, 8, 4, 2, 7279, 6864},
      {5, 32, 1, 1, 465, 247},   {5, 8, 4, 1, 473, 260},
      {5, 32, 1, 2, 465, 494},   {5, 8, 4, 2, 473, 520},
  };
  for (int log2w : {5, 7}) {
    const int w = 1 << log2w;
    std::vector<int> iters;
    for (const auto &p : rm::count_image(log2w))
      iters.push_back(p.iterations);
    for (const P004 &k : cases) {
      if (k.log2w != log2w)
        continue;
      const auto ord =
          eff::apply_order(iters, eff::order_tiles(w, w, k.tw, k.th));
      const auto r = eff::persistent(ord, 32, 4, k.c, 1);
      EXPECT_EQ(r.loop_slots, k.loop) << log2w << " " << k.tw << " " << k.c;
      EXPECT_EQ(r.setup_slots, k.setup) << log2w << " " << k.tw << " " << k.c;
      EXPECT_EQ(r.refill_events * k.c, k.setup);
      // The default argument is N = 1.
      const auto d = eff::persistent(ord, 32, 4, k.c);
      EXPECT_EQ(d.total_slots(), r.total_slots());
    }
  }
}
