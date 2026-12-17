#!/usr/bin/env bash
# G4 (ADR 0003 section 3): gem5 direct mode against the ISS timing mode, same
# parameter file, RM_DV and RM_BENCH. Pass: both framebuffers equal the golden
# (kernels/golden, RM-HASH-3) and gem5 CYCLES is within TOL_PCT (1%) of the
# ISS's. Writes everything (with provenance) to OUT_DIR.
# Usage: crosscheck.sh OUT_DIR
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
out="$1"
TOL_PCT=1
gem5="$root/model/gem5_ext/build/RISCV/gem5.opt"
kernel="$root/kernels/build/raymarch/raymarch.bin"
gem5_src="${GEM5_SRC:-$HOME/.local/opt/gem5-v26.0.0.0}"
commit="$(git -C "$root" rev-parse HEAD)"
if [ -n "$(git -C "$root" status --porcelain -- model/iss model/configs model/gem5_ext kernels)" ]; then
  dirty=yes
else
  dirty=no
fi
venv_site="$("$root/.venv/bin/python" -c 'import sysconfig; print(sysconfig.get_paths()["purelib"])')"
mkdir -p "$out"
status=0
summary="$out/crosscheck.txt"
{
  echo "G4 cross-check (ADR 0003 section 3): gem5 direct mode vs ISS timing mode"
  echo "git $commit dirty=$dirty; gem5 v26.0.0.0 $(git -C "$gem5_src" rev-parse HEAD)"
  echo "kernel sha256 $(sha256sum "$kernel" | cut -d' ' -f1); tolerance ${TOL_PCT}%"
} > "$summary"
for w in 32 128; do
  golden="$(cat "$root/kernels/golden/raymarch_$w.sha256")"
  # ISS timing mode (its own provenance JSON).
  "$root/model/iss/run_timing.sh" "$out" "iss_rm$w" -- "$kernel" --rm "$w" \
    --fb-out "$out/iss_fb_$w.bin" > /dev/null
  iss_cycles="$(grep -o 'CYCLES=[0-9]*' "$out/iss_rm$w.log" | cut -d= -f2)"
  iss_hash="$(sha256sum "$out/iss_fb_$w.bin" | cut -d' ' -f1)"
  # gem5 direct mode, same parameter file.
  PYTHONPATH="$venv_site" "$gem5" -q --outdir="$out/gem5_rm$w" \
    "$root/model/configs/gem5/tinysimt.py" --mode direct --kernel "$kernel" \
    --rm "$w" --git-commit "$commit" --git-dirty "$dirty" \
    --gem5-version "v26.0.0.0 $(git -C "$gem5_src" rev-parse HEAD)" \
    > "$out/gem5_rm$w.log" 2>&1
  g_cycles="$(grep -o 'CYCLES=[0-9]*' "$out/gem5_rm$w.log" | cut -d= -f2)"
  g_hash="$(sha256sum "$out/gem5_rm$w/fb_$w.bin" | cut -d' ' -f1)"
  rm -f "$out/iss_fb_$w.bin"
  diff_pct="$(awk -v a="$g_cycles" -v b="$iss_cycles" 'BEGIN{printf "%.4f", (a-b)*100.0/b}')"
  ok=PASS
  [ "$iss_hash" = "$golden" ] || ok=FAIL
  [ "$g_hash" = "$golden" ] || ok=FAIL
  awk -v d="$diff_pct" -v t="$TOL_PCT" 'BEGIN{exit !((d<0?-d:d) <= t)}' || ok=FAIL
  [ "$ok" = PASS ] || status=1
  line="RM W=$w: ISS CYCLES=$iss_cycles gem5 CYCLES=$g_cycles diff=${diff_pct}%"
  line="$line; fb ISS $( [ "$iss_hash" = "$golden" ] && echo golden || echo MISMATCH)"
  line="$line, gem5 $( [ "$g_hash" = "$golden" ] && echo golden || echo MISMATCH): $ok"
  echo "$line" | tee -a "$summary"
done
[ $status -eq 0 ] && echo "crosscheck: PASS" | tee -a "$summary" || echo "crosscheck: FAIL" | tee -a "$summary"
exit $status
