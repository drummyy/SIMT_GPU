#!/usr/bin/env bash
# Runs the analytic model and records provenance.
# Output: model/results/analytic_<YYYY-MM-DD>/{config.txt,metrics.csv,summary.md}
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../.." && pwd)"
bin="$here/build/analytic_model"
out="$root/model/results/analytic_$(date +%F)"
mkdir -p "$out"
"$bin" --print-config >"$out/config.txt"
hash="$(sha256sum "$out/config.txt" | cut -d' ' -f1)"
commit="$(git -C "$root" rev-parse HEAD)"
# Dirty = any uncommitted change in the working tree, ignoring this run's own
# output directory (which is written before the check).
if [ -n "$(git -C "$root" status --porcelain -- . ":(exclude)model/results/analytic_$(date +%F)")" ]; then
  dirty=yes
else
  dirty=no
fi
"$bin" --out "$out" --config-hash "$hash" --git-commit "$commit" --git-dirty "$dirty"
