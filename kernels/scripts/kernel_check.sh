#!/usr/bin/env bash
# Ray-marcher golden-hash check (flow script, called by `make -C kernels check`
# and the top-level `make kernel-check`).
# Usage: kernel_check.sh ISS KERNEL.bin OUT_DIR GOLDEN_DIR
#
# For W in {32, 128} (RM-IMG-2): run the ISS ray-marcher launch (--rm W,
# LP-RM-1..5) under three dispatch orders (LP-DISP-1..3) and require
# byte-identical framebuffers; hash the framebuffer bytes with SHA-256
# (RM-HASH-1, lowercase hex) and compare with GOLDEN_DIR/raymarch_<W>.sha256
# (RM-HASH-3: 64 hex characters + one newline). This script only reads
# GOLDEN_DIR; goldens are installed by the owner only (RM-HASH-4, CLAUDE.md
# rule 3).
#
# Exit: 0 all match; 1 a mismatch, dispatch-order difference or ISS failure;
# 2 no mismatch but at least one golden not installed.
set -u
ISS=$1; BIN=$2; OUT=$3; GOLD=$4
ORDERS=("in-order" "reverse" "random")
mkdir -p "$OUT"

if [[ ! -x "$ISS" ]]; then
  echo "kernel-check: ISS not found at $ISS (build model/iss first); NOT run"
  exit 2
fi

status=0; missing=0
for W in 32 128; do
  ref=""
  for ord in "${ORDERS[@]}"; do
    fb="$OUT/raymarch_${W}.$ord.fb"
    "$ISS" --rm "$W" --dispatch "$ord" --fb-out "$fb" --stats "$OUT/raymarch_${W}.$ord.json" \
      "$BIN" > "$OUT/raymarch_${W}.$ord.log" 2>&1
    rc=$?
    if (( rc != 0 )); then
      echo "raymarch W=$W [$ord]: FAIL (ISS exit $rc, see $OUT/raymarch_${W}.$ord.log)"
      sed 's/^/    /' "$OUT/raymarch_${W}.$ord.log" | head -20
      status=1; continue
    fi
    size=$(stat -c %s "$fb")
    if (( size != W * W * 4 )); then
      echo "raymarch W=$W [$ord]: FAIL (framebuffer is $size bytes, expected $((W*W*4)))"
      status=1; continue
    fi
    if [[ -z "$ref" ]]; then ref="$fb"
    elif ! cmp "$ref" "$fb"; then
      echo "raymarch W=$W [$ord]: FAIL (framebuffer differs from $(basename "$ref"), LP-DISP-2)"
      status=1
    fi
  done
  [[ -n "$ref" ]] || continue
  echo "raymarch W=$W: framebuffers identical under dispatch orders: ${ORDERS[*]}"
  hash=$(sha256sum "$ref" | cut -d' ' -f1)
  echo "raymarch W=$W: sha256 $hash"
  g="$GOLD/raymarch_${W}.sha256"
  if [[ ! -f "$g" ]]; then
    echo "raymarch W=$W: no golden installed (owner installs goldens)"
    missing=1; continue
  fi
  # RM-HASH-3 format: exactly 64 lowercase hex characters and one newline.
  if [[ $(stat -c %s "$g") -ne 65 ]] || ! grep -qxE '[0-9a-f]{64}' "$g"; then
    echo "raymarch W=$W: FAIL (golden $g is not in RM-HASH-3 format)"
    status=1; continue
  fi
  gold=$(head -c 64 "$g")
  if [[ "$hash" == "$gold" ]]; then
    echo "raymarch W=$W: PASS (matches golden)"
  else
    echo "raymarch W=$W: FAIL (golden $gold)"
    status=1
  fi
done

if (( status != 0 )); then echo "kernel-check: FAIL"; exit 1; fi
if (( missing )); then echo "kernel-check: INCOMPLETE (golden missing)"; exit 2; fi
echo "kernel-check: PASS"
exit 0
