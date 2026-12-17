#!/usr/bin/env bash
# Sweep entry point: one timing-mode run of tinysimt_iss with provenance.
# Usage: run_timing.sh OUT_DIR NAME -- <tinysimt_iss arguments>
#   e.g. run_timing.sh model/results/iss_sweep_X lanes16 -- \
#          kernels/raymarch/raymarch.bin --rm 128 --param LANES=16
# Writes OUT_DIR/NAME.json (stats + provenance: model version, config hash,
# kernel sha256, git commit, dirty flag) and OUT_DIR/NAME.log (stdout).
# --timing is always added. Predictions go in docs/predictions_log.md first
# (CLAUDE.md rule 7).
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../.." && pwd)"
[ $# -ge 3 ] && [ "$3" = "--" ] || { echo "usage: $0 OUT_DIR NAME -- ARGS..." >&2; exit 2; }
out="$1"; name="$2"; shift 3
mkdir -p "$out"
commit="$(git -C "$root" rev-parse HEAD)"
if [ -n "$(git -C "$root" status --porcelain -- model/iss model/configs)" ]; then
  dirty=yes
else
  dirty=no
fi
"$here/build/tinysimt_iss" --timing "$@" \
  --stats "$out/$name.json" --git-commit "$commit" --git-dirty "$dirty" \
  | tee "$out/$name.log"
