#!/usr/bin/env bash
# Timing sweeps for predictions P-007..P-012 (docs/predictions_log.md, logged
# in 5fc98a0 before the model existed) plus labelled sensitivity runs.
# Baseline (main-session decision 2026-12-17): parameter-file defaults with
# SQRT_UNIT=iterative, passed explicitly so the config hash records it.
# Workload: RM_BENCH ray-marcher kernel, --rm 128 --timing.
# Usage: model/results/timing_2026-12-17/run_sweep.sh  (inside scripts/env.sh)
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
out="$here"
iss="$root/model/iss"
kernel="$root/kernels/build/raymarch/raymarch.bin"
fbdir="$root/model/iss/build/sweep_fb"
mkdir -p "$out" "$fbdir"
run() { # NAME PARAM...
  local name="$1"; shift
  local args=("$kernel" --rm 128 --fb-out "$fbdir/$name.fb" --param SQRT_UNIT=iterative)
  for p in "$@"; do args+=(--param "$p"); done
  "$iss/run_timing.sh" "$out" "$name" -- "${args[@]}" >/dev/null
}
# Predictions
run base                                   # P-007, P-012, baseline of P-008..P-011
run p008_lanes16 LANES=16
run p008_lanes32 LANES=32
run p009_warps2 WARPS_PER_CORE=2
run p009_warps8 WARPS_PER_CORE=8
run p010_cores2 NUM_CORES=2
run p010_cores4 NUM_CORES=4
run p011_pipelined SQRT_UNIT=pipelined
# Analysis run for P-012 (not a prediction): ideal memory (no load latency
# beyond one burst, unbounded request queue)
run ana_p012_idealmem L_MEM=0 MEM_QUEUE_BURSTS=1000000
# Sensitivity runs (not predictions)
run sens_lsqrt12 L_SQRT=12
run sens_lsqrt48 L_SQRT=48
for l in 8 16; do
  for w in 4 8; do
    for c in 1 2 4; do
      run "sens_grid_l${l}_w${w}_c${c}" LANES=$l WARPS_PER_CORE=$w NUM_CORES=$c
    done
  done
done
# Sensitivity at LANES=32 (I = 1), where latency is not hidden by multi-cycle
# issue (not predictions; added after seeing the 8-lane results).
run sens_l32_w2 LANES=32 WARPS_PER_CORE=2
run sens_l32_w8 LANES=32 WARPS_PER_CORE=8
run sens_l32_pipelined LANES=32 SQRT_UNIT=pipelined
run sens_l32_lsqrt48 LANES=32 L_SQRT=48
run sens_l32_idealmem LANES=32 L_MEM=0 MEM_QUEUE_BURSTS=1000000
sha256sum "$kernel" >"$out/kernel.sha256"
python3 -I "$here/summarize.py" "$out"
