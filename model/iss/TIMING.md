# TinySIMT ISS timing mode: assumptions

Status: model assumptions written by the model-engineer before the timing mode
was implemented (2026-12-17). **Not normative.** Nothing here is a spec rule:
the ISA defines no timing (ISA-TIME-1). These assumptions exist so that ADR 0002
items A2 (LANES), A4 (WARPS_PER_CORE), A5 (NUM_CORES) and A6 (sqrt/mul units)
can be compared under one consistent, documented cost model. Every latency named
below is a parameter in `model/configs/tinysimt_params.json` (section `timing`);
the defaults there are placeholders chosen for plausibility, not measurements,
and are meant to be swept.

## T-0. Relation to the functional model

- T-0.1 The timing mode is layered on the same functional execution as the
  functional mode. A warp instruction is executed functionally (registers,
  memory, PC, mask, stack, faults) at the cycle it **starts issuing**. The timing
  model only decides *when* each warp instruction issues; it never changes what
  the instruction does.
- T-0.2 This is sound because warps do not communicate (ISA-MEM-7, LP-DISP-2):
  executing an instruction at issue instead of at writeback cannot change the
  results of a correct kernel. A test checks that RAM after a launch is identical
  with timing on and off, and for several dispatch orders.
- T-0.3 On a fault, the launch ends at the cycle the faulting instruction issues
  (DONE and ERROR set at the end of that cycle).

## T-1. Structure

- T-1.1 NUM_CORES cores. Each core has WARPS_PER_CORE warp slots (resident
  warps), one issue port, LANES physical lanes, one MUL/FXMUL unit, one
  FXSQRT/FXRSQRT unit, and a shared path to one memory port (T-5).
- T-1.2 WARP_SIZE = 32. A warp instruction occupies its core's issue port for
  `I = ceil(32 / LANES)` consecutive cycles (lane groups of LANES threads, as in
  G80). Every warp instruction takes I cycles of the port, including JOIN, EXIT,
  SSY and branches, regardless of how many lanes are active (inactive lanes are
  not compacted out).
- T-1.3 **Fetch and decode are free in v1**: there is no instruction cache, no
  fetch bandwidth limit and no decode stage cost. An instruction is available to
  issue as soon as the warp's previous instruction allows (T-3). IMEM is a
  separate memory from RAM, so fetch never uses the RAM port.

## T-2. Dispatch of warps to cores

- T-2.1 Warps are dispatched in increasing global warp id. At the start of each
  cycle, free slots are filled in slot-major order across cores (slot 0 of core
  0, slot 0 of core 1, ..., slot 1 of core 0, ...), so the first warps are spread
  over all cores.
- T-2.2 A warp dispatched into a slot at cycle t may first issue at cycle
  t + T_DISPATCH (register-file initialization per ISA-EXEC-5 and PC setup).
  The launch's first dispatch happens at cycle 0 (the cycle after START).
- T-2.3 A slot becomes free I cycles after its warp starts issuing EXIT (when
  EXIT leaves the issue port). Outstanding stores of that warp continue in the
  memory port (T-5); they do not hold the slot.

## T-3. Issue

- T-3.1 Each core issues at most one warp instruction per cycle, and only when
  its issue port is free (T-1.2).
- T-3.2 Round-robin: the core considers its slots starting from the slot after
  the one that issued last, and issues the first ready warp.
- T-3.3 Per-warp in-order issue: a warp's next instruction is the one at its PC.
  A warp cannot issue its next instruction before its previous instruction has
  left the issue port (t + I).
- T-3.4 Control: after a control instruction (conditional branch, JAL, JALR,
  SSY, JOIN) starts issuing at cycle t, the warp's next instruction may issue no
  earlier than t + max(I, L_BRANCH). (The next PC and mask are known only after
  the branch resolves; there is no branch prediction.)
- T-3.5 A warp is **ready** at cycle t if all hold, checked in this order (the
  first that fails is the warp's blocking reason, T-7):
  1. control / in-order: t >= the warp's next-issue time (T-3.3, T-3.4);
  2. dependency (scoreboard): every source register the instruction reads, and
     its destination register (WAW), has no write in flight: t >= ready time of
     each of those registers (T-4). x0 never has a write in flight;
  3. unit busy: for FXSQRT/FXRSQRT with SQRT_UNIT = "iterative", the core's
     sqrt unit is free (T-4.3);
  4. memory: for LW/SW, the memory port backlog allows a new request (T-5.3).
  An instruction whose fetch would fault or that is illegal is always ready (it
  issues, faults and ends the launch, T-0.3).

## T-4. Execution units and latencies

Latencies count from the cycle the instruction **starts** issuing (t). A
dependent instruction may start issuing at cycle t + L. Because both the
producer and the dependent stream their lane groups in the same order, lane
group g of the producer completes at t + g + L and lane group g of the
dependent reads at t' + g, so t' >= t + L is sufficient (G80-style lane-group
pipelining). With I >= L the latency is hidden even for a single warp.

- T-4.1 ALU (ADD..AND, immediates, LUI, AUIPC, SREG, MIN, MAX, and the rd write
  of JAL/JALR): result ready at t + L_ALU. Fully pipelined.
- T-4.2 MUL and FXMUL: result ready at t + L_MUL. Fully pipelined (a new lane
  group every cycle); no structural hazard beyond the issue port.
- T-4.3 FXSQRT and FXRSQRT share one unit per core, selected by SQRT_UNIT:
  - "pipelined": result ready at t + L_SQRT; no structural hazard.
  - "iterative": the unit is busy from t to t + L_SQRT for the whole warp
    instruction (all 32 lanes, e.g. 32 bit-serial datapaths or an equivalent
    design); result ready at t + L_SQRT; another FXSQRT/FXRSQRT of any warp on
    that core cannot start issuing until the unit is free.
  (The "software sequence" alternative of ADR 0002 A6 is modelled by running a
  kernel that does not use the instructions, not by this switch.)
- T-4.4 SSY, JOIN, EXIT, branches: no register result (T-3.4 applies).

## T-5. Memory (ADR 0002 A7: on-chip SRAM, one arbiter, no GPU data caches)

- T-5.1 One memory port shared by all cores (and, in the real SoC, the
  controller; controller traffic during a launch is **not** modelled: in the
  launch protocol the controller only polls STATUS, which is a register access,
  not a RAM access).
- T-5.2 Coalescing: for an LW or SW, the active lanes' word addresses are
  grouped into aligned bursts of BURST_BYTES (burst id = addr / BURST_BYTES).
  The number of distinct bursts n is the cost; each burst occupies the port for
  BURST_CYCLES cycles. Lanes reading or writing the same burst share it (a
  warp-uniform load, such as an argument-block load, is one burst).
- T-5.3 Requests are served in issue order. A memory instruction starting to
  issue at cycle t reserves the port from s = max(t, port_free) for
  n * BURST_CYCLES cycles; port_free becomes s + n * BURST_CYCLES. A memory
  instruction may issue only if the backlog port_free - t is at most
  MEM_QUEUE_BURSTS * BURST_CYCLES (a finite request queue); otherwise the warp
  is blocked with reason "memory".
- T-5.4 Stores are fire-and-forget: they hold no register and the warp continues
  (T-3.3).
- T-5.5 Loads: rd is ready at s + n * BURST_CYCLES + L_MEM, i.e. L_MEM cycles
  after the load's last burst leaves the port. The minimum load-to-use latency is
  therefore BURST_CYCLES + L_MEM.
- T-5.6 Same-warp ordering (ISA-MEM-6) needs no modelling: requests are served
  in order, and the functional value was already produced at issue (T-0.1).

## T-6. End of launch and CYCLES

- T-6.1 The launch ends (DONE) at the first cycle boundary at which every warp
  has executed EXIT and left the issue port, and the memory port has drained
  (port_free <= cycle). Draining is required by LP-ORD-2 (every GPU store visible
  before DONE). Outstanding register writes of exited warps are not waited for.
- T-6.2 In timing mode CYCLES (REG-CYC-1) is this cycle count: the number of
  cycles from the first cycle after START to DONE. START-write and STATUS-poll
  latencies of the controller are not included (they belong to the SoC/launch
  overhead measured by LP-TIME-1, which this model does not simulate).
- T-6.3 In functional mode (timing off), CYCLES counts warp instructions
  executed (one per `step()`). It is not a timing estimate.

## T-7. Statistics

- T-7.1 total_cycles: CYCLES at DONE.
- T-7.2 warp_instructions: warp instructions fetched and issued, including a
  faulting one (ILLEGAL_INSTR, memory and stack faults). A FETCH fault is not
  counted (no instruction was fetched), though it still takes its issue slot
  and ends the launch (T-0.3). thread_instructions: sum over issued warp instructions of the number
  of active lanes at issue.
- T-7.3 simd_efficiency = thread_instructions / (32 * warp_instructions).
  JOIN and EXIT count with their mask at issue.
- T-7.4 Per core and per cycle, exactly one of: **issue** (an instruction starts
  issuing), **busy** (the port is still occupied by a multi-cycle issue), or
  **stall**. A stall cycle is split: if the core has no resident warp it counts
  as **no_warp** (waiting for dispatch, or the tail of the launch). Otherwise
  every resident warp is blocked, and the cycle is divided equally among the
  resident warps' blocking reasons (T-3.5: control, dependency, unit, memory),
  so a cycle with two warps blocked on dependency and one on memory adds 2/3 to
  dependency and 1/3 to memory. A warp waiting for T_DISPATCH counts as
  control. The categories sum exactly to the stall cycles. Totals are summed
  over cores, so issue + busy + stall = NUM_CORES * total_cycles.
- T-7.5 Instruction mix: dynamic warp-instruction count per mnemonic.

## T-8. Known simplifications (candidates for later refinement)

- No register-file bank conflicts, no operand-collector limits, no writeback
  port limits.
- No instruction cache or fetch bandwidth (T-1.3).
- One port for all memory traffic with a fixed burst cost; no SRAM banking.
- No controller interference on the memory port (T-5.1).
- Dispatch is free apart from T_DISPATCH; START-to-first-dispatch latency is 0.
