// Warp schedulers. A scheduler decides which warp's instruction executes next
// (functional mode) or when it issues (timing mode); the Executor defines what
// it does. LP-DISP-1: any order is legal; LP-DISP-2: a correct kernel's results
// do not depend on it.
#pragma once

#include "machine.hpp"

#include <cstdint>
#include <memory>
#include <random>
#include <vector>

namespace tinysimt {

enum class DispatchOrder {
  kInOrder, // warp 0 runs to EXIT, then warp 1, ...
  kReverse, // highest warp id first, each to EXIT
  kRandom,  // seeded: a window of resident warps, random instruction-level
            // interleaving, pseudo-random admission order
};

struct TickResult {
  enum class Status { kRunning, kDone, kFault };
  Status status = Status::kRunning;
  ExecInfo fault; // valid for kFault
};

class Scheduler {
public:
  virtual ~Scheduler() = default;
  // One step: one warp instruction (functional) or one cycle (timing).
  virtual TickResult tick() = 0;
};

class FunctionalScheduler : public Scheduler {
public:
  FunctionalScheduler(Executor &ex, DispatchOrder order, std::uint64_t seed,
                      unsigned window);
  TickResult tick() override;

private:
  void refill();
  Executor &ex_;
  DispatchOrder order_;
  std::mt19937_64 rng_;
  unsigned window_;
  std::uint64_t lo_ = 0; // pending warp ids are [lo_, hi_)
  std::uint64_t hi_ = 0;
  std::uint64_t exited_ = 0;
  std::vector<std::unique_ptr<Warp>> resident_;
};

// Timing statistics (TIMING.md T-7). Cycle categories are summed over cores.
struct TimingStats {
  std::uint64_t cycles = 0;
  double issue = 0;
  double busy = 0;
  double stall_control = 0;
  double stall_dependency = 0;
  double stall_unit = 0;
  double stall_memory = 0;
  double stall_no_warp = 0;
  std::uint64_t load_bursts = 0;
  std::uint64_t store_bursts = 0;
  std::uint64_t mem_port_busy = 0; // cycles the memory port was occupied
};

class TimingScheduler : public Scheduler {
public:
  TimingScheduler(Executor &ex, const Params &p);
  TickResult tick() override;
  const TimingStats &stats() const { return stats_; }

private:
  enum class Block { kReady, kControl, kDependency, kUnit, kMemory };
  struct Slot {
    std::unique_ptr<Warp> warp;
    std::uint64_t next_issue = 0;
    std::uint64_t release_at = 0; // valid once the warp has exited
    std::array<std::uint64_t, 32> reg_ready{};
  };
  struct Core {
    std::vector<Slot> slots;
    std::uint64_t port_free = 0;
    std::uint64_t sqrt_free = 0;
    unsigned rr = 0; // slot that issued last
  };
  Block blocked(const Core &c, const Slot &s) const;
  void dispatch();
  unsigned bursts(const ExecInfo &info) const;

  Executor &ex_;
  Params p_;
  unsigned issue_cycles_;
  std::vector<Core> cores_;
  std::uint64_t now_ = 0;
  std::uint64_t next_warp_ = 0;
  std::uint64_t num_warps_ = 0;
  std::uint64_t exited_ = 0;
  std::uint64_t mem_free_ = 0;
  std::uint64_t last_exit_end_ = 0;
  TimingStats stats_;
};

} // namespace tinysimt
