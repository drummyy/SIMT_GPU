#!/usr/bin/env bash
# Kernel-level tests on the GPU ISS (flow script, called by `make -C kernels test`).
# Usage: run_tests.sh ISS BUILD_DIR tests/<kernel>[_<W>].expect ...
#
# For each .expect file: kernel = file stem with an optional trailing _<W>
# removed; the launch uses "# @threads N" and "# @W W" from the file, with the
# LP-RM-2 argument block {FB_BASE, W, log2W} at ARG_BASE. The RAM range
# FB_BASE .. FB_BASE + 0xFFFF (MM-SW-2) is dumped and compared with the file by
# check_expect.py. Every test runs under three dispatch orders (LP-DISP-1..3)
# and must pass under each, with byte-identical dumps.
set -u
ISS=$1; BUILD=$2; shift 2
FB_BASE=0x80020000
DUMP_LEN=0x10000
ORDERS=("in-order" "reverse" "random")

if [[ ! -x "$ISS" ]]; then
  echo "test: ISS not found at $ISS (build model/iss first); tests NOT run"
  exit 2
fi

pass=0; fail=0
for exp in "$@"; do
  stem=$(basename "$exp" .expect)
  kernel=$(sed -E 's/_[0-9]+$//' <<<"$stem")
  bin="$BUILD/tests/$kernel.bin"
  threads=$(sed -nE 's/^# @threads ([0-9]+).*/\1/p' "$exp")
  W=$(sed -nE 's/^# @W ([0-9]+).*/\1/p' "$exp")
  if [[ -z "$threads" || -z "$W" || ! -f "$bin" ]]; then
    echo "test $stem: FAIL (missing @threads/@W or kernel $bin)"; fail=$((fail+1)); continue
  fi
  log2w=0; while (( (1 << log2w) < W )); do log2w=$((log2w+1)); done
  ok=1; ref=""
  for ord in "${ORDERS[@]}"; do
    out="$BUILD/tests/$stem.$ord.dump"
    "$ISS" --threads "$threads" --arg $FB_BASE --arg "$W" --arg "$log2w" \
      --dispatch "$ord" --dump "$FB_BASE:$DUMP_LEN:$out" "$bin" > "$BUILD/tests/$stem.$ord.log" 2>&1
    rc=$?
    if (( rc != 0 )); then
      echo "test $stem [$ord]: FAIL (ISS exit $rc, see $BUILD/tests/$stem.$ord.log)"
      sed 's/^/    /' "$BUILD/tests/$stem.$ord.log" | head -20
      ok=0; continue
    fi
    msg=$(python3 scripts/check_expect.py "$out" $FB_BASE "$exp"); rc=$?
    echo "$msg" | sed "s/^/  [$ord] /"
    (( rc == 0 )) || ok=0
    if [[ -z "$ref" ]]; then ref="$out"
    elif ! cmp -s "$ref" "$out"; then
      echo "test $stem [$ord]: FAIL (RAM dump differs from in-order dispatch, LP-DISP-2)"; ok=0
    fi
  done
  if (( ok )); then echo "test $stem: PASS"; pass=$((pass+1)); else echo "test $stem: FAIL"; fail=$((fail+1)); fi
done
echo "test: $pass passed, $fail failed"
(( fail == 0 ))
