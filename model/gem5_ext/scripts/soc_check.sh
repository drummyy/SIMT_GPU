#!/usr/bin/env bash
# G3: the gem5 SoC platform runs the unmodified controller images and gives
# the golden RM_DV framebuffer (RM-HASH-3): GPU launch image and CPU-only ray
# marcher, RV32I and RV32IM. Also runs the controller bus-rules test and its
# known-failing variant. Timing figures are printed but are not results:
# uncalibrated, controller timing unspecified (ADR 0003 Q2).
# Usage: soc_check.sh OUT_DIR
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
out="$1"
gem5="$root/model/gem5_ext/build/RISCV/gem5.opt"
venv_site="$("$root/.venv/bin/python" -c 'import sysconfig; print(sysconfig.get_paths()["purelib"])')"
golden="$(cat "$root/kernels/golden/raymarch_32.sha256")"
mkdir -p "$out"
run() { # name isa elf expected_exit_code
  PYTHONPATH="$venv_site" "$gem5" -q --outdir="$out/$1" \
    "$root/model/configs/gem5/tinysimt.py" --mode soc --isa "$2" --elf "$3" \
    > "$out/$1.log" 2>&1 || true
  local code
  code="$(grep -o "code [0-9]*" "$out/$1.log" | tail -1 | cut -d' ' -f2)"
  if [ "$code" != "$4" ]; then
    echo "$1: FAIL (tohost code ${code:-none}, expected $4; see $out/$1.log)"
    return 1
  fi
}
status=0
tb="$root/model/gem5_ext/tests/build"
run bus_rv32i rv32i "$tb/soc_bus_good.elf" 1 && echo "bus rules: PASS" || status=1
run bus_bad rv32i "$tb/soc_bus_bad.elf" 7 && \
  echo "bus rules known-failing variant: failed with code 3 as intended" || status=1
for kind in rm_gpu rm; do
  for isa in rv32i rv32im; do
    elf="$root/sw/controller/build/$isa/${kind}_32.elf"
    name="${kind}_32_$isa"
    [ "$isa" = rv32i ] && { "$root/model/gem5_ext/smoke/check_no_m.sh" "$elf" > /dev/null || { echo "$name: M instructions in RV32I image"; status=1; continue; }; }
    run "$name" "$isa" "$elf" 1 || { status=1; continue; }
    rep="$(python3 -I "$here/sig_report.py" "$out/$name/signature.txt" 32 "$out/$name/report.json")" || { echo "$name: bad results block"; status=1; continue; }
    hash="$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["sha256"])' "$out/$name/report.json")"
    if [ "$hash" = "$golden" ]; then echo "$name: framebuffer = golden: PASS"; else echo "$name: framebuffer $hash != golden: FAIL"; status=1; fi
    echo "  (uncalibrated) $rep"
  done
done
[ $status -eq 0 ] && echo "soc-check: PASS" || echo "soc-check: FAIL"
exit $status
