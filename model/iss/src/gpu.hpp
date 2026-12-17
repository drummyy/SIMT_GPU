// TinySIMT GPU ISS top level: memory map (memory_map.md), register block
// (gpu_regs.md), launch (launch_protocol.md) and warp execution (gpu_isa.md).
//
// Controller-side API (the shape a DPI-C wrapper or a Spike device plugin
// needs): bus_read/bus_write for any controller access, mmio_read/mmio_write
// for word accesses, step()/run_until_done() to advance the GPU.
#pragma once

#include "machine.hpp"
#include "params.hpp"
#include "sched.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace tinysimt {

// Register offsets (gpu_regs.md section 2).
namespace reg {
inline constexpr std::uint32_t kId = 0x000;
inline constexpr std::uint32_t kVersion = 0x004;
inline constexpr std::uint32_t kConfig = 0x008;
inline constexpr std::uint32_t kImemSize = 0x00C;
inline constexpr std::uint32_t kCtrl = 0x010;
inline constexpr std::uint32_t kStatus = 0x014;
inline constexpr std::uint32_t kErrCode = 0x018;
inline constexpr std::uint32_t kErrPc = 0x01C;
inline constexpr std::uint32_t kErrWarp = 0x020;
inline constexpr std::uint32_t kKernelPc = 0x030;
inline constexpr std::uint32_t kNumThreads = 0x034;
inline constexpr std::uint32_t kArgPtr = 0x038;
inline constexpr std::uint32_t kCyclesLo = 0x040;
inline constexpr std::uint32_t kCyclesHi = 0x044;
inline constexpr std::uint32_t kStatusBusy = 1u << 0;
inline constexpr std::uint32_t kStatusDone = 1u << 1;
inline constexpr std::uint32_t kStatusError = 1u << 2;
} // namespace reg

class Gpu {
public:
  explicit Gpu(const Params &p);

  const Params &params() const { return p_; }

  // ---- Controller bus (one access of 1, 2 or 4 bytes; data in the low
  // bits, little-endian). Applies REG-ACC-*, MM-IMEM-2..4, MM-RAM-2,
  // MM-ACC-1. A controller RAM access that is not naturally aligned is not a
  // bus transaction the specs define (the RV32 core traps or splits it), so it
  // throws std::invalid_argument, as does a size other than 1, 2 or 4.
  std::uint32_t bus_read(std::uint32_t addr, unsigned size);
  void bus_write(std::uint32_t addr, unsigned size, std::uint32_t data);
  std::uint32_t mmio_read(std::uint32_t addr) { return bus_read(addr, 4); }
  void mmio_write(std::uint32_t addr, std::uint32_t data) {
    bus_write(addr, 4, data);
  }

  // ---- Loader backdoor (testbench preload, MM-RST-2). Not a bus access:
  // ignores BUSY. Throws std::out_of_range if the range leaves the region.
  void load_ram(std::uint32_t addr, const std::vector<std::uint8_t> &bytes);
  void load_imem(std::uint32_t offset, const std::vector<std::uint8_t> &bytes);
  std::vector<std::uint8_t> dump_ram(std::uint32_t addr,
                                     std::uint32_t len) const;
  const Memory &memory() const { return mem_; }

  // ---- Model configuration (apply while not BUSY; affects the next START).
  void set_dispatch(DispatchOrder order, std::uint64_t seed = 1,
                    unsigned window = 8);
  void set_timing(bool on) { timing_ = on; }
  bool timing() const { return timing_; }
  // RAM storage outside the ISS (ADR 0003 section 2.1; see RamBackend).
  void set_ram_backend(RamBackend *b) { mem_.set_ram_backend(b); }

  // ---- Externally timed mode (ADR 0003 section 2.1: the gem5 GPU model).
  // When on, START validates and latches the launch exactly as in the other
  // modes and creates the Executor, but no scheduler: step() does nothing and
  // the external timing model executes warp instructions through executor(),
  // reports the cycle count with set_external_cycles() (REG-CYC-2) and ends
  // the launch with external_finish(). Apply while not BUSY.
  void set_external(bool on) { external_ = on; }
  bool external() const { return external_; }
  // The launch's Executor; non-null only while BUSY in externally timed mode.
  Executor *executor() { return external_ ? ex_.get() : nullptr; }
  void set_external_cycles(std::uint64_t cycles);
  // Ends the running launch: DONE, plus ERROR and ERR_* from *fault if it is
  // non-null (REG-STATUS-2, REG-ERR-1, ISA-FAULT-3). CYCLES = cycles.
  void external_finish(const ExecInfo *fault, std::uint64_t cycles);
  void set_observer(Observer obs) { observer_ = std::move(obs); }

  // ---- Execution.
  bool busy() const { return status_ & reg::kStatusBusy; }
  // Advances the GPU by one step: one warp instruction (functional mode) or
  // one cycle (timing mode). No effect while not BUSY.
  void step();
  // Steps until DONE or until max_steps steps; returns true if DONE.
  bool run_until_done(std::uint64_t max_steps = UINT64_MAX);
  std::uint64_t steps() const { return steps_; }

  // Statistics of the most recent launch (zero if none ran).
  const ExecStats &exec_stats() const { return exec_stats_; }
  const TimingStats &timing_stats() const { return timing_stats_; }

private:
  std::uint32_t reg_read(std::uint32_t off) const;
  void reg_write(std::uint32_t off, std::uint32_t data);
  void start();
  void finish(const TickResult &r);

  Params p_;
  Memory mem_;
  // Register block state.
  std::uint32_t status_ = 0;
  std::uint32_t err_code_ = 0;
  std::uint32_t err_pc_ = 0;
  std::uint32_t err_warp_ = 0;
  std::uint32_t kernel_pc_ = 0;
  std::uint32_t num_threads_ = 0;
  std::uint32_t arg_ptr_ = 0;
  std::uint64_t cycles_ = 0;
  // Launch state.
  std::unique_ptr<Executor> ex_;
  std::unique_ptr<Scheduler> sched_;
  TimingScheduler *tsched_ = nullptr;
  std::uint64_t steps_ = 0;
  ExecStats exec_stats_;
  TimingStats timing_stats_;
  // Model configuration.
  DispatchOrder order_ = DispatchOrder::kInOrder;
  std::uint64_t seed_ = 1;
  unsigned window_ = 8;
  bool timing_ = false;
  bool external_ = false;
  Observer observer_;
};

} // namespace tinysimt
