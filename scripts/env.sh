# TinySIMT tool environment. Usage: source scripts/env.sh
# Pinned versions are recorded in docs/adr/0001-toolchain.md.
# Does not modify your shell profile; affects only the shell that sources it.

TINYSIMT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OPT="$HOME/.local/opt"

# Drop the user's older Verilator (5.024, kept for another project) from PATH
# so this project uses pacman's /usr/bin/verilator (5.052).
PATH="$(printf '%s' "$PATH" | tr ':' '\n' | grep -v '/verilator-5.024/' | paste -sd: -)"

# Prepended: project-pinned tools.
PATH="$TINYSIMT_ROOT/.venv/bin:$PATH"
PATH="$OPT/verible-v0.0-4318/bin:$PATH"
PATH="$OPT/spike-129eaa19/bin:$PATH"
# Appended: OSS CAD Suite (Yosys, SymbiYosys, eqy, solvers, slang, Icarus, Surfer).
# Appended so its bundled Verilator does not shadow /usr/bin/verilator.
PATH="$PATH:$OPT/oss-cad-suite-20261216/bin"
export PATH

export GEM5_ROOT="$OPT/gem5-v26.0.0.0"
export RISCV_ARCH_TEST="$OPT/riscv-arch-test"
export TINYSIMT_ROOT

# AMD Vivado simulator (xsim) for UVM/coverage, if not already on PATH.
if ! command -v xsim >/dev/null 2>&1 && [ -r "$HOME/2025.2/Vivado/settings64.sh" ]; then
  # shellcheck disable=SC1091
  source "$HOME/2025.2/Vivado/settings64.sh"
fi
