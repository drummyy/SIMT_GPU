#!/usr/bin/env bash
# xsim capability suite runner (ADR 0001 decision 5).
#
# Usage: dv/capability/run.sh [probe ...]      (default: every probe)
#
# Each probe directory holds probe.cfg, a bash fragment that sets the build
# (TOP, SRCS, options) and declares variants with their exact expected
# evidence. For every variant the runner simulates once, under a timeout, and
# compares the log against every expectation. A variant "behaves as expected"
# only if every expectation matches exactly. The script exits nonzero if any
# build or variant does not behave as expected.
#
# Why logs and not exit status: xsim 2025.2 exits 0 after $error, $fatal,
# failed assertions, illegal covergroup bins and UVM_ERROR/UVM_FATAL, and
# xelab can print "ERROR: ... Unsupported construct" and still exit 0 with a
# runnable snapshot (see RESULTS.md). Exit status is still checked (it catches
# crashes; a timeout gives 124), but the verdict comes from counted log lines.
#
# Default expectations (a probe/variant overrides one by declaring an
# expectation with the same pattern):
#   build: 0 lines ^ERROR, 0 lines ^WARNING, 0 lines ^CRITICAL in
#          xvlog.log + xelab.log; both tools exit 0
#   each variant: exit status 0
#          0 lines ^(Error|ERROR)        $error, assertion, illegal-bin errors
#          0 lines ^(Fatal|FATAL)        $fatal
#          0 lines ^CAP_CHECK FAIL       probe self-checks
#          1 line  ^CAP_DONE             probe reached its end
#
# A variant tagged with "gap" documents a known xsim defect: its expectations
# are the observed (wrong) behavior, so the runner notices if it changes. It
# is reported as KNOWN-GAP, not as support.
#
# Generated files go to dv/capability/build/ (never committed: proprietary
# tool output, CLAUDE.md rule 9).

set -u
CAP_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$CAP_DIR/../.." && pwd)"
BUILD_ROOT="$CAP_DIR/build"
SIM_TIMEOUT_DEFAULT=120
BUILD_TIMEOUT=900

# shellcheck disable=SC1091
source "$ROOT/scripts/env.sh"
for t in xvlog xelab xsim xsc xcrg; do
  command -v "$t" >/dev/null 2>&1 || {
    echo "run.sh: $t not on PATH" >&2
    exit 2
  }
done

mkdir -p "$BUILD_ROOT"
SUMMARY="$BUILD_ROOT/summary.txt"
: >"$SUMMARY"
n_ok=0
n_gap=0
n_bad=0

say() { printf '%s\n' "$*" | tee -a "$SUMMARY"; }

# ---------------------------------------------------------------- probe.cfg API
# variant NAME EXPECT DESCRIPTION -- PLUSARGS...
#   EXPECT is PASS or FAIL: the outcome the variant is designed to produce.
# gap TEXT              tag the current variant as a documented xsim defect
# seed N                -sv_seed for the current variant (default 1)
# timeout_s S           simulation timeout in seconds
# status N              expected xsim exit status (default 0; 124 = timeout)
# expect N REGEX        exactly N simulation-log lines match REGEX (grep -E)
# expect_xcrg N REGEX   exactly N lines of the xcrg functional-coverage text
#                       report match REGEX
# expect_ccov N REGEX   exactly N lines of the code-coverage report match
#                       REGEX (see the codecov probe)
# expect_build N REGEX  exactly N lines of xvlog.log + xelab.log match REGEX
# pre_variant VARIANT   optional function run before each simulation
# post_checks()         optional function run after all variants; it calls
# cross_check NAME DESC TEST EVIDENCE   (TEST is a bash condition that must
#                       be true; used to compare variants, e.g. seeds)
# Every simulation also gets +CAP_SEED=<seed> so a probe can print its seed.
# compile_fail NAME TOP REGEX DESC -- FILES...
#                       a separate build that must FAIL (nonzero xvlog or
#                       xelab exit) with exactly one line matching REGEX
declare -a V_NAMES=() CF_NAMES=()
declare -A V_EXPECT=() V_DESC=() V_ARGS=() V_SEED=() V_TMO=() V_STATUS=() V_FILE=() V_GAP=()
declare -A CF_TOP=() CF_RE=() CF_DESC=() CF_FILES=()
cur=""
variant() {
  cur="$1"
  V_NAMES+=("$1")
  V_EXPECT[$1]="$2"
  V_DESC[$1]="$3"
  shift 3
  [ "${1:-}" = "--" ] && shift
  V_ARGS[$cur]="$*"
  V_SEED[$cur]=1
  V_TMO[$cur]=$SIM_TIMEOUT_DEFAULT
  V_STATUS[$cur]=0
  V_GAP[$cur]=""
  V_FILE[$cur]="$PBUILD/exp_$cur.txt"
  {
    printf 'log\t0\t%s\n' '^(Error|ERROR)'
    printf 'log\t0\t%s\n' '^(Fatal|FATAL)'
    printf 'log\t0\t%s\n' '^CAP_CHECK FAIL'
    printf 'log\t1\t%s\n' '^CAP_DONE'
  } >"${V_FILE[$cur]}"
}
gap() { V_GAP[$cur]="$1"; }
seed() { V_SEED[$cur]="$1"; }
timeout_s() { V_TMO[$cur]="$1"; }
status() { V_STATUS[$cur]="$1"; }
expect() { printf 'log\t%s\t%s\n' "$1" "$2" >>"${V_FILE[$cur]}"; }
expect_xcrg() { printf 'xcrg\t%s\t%s\n' "$1" "$2" >>"${V_FILE[$cur]}"; }
expect_ccov() { printf 'ccov\t%s\t%s\n' "$1" "$2" >>"${V_FILE[$cur]}"; }
expect_build() { printf 'build\t%s\t%s\n' "$1" "$2" >>"$PBUILD/exp_build.txt"; }
compile_fail() {
  CF_NAMES+=("$1")
  CF_TOP[$1]="$2"
  CF_RE[$1]="$3"
  CF_DESC[$1]="$4"
  local n="$1"
  shift 4
  [ "${1:-}" = "--" ] && shift
  CF_FILES[$n]="$*"
}

cross_check() {
  local name="$1" desc="$2" test="$3" evid="$4" verdict=as-expected obs=TRUE
  if ! eval "$test"; then
    verdict=NOT-AS-EXPECTED
    obs=FALSE
    n_bad=$((n_bad + 1))
  else
    n_ok=$((n_ok + 1))
  fi
  say "$(printf '%-12s %-18s %-11s expect=%-4s observe=%-8s %-16s [%s] %s' \
    "$CUR_PROBE" "$name" "(cross)" "TRUE" "$obs" "$verdict" "$evid" "$desc")"
}

count_lines() { # REGEX FILE...
  local re="$1"
  shift
  local f
  for f in "$@"; do [ -f "$f" ] || {
    echo "nofile"
    return
  }; done
  cat "$@" | grep -cE -- "$re" || true
}

# Evaluate an expectation file (kind TAB count TAB regex; the last line for a
# given kind+regex wins). Prints one mismatch per line.
eval_expect() { # EXPFILE LOG XCRG CCOV BUILDLOGS...
  local ef="$1" log="$2" rep="$3" crep="$4"
  shift 4
  local kind n re obs
  while IFS=$'\t' read -r kind n re; do
    case "$kind" in
      log) obs=$(count_lines "$re" "$log") ;;
      xcrg) obs=$(count_lines "$re" "$rep") ;;
      ccov) obs=$(count_lines "$re" "$crep") ;;
      build) obs=$(count_lines "$re" "$@") ;;
    esac
    [ "$obs" = "$n" ] || echo "$kind /$re/ expected $n observed $obs"
  done < <(awk -F'\t' '{k=$1 FS $3; last[k]=$0; if(!(k in seen)){seen[k]=1; order[++n]=k}}
                       END{for(i=1;i<=n;i++) print last[order[i]]}' "$ef")
}

# ---------------------------------------------------------------- one probe
run_probe() {
  local probe="$1"
  local pdir="$CAP_DIR/$probe"
  PBUILD="$BUILD_ROOT/$probe"
  rm -rf "$PBUILD"
  mkdir -p "$PBUILD"

  # Build settings, set by probe.cfg.
  TOP=""
  SRCS=()
  XVLOG_OPTS=()
  XELAB_OPTS=()
  XSIM_OPTS=()
  FCOV=0 # 1: per-variant functional coverage DB + xcrg text report
  CCOV=0 # 1: call the probe's ccov_report after each variant
  PREBUILD_FAIL_RE="" # set: pre_build must fail with this message (a gap)
  PREBUILD_DESC=""
  pre_build() { :; }
  post_checks() { :; }
  pre_variant() { :; }
  ccov_report() { :; }
  CUR_PROBE="$probe"
  V_NAMES=()
  CF_NAMES=()
  V_EXPECT=() V_DESC=() V_ARGS=() V_SEED=() V_TMO=() V_STATUS=() V_FILE=() V_GAP=()
  CF_TOP=() CF_RE=() CF_DESC=() CF_FILES=()
  {
    printf 'build\t0\t%s\n' '^ERROR'
    printf 'build\t0\t%s\n' '^WARNING'
    printf 'build\t0\t%s\n' '^CRITICAL'
  } >"$PBUILD/exp_build.txt"

  # shellcheck disable=SC1090
  source "$pdir/probe.cfg"

  pushd "$PBUILD" >/dev/null || return 1

  local c
  for c in "${CF_NAMES[@]}"; do run_compile_fail "$probe" "$c"; done

  # A probe whose pre_build step is known to fail on this host: check that
  # it fails with exactly one line matching PREBUILD_FAIL_RE, then stop.
  if [ -n "$PREBUILD_FAIL_RE" ]; then
    local pst n verdict=as-expected observe=OK
    pre_build >"$PBUILD/pre_build.out" 2>&1
    pst=$?
    n=$(count_lines "$PREBUILD_FAIL_RE" "$PBUILD/pre_build.out")
    [ "$pst" != 0 ] && observe=REJECTED
    if [ "$observe" = REJECTED ] && [ "$n" = 1 ]; then
      n_gap=$((n_gap + 1))
      verdict=KNOWN-GAP
    else
      n_bad=$((n_bad + 1))
      verdict=NOT-AS-EXPECTED
    fi
    say "$(printf '%-12s %-18s %-11s expect=%-4s observe=%-8s %-16s [exit=%s msg=%s] %s' \
      "$probe" "(pre_build)" "" "REJ" "$observe" "$verdict" "$pst" "$n" "$PREBUILD_DESC")"
    [ "$verdict" = KNOWN-GAP ] || say "    mismatch: expected pre_build to fail with 1 line /$PREBUILD_FAIL_RE/"
    popd >/dev/null || true
    return
  fi

  if [ -n "$TOP" ]; then
    local srcs=() s
    for s in "${SRCS[@]}"; do srcs+=("$CAP_DIR/$s"); done
    local bst=0 why=""
    if ! pre_build >"$PBUILD/pre_build.out" 2>&1; then
      bst=1
      why="pre_build failed (see $PBUILD/pre_build.out)"
    elif ! timeout "$BUILD_TIMEOUT" xvlog -sv "${XVLOG_OPTS[@]}" --log "$PBUILD/xvlog.log" \
      "${srcs[@]}" >/dev/null 2>&1; then
      bst=1
      why="xvlog failed (see $PBUILD/xvlog.log)"
    elif ! timeout "$BUILD_TIMEOUT" xelab "$TOP" -s snap "${XELAB_OPTS[@]}" \
      --log "$PBUILD/xelab.log" >/dev/null 2>&1; then
      bst=1
      why="xelab failed (see $PBUILD/xelab.log)"
    fi
    local mm=()
    if [ $bst = 0 ]; then
      mapfile -t mm < <(eval_expect "$PBUILD/exp_build.txt" "" "" "" \
        "$PBUILD/xvlog.log" "$PBUILD/xelab.log")
    else
      mm=("$why")
    fi
    local nerr nwarn
    nerr=$(count_lines '^ERROR' "$PBUILD/xvlog.log" "$PBUILD/xelab.log")
    nwarn=$(count_lines '^WARNING' "$PBUILD/xvlog.log" "$PBUILD/xelab.log")
    if [ ${#mm[@]} -eq 0 ]; then
      n_ok=$((n_ok + 1))
      say "$(printf '%-12s %-18s %-11s expect=%-4s observe=%-8s %-16s [ERROR=%s WARNING=%s]' \
        "$probe" "(build)" "" "OK" "OK" "as-expected" "$nerr" "$nwarn")"
    else
      n_bad=$((n_bad + 1))
      say "$(printf '%-12s %-18s %-11s expect=%-4s observe=%-8s %-16s [ERROR=%s WARNING=%s]' \
        "$probe" "(build)" "" "OK" "BAD" "NOT-AS-EXPECTED" "$nerr" "$nwarn")"
      for c in "${mm[@]}"; do say "    mismatch: $c"; done
      [ $bst = 0 ] || {
        popd >/dev/null
        return
      }
    fi

    local v
    for v in "${V_NAMES[@]}"; do run_variant "$probe" "$v"; done
    post_checks
  fi
  popd >/dev/null || true
}

run_compile_fail() {
  local probe="$1" c="$2"
  local d="$PBUILD/cf_$c"
  mkdir -p "$d"
  local srcs=() s
  for s in ${CF_FILES[$c]}; do srcs+=("$CAP_DIR/$s"); done
  local vst est=skipped
  (cd "$d" && timeout "$BUILD_TIMEOUT" xvlog -sv --log "$d/xvlog.log" "${srcs[@]}" >/dev/null 2>&1)
  vst=$?
  : >"$d/xelab.log"
  if [ $vst = 0 ]; then
    (cd "$d" && timeout "$BUILD_TIMEOUT" xelab "${CF_TOP[$c]}" -s snap --log "$d/xelab.log" >/dev/null 2>&1)
    est=$?
  fi
  local n
  n=$(count_lines "${CF_RE[$c]}" "$d/xvlog.log" "$d/xelab.log")
  local observe=OK
  [ $vst != 0 ] || [ "$est" != 0 ] && observe=REJECTED
  local verdict=as-expected
  if [ "$observe" = REJECTED ] && [ "$n" = 1 ]; then
    n_ok=$((n_ok + 1))
  else
    verdict=NOT-AS-EXPECTED
    n_bad=$((n_bad + 1))
  fi
  say "$(printf '%-12s %-18s %-11s expect=%-4s observe=%-8s %-16s [xvlog=%s xelab=%s msg=%s] %s' \
    "$probe" "$c" "(compile)" "REJ" "$observe" "$verdict" "$vst" "$est" "$n" "${CF_DESC[$c]}")"
  [ "$verdict" = as-expected ] || say "    mismatch: expected a failing build with 1 line /${CF_RE[$c]}/"
}

run_variant() {
  local probe="$1" v="$2"
  local log="$PBUILD/sim_$v.log"
  local args=(-testplusarg "CAP_SEED=${V_SEED[$v]}") a
  for a in ${V_ARGS[$v]}; do args+=(-testplusarg "${a#+}"); done
  local cov_args=()
  if [ "$FCOV" = 1 ]; then
    cov_args=(-cov_db_dir "$PBUILD/cov" -cov_db_name "$v")
  fi
  pre_variant "$v"

  timeout -k 10 "${V_TMO[$v]}" xsim snap -R -sv_seed "${V_SEED[$v]}" \
    "${XSIM_OPTS[@]}" "${cov_args[@]}" "${args[@]}" -log "$log" >"$PBUILD/sim_$v.out" 2>&1
  local st=$?

  local rep="" crep=""
  if [ "$FCOV" = 1 ]; then
    xcrg -cov_db_dir "$PBUILD/cov" -cov_db_name "$v" -report_format text \
      -report_dir "$PBUILD/xcrg_$v" -log "$PBUILD/xcrg_$v.log" >/dev/null 2>&1
    rep="$PBUILD/xcrg_$v/functionalCoverageReport/xcrg_func_cov_report.txt"
  fi
  if [ "$CCOV" = 1 ]; then
    ccov_report "$v"
    crep="$PBUILD/ccov_$v.txt"
  fi

  local bad=()
  mapfile -t bad < <(eval_expect "${V_FILE[$v]}" "$log" "$rep" "$crep")
  [ "$st" = "${V_STATUS[$v]}" ] || bad+=("exit status expected ${V_STATUS[$v]} observed $st")

  # Observed outcome, from the evidence alone.
  local e f cf d outcome ue uf
  e=$(count_lines '^(Error|ERROR)' "$log")
  f=$(count_lines '^(Fatal|FATAL)' "$log")
  cf=$(count_lines '^CAP_CHECK FAIL' "$log")
  d=$(count_lines '^CAP_DONE checks=[0-9]+ fails=0$' "$log")
  ue=$(grep -oE '^UVM_ERROR :[[:space:]]*[0-9]+' "$log" 2>/dev/null | grep -oE '[0-9]+$' | tail -1)
  uf=$(grep -oE '^UVM_FATAL :[[:space:]]*[0-9]+' "$log" 2>/dev/null | grep -oE '[0-9]+$' | tail -1)
  if [ "$st" = 124 ] || [ "$st" = 137 ]; then
    outcome=TIMEOUT
  elif [ "$st" != 0 ]; then
    outcome="CRASH($st)"
  elif [ "$e" = 0 ] && [ "$f" = 0 ] && [ "$cf" = 0 ] && [ "$d" = 1 ] &&
    [ "${ue:-0}" = 0 ] && [ "${uf:-0}" = 0 ]; then
    outcome=PASS
  else
    outcome=FAIL
  fi
  local ev="exit=$st Error=$e Fatal=$f CHECK_FAIL=$cf DONE_CLEAN=$d"
  [ -n "${ue:-}" ] && ev="$ev UVM_ERROR=$ue UVM_FATAL=${uf:-?}"
  local verdict
  if [ ${#bad[@]} -eq 0 ]; then
    if [ -n "${V_GAP[$v]}" ]; then
      verdict="KNOWN-GAP"
      n_gap=$((n_gap + 1))
    else
      verdict="as-expected"
      n_ok=$((n_ok + 1))
    fi
  else
    verdict="NOT-AS-EXPECTED"
    n_bad=$((n_bad + 1))
  fi
  local desc="${V_DESC[$v]}"
  [ -n "${V_GAP[$v]}" ] && desc="$desc | GAP: ${V_GAP[$v]}"
  say "$(printf '%-12s %-18s seed=%-6s expect=%-4s observe=%-8s %-16s [%s] %s' \
    "$probe" "$v" "${V_SEED[$v]}" "${V_EXPECT[$v]}" "$outcome" "$verdict" "$ev" "$desc")"
  local b
  for b in "${bad[@]}"; do say "    mismatch: $b"; done
}

# Code coverage: xcrg writes HTML only. The probe's ccov_report function (in
# its probe.cfg) turns it into $PBUILD/ccov_<variant>.txt for expect_ccov.

# ---------------------------------------------------------------- main
if [ $# -gt 0 ]; then
  PROBES=("$@")
else
  PROBES=()
  for d in "$CAP_DIR"/*/probe.cfg; do PROBES+=("$(basename "$(dirname "$d")")"); done
fi

say "xsim capability suite: $(xsim -version | head -1)"
for p in "${PROBES[@]}"; do run_probe "$p"; done
say "SUMMARY: $n_ok as expected, $n_gap known gaps (behaving as documented), $n_bad NOT as expected"
[ "$n_bad" -eq 0 ]
