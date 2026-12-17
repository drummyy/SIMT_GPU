# ADR 0003: gem5 as the performance platform

- **Status:** **Accepted** (2026-12-17), with the defaults in "Draft defaults for the former open questions".
- **Date:** 2026-12-17

## Context
- ADR 0002 accepted A2 and A4–A8 using the cycle-approximate timing mode of the ISS (`model/iss/`, `iss-0.1.0`, assumptions in `model/iss/TIMING.md`). That model is deliberately simple: fetch, decode and register-file ports are free (T-1.3), latencies are placeholders, memory is one fixed-cost port (T-5), and the controller does not exist (T-5.1, T-8).
- The controller's code and data live in the same RAM as the GPU's data (MM-SW-1). During a launch the controller fetches instructions and polls STATUS while the GPU stores, so the two contend for the memory system. The ISS timing mode cannot show this, and A7 (memory system) was accepted on a model that ignores it.
- The phase 6 CPU-vs-GPU comparison needs both sides timed on the same memory system (CLAUDE.md fairness rules), including launch overhead (LP-TIME-1). Only a platform that models the controller, the GPU and one shared memory can produce those numbers before and alongside the RTL.
- gem5 v26.0.0.0 is already pinned and built for RISC-V (ADR 0001).
- This ADR is about modelling infrastructure, not a design feature, so rule 8's model-result requirement does not apply to it (as in ADR 0001). Any design change that gem5 results lead to still needs its own ADR, or a revision of ADR 0002.

## Decision

### 1. Roles
| Model | Role | Changes under this ADR |
|---|---|---|
| ISS functional mode (`model/iss/`) | **Functional reference** for the GPU ISA and launch protocol. It is also the reference that DV wraps through DPI-C. | Refactored only so that execution can be driven from outside and memory accesses go through an interface (section 2). Its functional behaviour is unchanged: `make model-test` and `make kernel-check` must pass unchanged before and after. |
| ISS timing mode | **Cheap cross-check** for gem5. It is kept, not retired. | Frozen: no new timing features. New timing detail goes into gem5 only. |
| gem5 (`model/gem5_ext/`, `model/configs/`) | **Timing platform**: architecture sweeps, re-validation of ADR 0002, and the phase 6 CPU-vs-GPU timing for configurations that are not built in RTL (section 4a). | New. |

### 2. Scope
1. **GPU SimObject in `model/gem5_ext/`, reusing the ISS for execution.** The SimObject owns timing: warp slots, issue, scoreboard, units, the LSU and its memory port. The ISS executes each warp instruction when it issues, following the same functional-first scheme as ISS timing mode (T-0.1). The GPU's loads and stores are timed by gem5 memory packets, and the data comes from the ISS's memory interface, which the gem5 adapter maps to gem5's functional memory access.
2. **ISS stays independent of gem5.** No gem5 header or type goes into `model/iss/`. The adapter lives in `model/gem5_ext/`. This keeps the ISS usable as a DPI-C reference without gem5.
3. **Controller on a stock gem5 RISC-V CPU** in RV32 mode, running the unmodified controller images from `sw/controller/` (RV32I and RV32IM builds), bare-metal from 0x8000_0000 (MM-RST-2). The CPU must provide Zicntr `cycle`/`cycleh` (LP-TIME-0). gem5 decodes M in every RV32 configuration, so the RV32I image is checked to contain no M-extension instructions (objdump) before any RV32I result is reported. The CPU model is MinorCPU (see Q2 below).
4. **One shared memory system** following the memory map: RAM (256 KiB) behind one arbiter shared by the controller and every GPU core, IMEM as a separate memory written by the controller and fetched by the GPU (MM-IMEM-1..3), the GPU register block as an MMIO device (register map), and no GPU data cache (ADR 0002 A7). The **CPU-only and GPU runs use the same memory configuration**: the CPU-only run just never starts the GPU. This is what makes the fairness rules hold.
5. **Build:** the extension is compiled into gem5 with gem5's `EXTRAS` mechanism, into a project build directory, from the pinned gem5 commit. The pinned install is not modified.
6. **First step is a smoke test,** before any timing work. It checks the gem5 facts this ADR relies on: RV32 bare-metal boot, Zicntr, `EXTRAS` build, and an MMIO device on the shared bus. Any fact that fails is reported, and this ADR is revised before work continues.

### 3. Cross-check against the ISS timing mode
gem5 gets an **ISS-matched configuration**: GPU latencies from `model/configs/tinysimt_params.json` (`timing` section), an ideal single-port memory reproducing T-5, and no controller activity during the launch. On RM_DV and RM_BENCH this configuration must reproduce the ISS timing mode's CYCLES within a tolerance (**±1%**, Q1 below). A larger difference is a bug in one of the two models, to be found and logged in `docs/bug_log.md` before any other gem5 result is used.

### 4. Calibration against RTL
Once RTL exists, gem5 cycle counts are checked against RTL simulation. A gem5 configuration that passes is tagged as calibrated (`gem5ext-X.Y.Z-cal`), and only a calibrated version produces phase 6 numbers (section 4a).

**Metrics:** GPU CYCLES (REG-CYC-1; LP-TIME-3 names it the model/RTL correlation figure), and controller `cycle` deltas for LP-TIME-1, LP-TIME-2 and LP-TIME-4.

**Proposed calibration tests** (each runs the same binary on gem5 and RTL):
| ID | Test | What it calibrates |
|---|---|---|
| CAL-1 | One warp, a long chain of independent ALU instructions | Issue occupancy I = WARP_SIZE / LANES |
| CAL-2 | One warp, dependent ALU / FXMUL chains | L_ALU, L_MUL, scoreboard |
| CAL-3 | One warp, back-to-back FXSQRT/FXRSQRT | L_SQRT, iterative-unit occupancy |
| CAL-4 | One warp, taken / not-taken branches, divergent SSY/JOIN | L_BRANCH, reconvergence cost |
| CAL-5 | One warp, single LW and SW; a fully coalesced warp store; a scattered warp store | L_MEM, burst size and cost |
| CAL-6 | 4 warps / 2 cores issuing stores at the same time | Arbiter and port contention |
| CAL-7 | Controller-only: a fixed RV32I loop, and the same loop with RAM loads/stores | Controller CPI and memory latency |
| CAL-8 | Empty kernel (EXIT only) launched through the driver | Launch overhead (LP-TIME-1 with no work), dispatch (T_DISPATCH) |
| CAL-9 | Controller polling while the GPU stores | Controller/GPU interference on RAM |
| CAL-10 | RM_DV end to end, GPU and CPU-only (RV32I, RV32IM) | Whole-application check |

**Tolerance** (Q1 below):
- CAL-1..CAL-9 (micro tests): within **max(2 cycles, 2%)** of RTL.
- CAL-10 (whole application): within **5%** of RTL for every figure.
- **Ranking rule:** every ranking that an ADR decision relies on must be the same on calibrated gem5 as on RTL, wherever RTL can run both configurations.

A failed calibration is fixed by changing the gem5 model or its parameters with a recorded reason, never by changing a result or loosening the tolerance (rule 3).

### 4a. Source of phase 6 numbers
- **RTL simulation is the source wherever the configuration exists in RTL.** That covers both sides of the comparison: the GPU run (LP-TIME-1, LP-TIME-2) and the CPU-only RV32I and RV32IM runs (LP-TIME-4) on the same RTL SoC.
- **Calibrated gem5 is the source for configurations that are not built in RTL** (for example PERF with 4 cores, if only TAPEOUT_SMALL is built), and only with the calibration tests passing for the nearest RTL configuration.
- **One comparison, one source.** All figures in one CPU-vs-GPU comparison come from the same source, so that the CPU and GPU sides always share one memory system (fairness rules). An RTL GPU figure is never compared with a gem5 CPU figure, or the other way round.
- Every reported figure states its source (RTL simulator and RTL git commit, or calibrated gem5 version), as well as the F1/F2 folds (RM-ROLE-5 (f)).

### 5. Result rules
- Results are stored in `model/results/gem5_<date>[suffix]/`, one JSON per run, plus the run log and the sweep script.
- Each run's `provenance` records: **config hash** (SHA-256 of the canonical parameter JSON, the gem5 config script and its command-line arguments), **gem5 version and commit** (v26.0.0.0, `fed0e07e…`), **model version** (`gem5ext-X.Y.Z`, plus the ISS version it links, `iss-X.Y.Z`), **git commit** and a dirty flag, and the SHA-256 of every binary run (GPU kernel, controller image).
- A result from a dirty working tree doesn't count; it is re-run from committed code (as for the analytic and timing results).
- A run whose framebuffer hash differs from the golden (`kernels/golden/`) is invalid, and no timing from it is reported (CLAUDE.md fairness rules).
- Rule 7 applies to every sweep: the prediction is committed to `docs/predictions_log.md` before the run.

### 6. Re-validating ADR 0002 A4–A7 on gem5
Order and reasoning:
1. **A7, memory share of runtime (first).** This is the assumption the ISS timing model could not test: controller fetches and polling share RAM with GPU stores (MM-SW-1). Question: what fraction of GPU time (LP-TIME-1) is lost to memory, including controller interference, on RM_BENCH at the accepted baseline and at PERF (4 cores)? D9 relied on memory being about 0.3% busy.
2. **A5, cores.** More cores means more store traffic through the single arbiter, so this is the next most memory-sensitive decision (D7 relied on 1 → 4 cores giving 3.98x).
3. **A4, resident warps.** D6 kept 4 warps as margin against unknown latencies. gem5 tests it with memory latency and contention that are no longer ideal.
4. **A6, sqrt/mul units.** D8 is least likely to change at 8 lanes; it is checked last.

For each step: log the prediction → run → store results with provenance → compare with the ADR 0002 decision.

**If gem5 disagrees with ADR 0002, ADR 0002 is revised with a new dated decision. The results are never changed.** A decision is revisited when gem5 changes the ranking it relied on, or when the premise it states fails (for D9: memory costs more than a threshold, **5% of GPU time**, Q4 below). Before calibration, a disagreement is recorded in ADR 0002 as provisional, and is confirmed or withdrawn after calibration (Q4 below).

## Main choices and why
- **Reuse the ISS instead of writing a second GPU model in gem5.** A second implementation of the ISA would be one more thing to keep bit-exact. With one shared execution engine, gem5 and the ISS can only differ in timing, and the ISS-matched cross-check (section 3) catches timing bugs in either one. The cost is a refactor of the ISS memory path; it is guarded by the existing ISS tests and kernel-check.
- **Functional-first data path** (data from the ISS at issue, gem5 packets only for timing). This is simpler than carrying data in timing packets. It is sound because warps do not communicate (ISA-MEM-7, LP-DISP-2) and the controller may not touch the running launch's framebuffer or argument block (MM-RAM-6, LP-ORD-4). The catch: if a future spec change allows communication through memory during a launch, this choice must be revisited.
- **Stock gem5 CPU for the controller.** Writing a custom CPU model is out of scope. Calibration (CAL-7, CAL-10) measures how far the stock model is from the real core.
- **Keep the ISS timing mode, frozen.** It is cheap, already validated against its predictions, and an independent second opinion on gem5. Freezing it avoids maintaining two evolving timing models.
- **A7 first.** It is the only ADR 0002 decision whose key input (controller traffic) was missing from the model it was accepted on.

## Draft defaults for the former open questions
These are this draft's choices, made on the grounds given. Each can be changed before acceptance, or later by revising this ADR. A result is never changed to fit them.

- **Q1. Tolerances: as proposed.** ±1% for the ISS cross-check; max(2 cycles, 2%) for CAL-1..CAL-9; 5% for CAL-10; plus the ranking rule, which decides when a number is within tolerance but a ranking flips.
  - The ISS cross-check can be tight because both models share one execution engine and the matched configuration copies the T-* assumptions, so only accounting details (launch start and end, T-6) should differ.
  - For micro tests, the gem5 GPU model and the RTL implement the same block specs, so they should agree almost to the cycle on single-warp sequences. 2 cycles allows for pipeline fill and end-of-launch accounting.
  - 5% for the whole application leaves room for effects the micro tests do not isolate. It is also below the smallest speedup ADR 0002 acted on (the 1.12x of the 8x4 tiles).
  - The ranking rule matters most where a decision rested on a near tie, such as D8 (pipelined vs iterative sqrt, 1.00x).
- **Q2. Controller CPU model: gem5 MinorCPU.** It is an in-order pipelined model with configurable stage latencies and functional units, the closest stock match for a small in-order RV32 core. TimingSimpleCPU has no pipeline, and O3 is out of order.
  - Its parameters (stage count, branch and load-use penalties, RV32IM multiplier latency) come from a **controller core block spec**, which does not exist yet. That is a spec gap. The model lane may not read `rtl/` (rule 1), so the parameters cannot be taken from the RTL.
  - Until the spec exists, MinorCPU's default parameters are used. Every controller-side figure is labelled "controller timing unspecified" until then, and "uncalibrated" until CAL-7 passes.
- **Q3. Source of phase 6 numbers:** RTL measurements wherever the configuration exists in RTL, calibrated gem5 for the rest (section 4a).
- **Q4. When ADR 0002 changes.**
  - **The D9 threshold is 5% of GPU time** (LP-TIME-1, RM_BENCH). This is the same as the whole-application calibration tolerance: an effect smaller than the model's own error cannot justify a design change.
  - **Uncalibrated gem5 results may revise ADR 0002 provisionally.** RTL for the GPU core is designed against ADR 0002 during phase 5, so a contradicted decision should be flagged before RTL is built on it. A provisional revision is marked as such in ADR 0002, and it is confirmed or withdrawn once calibration (G6) passes. It does not change `tinysimt_pkg` parameters by itself; a parameter change needs the confirmed revision.
- **Q5. Order after A7: A5, then A4, then A6** (section 6).
  - A5 comes next because core count scales the store traffic through the single arbiter.
  - A4 then tests the latency margin D6 kept, under memory latency that is no longer ideal.
  - A6 is last because at 8 lanes the core is issue-bound, which hides the sqrt unit's latency (D8). That is the hardest premise for gem5 to overturn.

## Consequences
- The ISS memory path is refactored (section 2) by the model-engineer. The ISS functional tests and kernel-check must pass unchanged.
- `model/gem5_ext/` and gem5 configs under `model/configs/` are added in the model-engineer lane, which already covers them.
- A gem5 track runs alongside phase 4 (`docs/roadmap.md`). Phase 6 CPU-vs-GPU timing comes from RTL simulation where the configuration is built, and from calibrated gem5 otherwise (section 4a).
- **ADR 0002 wording to fix once this ADR is accepted** (not changed now): line 28 (A7, "memory share of runtime (gem5 stage)") and line 36 (modelling plan step 2, "gem5 / cycle model (later)"). Step 2 was carried out by the ISS timing mode; the gem5 stage is now this ADR's section 6.
- Calibration needs RTL, so calibrated numbers arrive with phase 5. Until then every gem5 result is labelled uncalibrated.
