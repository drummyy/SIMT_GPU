#include "sched.hpp"

#include <algorithm>
#include <stdexcept>

namespace tinysimt {

// ---------------------------------------------------- FunctionalScheduler

FunctionalScheduler::FunctionalScheduler(Executor &ex, DispatchOrder order,
                                         std::uint64_t seed, unsigned window)
    : ex_(ex), order_(order), rng_(seed),
      window_(order == DispatchOrder::kRandom ? std::max(1u, window) : 1u) {
  hi_ = ex_.ctx().num_warps();
  refill();
}

void FunctionalScheduler::refill() {
  while (resident_.size() < window_ && lo_ < hi_) {
    std::uint64_t id;
    bool front = order_ == DispatchOrder::kInOrder ||
                 (order_ == DispatchOrder::kRandom && (rng_() & 1u));
    if (front)
      id = lo_++;
    else
      id = --hi_;
    resident_.push_back(ex_.make_warp(static_cast<std::uint32_t>(id)));
  }
}

TickResult FunctionalScheduler::tick() {
  TickResult r;
  if (resident_.empty()) {
    r.status = TickResult::Status::kDone;
    return r;
  }
  std::size_t k = 0;
  if (order_ == DispatchOrder::kRandom)
    k = static_cast<std::size_t>(rng_() % resident_.size());
  Warp &w = *resident_[k];
  ExecInfo info = ex_.step(w);
  if (info.fault != Fault::kNone) {
    r.status = TickResult::Status::kFault;
    r.fault = info;
    return r;
  }
  if (w.exited) {
    resident_.erase(resident_.begin() + static_cast<std::ptrdiff_t>(k));
    ++exited_;
    refill();
  }
  if (resident_.empty())
    r.status = TickResult::Status::kDone;
  return r;
}

// ------------------------------------------------------- TimingScheduler

TimingScheduler::TimingScheduler(Executor &ex, const Params &p)
    : ex_(ex), p_(p), issue_cycles_((kWarpSize + p.lanes - 1) / p.lanes),
      cores_(p.num_cores) {
  for (auto &c : cores_) {
    c.slots.resize(p.warps_per_core);
    c.rr = p.warps_per_core - 1; // first search starts at slot 0
  }
  num_warps_ = ex_.ctx().num_warps();
}

// T-2.1: fill free slots in slot-major order across cores; T-2.3: a slot is
// free once its warp has exited and left the issue port.
void TimingScheduler::dispatch() {
  for (unsigned s = 0; s < p_.warps_per_core; ++s) {
    for (auto &c : cores_) {
      Slot &sl = c.slots[s];
      if (sl.warp && sl.warp->exited && sl.release_at <= now_)
        sl.warp.reset();
      if (!sl.warp && next_warp_ < num_warps_) {
        sl.warp = ex_.make_warp(static_cast<std::uint32_t>(next_warp_++));
        sl.next_issue = now_ + p_.t_dispatch; // T-2.2
        sl.reg_ready.fill(0);
      }
    }
  }
}

// T-3.5, checked in order.
TimingScheduler::Block TimingScheduler::blocked(const Core &c,
                                                const Slot &s) const {
  if (now_ < s.next_issue)
    return Block::kControl;
  Insn d;
  if (!ex_.peek(*s.warp, &d))
    return Block::kReady; // fetch fault: issues and ends the launch
  if ((d.reads_rs1 && s.reg_ready[d.rs1] > now_) ||
      (d.reads_rs2 && s.reg_ready[d.rs2] > now_) ||
      (d.writes_rd && s.reg_ready[d.rd] > now_))
    return Block::kDependency;
  UnitClass u = unit_class(d.op);
  if (u == UnitClass::kSqrt && p_.sqrt_unit == SqrtUnit::kIterative &&
      c.sqrt_free > now_)
    return Block::kUnit;
  if ((u == UnitClass::kLoad || u == UnitClass::kStore) && mem_free_ > now_ &&
      mem_free_ - now_ > std::uint64_t{p_.mem_queue_bursts} * p_.burst_cycles)
    return Block::kMemory;
  return Block::kReady;
}

// T-5.2: distinct aligned bursts touched by the active lanes.
unsigned TimingScheduler::bursts(const ExecInfo &info) const {
  std::array<std::uint32_t, kWarpSize> ids{};
  unsigned n = 0;
  for (unsigned l = 0; l < kWarpSize; ++l)
    if (info.mem_lanes & (1u << l))
      ids[n++] = info.addr[l] / p_.burst_bytes;
  std::sort(ids.begin(), ids.begin() + n);
  return static_cast<unsigned>(std::unique(ids.begin(), ids.begin() + n) -
                               ids.begin());
}

TickResult TimingScheduler::tick() {
  TickResult r;
  dispatch();
  for (auto &c : cores_) {
    if (c.port_free > now_) { // T-1.2 multi-cycle issue in progress
      stats_.busy += 1;
      continue;
    }
    const unsigned ns = p_.warps_per_core;
    int pick = -1;
    unsigned resident = 0;
    unsigned counts[5] = {0, 0, 0, 0, 0};
    for (unsigned k = 1; k <= ns; ++k) {
      unsigned si = (c.rr + k) % ns;
      const Slot &s = c.slots[si];
      if (!s.warp || s.warp->exited)
        continue;
      ++resident;
      Block b = blocked(c, s);
      if (b == Block::kReady) {
        pick = static_cast<int>(si);
        break;
      }
      ++counts[static_cast<int>(b)];
    }
    if (pick < 0) { // T-7.4 stall accounting
      if (resident == 0) {
        stats_.stall_no_warp += 1;
      } else {
        double inv = 1.0 / resident;
        stats_.stall_control += counts[1] * inv;
        stats_.stall_dependency += counts[2] * inv;
        stats_.stall_unit += counts[3] * inv;
        stats_.stall_memory += counts[4] * inv;
      }
      continue;
    }

    // Issue (T-0.1: functional execution at issue).
    Slot &s = c.slots[static_cast<unsigned>(pick)];
    c.rr = static_cast<unsigned>(pick);
    stats_.issue += 1;
    ExecInfo info = ex_.step(*s.warp);
    if (info.fault != Fault::kNone) { // T-0.3
      r.status = TickResult::Status::kFault;
      r.fault = info;
      ++now_;
      stats_.cycles = now_;
      return r;
    }
    const std::uint64_t t = now_;
    const unsigned ic = issue_cycles_;
    c.port_free = t + ic;
    s.next_issue = t + ic; // T-3.3
    const Insn &d = info.insn;
    switch (unit_class(d.op)) {
    case UnitClass::kAlu:
      if (d.writes_rd)
        s.reg_ready[d.rd] = t + p_.l_alu;
      break;
    case UnitClass::kMul:
      if (d.writes_rd)
        s.reg_ready[d.rd] = t + p_.l_mul;
      break;
    case UnitClass::kSqrt:
      if (d.writes_rd)
        s.reg_ready[d.rd] = t + p_.l_sqrt;
      if (p_.sqrt_unit == SqrtUnit::kIterative)
        c.sqrt_free = t + p_.l_sqrt;
      break;
    case UnitClass::kLoad:
    case UnitClass::kStore: {
      unsigned n = bursts(info);
      std::uint64_t start = std::max(t, mem_free_);
      std::uint64_t occ = std::uint64_t{n} * p_.burst_cycles;
      mem_free_ = start + occ;
      stats_.mem_port_busy += occ;
      if (unit_class(d.op) == UnitClass::kLoad) {
        stats_.load_bursts += n;
        if (d.writes_rd)
          s.reg_ready[d.rd] = mem_free_ + p_.l_mem; // T-5.5
      } else {
        stats_.store_bursts += n;
      }
      break;
    }
    case UnitClass::kControl: // T-3.4
      if (d.writes_rd)
        s.reg_ready[d.rd] = t + p_.l_alu;
      s.next_issue = t + std::max<std::uint64_t>(ic, p_.l_branch);
      break;
    case UnitClass::kExit: // T-2.3
      s.release_at = t + ic;
      ++exited_;
      last_exit_end_ = std::max(last_exit_end_, t + ic);
      break;
    case UnitClass::kNone:
      throw std::logic_error("illegal instruction issued without fault");
    }
  }
  ++now_;
  stats_.cycles = now_;
  // T-6.1: all warps exited and left the port, memory port drained.
  if (exited_ == num_warps_ && last_exit_end_ <= now_ && mem_free_ <= now_)
    r.status = TickResult::Status::kDone;
  return r;
}

} // namespace tinysimt
