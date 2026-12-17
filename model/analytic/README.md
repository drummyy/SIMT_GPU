# Analytic model (ADR 0002, Modeling plan step 1)

Answers predictions P-001..P-005 in `docs/predictions_log.md`.

**Non-normative.** This directory holds a fourth implementation of the
ray-marcher arithmetic. It is never a golden source. It computes only per-pixel
loop-iteration counts and outcome classes, keeps them in memory, and writes
only aggregate metrics. It produces no gray values, images, per-pixel maps or
hashes.

## Build, test, run

```
source scripts/env.sh
make -C model/analytic test   # GoogleTest suite
make -C model/analytic run    # writes model/results/analytic_<date>/
make -C model/analytic run SUFFIX=b   # writes model/results/analytic_<date>b/
```

Requires C++20 (arithmetic `>>` on negative values and modular narrowing are
defined there; `fx.hpp` static_asserts both). The top-level `make model-test`
target is not yet wired to this directory.

## Files

- `fx.hpp`: Q16.16 ops from `docs/spec/fixed_point.md` that the ray marcher
  uses (fxadd, fxsub, fxmul, fxabs, fxmin, fxmax, fxshr, fxfromint, fxsqrt,
  fxrsqrt, fxlt, fxgt). Every FX-APP-3 overflow, FX-APP-5 negative root and
  FX-APP-6 rsqrt(0) throws `fx::FxAppError` naming the pixel, operation and
  operands. The driver aborts (exit 1) on it.
- `raymarch_count.{hpp,cpp}`: camera, scene and march loop of
  `docs/spec/raymarch_app.md` (RM-CAM, RM-SCN, RM-MARCH), every operation in
  the spec's grouping and order (FX-EXPR-1..3), each result bound to a local so
  the sequence is fixed.
- `efficiency.{hpp,cpp}`: the metrics below.
- `main.cpp`, `run.sh`: driver and provenance.

## Definitions

**Iterations of a pixel.** HIT or MISS at step s counts s + 1 loop iterations.
EXHAUSTED counts 64 (RM-MARCH-2/3).

**Issue order.** A permutation of the W x H pixels. *Row-linear*: row-major
(j*W + i). *Tile tw x th*: tiles of tw x th pixels visited in row-major tile
order; inside a tile, pixels in row-major order. Row-linear with warp width
Wt is the tile mapping Wt x 1.

**Slot.** One warp-wide issue of one loop iteration (a "warp-iteration slot"),
or one unit of the setup cost. A warp of Wt threads occupies Wt lanes per slot.
Slots are counted, not cycles: the mapping of a 32-thread warp onto 8
physical lanes, latency hiding and memory are not modelled (gem5 stage).

**c_setup.** Slots per pixel-setup pass (camera ray generation and loop
entry), in the same units as one loop iteration. Swept at 1 and 2.

**useful** = sum over all threads of their loop iterations (lane-iterations
doing work). Independent of mapping.

**loop_slots**, **setup_slots**, **total_slots** = loop_slots + setup_slots.

**SIMD efficiency** = useful / (Wt x loop_slots). Setup slots are excluded,
matching P-001's metric.

**Utilization** = useful / (Wt x total_slots). Setup slots included.

**Speedup** of X over Y = total_slots(Y) / total_slots(X), only between
configurations with the same Wt (same lanes per slot) and the same c_setup.

### Baseline (reconvergence stack)

Consecutive groups of Wt threads in issue order form warps. A warp costs
c_setup + max(iterations in the warp) slots: loop_slots += max,
setup_slots += c_setup. SIMD efficiency = useful / (Wt x sum over warps of
max). Both image sizes are multiples of every Wt used, so there are no
partial warps.

### Software persistent threads (Wt = 32, K = 4)

K warps of Wt lanes. A global counter walks the issue order (row-major, or
8x4 tile order). The warps are visited round-robin (warp 0, 1, ..., K-1,
repeat). On each visit (a warp-iteration) of a warp:

1. Every lane without a pixel, in lane order 0..Wt-1, takes the next pixel
   from the counter, if any remain.
2. If no lane holds a pixel, the warp retires (no slots charged).
3. If at least one lane fetched in step 1, the warp pays c_setup slots
   (serialized; the whole warp waits on the divergent setup path).
4. The warp pays one loop slot. Every lane holding a pixel performs one loop
   iteration (useful += active lanes). A lane whose pixel has no iterations
   left becomes free for the next visit.

Total time is the sum of all slots of all K warps (one issue port; the K warps
are interleaved, not concurrent). Speedup is against the baseline,
row-linear, Wt = 32, same c_setup.

### Batched-refill persistent threads (Wt = 32, K = 4, batch threshold N)

Answers P-006 (model version `analytic-0.2.0`). Identical to the persistent
threads above, except for step 1 and step 3. On each visit of a warp, let
idle = lanes without a pixel, active = lanes holding a pixel, and
remaining = pixels not yet taken from the counter.

1. A **refill event** happens if remaining > 0, idle > 0, and at least one
   of: idle >= N; active = 0; remaining < N (so the tail can drain). A refill
   event gives every idle lane, in lane order, the next pixel, as long as
   pixels remain. Otherwise no lane fetches on this visit.
2. If no lane holds a pixel, the warp retires (no slots charged).
3. Each refill event costs c_setup slots once, serialized.
4. One loop slot, as before.

N = 1 is exactly the persistent-threads scheme above (any idle lane triggers a
refill). Swept: N in {4, 8, 16}, fetch order row-major and 8x4 tile,
c_setup in {1, 2}. **refill_events** counts step-1 events
(setup_slots = c_setup x refill_events). Speedup is against the baseline,
row-linear, Wt = 32, same c_setup; the result is also compared with the 8x4
tile baseline.

### Ideal hardware compaction (Wt = 32, R = 4)

Groups of R consecutive warps in issue order (R x Wt threads). For each loop
iteration k = 0, 1, ..., the group's active threads are those with more than k
iterations; they are packed into ceil(active / Wt) slots with zero overhead.
The group pays c_setup once. Speedup is against the best persistent-threads
result (row-major or 8x4 order, whichever has fewer total slots) at the same
c_setup.

## Provenance

`run.sh` writes `config.txt` (the canonical parameter text from
`analytic_model --print-config`), and records in `metrics.csv` and
`summary.md`: config hash = sha256 of `config.txt`, model version string,
`git rev-parse HEAD`, and whether the working tree had uncommitted changes
(the run's own output directory excluded).
