# Predictions log

Rule 7: a prediction is recorded (and committed) **before** the sweep or model run it predicts. After the run, its result is appended below the prediction, never edited into it.

Format: ID, date, author, question, prediction with reasoning, metric, and run (filled in afterwards).

---

## P-001: SIMD efficiency of the baseline (warp 32, row-linear mapping)
- **Date / author:** 2026-12-17, main session (Claude). The owner delegated predictions; the owner may add their own guess below before the run.
- **Question:** On RM_BENCH (128x128) with 32-thread warps mapped to 32 consecutive pixels of a row and a reconvergence stack, what fraction of issued lane-iterations do useful work?
- **Metric:** SIMD efficiency = (sum over threads of loop iterations) / (sum over warps of 32 x max iterations in that warp).
- **Prediction:** **55%** (plausible range 40–70%).
- **Reasoning:** sky rays exit in a few iterations; ground rays take moderate counts; horizon-grazing and silhouette rays approach 64. Rows that cross the horizon or object edges contain a few long rays that hold whole warps.
- **Owner's guess (optional):**
- **Run:** 2026-12-17, analytic model `analytic-0.1.0`, config hash `554e2106...ddbeddb`, git `fbc773a` (working tree dirty: model code not yet committed; to be re-run clean). Results: `model/results/analytic_2026-12-17/`. **Measured 71.8%** on RM_BENCH (RM_DV: 70.5%). **Miss:** above the 55% point prediction and just outside the 40–70% range. The image is about half sky/far-ground MISS rays and half HIT rays, with a mean of 14.2 iterations, and neighbouring pixels in a row usually need similar counts, so fewer warps are held by long outliers than assumed.

## P-002: Effect of warp width
- **Date / author:** 2026-12-17, Claude.
- **Question:** Same metric as P-001, for 16- and 8-thread warps (row-linear).
- **Prediction:** **62%** at 16 and **70%** at 8. Each halving gains about 7–8 points.
- **Reasoning:** narrower warps contain fewer outliers, but neighbouring pixels are correlated, so the gain is moderate.
- **Run:** 2026-12-17, same run as P-001. **Measured 80.3% at 16 and 90.5% at 8** (RM_BENCH; RM_DV: 70.7% and 78.3%). **Miss** on the absolute values (both about 18–20 points above the prediction, which carried over P-001's low base). The gain per halving was +8.5 and +10.2 points, close to or slightly above the predicted 7–8.

## P-003: Effect of 2D tile mapping
- **Date / author:** 2026-12-17, Claude.
- **Question:** For 32-thread warps, does an 8x4 pixel tile beat a 32x1 row segment?
- **Prediction:** Yes, by **+3 to +5 points** of SIMD efficiency.
- **Reasoning:** the step count varies mostly with screen y (the horizon) and near silhouettes. A compact tile spans fewer distinct situations than a long row.
- **Run:** 2026-12-17, same run as P-001. RM_BENCH: 32x1 71.8%, 16x2 76.9%, **8x4 81.0% (+9.2 points)**, i.e. 1.12x fewer total slots at c_setup = 1. **Direction hit, magnitude miss** (about twice the predicted gain). On RM_DV the effect reverses: 8x4 gives 63.6% vs 70.5% for rows (−6.9 points). At 32x32 an 8x4 tile covers 1/8 of the image width, so tiles straddle the objects' silhouettes more often than rows do; the RM_DV mapping result should not be used to choose the mapping.

## P-004: Software persistent threads
- **Date / author:** 2026-12-17, Claude.
- **Question:** With 32-thread warps where a lane that finishes fetches the next pixel (setup cost = 1 loop iteration, serialized when any lane in the warp fetches), what is the SIMD efficiency, and what is the speedup over P-001's baseline?
- **Prediction:** efficiency **80%**, speedup **about 1.4x** over baseline. At setup cost = 2 iterations, about 1.25x.
- **Reasoning:** idle lanes are refilled. The cost is the divergent setup path every time some lane fetches, which happens often with 32 lanes.
- **Run:** 2026-12-17, same run as P-001 (K = 4, model definitions in `model/analytic/README.md`). RM_BENCH, row-major order: SIMD efficiency (loop slots only) **99.7%**, but some lane fetches in 46% of warp-iterations, so setup slots are 3342 against 7281 loop slots. Speedup over the row-linear Wt = 32 baseline: **0.999x at c_setup = 1 and 0.797x at c_setup = 2** (8x4 tile order: 0.991x / 0.787x). **Miss** on both numbers: loop-slot efficiency is higher than predicted, but there is no speedup, because the serialized setup path is paid on almost half of all warp-iterations and cancels the gain. The 8x4 tile baseline with no persistent threads (1.12x / 1.11x) beats this scheme.

## P-005: Is hardware compaction worth an ADR?
- **Date / author:** 2026-12-17, Claude.
- **Question:** Does an idealised hardware compaction (active threads at the same PC regrouped across warps with no overhead) exceed 1.3x over baseline + persistent threads (the ADR 0002 threshold)?
- **Prediction:** **No.** The ideal bound is about 1.15x over persistent threads, below the threshold.
- **Reasoning:** after persistent threads, the remaining loss is mostly setup-path serialization and the tail at the end of the image, which compaction only partly removes.
- **Run:** 2026-12-17, same run as P-001 (R = 4 warps per group, c_setup once per group). RM_BENCH, ideal compaction (8x4 order) over the best persistent-threads result: **1.27x at c_setup = 1, 1.65x at c_setup = 2** (row order: 1.24x / 1.61x). **Miss:** the value is higher than the predicted 1.15x, and at c_setup = 2 the result is above the 1.3x threshold. The reasoning failed because persistent threads gave no speedup over the baseline (P-004), so compaction is measured against a weak reference. Against the best software-only option measured (reconvergence stack with the 8x4 tile mapping, no persistent threads), ideal compaction gives **1.13x (c_setup = 1) and 1.18x (c_setup = 2)**, below the threshold. Which reference the ADR 0002 threshold means is for the owner to decide.

## P-006: Batched-refill persistent threads
- **Date / author:** 2026-12-17, Claude. The owner delegated this prediction ("go with recommended").
- **Question:** With 32-thread warps and K = 4 persistent warps, idle lanes refill only when at least N lanes are idle (or when no active lane remains, or when fewer than N pixels remain), paying c_setup once per refill event. For N in {4, 8, 16}, in both row-major and 8x4-tile fetch order, what is the best speedup over the row-linear warp-32 baseline, and does it beat the 8x4-tile baseline (1.12x at c_setup = 1, 1.11x at c_setup = 2)?
- **Metric:** total slots (loop + setup), same definitions as P-004 (`model/analytic/README.md`).
- **Prediction:** best at **N = 8**, about **1.20x at c_setup = 1** (beats tiles) and **1.10x at c_setup = 2** (does not beat tiles). Tile fetch order is better than row order by a few percent.
- **Reasoning:** batching cuts refill events by several times, so setup serialization drops from 46% of warp-iterations to about 10%. The cost is idle lanes while waiting for the batch to fill. With N = 8 the waiting averages about 4 lane-slots, which is small next to the saved setups.
- **Run:** 2026-12-17, analytic model `analytic-0.2.0`, config hash `868da27d...678785d3`, git `04eb785` (working tree dirty: model changes not yet committed; to be re-run clean). Results: `model/results/analytic_2026-12-17b/`. RM_BENCH speedup over the row-linear Wt = 32 baseline (row / 8x4 fetch order): c_setup = 1: N = 4 1.149 / 1.117x, **N = 8 1.179 / 1.176x**, N = 16 1.102 / 1.132x; c_setup = 2: N = 4 1.008 / 0.961x, N = 8 1.084 / 1.073x, **N = 16 1.076 / 1.101x**. **Mostly hit:** at c_setup = 1 the best is N = 8 at 1.18x (predicted about 1.20x), which beats the 8x4 tile baseline (1.12x) by 1.05x. At c_setup = 2 the best is 1.10x (predicted about 1.10x), which does not beat the tiles (1.11x), but the best N is 16, not 8. **Miss on fetch order:** tile order is not consistently better (it loses slightly at N = 4 and N = 8 and wins only at N = 16). At N = 8, refill events fell 2.7x (3342 to 1260), and setup is paid on 16% of warp-iterations, against the predicted 10%. RM_DV: best 1.16x (c_setup = 1) and 1.07x (c_setup = 2), both at N = 8 in row order.

---
# Cycle-approximate stage (ISS timing mode). Logged 2026-12-17, before the timing model existed.
All P-007..P-012 entries were written by the main session (Claude) under the owner's delegation. Workload: the RM_BENCH (128x128) ray-marcher kernel. Unless stated: warp 32, 8x4 tile mapping, reconvergence stack, 1 core, 4 resident warps, 8 lanes, an iterative per-lane FXSQRT/FXRSQRT unit, and the timing model's default latencies (whatever `model/iss/TIMING.md` documents, recorded in each run).

## P-007: Dynamic instructions per pixel
- **Question:** how many dynamic thread instructions does the kernel execute per pixel on average?
- **Prediction:** **about 1,000** (range 700–1,400). About 40 for setup plus about 65 per march iteration times 14.2 mean iterations.
- **Run:** 2026-12-17, ISS `iss-0.1.0`, git `e752e96` (clean), results `model/results/timing_2026-12-17/` (summary.md); RM_BENCH `--rm 128 --timing`, baseline = parameter-file defaults with SQRT_UNIT=iterative (main-session decision), kernel sha256 `49f0b10c...`, framebuffer identical in all runs, run `base` (config hash `c044ce7be533...`). **Measured 736.8 thread instructions per pixel** (active-lane instructions; 896.8 issued lane slots per pixel, SIMD efficiency 82.2%). **Hit** (inside 700–1,400), 26% below the 1,000 point value. With about 40 setup instructions and 14.2 mean iterations this implies about 49 instructions per iteration rather than 65 (an inference from totals, not a per-iteration count).

## P-008: Physical lanes (ADR 0002 A2)
- **Question:** speedup in total GPU cycles of 16 and 32 lanes over 8 lanes (1 core, 4 warps).
- **Prediction:** **1.7x at 16 lanes, 2.4x at 32 lanes.** Sub-linear, because with fewer cycles per warp instruction, 4 warps hide less dependency and unit latency.
- **Run:** 2026-12-17, ISS `iss-0.1.0`, git `e752e96` (clean), results `model/results/timing_2026-12-17/` (summary.md); RM_BENCH `--rm 128 --timing`, baseline = parameter-file defaults with SQRT_UNIT=iterative (main-session decision), kernel sha256 `49f0b10c...`, framebuffer identical in all runs, runs `base`, `p008_lanes16`, `p008_lanes32`. **Measured 1.999x at 16 lanes and 3.632x at 32 lanes** (1,836,804 / 919,017 / 505,736 cycles). **Miss** (both above the prediction). At 8 and 16 lanes a warp instruction occupies the issue port for 4 or 2 cycles, at least the ALU latency of the placeholder model, so the port is 100% occupied and scaling is linear. Only at 32 lanes do stalls appear: 8.2% dependency, 0.8% sqrt unit.

## P-009: Resident warps per core (A4)
- **Question:** cycles for 2, 4 and 8 resident warps per core (8 lanes, 1 core).
- **Prediction:** 2 to 4 warps gives **about 1.25x**; 4 to 8 warps gives **under 1.10x**. With 8 lanes each warp instruction already occupies 4 issue cycles, so a few warps cover ALU latency.
- **Run:** 2026-12-17, ISS `iss-0.1.0`, git `e752e96` (clean), results `model/results/timing_2026-12-17/` (summary.md); RM_BENCH `--rm 128 --timing`, baseline = parameter-file defaults with SQRT_UNIT=iterative (main-session decision), kernel sha256 `49f0b10c...`, framebuffer identical in all runs, runs `p009_warps2`, `base`, `p009_warps8`. **Measured 2→4 warps 1.0013x, 4→8 warps 1.00002x** (1,839,123 / 1,836,804 / 1,836,759 cycles). **Miss** on 2→4 (predicted about 1.25x). **Hit** on 4→8 (under 1.10x). At 8 lanes the 4-cycle issue hides the 4-cycle ALU latency, so even 2 warps keep the port busy. Sensitivity at 32 lanes (not a prediction): 2→4 1.635x, 4→8 1.059x.

## P-010: Cores (A5)
- **Question:** speedup of 2 and 4 cores over 1 core (8 lanes, 4 warps each).
- **Prediction:** **1.95x and 3.8x.** Nearly linear: memory traffic is one store per pixel, and the tail effect at the end of the launch is small with 512 warps.
- **Run:** 2026-12-17, ISS `iss-0.1.0`, git `e752e96` (clean), results `model/results/timing_2026-12-17/` (summary.md); RM_BENCH `--rm 128 --timing`, baseline = parameter-file defaults with SQRT_UNIT=iterative (main-session decision), kernel sha256 `49f0b10c...`, framebuffer identical in all runs, runs `base`, `p010_cores2`, `p010_cores4`. **Measured 1.997x and 3.982x.** **Hit** (nearly linear), slightly above the 1.95x / 3.8x point values. Tail (no-warp) cycles are 0.1% / 0.4% of core-cycles; memory stalls are 0.

## P-011: Square-root unit style (A6)
- **Question:** total-cycle penalty of an iterative (non-pipelined) per-lane sqrt/rsqrt unit vs a fully pipelined one with the same latency (8 lanes, 4 warps, 1 core).
- **Prediction:** **10–15% more cycles** for the iterative unit. Each march iteration has 2 FXSQRT against about 65 instructions.
- **Run:** 2026-12-17, ISS `iss-0.1.0`, git `e752e96` (clean), results `model/results/timing_2026-12-17/` (summary.md); RM_BENCH `--rm 128 --timing`, baseline = parameter-file defaults with SQRT_UNIT=iterative (main-session decision), kernel sha256 `49f0b10c...`, framebuffer identical in all runs, runs `base` (iterative) and `p011_pipelined`, L_SQRT = 24. **Measured: the iterative unit is 0.03% *faster*** (1,836,804 vs 1,837,407 cycles, a round-robin scheduling difference). **Miss** (predicted 10–15% slower). FXSQRT+FXRSQRT are 4.0% of warp instructions (18,424 of 459,176), and at 8 lanes the unit's 24 busy cycles fit within the about 100 issue cycles between sqrt instructions per core. Sensitivity (not a prediction): at 32 lanes, iterative vs pipelined differs by 0.6%, but iterative with L_SQRT = 48 is 1.76x slower than with 24 (21.6% unit stalls).

## P-012: Memory share (A7)
- **Question:** what fraction of total GPU cycles is attributable to memory stalls (store port busy or load latency) in the baseline?
- **Prediction:** **under 2%.** One coalesced framebuffer store per thread, plus three argument loads.
- **Run:** 2026-12-17, ISS `iss-0.1.0`, git `e752e96` (clean), results `model/results/timing_2026-12-17/` (summary.md); RM_BENCH `--rm 128 --timing`, baseline = parameter-file defaults with SQRT_UNIT=iterative (main-session decision), kernel sha256 `49f0b10c...`, framebuffer identical in all runs, runs `base` and analysis run `ana_p012_idealmem` (L_MEM=0, unbounded queue). **Measured 0.0% of core-cycles stalled on memory**; the ideal-memory run has identical cycles (load-latency share 0 too); memory port busy 0.31% of cycles (1,536 load and 4,096 store bursts). **Hit** (under 2%).
