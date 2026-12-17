#include "machine.hpp"

#include "fxops.hpp"

#include <bit>
#include <stdexcept>
#include <string>

namespace tinysimt {

const char *fault_name(Fault f) {
  switch (f) {
  case Fault::kNone:
    return "NONE";
  case Fault::kIllegalInstr:
    return "ILLEGAL_INSTR";
  case Fault::kMisaligned:
    return "MISALIGNED";
  case Fault::kAccess:
    return "ACCESS";
  case Fault::kStackOverflow:
    return "STACK_OVERFLOW";
  case Fault::kStackUnderflow:
    return "STACK_UNDERFLOW";
  case Fault::kNonuniformJalr:
    return "NONUNIFORM_JALR";
  case Fault::kExitStackNotEmpty:
    return "EXIT_STACK_NOT_EMPTY";
  case Fault::kFetch:
    return "FETCH";
  case Fault::kBadLaunch:
    return "BAD_LAUNCH";
  }
  return "UNKNOWN";
}

// ---------------------------------------------------------------- Memory

Memory::Memory(std::uint32_t ram_size, std::uint32_t imem_size)
    : ram_size_(ram_size), imem_size_(imem_size), ram_(ram_size, 0),
      imem_(imem_size, 0) {}

bool Memory::in_ram(std::uint32_t addr, std::uint32_t n) const {
  // 64-bit arithmetic: no wrap at the top of the address space.
  std::uint64_t a = addr;
  return a >= kRamBase && a + n <= std::uint64_t{kRamBase} + ram_size_;
}

bool Memory::in_imem(std::uint32_t addr, std::uint32_t n) const {
  std::uint64_t a = addr;
  return a >= kImemBase && a + n <= std::uint64_t{kImemBase} + imem_size_;
}

std::uint32_t Memory::ram_read(std::uint32_t addr, unsigned n) const {
  if (backend_)
    return backend_->read(addr, n);
  std::uint32_t off = addr - kRamBase;
  std::uint32_t v = 0;
  for (unsigned i = 0; i < n; ++i)
    v |= std::uint32_t{ram_[off + i]} << (8 * i);
  return v;
}

void Memory::ram_write(std::uint32_t addr, unsigned n, std::uint32_t v) {
  if (backend_) {
    backend_->write(addr, n, v);
    return;
  }
  std::uint32_t off = addr - kRamBase;
  for (unsigned i = 0; i < n; ++i)
    ram_[off + i] = static_cast<std::uint8_t>(v >> (8 * i));
}

std::uint32_t Memory::imem_read32(std::uint32_t addr) const {
  std::uint32_t off = addr - kImemBase;
  std::uint32_t v = 0;
  for (unsigned i = 0; i < 4; ++i)
    v |= std::uint32_t{imem_[off + i]} << (8 * i);
  return v;
}

void Memory::imem_write32(std::uint32_t addr, std::uint32_t v) {
  std::uint32_t off = addr - kImemBase;
  for (unsigned i = 0; i < 4; ++i)
    imem_[off + i] = static_cast<std::uint8_t>(v >> (8 * i));
}

// -------------------------------------------------------------- Executor

std::unique_ptr<Warp> Executor::make_warp(std::uint32_t id) const {
  auto w = std::make_unique<Warp>(); // registers zero (ISA-EXEC-5)
  w->id = id;
  w->pc = ctx_.kernel_pc;
  w->active = 0xFFFFFFFFu;
  w->stack.reserve(stack_depth_);
  return w;
}

// ISA-CF-12: 4-aligned and IMEM_BASE <= pc <= IMEM_BASE + IMEM_SIZE - 4.
bool Executor::fetchable(std::uint32_t pc) const {
  return (pc & 3u) == 0 && mem_.in_imem(pc, 4);
}

bool Executor::peek(const Warp &w, Insn *out) const {
  if (!fetchable(w.pc))
    return false;
  *out = decode(mem_.imem_read32(w.pc));
  return true;
}

ExecInfo Executor::step(Warp &w) {
  ExecInfo r;
  r.warp = w.id;
  r.pc = w.pc;
  r.active = w.active;
  if (!fetchable(w.pc)) {
    // ISA-CF-12 / ISA-FAULT-3: ERR_PC is the unfetchable PC.
    r.fault = Fault::kFetch;
    r.fault_pc = w.pc;
  } else {
    r.fetched = true;
    r.insn = decode(mem_.imem_read32(w.pc));
    ++stats_.warp_insts;
    stats_.thread_insts += static_cast<unsigned>(std::popcount(w.active));
    ++stats_.mix[static_cast<std::size_t>(r.insn.op)];
    execute(w, r);
  }
  if (r.fault == Fault::kNone && !w.exited)
    check_invariants(w);
  if (obs_ && *obs_)
    (*obs_)(TraceEvent{&r, &w});
  return r;
}

// ISA-CF-11 is a derived invariant: a violation is a bug in this model, not a
// program behavior, so it throws.
void Executor::check_invariants(const Warp &w) const {
  if (w.active == 0)
    throw std::logic_error("ISA-CF-11 violated: empty active mask, warp " +
                           std::to_string(w.id));
  for (const auto &e : w.stack)
    if (e.mask == 0)
      throw std::logic_error("ISA-CF-11 violated: empty stack mask, warp " +
                             std::to_string(w.id));
  if (w.stack.size() > stack_depth_)
    throw std::logic_error("stack deeper than STACK_DEPTH");
}

namespace {

std::int32_t s32(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// RV32I/M integer semantics; b is rs2 or the immediate (as unsigned).
std::uint32_t alu(Op op, std::uint32_t a, std::uint32_t b) {
  switch (op) {
  case Op::kAdd:
  case Op::kAddi:
    return a + b;
  case Op::kSub:
    return a - b;
  case Op::kSll:
  case Op::kSlli:
    return a << (b & 31u);
  case Op::kSrl:
  case Op::kSrli:
    return a >> (b & 31u);
  case Op::kSra:
  case Op::kSrai:
    return static_cast<std::uint32_t>(s32(a) >> (b & 31u)); // C++20: floor
  case Op::kSlt:
  case Op::kSlti:
    return s32(a) < s32(b) ? 1u : 0u;
  case Op::kSltu:
  case Op::kSltiu:
    return a < b ? 1u : 0u;
  case Op::kXor:
  case Op::kXori:
    return a ^ b;
  case Op::kOr:
  case Op::kOri:
    return a | b;
  case Op::kAnd:
  case Op::kAndi:
    return a & b;
  case Op::kMul:
    return a * b; // low 32 bits (ISA-BASE-2); unsigned wraps mod 2^32
  case Op::kFxmul:
    return fx::fxmul(a, b);
  case Op::kFxsqrt:
    return fx::fxsqrt(a);
  case Op::kFxrsqrt:
    return fx::fxrsqrt(a);
  case Op::kMin:
    return fx::fxmin(a, b);
  case Op::kMax:
    return fx::fxmax(a, b);
  default:
    throw std::logic_error("alu: not an ALU op");
  }
}

bool branch_taken(Op op, std::uint32_t a, std::uint32_t b) {
  switch (op) {
  case Op::kBeq:
    return a == b;
  case Op::kBne:
    return a != b;
  case Op::kBlt:
    return s32(a) < s32(b);
  case Op::kBge:
    return s32(a) >= s32(b);
  case Op::kBltu:
    return a < b;
  case Op::kBgeu:
    return a >= b;
  default:
    throw std::logic_error("not a branch");
  }
}

} // namespace

void Executor::execute(Warp &w, ExecInfo &r) {
  const Insn &d = r.insn;
  const std::uint32_t pc = w.pc;
  const std::uint32_t act = w.active;
  const std::uint32_t pc4 = pc + 4u; // wraps mod 2^32 (section 6)
  auto fault = [&](Fault f) {
    r.fault = f;
    r.fault_pc = pc; // ISA-FAULT-3: PC of the faulting instruction
  };
  auto lanes = [act](auto &&fn) {
    for (unsigned l = 0; l < kWarpSize; ++l)
      if (act & (1u << l))
        fn(l);
  };
  auto wr = [&](unsigned l, std::uint32_t v) {
    if (d.writes_rd) // ISA-LANE-1/2
      w.x[l][d.rd] = v;
  };
  auto rs1 = [&](unsigned l) { return w.x[l][d.rs1]; };
  auto rs2 = [&](unsigned l) { return w.x[l][d.rs2]; };

  switch (d.op) {
  case Op::kIllegal:
    fault(Fault::kIllegalInstr); // ISA-FAULT-2
    return;

  case Op::kLui:
    lanes([&](unsigned l) { wr(l, static_cast<std::uint32_t>(d.imm)); });
    w.pc = pc4;
    return;
  case Op::kAuipc: // ISA-BASE-4
    lanes([&](unsigned l) { wr(l, pc + static_cast<std::uint32_t>(d.imm)); });
    w.pc = pc4;
    return;

  case Op::kAddi:
  case Op::kSlti:
  case Op::kSltiu:
  case Op::kXori:
  case Op::kOri:
  case Op::kAndi:
  case Op::kSlli:
  case Op::kSrli:
  case Op::kSrai:
  case Op::kFxsqrt:
  case Op::kFxrsqrt:
    lanes([&](unsigned l) {
      wr(l, alu(d.op, rs1(l), static_cast<std::uint32_t>(d.imm)));
    });
    w.pc = pc4;
    return;

  case Op::kAdd:
  case Op::kSub:
  case Op::kSll:
  case Op::kSlt:
  case Op::kSltu:
  case Op::kXor:
  case Op::kSrl:
  case Op::kSra:
  case Op::kOr:
  case Op::kAnd:
  case Op::kMul:
  case Op::kFxmul:
  case Op::kMin:
  case Op::kMax:
    lanes([&](unsigned l) { wr(l, alu(d.op, rs1(l), rs2(l))); });
    w.pc = pc4;
    return;

  case Op::kSreg: // ISA-CUST-8
    lanes([&](unsigned l) {
      std::uint32_t v = 0;
      switch (d.imm) {
      case 0:
        v = w.id * kWarpSize + l; // TID
        break;
      case 1:
        v = l; // LANE
        break;
      case 2:
        v = w.id; // WARP
        break;
      case 3:
        v = ctx_.num_threads; // NTHREADS (latched)
        break;
      case 4:
        v = ctx_.arg_ptr; // ARGPTR (latched)
        break;
      }
      wr(l, v);
    });
    w.pc = pc4;
    return;

  case Op::kLw:
  case Op::kSw: {
    // ISA-MEM-1: addresses of active lanes; ISA-MEM-9/10: first faulting
    // lane in lane order decides, misaligned before access.
    std::array<std::uint32_t, kWarpSize> a{};
    for (unsigned l = 0; l < kWarpSize; ++l) {
      if (!(act & (1u << l)))
        continue;
      a[l] = rs1(l) + static_cast<std::uint32_t>(d.imm);
      if (a[l] & 3u) {
        fault(Fault::kMisaligned);
        return; // ISA-MEM-11: no lane accesses memory
      }
      if (!mem_.in_ram(a[l], 4)) {
        fault(Fault::kAccess);
        return;
      }
    }
    if (d.op == Op::kLw) {
      std::array<std::uint32_t, kWarpSize> v{};
      lanes([&](unsigned l) { v[l] = mem_.ram_read(a[l], 4); });
      lanes([&](unsigned l) { wr(l, v[l]); });
    } else {
      // Ascending lane order: the highest lane wins (ISA-MEM-5).
      lanes([&](unsigned l) { mem_.ram_write(a[l], 4, rs2(l)); });
    }
    r.mem_lanes = act;
    r.addr = a;
    w.pc = pc4;
    return;
  }

  case Op::kJal: // ISA-CF-7
    lanes([&](unsigned l) { wr(l, pc4); });
    w.pc = pc + static_cast<std::uint32_t>(d.imm);
    return;

  case Op::kJalr: { // ISA-CF-8
    bool first = true;
    std::uint32_t target = 0;
    bool uniform = true;
    lanes([&](unsigned l) {
      std::uint32_t t = (rs1(l) + static_cast<std::uint32_t>(d.imm)) & ~1u;
      if (first) {
        target = t;
        first = false;
      } else if (t != target) {
        uniform = false;
      }
    });
    if (!uniform) {
      fault(Fault::kNonuniformJalr);
      return;
    }
    lanes([&](unsigned l) { wr(l, pc4); });
    w.pc = target;
    return;
  }

  case Op::kBeq:
  case Op::kBne:
  case Op::kBlt:
  case Op::kBge:
  case Op::kBltu:
  case Op::kBgeu: { // ISA-CF-2..5, ISA-CF-10
    const std::uint32_t target = pc + static_cast<std::uint32_t>(d.imm);
    std::uint32_t t_mask = 0;
    lanes([&](unsigned l) {
      if (branch_taken(d.op, rs1(l), rs2(l)))
        t_mask |= 1u << l;
    });
    const std::uint32_t n_mask = act & ~t_mask;
    if (n_mask == 0) { // CF-3 uniform taken
      w.pc = target;
    } else if (t_mask == 0) { // CF-4 uniform not taken
      w.pc = pc4;
    } else if (!w.stack.empty() &&
               w.stack.back().kind == StackEntry::Kind::kSync &&
               w.stack.back().pc == target) { // CF-5(a) break rule
      w.active = n_mask;
      w.pc = pc4;
    } else { // CF-5(b)
      if (w.stack.size() >= stack_depth_) {
        fault(Fault::kStackOverflow); // CF-10
        return;
      }
      w.stack.push_back({StackEntry::Kind::kDiv, pc4, n_mask});
      w.active = t_mask;
      w.pc = target;
    }
    return;
  }

  case Op::kSsy: // ISA-CF-1, ISA-CF-10
    if (w.stack.size() >= stack_depth_) {
      fault(Fault::kStackOverflow);
      return;
    }
    w.stack.push_back(
        {StackEntry::Kind::kSync, pc + static_cast<std::uint32_t>(d.imm), act});
    w.pc = pc4;
    return;

  case Op::kJoin: { // ISA-CF-6
    if (w.stack.empty()) {
      fault(Fault::kStackUnderflow);
      return;
    }
    StackEntry e = w.stack.back();
    w.stack.pop_back();
    w.active = e.mask;
    w.pc = e.kind == StackEntry::Kind::kDiv ? e.pc : pc4;
    return;
  }

  case Op::kExit: // ISA-CF-9
    if (!w.stack.empty()) {
      fault(Fault::kExitStackNotEmpty);
      return;
    }
    w.exited = true;
    return;

  case Op::kCount:
    break;
  }
  throw std::logic_error("execute: unhandled op");
}

} // namespace tinysimt
