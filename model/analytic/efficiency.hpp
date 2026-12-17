// SIMD-efficiency metrics for the analytic model. Definitions: README.md.
//
// All functions take per-thread loop-iteration counts already arranged in
// *issue order* (see order_tiles); they know nothing about the ray marcher.
#pragma once

#include <cstdint>
#include <vector>

namespace eff {

// Pixel indices (row-major j*W + i) of a W x H image in tile order: tiles of
// tw x th pixels, tiles visited in row-major tile order, pixels inside a tile
// in row-major order. tw = Wt, th = 1 is the row-linear mapping.
// Requires tw | W and th | H.
std::vector<int> order_tiles(int w, int h, int tw, int th);

// Gathers iters[order[k]].
std::vector<int> apply_order(const std::vector<int> &iters,
                             const std::vector<int> &order);

struct Result {
  std::int64_t useful = 0;        // sum of thread iterations
  std::int64_t loop_slots = 0;    // warp loop-iteration slots issued
  std::int64_t setup_slots = 0;   // c_setup slots issued
  std::int64_t refill_events = 0; // persistent threads only: refill events
  int wt = 0;
  std::int64_t total_slots() const { return loop_slots + setup_slots; }
  // useful / (Wt * loop_slots)
  double simd_eff() const;
  // useful / (Wt * total_slots)
  double utilization() const;
};

// Reconvergence-stack baseline: consecutive groups of Wt threads in issue
// order form a warp; each warp costs c_setup + max(iterations in the warp).
// A final partial warp (N not a multiple of Wt) is still charged Wt lanes.
Result baseline(const std::vector<int> &ordered, int wt, int c_setup);

// Software persistent threads: K warps of Wt lanes, one global counter over
// the issue order, round-robin warp scheduling. n_batch is the batched-refill
// threshold N (README.md); n_batch = 1 refills whenever any lane is idle.
Result persistent(const std::vector<int> &ordered, int wt, int k, int c_setup,
                  int n_batch = 1);

// Ideal hardware compaction: groups of R consecutive warps (R*Wt threads in
// issue order). At each loop iteration k the group's active threads (those
// with iterations > k) take ceil(active / Wt) slots; c_setup once per group.
Result compaction(const std::vector<int> &ordered, int wt, int r, int c_setup);

} // namespace eff
