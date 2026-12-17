#!/usr/bin/env bash
# Runs the analytic model and records provenance.
# Usage: run.sh [SUFFIX]
# Output: model/results/analytic_<YYYY-MM-DD><SUFFIX>/{config.txt,metrics.csv,summary.md}
# A suffix (e.g. "b") keeps a later run from overwriting committed results.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../.." && pwd)"
bin="$here/build/analytic_model"
rel="model/results/analytic_$(date +%F)${1:-}"
out="$root/$rel"
mkdir -p "$out"
"$bin" --print-config >"$out/config.txt"
hash="$(sha256sum "$out/config.txt" | cut -d' ' -f1)"
commit="$(git -C "$root" rev-parse HEAD)"
# Dirty = any uncommitted change in the working tree, ignoring this run's own
# output directory (which is written before the check).
if [ -n "$(git -C "$root" status --porcelain -- . ":(exclude)$rel")" ]; then
  dirty=yes
else
  dirty=no
fi
"$bin" --out "$out" --config-hash "$hash" --git-commit "$commit" --git-dirty "$dirty"
