# ADR 0002: GPU architecture baseline and modeling plan

- **Status:** Proposed. Pending model results (rule 8). No RTL may depend on this ADR until it is Accepted.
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

## Consequences
- RTL work on the GPU core waits for this ADR to be Accepted with model results attached.
- The analytic model holds a fourth implementation of the ray-marcher arithmetic. It is not normative, is never a golden source, and the three independent implementations (kernel, CPU, reference) must not read it (enforced by `.claude/hooks/lane_guard.py`).
