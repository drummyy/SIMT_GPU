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
- **Run:** _pending_

## P-002: Effect of warp width
- **Date / author:** 2026-12-17, Claude.
- **Question:** Same metric as P-001, for 16- and 8-thread warps (row-linear).
- **Prediction:** **62%** at 16 and **70%** at 8. Each halving gains about 7–8 points.
- **Reasoning:** narrower warps contain fewer outliers, but neighbouring pixels are correlated, so the gain is moderate.
- **Run:** _pending_

## P-003: Effect of 2D tile mapping
- **Date / author:** 2026-12-17, Claude.
- **Question:** For 32-thread warps, does an 8x4 pixel tile beat a 32x1 row segment?
- **Prediction:** Yes, by **+3 to +5 points** of SIMD efficiency.
- **Reasoning:** the step count varies mostly with screen y (the horizon) and near silhouettes. A compact tile spans fewer distinct situations than a long row.
- **Run:** _pending_

## P-004: Software persistent threads
- **Date / author:** 2026-12-17, Claude.
- **Question:** With 32-thread warps where a lane that finishes fetches the next pixel (setup cost = 1 loop iteration, serialized when any lane in the warp fetches), what is the SIMD efficiency, and what is the speedup over P-001's baseline?
- **Prediction:** efficiency **80%**, speedup **about 1.4x** over baseline. At setup cost = 2 iterations, about 1.25x.
- **Reasoning:** idle lanes are refilled. The cost is the divergent setup path every time some lane fetches, which happens often with 32 lanes.
- **Run:** _pending_

## P-005: Is hardware compaction worth an ADR?
- **Date / author:** 2026-12-17, Claude.
- **Question:** Does an idealised hardware compaction (active threads at the same PC regrouped across warps with no overhead) exceed 1.3x over baseline + persistent threads (the ADR 0002 threshold)?
- **Prediction:** **No.** The ideal bound is about 1.15x over persistent threads, below the threshold.
- **Reasoning:** after persistent threads, the remaining loss is mostly setup-path serialization and the tail at the end of the image, which compaction only partly removes.
- **Run:** _pending_
