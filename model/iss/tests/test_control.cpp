// SIMT control flow (gpu_isa.md section 6, ISA-CF-1..14), including both
// worked examples traced step by step, and the ISA-CF-11 invariant.
#include "helpers.hpp"

using namespace tst;

namespace {

using K = StackEntry::Kind;

struct Step {
  std::uint32_t pc;       // pc of the instruction (offset from IMEM_BASE)
  std::uint32_t active;   // active mask after
  std::uint32_t pc_after; // offset
  std::vector<StackEntry> stack; // after, bottom first
};

// Records the control-flow-relevant events of warp 0.
struct Tracer {
  std::vector<Step> steps;
  std::uint64_t cf11 = 0;
  void install(Gpu &g, bool cf_only = true) {
    g.set_observer([this, cf_only](const TraceEvent &e) {
      if (e.info->fault == Fault::kNone && !e.warp->exited) {
        ++cf11; // ISA-CF-11 checked on every instruction of every warp
        EXPECT_NE(e.warp->active, 0u);
        for (auto &s : e.warp->stack)
          EXPECT_NE(s.mask, 0u);
      }
      if (e.info->warp != 0 || e.info->fault != Fault::kNone)
        return;
      UnitClass u = unit_class(e.info->insn.op);
      if (cf_only && u != UnitClass::kControl)
        return;
      if (e.info->insn.op == Op::kJal || e.info->insn.op == Op::kJalr)
        return; // only ssy, branches, join
      steps.push_back({e.info->pc - kImemBase, e.warp->active,
                       e.warp->pc - kImemBase, e.warp->stack});
    });
  }
};

void expect_steps(const std::vector<Step> &got, const std::vector<Step> &want) {
  ASSERT_EQ(got.size(), want.size());
  for (std::size_t k = 0; k < want.size(); ++k) {
    SCOPED_TRACE("step " + std::to_string(k));
    EXPECT_EQ(got[k].pc, want[k].pc);
    EXPECT_EQ(got[k].active, want[k].active);
    EXPECT_EQ(got[k].pc_after, want[k].pc_after);
    EXPECT_EQ(got[k].stack, want[k].stack);
  }
}

} // namespace

// gpu_isa.md 6.2 (loop with two exits). Lanes 0..3 hit on iteration 1,
// lanes 4..7 miss on iteration 1, lanes 8..15 hit on iteration 2, lanes
// 16..31 hit on iteration 3 (all remaining lanes: CF-3 to DONE).
TEST(ControlFlow, WorkedExampleLoopTwoExits) {
  Gpu g(params());
  Tracer tr;
  tr.install(g);
  for (std::uint32_t l = 0; l < 32; ++l)
    wr32(g, kInA + 4 * l, l < 4 ? 0 : l < 8 ? 100 : l < 16 ? 1 : 2);
  auto kernel = read_asm("cf_loop");
  ASSERT_EQ(words(kernel)[14], enc::sreg(1, 1)) << "SETUP moved";
  auto r = launch(g, kernel, 32, kImemBase + 0x38, kArgBase, {10});
  ASSERT_TRUE(r.done() && !r.error()) << r.err_code;
  const std::vector<StackEntry> s1 = {{K::kSync, 0x4000001C, 0xFFFFFFFF}};
  expect_steps(tr.steps,
               {
                   {0x00, 0xFFFFFFFF, 0x04, s1}, // 1 ssy (CF-1)
                   {0x08, 0xFFFFFFF0, 0x0C, s1}, // 2 CF-5(a), lanes 0..3 hit
                   {0x10, 0xFFFFFF00, 0x14, s1}, // 3 CF-5(a), lanes 4..7 miss
                   {0x18, 0xFFFFFF00, 0x04, s1}, // 4 CF-3 loop back
                   {0x08, 0xFFFF0000, 0x0C, s1}, // 5 CF-5(a), lanes 8..15
                   {0x10, 0xFFFF0000, 0x14, s1}, //   CF-4
                   {0x18, 0xFFFF0000, 0x04, s1}, //   CF-3
                   {0x08, 0xFFFF0000, 0x1C, s1}, // 6 CF-3: pc = DONE
                   {0x1C, 0xFFFFFFFF, 0x20, {}}, // 7 join SYNC (CF-6)
               });
  for (std::uint32_t l = 0; l < 32; ++l)
    EXPECT_EQ(rd32(g, kOut + 4 * l), l < 4    ? 0u
                                     : l < 8  ? 100u
                                     : l < 16 ? 1u
                                              : 3u);
  EXPECT_GT(tr.cf11, 0u);
}

// gpu_isa.md 6.2, second paragraph: the remaining lanes exhaust the step
// budget, the branch at 0x18 is uniformly not taken (CF-4) and they reach the
// JOIN by fall-through with the same result at step 7.
TEST(ControlFlow, WorkedExampleLoopBudgetExhausted) {
  Gpu g(params());
  Tracer tr;
  tr.install(g);
  for (std::uint32_t l = 0; l < 32; ++l)
    wr32(g, kInA + 4 * l, l < 4 ? 0 : l < 8 ? 100 : l < 16 ? 1 : 5);
  auto r = launch(g, read_asm("cf_loop"), 32, kImemBase + 0x38, kArgBase, {2});
  ASSERT_TRUE(r.done() && !r.error());
  const std::vector<StackEntry> s1 = {{K::kSync, 0x4000001C, 0xFFFFFFFF}};
  expect_steps(tr.steps, {
                             {0x00, 0xFFFFFFFF, 0x04, s1},
                             {0x08, 0xFFFFFFF0, 0x0C, s1},
                             {0x10, 0xFFFFFF00, 0x14, s1},
                             {0x18, 0xFFFFFF00, 0x04, s1},
                             {0x08, 0xFFFF0000, 0x0C, s1},
                             {0x10, 0xFFFF0000, 0x14, s1},
                             {0x18, 0xFFFF0000, 0x1C, s1}, // CF-4 fall-through
                             {0x1C, 0xFFFFFFFF, 0x20, {}},
                         });
  for (std::uint32_t l = 16; l < 32; ++l)
    EXPECT_EQ(rd32(g, kOut + 4 * l), 5u + 4u); // t = 5 + 4
}

// gpu_isa.md 6.3 (if/else, DIV path).
TEST(ControlFlow, WorkedExampleIfElse) {
  Gpu g(params());
  Tracer tr;
  tr.install(g);
  auto r = launch(g, read_asm("cf_ifelse"), 32, kImemBase + 0x30);
  ASSERT_TRUE(r.done() && !r.error());
  const StackEntry sync = {K::kSync, 0x40000014, 0xFFFFFFFF};
  expect_steps(tr.steps, {
                             {0x00, 0xFFFFFFFF, 0x04, {sync}}, // 1 CF-1
                             {0x04,
                              0x0000FFFF,
                              0x10, // 2 CF-5(b)
                              {sync, {K::kDiv, 0x40000008, 0xFFFF0000}}},
                             {0x14, 0xFFFF0000, 0x08, {sync}}, // 3 join DIV
                             {0x14, 0xFFFFFFFF, 0x18, {}},     // 5 join SYNC
                         });
  for (std::uint32_t l = 0; l < 32; ++l)
    EXPECT_EQ(rd32(g, kOut + 4 * l), l < 16 ? 2u : 1u);
}

// ISA-CF-2..5 for every branch type with per-lane operands: inside an SSY
// region, a taken lane parks at the JOIN (break rule); x3 = 1 marks the lanes
// that did not take the branch.
TEST(ControlFlow, BranchConditionsPerLane) {
  const std::uint32_t vals[] = {0x00000000, 0x00000001, 0xFFFFFFFF,
                                0x7FFFFFFF, 0x80000000, 0x00010000};
  std::vector<std::uint32_t> a, b;
  for (auto x : vals)
    for (auto y : vals) {
      a.push_back(x);
      b.push_back(y);
    }
  while (a.size() % 32) {
    a.push_back(0);
    b.push_back(0);
  }
  using BrFn = std::uint32_t (*)(unsigned, unsigned, std::int32_t);
  struct Case {
    const char *name;
    BrFn enc;
    bool (*f)(std::uint32_t, std::uint32_t);
  };
  auto S = [](std::uint32_t v) { return static_cast<std::int32_t>(v); };
  (void)S;
  const Case cases[] = {
      {"beq", enc::beq,
       [](std::uint32_t x, std::uint32_t y) { return x == y; }},
      {"bne", enc::bne,
       [](std::uint32_t x, std::uint32_t y) { return x != y; }},
      {"blt", enc::blt,
       [](std::uint32_t x, std::uint32_t y) {
         return static_cast<std::int32_t>(x) < static_cast<std::int32_t>(y);
       }},
      {"bge", enc::bge,
       [](std::uint32_t x, std::uint32_t y) {
         return static_cast<std::int32_t>(x) >= static_cast<std::int32_t>(y);
       }},
      {"bltu", enc::bltu,
       [](std::uint32_t x, std::uint32_t y) { return x < y; }},
      {"bgeu", enc::bgeu,
       [](std::uint32_t x, std::uint32_t y) { return x >= y; }},
  };
  for (const auto &c : cases) {
    Gpu g(params());
    Cf11Checker chk;
    chk.install(g);
    for (std::size_t k = 0; k < a.size(); ++k) {
      wr32(g, kInA + 4 * static_cast<std::uint32_t>(k), a[k]);
      wr32(g, kInB + 4 * static_cast<std::uint32_t>(k), b[k]);
    }
    Prog p;
    p << enc::sreg(5, 0) << enc::slli(6, 5, 2);
    p << enc::li(7, kInA) << enc::add(8, 7, 6) << enc::lw(1, 8, 0);
    p << enc::li(7, kInB) << enc::add(8, 7, 6) << enc::lw(2, 8, 0);
    p << enc::ssy(12) << c.enc(1, 2, 8) << enc::addi(3, 0, 1) << enc::kJoin;
    p << enc::li(7, kOut) << enc::add(8, 7, 6) << enc::sw(3, 8, 0)
      << enc::kExit;
    auto r = launch(g, p, static_cast<std::uint32_t>(a.size()));
    ASSERT_FALSE(r.error()) << c.name;
    for (std::size_t k = 0; k < a.size(); ++k)
      EXPECT_EQ(rd32(g, kOut + 4 * static_cast<std::uint32_t>(k)),
                c.f(a[k], b[k]) ? 0u : 1u)
          << c.name << " " << std::hex << a[k] << " " << b[k];
  }
}

// ISA-CF-10: the ninth SSY overflows STACK_DEPTH = 8.
TEST(ControlFlow, SsyStackOverflow) {
  Gpu g(params());
  Prog p;
  for (int k = 0; k < 9; ++k)
    p << enc::ssy(0x100);
  p << enc::kExit;
  auto r = launch(g, p, 32);
  EXPECT_TRUE(r.done() && r.error());
  EXPECT_EQ(r.err_code, 4u);
  EXPECT_EQ(r.err_pc, kImemBase + 8 * 4);
}

// ISA-CF-10: a divergent branch under CF-5(b) with a full stack overflows;
// ISA-CF-5(a) at a full stack never pushes and never overflows.
TEST(ControlFlow, DivergentPushOverflowVsBreakRule) {
  auto prog = [](bool break_rule) {
    Prog p;
    p << enc::sreg(1, 1) << enc::addi(2, 0, 16); // 0x00, 0x04
    for (int k = 0; k < 7; ++k)
      p << enc::ssy(0x200);     // 0x08..0x20 (7 entries)
    p << enc::ssy(0x60 - 0x24); // 0x24: 8th entry, SYNC pc = 0x60
    // 0x28: divergent branch; target 0x60 (= top SYNC: break rule) or 0x5C.
    p << enc::blt(1, 2, break_rule ? 0x60 - 0x28 : 0x5C - 0x28);
    while (p.w.size() < 0x5C / 4)
      p << enc::kNop;
    p << enc::kNop;  // 0x5C
    p << enc::kJoin; // 0x60
    p << enc::kExit; // 0x64 (stack still holds 7 entries -> code 7)
    return p;
  };
  {
    Gpu g(params());
    auto r = launch(g, prog(false), 32);
    EXPECT_EQ(r.err_code, 4u);
    EXPECT_EQ(r.err_pc, kImemBase + 0x28);
  }
  {
    Gpu g(params());
    auto r = launch(g, prog(true), 32);
    EXPECT_EQ(r.err_code, 7u) << "break rule must not overflow";
    EXPECT_EQ(r.err_pc, kImemBase + 0x64);
  }
}

// ISA-CF-6: JOIN with an empty stack.
TEST(ControlFlow, JoinUnderflow) {
  Gpu g(params());
  Prog p;
  p << enc::kNop << enc::kJoin << enc::kExit;
  auto r = launch(g, p, 32);
  EXPECT_EQ(r.err_code, 5u);
  EXPECT_EQ(r.err_pc, kImemBase + 4);
}

// gpu_isa.md 6.1 note: a DIV entry pushed with no enclosing SSY leads to
// STACK_UNDERFLOW on the second JOIN.
TEST(ControlFlow, DivWithoutSsyUnderflowsOnSecondJoin) {
  Gpu g(params());
  Prog p;
  p << enc::sreg(1, 1) << enc::addi(2, 0, 16); // 0x00, 0x04
  p << enc::blt(1, 2, 12);                     // 0x08 -> 0x14 (divergent)
  p << enc::kNop;                              // 0x0C
  p << enc::jal(0, 8);                         // 0x10 -> 0x18
  p << enc::kNop;                              // 0x14
  p << enc::kJoin;                             // 0x18
  p << enc::kExit;                             // 0x1C
  auto r = launch(g, p, 32);
  EXPECT_EQ(r.err_code, 5u);
  EXPECT_EQ(r.err_pc, kImemBase + 0x18);
}

// ISA-CF-9: EXIT with a non-empty stack.
TEST(ControlFlow, ExitWithNonEmptyStack) {
  Gpu g(params());
  Prog p;
  p << enc::ssy(8) << enc::kExit << enc::kJoin;
  auto r = launch(g, p, 32);
  EXPECT_EQ(r.err_code, 7u);
  EXPECT_EQ(r.err_pc, kImemBase + 4);
}

// ISA-CF-9: EXIT terminates the whole warp regardless of the active mask.
TEST(ControlFlow, ExitWithPartialMaskEndsWarp) {
  Gpu g(params());
  std::vector<std::uint32_t> exit_masks;
  g.set_observer([&](const TraceEvent &e) {
    if (e.info->insn.op == Op::kExit) {
      exit_masks.push_back(e.info->active);
      EXPECT_TRUE(e.warp->exited);
    }
  });
  Prog p;
  // A DIV entry without SSY: after the JOIN pops it, active = lanes >= 16 and
  // the stack is empty, so EXIT is legal with a partial mask and ends the
  // warp; lanes 0..15 never run again.
  p << enc::sreg(1, 1) << enc::addi(2, 0, 16); // 0x00, 0x04
  p << enc::blt(1, 2, 0x14 - 0x08);            // 0x08 -> 0x14, push DIV
  p << enc::kExit;                             // 0x0C
  p << enc::kNop;                              // 0x10
  p << enc::kJoin;                             // 0x14 pop DIV -> 0x0C
  auto r = launch(g, p, 64);
  EXPECT_TRUE(r.done() && !r.error()) << r.err_code;
  EXPECT_EQ(exit_masks, (std::vector<std::uint32_t>{0xFFFF0000u, 0xFFFF0000u}));
}

// ISA-CF-8: JALR targets must agree across active lanes.
TEST(ControlFlow, NonuniformJalr) {
  Gpu g(params());
  Prog p;
  p << enc::sreg(1, 1) << enc::slli(1, 1, 2) << enc::li(2, kImemBase + 0x40)
    << enc::add(2, 2, 1) << enc::jalr(0, 2, 0) << enc::kExit;
  auto r = launch(g, p, 32);
  EXPECT_EQ(r.err_code, 6u);
  EXPECT_EQ(r.err_pc, kImemBase + 0x14);
}

// gpu_isa.md 6.1: a branch from inside a nested SSY region to the outer SSY
// label is handled by CF-5(b); the lanes that took it rejoin at the inner
// JOIN, not after the outer one.
TEST(ControlFlow, NestedBreakToOuterLabelUsesDivPath) {
  Gpu g(params());
  Tracer tr;
  tr.install(g);
  Prog p;
  p << enc::sreg(1, 1) << enc::addi(2, 0, 16); // 0x00, 0x04
  p << enc::ssy(0x20 - 0x08);                  // 0x08 OUTER = 0x20
  p << enc::ssy(0x18 - 0x0C);                  // 0x0C INNER = 0x18
  p << enc::blt(1, 2, 0x20 - 0x10);            // 0x10 -> OUTER
  p << enc::addi(3, 3, 1);                     // 0x14 (not-taken lanes)
  p << enc::kJoin;                             // 0x18 INNER
  p << enc::addi(4, 4, 1);                     // 0x1C
  p << enc::kJoin;                             // 0x20 OUTER
  p << enc::sreg(5, 0) << enc::slli(5, 5, 2) << enc::li(6, kOut)
    << enc::add(5, 5, 6) << enc::sw(3, 5, 0) << enc::sw(4, 5, 0x200)
    << enc::kExit;
  auto r = launch(g, p, 32);
  ASSERT_TRUE(r.done() && !r.error()) << r.err_code;
  const StackEntry outer = {K::kSync, 0x40000020, 0xFFFFFFFF};
  const StackEntry inner = {K::kSync, 0x40000018, 0xFFFFFFFF};
  expect_steps(tr.steps,
               {
                   {0x08, 0xFFFFFFFF, 0x0C, {outer}},
                   {0x0C, 0xFFFFFFFF, 0x10, {outer, inner}},
                   {0x10,
                    0x0000FFFF,
                    0x20,
                    {outer, inner, {K::kDiv, 0x40000014, 0xFFFF0000}}},
                   {0x20, 0xFFFF0000, 0x14, {outer, inner}}, // pops DIV
                   {0x18, 0xFFFFFFFF, 0x1C, {outer}},
                   {0x20, 0xFFFFFFFF, 0x24, {}},
               });
  for (std::uint32_t l = 0; l < 32; ++l) {
    EXPECT_EQ(rd32(g, kOut + 4 * l), l < 16 ? 0u : 1u);
    EXPECT_EQ(rd32(g, kOut + 0x200 + 4 * l), 1u); // all lanes ran 0x1C
  }
}

// ISA-CF-5(a) applies only if the top entry is SYNC: a divergent branch whose
// target equals the pc of a DIV entry on top takes CF-5(b) (pushes).
TEST(ControlFlow, BreakRuleNotAppliedToDivTop) {
  Gpu g(params());
  std::size_t max_depth = 0;
  g.set_observer([&](const TraceEvent &e) {
    max_depth = std::max(max_depth, e.warp->stack.size());
  });
  Prog p;
  p << enc::sreg(1, 1) << enc::addi(2, 0, 16) << enc::addi(3, 0, 8); // 0x00..
  p << enc::ssy(0x30 - 0x0C);       // 0x0C END = 0x30
  p << enc::blt(1, 2, 0x1C - 0x10); // 0x10 -> ELSE, push {DIV, 0x14, >=16}
  p << enc::addi(4, 4, 1);          // 0x14 A
  p << enc::jal(0, 0x30 - 0x18);    // 0x18 -> END
  p << enc::blt(1, 3, 0x14 - 0x1C); // 0x1C ELSE: target A == top DIV pc
  p << enc::addi(5, 5, 1);          // 0x20
  p << enc::kJoin;                  // 0x24
  p << enc::kNop << enc::kNop;      // 0x28, 0x2C
  p << enc::kJoin;                  // 0x30 END
  p << enc::sreg(6, 0) << enc::slli(6, 6, 2) << enc::li(7, kOut)
    << enc::add(6, 6, 7) << enc::sw(4, 6, 0) << enc::sw(5, 6, 0x100)
    << enc::kExit;
  auto r = launch(g, p, 32);
  ASSERT_TRUE(r.done() && !r.error()) << r.err_code;
  EXPECT_EQ(max_depth, 3u); // SYNC + DIV + DIV
  for (std::uint32_t l = 0; l < 32; ++l) {
    EXPECT_EQ(rd32(g, kOut + 4 * l), (l < 8 || l >= 16) ? 1u : 0u) << l;
    EXPECT_EQ(rd32(g, kOut + 0x100 + 4 * l), (l >= 8 && l < 16) ? 1u : 0u) << l;
  }
}

// ISA-CF-12 / ISA-CF-14: transfers to unfetchable PCs complete; the fault is
// raised at fetch with ERR_PC = the unfetchable PC. Never-fetched targets
// cause no fault.
TEST(ControlFlow, FetchFaultsAndNeverFetchedTargets) {
  const std::uint32_t imem_end = kImemBase + params().imem_size;
  {
    // Uniformly taken branch to pc + 2 (misaligned).
    Gpu g(params());
    Prog p;
    p << enc::kNop << enc::beq(0, 0, 2) << enc::kExit;
    auto r = launch(g, p, 32);
    EXPECT_EQ(r.err_code, 8u);
    EXPECT_EQ(r.err_pc, kImemBase + 4 + 2);
  }
  {
    // Not-taken branch with a misaligned target, SSY to a misaligned target
    // that is never fetched: no fault.
    Gpu g(params());
    Prog p;
    p << enc::bne(0, 0, 2) << enc::ssy(6) << enc::kJoin << enc::kExit;
    auto r = launch(g, p, 32);
    EXPECT_TRUE(r.done() && !r.error()) << r.err_code;
  }
  {
    // JAL to pc + 2.
    Gpu g(params());
    Prog p;
    p << enc::jal(1, 2);
    auto r = launch(g, p, 32);
    EXPECT_EQ(r.err_code, 8u);
    EXPECT_EQ(r.err_pc, kImemBase + 2);
  }
  {
    // JALR to the first address past IMEM, and into RAM.
    for (std::uint32_t target : {imem_end, kRamBase, 0u}) {
      Gpu g(params());
      Prog p;
      p << enc::li(1, target) << enc::jalr(0, 1, 0);
      auto r = launch(g, p, 32);
      EXPECT_EQ(r.err_code, 8u);
      EXPECT_EQ(r.err_pc, target);
    }
  }
  {
    // pc + 4 running past the end of IMEM.
    Gpu g(params());
    g.load_imem(params().imem_size - 4, {0x13, 0, 0, 0}); // nop at last word
    g.mmio_write(kGpuBase + reg::kKernelPc, imem_end - 4);
    g.mmio_write(kGpuBase + reg::kNumThreads, 32);
    g.mmio_write(kGpuBase + reg::kCtrl, 1);
    g.run_until_done(1000);
    EXPECT_EQ(g.mmio_read(kGpuBase + reg::kErrCode), 8u);
    EXPECT_EQ(g.mmio_read(kGpuBase + reg::kErrPc), imem_end);
  }
}

// ISA-CF-3 special case: a uniformly taken branch to the top SYNC pc simply
// jumps there and the JOIN executes normally (also covered by step 6 of the
// loop example).
TEST(ControlFlow, UniformBranchToSyncTarget) {
  Gpu g(params());
  Tracer tr;
  tr.install(g);
  Prog p;
  p << enc::ssy(12) << enc::beq(0, 0, 8) << enc::kNop << enc::kJoin
    << enc::kExit;
  auto r = launch(g, p, 32);
  ASSERT_TRUE(r.done() && !r.error());
  const StackEntry s = {K::kSync, 0x4000000C, 0xFFFFFFFF};
  expect_steps(tr.steps, {
                             {0x00, 0xFFFFFFFF, 0x04, {s}},
                             {0x04, 0xFFFFFFFF, 0x0C, {s}},
                             {0x0C, 0xFFFFFFFF, 0x10, {}},
                         });
}

// ISA-CF-7: JAL is warp-uniform and leaves mask and stack unchanged.
TEST(ControlFlow, JalLeavesMaskAndStack) {
  Gpu g(params());
  std::vector<std::pair<std::uint32_t, std::size_t>> seen;
  g.set_observer([&](const TraceEvent &e) {
    if (e.info->insn.op == Op::kJal)
      seen.emplace_back(e.warp->active, e.warp->stack.size());
  });
  Prog p;
  p << enc::sreg(1, 1) << enc::addi(2, 0, 8)
    << enc::ssy(0x1C - 0x08)       // 0x08 -> 0x1C
    << enc::bge(1, 2, 0x1C - 0x0C) // 0x0C park lanes >= 8
    << enc::jal(0, 8)              // 0x10 -> 0x18
    << enc::kNop                   // 0x14
    << enc::kNop                   // 0x18
    << enc::kJoin                  // 0x1C
    << enc::kExit;
  auto r = launch(g, p, 32);
  ASSERT_FALSE(r.error());
  ASSERT_EQ(seen.size(), 1u);
  EXPECT_EQ(seen[0].first, 0x000000FFu);
  EXPECT_EQ(seen[0].second, 1u);
}
