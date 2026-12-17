# ADR 0002: GPU architecture baseline and modeling plan

- **Status:** **Partially accepted** (2026-12-17). A1 and A3 are accepted with the analytic model results below. A2 and A4–A8 remain Proposed, pending the cycle-level (gem5) stage (rule 8). RTL may depend only on the accepted items.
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

## Consequences
- RTL work on the GPU core waits for this ADR to be Accepted with model results attached.
- The analytic model holds a fourth implementation of the ray-marcher arithmetic. It is not normative, is never a golden source, and the three independent implementations (kernel, CPU, reference) must not read it (enforced by `.claude/hooks/lane_guard.py`).
