# ADR 0002: GPU architecture baseline and modeling plan

- **Status:** **Accepted** (2026-12-17). A1 and A3 were accepted after the analytic model; A2 and A4–A8 were accepted after the cycle-approximate timing model (section "Decisions after the timing model"). The main session decided A2 and A4–A8 under the owner's overnight delegation ("You can make any decisions needed about the specs from now through phase 3 as needed, just go with recommended"); the owner should review them.
- **Date:** 2026-12-17
- **Decider:** project owner. The owner accepted the main session's recommendations as a whole ("go with your recommendations"). The owner's own constraint is quoted under Area stance.

## Context
- Workload: `docs/spec/raymarch_app.md`. Each pixel runs the same march loop for 1–64 iterations, plus one framebuffer store. Neighbouring pixels exit the loop at different steps, so the workload is dominated by **loop divergence**, not branch divergence and not memory.
- Available parallelism: RM_BENCH (128x128) = 16,384 threads; RM_DV (32x32) = 1,024 threads.
- There is no die-size target, and tapeout vs GDS-only is undecided.

## Area stance (owner constraint)
> "Keep it conservative enough to where tapeout could be possible but also don't hold back just because of that."

Planning interpretation (an assumption, not a commitment):
- Every architectural parameter is a `tinysimt_pkg` / model parameter, not a hard-coded value.
- At least one named configuration (**TAPEOUT_SMALL**) must be plausible for a small open-PDK multi-project-wafer slot in a 130–180 nm-class open PDK. A planning number of about 10 mm² or less of core area is used until a PDK is chosen.
- Larger configurations (**PERF**) may exceed that and are used for the architecture study.

## Baseline decisions (proposed)
| # | Item | Baseline | Swept by the model | Owner's preference / rationale |
|---|---|---|---|---|
| A1 | Warp width (threads per warp) | **32** | 8, 16, 32 (to measure what 32 costs) | Owner: "32 to match NVIDIA". |
| A2 | Physical lanes per core | **8** (a 32-thread warp instruction issues over 4 cycles, as in G80) | 8, 16, 32 | Each lane needs a 32x32 multiplier, so lane count dominates area. Warp width is a programming-model choice separate from lane count. |
| A3 | Divergence handling | **Immediate post-dominator reconvergence stack** | baseline vs. software persistent threads vs. (only if justified) hardware compaction | Owner: "something smarter if it has a big impact". Order of escalation: measure, then software persistent threads (no silicon), then hardware compaction only by a new ADR. |
| A4 | Resident warps per core | **4** | 2, 4, 8 | Hides pipeline and multi-cycle-unit latency. The register file (warps x 32 x regs x 4 B) is the area limit. |
| A5 | Cores | **parameter N**; TAPEOUT_SMALL = 1, PERF up to 4 | 1, 2, 4 | Area is roughly linear in N. |
| A6 | sqrt / rsqrt / mul | open: hardware unit vs. software sequence (FX-SQRT-5) | both | Decided by per-pixel cost from the model. |
| A7 | Memory system | **On-chip SRAM shared by the GPU and controller through one simple arbiter; no GPU data caches; LSU coalesces a warp's stores into wide bursts; shared instruction SRAM loaded by the controller** | memory share of runtime (gem5 stage) | The workload performs one store per pixel against ~10^3 arithmetic operations. |
| A8 | Framebuffer location for RM_BENCH (64 KB) | open: on-chip SRAM vs. external memory (e.g. HyperRAM/PSRAM) | n/a (area-driven) | RM_DV (4 KB) is on-chip. Both CPU and GPU use the same memory (fairness rules). |

## Escalation threshold (set before measuring)
Hardware warp compaction is considered (new ADR) only if the analytic model shows it gives **at least 1.3x** speedup over **baseline + software persistent threads** on RM_BENCH, after the setup-cost overhead of persistent threads is included.

## Modeling plan
1. **Analytic model** (`model/analytic/`, C++): per-pixel loop-iteration counts computed bit-exactly from the spec. From those it computes SIMD efficiency for warp widths 8/16/32, pixel-to-thread mappings (row-linear, 2D tiles) and software persistent threads (with a setup-cost parameter). Predictions P-001…P-005 in `docs/predictions_log.md` were logged before it was run.
2. **gem5 / cycle model** (later): latency hiding (A4), cores (A5), unit choices (A6), and memory share (A7). These need their own predictions before running.

## Analytic model results (2026-12-17)
Model `model/analytic/` (`analytic-0.1.0` and `analytic-0.2.0`); results `model/results/analytic_2026-12-17/` (git `073d96e`) and `analytic_2026-12-17b/` (git `d7f58d6`), clean provenance. Predictions P-001…P-006 and their outcomes are in `docs/predictions_log.md` (P-001…P-005 missed, P-006 mostly hit). The baseline, tile and persistent-threads slot counts were independently reproduced by a separate implementation in the main session.

RM_BENCH, warp 32 unless stated; speedup = ratio of total slots (loop + setup) to the row-linear warp-32 baseline:

| Configuration | SIMD efficiency | Speedup c_setup=1 / 2 |
|---|---|---|
| Reconvergence stack, row mapping (baseline) | 71.8% | 1.00 / 1.00 |
| Warp 16 / warp 8, row mapping | 80.3% / 90.5% | not comparable (slots ≠ cycles) |
| Reconvergence stack, **8x4 tile mapping** | 81.0% | **1.12 / 1.11** |
| Persistent threads, refill on any idle lane | 99.7% (loop slots) | 1.00 / 0.80 |
| Persistent threads, **batched refill N=8** (N=16 best at c=2) | n/a | **1.18** / 1.10 |
| Ideal hardware compaction (R=4, zero overhead) | 86–88% | ≤1.18x over the best software option under either reading |

## Decisions after the analytic model (owner: "go with recommended", 2026-12-17)
- **D1, threshold reference:** the 1.3x escalation threshold compares against the **best software-only option** measured. Ideal hardware compaction reaches at most about 1.18x over it (1.08x over batched persistent threads at c_setup = 1), so **no hardware compaction**. Under the literal reading (vs batched persistent threads) it also falls short.
- **D2, A1 accepted:** **32-thread warps**, an owner preference made knowing the cost. With the same lanes, narrower warps waste fewer lane slots (90.5% at warp 8 vs 81.0% at warp 32 with tiles); the instruction fetch/decode savings of wider warps are to be quantified at the cycle-model stage.
- **D3, A3 accepted:** **immediate post-dominator reconvergence stack**, plus **8x4 pixel-tile mapping** of threads to pixels as the default. The mapping is specified as RM-MAP-1 in `docs/spec/raymarch_app.md`, referenced by the launch protocol (LP-RM-3).
- **D4, software option kept open:** batched-refill persistent threads (N = 8 or 16) need no hardware, so they are not an architecture item. Whether they beat tiles depends on the real cost of the setup path (c_setup = 1 vs 2 in slots), which the cycle model must measure with a new prediction. Tiles and batching combined has not been modelled.

## Timing model results (2026-12-17)
Model `model/iss/` timing mode (`iss-0.1.0`), assumptions in `model/iss/TIMING.md`; results `model/results/timing_2026-12-17/` (git `e752e96`, clean); predictions P-007…P-012 with outcomes in `docs/predictions_log.md`. Workload RM_BENCH; baseline 8 lanes, 4 warps, 1 core, iterative sqrt unit (L_SQRT 24). Framebuffer hash identical in all 31 runs.

| Configuration | Cycles | Speedup |
|---|---|---|
| Baseline 8 lanes / 4 warps / 1 core | 1,836,804 | 1.00 |
| 16 lanes / 32 lanes | 919,017 / 505,736 | 2.00 / 3.63 |
| 2 warps / 8 warps per core | 1,839,123 / 1,836,759 | 1.00 / 1.00 |
| 2 cores / 4 cores | 919,749 / 461,247 | 2.00 / 3.98 |
| Pipelined instead of iterative sqrt | 1,837,407 | 1.00 |
| Ideal memory | 1,836,804 | 1.00 |
| 16 lanes x 8 warps x 4 cores | 230,029 | 7.99 |

Findings:
- At 8 lanes the core is **issue-bound**: each warp instruction holds the issue port for 4 cycles, which equals the ALU latency, so dependencies, the sqrt unit and memory are fully hidden. Speed scales linearly with total lanes (lanes x cores) until about 32 lanes per core.
- At 32 lanes per core, warps (2 warps: 2.22x vs 4 warps: 3.63x) and the sqrt unit (L_SQRT 48 iterative: 2.06x) start to matter.
- Memory is about 0.3% busy; stores are not a bottleneck.
- 736.8 thread instructions per pixel; SIMD efficiency 82.2%.
- **Caveat:** fetch, decode and register-file ports are free in the model, and the latencies are placeholders. The model cannot rank "more lanes" against "more cores"; area decides that.

## Decisions after the timing model (main session under the owner's delegation, 2026-12-17)
- **D5, A2 accepted: 8 lanes per core.** Speed is linear in total lanes, so lanes are an area choice. 8 lanes keeps every latency hidden with few warps, keeps the per-core register-file and multiplier count small, and keeps TAPEOUT_SMALL plausible. More throughput comes from cores (D7). `LANES` stays a parameter (WARP_SIZE / LANES must be an integer).
- **D6, A4 accepted: 4 resident warps per core.** At 8 lanes 2 warps already suffice in the model, but the model's latencies are placeholders; 4 warps keeps margin if the real ALU or memory latency exceeds 4 cycles, and covers 16-lane configurations. Register-file cost: 4 x 32 threads x 32 regs x 4 B = 16 KiB per core; revisit for TAPEOUT_SMALL once a PDK is chosen. **Design constraint for RTL:** the ALU result latency must stay ≤ WARP_SIZE / LANES cycles (4) for the 8-lane result to hold.
- **D7, A5 accepted: NUM_CORES is a parameter; TAPEOUT_SMALL = 1, PERF = 4** (about 4x). DV starts at 1 core and also runs 2 cores, so multi-core paths (GR-RUN-6) are covered.
- **D8, A6 accepted: hardware units.** FXMUL uses each lane's 32x32 multiplier (also used by MUL). FXSQRT/FXRSQRT use one **iterative** unit per core, 8 lanes wide, latency ≤ 24 cycles (≤ 1.00x cost vs pipelined at 8 lanes). A pipelined unit is reconsidered only with more than 16 lanes per core.
- **D9, A7 accepted as proposed:** on-chip SRAM shared through one arbiter, no GPU data cache, warp store coalescing into 16-byte bursts.
- **D10, A8 accepted: framebuffer in on-chip RAM** (FB_BASE in the 256 KiB RAM, as in `memory_map.md`). External memory for TAPEOUT_SMALL needs a new ADR if area requires it.

## Consequences
- RTL work on the GPU core waits for this ADR to be Accepted with model results attached.
- The analytic model holds a fourth implementation of the ray-marcher arithmetic. It is not normative, is never a golden source, and the three independent implementations (kernel, CPU, reference) must not read it (enforced by `.claude/hooks/lane_guard.py`).
