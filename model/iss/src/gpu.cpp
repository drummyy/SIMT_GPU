#include "gpu.hpp"

#include <stdexcept>

namespace tinysimt {

Gpu::Gpu(const Params &p) : p_(p), mem_(p.ram_size, p.imem_size) {
  p_.validate();
}

void Gpu::set_dispatch(DispatchOrder order, std::uint64_t seed,
                       unsigned window) {
  order_ = order;
  seed_ = seed;
  window_ = window;
}

// ------------------------------------------------------------------ bus

namespace {
bool in_window(std::uint32_t addr) {
  return addr >= kGpuBase && addr - kGpuBase < kGpuWindow;
}
void check_size(unsigned size) {
  if (size != 1 && size != 2 && size != 4)
    throw std::invalid_argument("bus access size must be 1, 2 or 4");
}
} // namespace

std::uint32_t Gpu::bus_read(std::uint32_t addr, unsigned size) {
  check_size(size);
  if (in_window(addr)) // REG-ACC-1: only aligned words
    return (size == 4 && (addr & 3u) == 0) ? reg_read(addr - kGpuBase) : 0;
  if (mem_.in_imem(addr, 1)) // MM-IMEM-2, MM-IMEM-4
    return (size == 4 && (addr & 3u) == 0) ? mem_.imem_read32(addr) : 0;
  if (mem_.in_ram(addr, 1)) { // MM-RAM-2
    if (addr & (size - 1))
      throw std::invalid_argument("misaligned controller RAM access");
    return mem_.ram_read(addr, size);
  }
  return 0; // MM-ACC-1
}

void Gpu::bus_write(std::uint32_t addr, unsigned size, std::uint32_t data) {
  check_size(size);
  if (in_window(addr)) { // REG-ACC-1
    if (size == 4 && (addr & 3u) == 0)
      reg_write(addr - kGpuBase, data);
    return;
  }
  if (mem_.in_imem(addr, 1)) { // MM-IMEM-3, MM-IMEM-4
    if (size == 4 && (addr & 3u) == 0 && !busy())
      mem_.imem_write32(addr, data);
    return;
  }
  if (mem_.in_ram(addr, 1)) { // MM-RAM-2 (MM-RAM-6: allowed while BUSY)
    if (addr & (size - 1))
      throw std::invalid_argument("misaligned controller RAM access");
    mem_.ram_write(addr, size, data);
    return;
  }
  // MM-ACC-1: ignored.
}

// ------------------------------------------------------------ registers

std::uint32_t Gpu::reg_read(std::uint32_t off) const {
  switch (off) {
  case reg::kId:
    return kGpuId; // REG-ID-1
  case reg::kVersion:
    return kGpuVersion;
  case reg::kConfig: // REG-CFG-1
    return (std::uint32_t{p_.warp_size} << 24) |
           (std::uint32_t{p_.lanes} << 16) |
           (std::uint32_t{p_.warps_per_core} << 8) | p_.num_cores;
  case reg::kImemSize:
    return p_.imem_size; // REG-IMEM-1
  case reg::kCtrl:
    return 0; // WO (REG-ACC-2)
  case reg::kStatus:
    return status_;
  case reg::kErrCode:
    return err_code_;
  case reg::kErrPc:
    return err_pc_;
  case reg::kErrWarp:
    return err_warp_;
  case reg::kKernelPc:
    return kernel_pc_;
  case reg::kNumThreads:
    return num_threads_;
  case reg::kArgPtr:
    return arg_ptr_;
  case reg::kCyclesLo: // REG-CYC-2: current count
    return static_cast<std::uint32_t>(cycles_);
  case reg::kCyclesHi:
    return static_cast<std::uint32_t>(cycles_ >> 32);
  default:
    return 0; // REG-ACC-4
  }
}

void Gpu::reg_write(std::uint32_t off, std::uint32_t data) {
  switch (off) {
  case reg::kCtrl: // REG-CTRL-1
    if ((data & 1u) && !busy())
      start();
    return;
  case reg::kKernelPc: // REG-LAUNCH-4: writable any time
    kernel_pc_ = data;
    return;
  case reg::kNumThreads:
    num_threads_ = data;
    return;
  case reg::kArgPtr:
    arg_ptr_ = data;
    return;
  default:
    return; // RO registers and unlisted offsets ignore writes
  }
}

void Gpu::start() {
  // REG-CTRL-1: clear DONE, ERROR, ERR_*, CYCLES; latch launch values.
  status_ = 0;
  err_code_ = err_pc_ = err_warp_ = 0;
  cycles_ = 0;
  steps_ = 0;
  exec_stats_ = {};
  timing_stats_ = {};
  LaunchCtx ctx{kernel_pc_, num_threads_, arg_ptr_};

  // REG-LAUNCH-2 / ISA-EXEC-1: invalid launch.
  bool bad = ctx.num_threads == 0 || (ctx.num_threads % kWarpSize) != 0 ||
             (ctx.kernel_pc & 3u) != 0 || !mem_.in_imem(ctx.kernel_pc, 4);
  if (bad) {
    status_ = reg::kStatusDone | reg::kStatusError;
    err_code_ = static_cast<std::uint32_t>(Fault::kBadLaunch);
    err_pc_ = ctx.kernel_pc;
    err_warp_ = 0;
    return;
  }

  ex_ = std::make_unique<Executor>(mem_, ctx, p_.stack_depth);
  ex_->set_observer(&observer_);
  if (external_) {
    tsched_ = nullptr;
    sched_.reset();
  } else if (timing_) {
    auto t = std::make_unique<TimingScheduler>(*ex_, p_);
    tsched_ = t.get();
    sched_ = std::move(t);
  } else {
    tsched_ = nullptr;
    sched_ =
        std::make_unique<FunctionalScheduler>(*ex_, order_, seed_, window_);
  }
  status_ = reg::kStatusBusy;
}

void Gpu::step() {
  if (!busy() || external_)
    return;
  TickResult r = sched_->tick();
  ++steps_;
  cycles_ = tsched_ ? tsched_->stats().cycles : steps_; // T-6.2, T-6.3
  exec_stats_ = ex_->stats();
  if (tsched_)
    timing_stats_ = tsched_->stats();
  if (r.status != TickResult::Status::kRunning)
    finish(r);
}

void Gpu::finish(const TickResult &r) {
  // REG-STATUS-2, REG-ERR-1, ISA-FAULT-3.
  status_ = reg::kStatusDone;
  if (r.status == TickResult::Status::kFault) {
    status_ |= reg::kStatusError;
    err_code_ = static_cast<std::uint32_t>(r.fault.fault);
    err_pc_ = r.fault.fault_pc;
    err_warp_ = r.fault.warp;
  }
  sched_.reset();
  tsched_ = nullptr;
  ex_.reset();
}

void Gpu::set_external_cycles(std::uint64_t cycles) {
  if (busy() && external_)
    cycles_ = cycles;
}

void Gpu::external_finish(const ExecInfo *fault, std::uint64_t cycles) {
  if (!busy() || !external_)
    throw std::logic_error("external_finish: no externally timed launch");
  cycles_ = cycles;
  exec_stats_ = ex_->stats();
  TickResult r;
  if (fault) {
    r.status = TickResult::Status::kFault;
    r.fault = *fault;
  } else {
    r.status = TickResult::Status::kDone;
  }
  finish(r);
}

bool Gpu::run_until_done(std::uint64_t max_steps) {
  for (std::uint64_t i = 0; i < max_steps && busy(); ++i)
    step();
  return (status_ & reg::kStatusDone) != 0;
}

// --------------------------------------------------------------- loader

void Gpu::load_ram(std::uint32_t addr, const std::vector<std::uint8_t> &b) {
  if (b.empty())
    return;
  if (!mem_.in_ram(addr, static_cast<std::uint32_t>(b.size())) ||
      b.size() > 0xFFFFFFFFu)
    throw std::out_of_range("load_ram: range outside RAM");
  if (mem_.ram_backend()) {
    for (std::size_t i = 0; i < b.size(); ++i)
      mem_.ram_write(addr + static_cast<std::uint32_t>(i), 1, b[i]);
    return;
  }
  std::copy(b.begin(), b.end(), mem_.ram().begin() + (addr - kRamBase));
}

void Gpu::load_imem(std::uint32_t offset, const std::vector<std::uint8_t> &b) {
  if (b.empty())
    return;
  if (std::uint64_t{offset} + b.size() > p_.imem_size)
    throw std::out_of_range("load_imem: range outside IMEM");
  std::copy(b.begin(), b.end(), mem_.imem().begin() + offset);
}

std::vector<std::uint8_t> Gpu::dump_ram(std::uint32_t addr,
                                        std::uint32_t len) const {
  if (len == 0)
    return {};
  if (!mem_.in_ram(addr, len))
    throw std::out_of_range("dump_ram: range outside RAM");
  if (mem_.ram_backend()) {
    std::vector<std::uint8_t> out(len);
    for (std::uint32_t i = 0; i < len; ++i)
      out[i] = static_cast<std::uint8_t>(mem_.ram_read(addr + i, 1));
    return out;
  }
  auto first = mem_.ram().begin() + (addr - kRamBase);
  return std::vector<std::uint8_t>(first, first + len);
}

} // namespace tinysimt
