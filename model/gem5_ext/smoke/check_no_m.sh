#!/usr/bin/env bash
# Fail if an RV32 ELF contains any M-extension instruction (ADR 0003 section 2.3:
# gem5 decodes M regardless of the profile, so an RV32I image is checked instead).
set -euo pipefail
elf="$1"
hits=$(riscv64-elf-objdump -d -M no-aliases "$elf" \
  | grep -E -c $'\t(mul|mulh|mulhsu|mulhu|div|divu|rem|remu)\t' || true)
if [ "$hits" -ne 0 ]; then
  echo "check_no_m: $elf: FAIL, $hits M-extension instructions"
  exit 1
fi
echo "check_no_m: $elf: OK, no M-extension instructions"
