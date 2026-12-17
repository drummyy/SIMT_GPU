// Architectural state and single-instruction execution of the TinySIMT GPU
// (gpu_isa.md sections 2..7). Schedulers (functional or timing) decide which
// warp executes next; the Executor defines what an instruction does.
#pragma once

#include "decode.hpp"
#include "params.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace tinysimt {

// ISA-FAULT-1.
enum class Fault : std::uint32_t {
  kNone = 0,
  kIllegalInstr = 1,
  kMisaligned = 2,
  kAccess = 3,
  kStackOverflow = 4,
  kStackUnderflow = 5,
  kNonuniformJalr = 6,
  kExitStackNotEmpty = 7,
  kFetch = 8,
  kBadLaunch = 9,
};
const char *fault_name(Fault f);

// External RAM storage (ADR 0003 section 2.1). When a backend is set, every RAM
// data access (GPU loads and stores, controller bus accesses, loader preload
// and dump) goes to it instead of Memory's own array; the address checks stay
// in Memory. The gem5 adapter sets one so that RAM is the shared gem5 memory.
// The ISS's own runs never set one. Addresses are bus addresses inside RAM;
// n is 1, 2 or 4; data little-endian in the low bits (MM-AS-1).
class RamBackend {
public:
  virtual ~RamBackend() = default;
  virtual std::uint32_t read(std::uint32_t addr, unsigned n) = 0;
  virtual void write(std::uint32_t addr, unsigned n, std::uint32_t v) = 0;
};

// RAM and IMEM contents (memory_map.md). Access-rule checks for the controller
// live in Gpu (bus); the GPU-side checks live in the Executor.
class Memory {
public:
  Memory(std::uint32_t ram_size, std::uint32_t imem_size);
  std::uint32_t ram_size() const { return ram_size_; }
  std::uint32_t imem_size() const { return imem_size_; }

  // MM-RAM-1: true if [addr, addr+n) lies inside RAM.
  bool in_ram(std::uint32_t addr, std::uint32_t n) const;
  // MM-IMEM-1: true if [addr, addr+n) lies inside IMEM.
  bool in_imem(std::uint32_t addr, std::uint32_t n) const;

  // Little-endian accessors (MM-AS-1). Preconditions: in range.
  std::uint32_t ram_read(std::uint32_t addr, unsigned n) const;
  void ram_write(std::uint32_t addr, unsigned n, std::uint32_t v);
  std::uint32_t imem_read32(std::uint32_t addr) const;
  void imem_write32(std::uint32_t addr, std::uint32_t v);

  // RAM storage: Memory's own array unless a backend is set (RamBackend).
  void set_ram_backend(RamBackend *b) { backend_ = b; }
  RamBackend *ram_backend() const { return backend_; }

  // Memory's own array (unused while a backend is set).
  std::vector<std::uint8_t> &ram() { return ram_; }
  const std::vector<std::uint8_t> &ram() const { return ram_; }
  std::vector<std::uint8_t> &imem() { return imem_; }
  const std::vector<std::uint8_t> &imem() const { return imem_; }

private:
  std::uint32_t ram_size_;
  std::uint32_t imem_size_;
  std::vector<std::uint8_t> ram_;
  std::vector<std::uint8_t> imem_;
  RamBackend *backend_ = nullptr;
};

// Reconvergence stack entry (gpu_isa.md section 6).
struct StackEntry {
  enum class Kind : std::uint8_t { kSync, kDiv };
  Kind kind;
  std::uint32_t pc;
  std::uint32_t mask;
  bool operator==(const StackEntry &) const = default;
};

// Per-warp architectural state (ISA-EXEC-3..5).
struct Warp {
  std::uint32_t id = 0; // global warp id
  std::uint32_t pc = 0;
  std::uint32_t active = 0xFFFFFFFFu;
  std::vector<StackEntry> stack;
  std::array<std::array<std::uint32_t, 32>, kWarpSize> x{}; // x[lane][reg]
  bool exited = false;
};

// Values latched at START (REG-LAUNCH-1, REG-LAUNCH-4).
struct LaunchCtx {
  std::uint32_t kernel_pc = 0;
  std::uint32_t num_threads = 0;
  std::uint32_t arg_ptr = 0;
  std::uint32_t num_warps() const { return num_threads / kWarpSize; }
};

// Result of executing (or attempting) one warp instruction.
struct ExecInfo {
  std::uint32_t warp = 0;
  std::uint32_t pc = 0;     // PC of the instruction
  std::uint32_t active = 0; // active mask at issue
  Insn insn;                // decoded (op = kIllegal on fetch fault)
  bool fetched = false;     // false on a FETCH fault
  Fault fault = Fault::kNone;
  std::uint32_t fault_pc = 0;  // ERR_PC (ISA-FAULT-3)
  std::uint32_t mem_lanes = 0; // lanes that accessed memory (LW/SW, no fault)
  std::array<std::uint32_t, kWarpSize> addr{}; // their addresses
};

// Observation of one executed warp instruction, for tests and tracing.
struct TraceEvent {
  const ExecInfo *info;
  const Warp *warp; // state after the instruction
};
using Observer = std::function<void(const TraceEvent &)>;

struct ExecStats {
  std::uint64_t warp_insts = 0;
  std::uint64_t thread_insts = 0;
  std::array<std::uint64_t, static_cast<std::size_t>(Op::kCount)> mix{};
};

// Executes warp instructions against Memory for one launch.
class Executor {
public:
  Executor(Memory &mem, const LaunchCtx &ctx, unsigned stack_depth)
      : mem_(mem), ctx_(ctx), stack_depth_(stack_depth) {}

  // A new warp in its ISA-EXEC-5 initial state.
  std::unique_ptr<Warp> make_warp(std::uint32_t id) const;

  // Decodes the instruction at the warp's PC without executing it. Returns
  // false (and leaves *out untouched) if the fetch would fault (ISA-CF-12).
  bool peek(const Warp &w, Insn *out) const;

  // Executes the warp's next instruction (fetch, decode, execute).
  ExecInfo step(Warp &w);

  void set_observer(const Observer *obs) { obs_ = obs; }
  const ExecStats &stats() const { return stats_; }
  const LaunchCtx &ctx() const { return ctx_; }

private:
  bool fetchable(std::uint32_t pc) const;
  void execute(Warp &w, ExecInfo &r);
  void check_invariants(const Warp &w) const;

  Memory &mem_;
  LaunchCtx ctx_;
  unsigned stack_depth_;
  const Observer *obs_ = nullptr;
  ExecStats stats_;
};

} // namespace tinysimt
