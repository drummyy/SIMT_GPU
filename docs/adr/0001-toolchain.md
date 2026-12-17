# ADR 0001: Toolchain

- **Status:** Accepted (2026-12-16)
- **Date:** 2026-12-16

## Context
TinySIMT needs tools for every stage of the flow: performance model, controller software, RTL, UVM verification, formal, and physical design. Constraints:
- No commercial EDA license is guaranteed. University access is uncertain.
- DV is the main skill being built, so the UVM simulator must reliably support UVM, constrained random, covergroups and SVA. A check that is silently ignored is effectively a weakened check (CLAUDE.md rule 3).
- Everything else should be open source and reproducible: pinned versions, and installs that don't depend on one machine's quirks.

This ADR covers tooling, not a design feature, so rule 8's "model result" requirement does not apply.

## Decision
1. **UVM, coverage and seeded regressions: AMD Vivado simulator (xsim) 2025.2.** It is free but proprietary, and it ships a precompiled UVM 1.2 library, functional coverage, and line, branch, condition and toggle coverage.
2. **Everything else is open source,** pinned as listed below.
3. **Verilator 5.052** handles lint, smoke tests and fast simulation. It is not used as the UVM simulator, because its UVM, covergroup, concurrent-SVA and constraint support is still partial.
4. **Testbenches stay vendor-neutral:** IEEE 1800 SystemVerilog and UVM 1.2 only, with no xsim-only features. That way a university Xcelium, VCS or Questa license, or a matured Verilator, can be adopted later without rewriting DV.
5. **Simulator capabilities are measured, not assumed.** Before the first real testbench, a capability suite under `dv/` runs one minimal test per feature we rely on, each with a known-failing variant that proves the check can fail. It covers covergroups (bins, crosses, `iff`), concurrent SVA (`|=>`, `##[m:$]`, `disable iff`), `randomize() with` (including array constraints), UVM factory/`config_db`/phasing, and DPI-C. Any construct xsim does not support correctly is banned from DV code, or the gap is reported.
6. **Environment:** `source scripts/env.sh` sets PATH for the project. It uses pacman's Verilator 5.052 instead of the user's 5.024, which `~/.bashrc` keeps for another project. It also appends OSS CAD Suite, so that suite's bundled Verilator doesn't shadow 5.052.

## Pinned versions

### Model, software, build
| Tool | Version / commit | Source / location |
|---|---|---|
| Host GCC | 16.2.1 (20260810) | pacman |
| Clang / clang-format | 23.1.3 | pacman |
| GNU Make | 4.4.1 | pacman |
| CMake | 4.4.4 | pacman |
| GoogleTest | 1.18.0 | pacman `gtest` |
| Python | 3.14.8 | pacman; project venv `.venv/` |
| numpy / matplotlib / Pillow | 2.5.5 / 3.11.2 / 13.0.0 | venv |
| pydot | 4.0.1 | venv; gem5 runs get the venv's packages through PYTHONPATH (`model/gem5_ext/Makefile`) to write the system diagram (`m5out/config.dot.{pdf,svg}`) |
| Graphviz | 16.1.0 | pacman (renders the gem5 system diagram) |
| SCons | 4.11.1 | venv |
| gem5 | v26.0.0.0, commit `fed0e07e930fecf1e73dce94dd44e69a5bf70c46`, `build/RISCV/gem5.opt` | source, `~/.local/opt/gem5-v26.0.0.0` |
| protobuf / hdf5 (gem5 deps) | 36.1 / 2.2.0 | pacman |

### Controller (RV32I / RV32IM)
| Tool | Version / commit | Source / location |
|---|---|---|
| riscv64-elf-gcc | 16.2.0 (multilibs `rv32i/ilp32`, `rv32im/ilp32`) | pacman |
| riscv64-elf-binutils / newlib / gdb | 2.47 / 4.6.0.20260123 / 18.1 | pacman |
| Spike | 1.1.1-dev, commit `129eaa195093de986dda812ba283f923f6883062` | source, `~/.local/opt/spike-129eaa19` |
| dtc | 1.8.1 | pacman |
| riscv-arch-test | commit `5207ef91c903d0cf9b3f51661e64ca2463fd74df` | git, `~/.local/opt/riscv-arch-test` |
| RISCOF | 1.25.3 | venv |

### RTL, DV, formal
| Tool | Version | Source / location |
|---|---|---|
| **xsim (Vivado simulator)** | **2025.2** | AMD, `~/2025.2/Vivado` |
| Verilator | 5.052 | pacman (`/usr/bin`) |
| Verible | v0.0-4318-g18044dc8 | GitHub release, `~/.local/opt/verible-v0.0-4318` |
| OSS CAD Suite | 2026-12-16 | YosysHQ release, `~/.local/opt/oss-cad-suite-20261216` |
| ├ Yosys | 0.72+19 (`d7ebcc3a7`) | |
| ├ SymbiYosys | v0.71-7-gb21f778 | |
| ├ eqy, Boolector, Yices, Z3 | bundled | |
| ├ Bitwuzla | 0.9.1 | |
| └ slang / yosys-slang plugin | 12.1.0+42710c788 | |
| GTKWave | 3.3.128 | pacman (Surfer is also in OSS CAD Suite) |

### Physical design
| Tool | Version | Source / location |
|---|---|---|
| OpenROAD-flow-scripts (OpenROAD, OpenSTA, Yosys) | Docker `openroad/orfs:26Q4-786-geeab674a2` | Docker Hub, **not yet pulled** |
| Magic | 8.3.715 | AUR `magic` |
| Netgen (LVS) | 1.5.336 | AUR `netgen-lvs` (not `netgen`, which is a mesh generator) |
| KLayout | 0.30.12 | pacman, **not yet installed** (mirror 404) |
| PDK | to be decided (SKY130 / GF180MCU / IHP SG13G2 / ASAP7) | `ciel` 3.3.0 in venv |

## Consequences
- **Good:** no license dependency, a fully reproducible open flow apart from xsim, and an install that is pinned and recorded.
- **xsim risks:** it is slower than commercial simulators; its concurrent-SVA and constraint-solver completeness is unverified (the capability suite answers this); it is proprietary, so its binaries, generated libraries and reports are not committed; and Vivado is not officially supported on Arch, though it works here.
- **Formal:** open SymbiYosys covers a subset of SVA. Full SVA formal needs commercial tools (Jasper, VC Formal, Questa Formal, or YosysHQ Tabby CAD), which are out of scope unless university access appears.
- **PD:** OpenROAD runs from Docker, so the `docker` group (root-equivalent) is required.
- **Venv:** RISCOF pins PyYAML 5.2. `pip check` is clean, but if a later tool needs a newer PyYAML, give RISCOF its own venv.

## Verification of the install (2026-12-16)
- gem5: a minimal SE simulation ran (`simulate() limit reached tick 1000`).
- Toolchain and Spike: a bare-metal multiply test was built for rv32i and rv32im.
  - rv32i calls `__mulsi3`/`__muldi3`; rv32im emits hardware `mul`/`mulh`.
  - Both pass on Spike, and known-bad variants report `*** FAILED *** (tohost = 2)`.
  - The rv32im binary does not complete on an rv32i-only Spike.
- Magic and Netgen start in batch mode. The yosys-slang plugin loads.
- **Not yet verified:** Docker/ORFS (needs re-login and pull) and KLayout (not installed). xsim UVM/SVA/coverage: see the next section.

## xsim capability suite results (2026-12-17)
Decision 5 is carried out by `dv/capability/` (`make dv-capability`): one probe per feature area, each with a pass variant and known-failing variants that must fail in one exact way. Result on Vivado Simulator v2025.2: 85 probes as expected, 19 known gaps that behave as documented, 0 not as expected. `dv/capability/RESULTS.md` holds the verdicts, the exact commands, and the banned and restricted constructs with their evidence; DV code follows that list.

Consequences for every DV flow:
- **Exit status carries no verdict.** xsim exits 0 after `$error`, `$fatal`, failed immediate and concurrent assertions, illegal coverage bins, UVM_ERROR and UVM_FATAL; xelab can print `ERROR:` and exit 0. Runners decide from the logs: no `Error`/`ERROR`/`Fatal` lines, both UVM error counts present and 0, a required end-of-test sentinel, a timeout on every tool call, and any unreviewed xvlog/xelab `WARNING` treated as a failure (unsupported features show up only as warnings).
- **Banned constructs** (silently wrong or rejected): `cover property` (ignored; use assertion pass actions or covergroups), `until` family, `nexttime`, `always [m:n]`, `s_eventually`/`strong`, `accept_on`/`reject_on` family, `eventually [m:n]`, `b[*1:$]`/`b[+]`, deferred assertions (`assert #0`, `assert final`), `default disable iff`, `.triggered`, `@(sequence)`, `unique {}`, UVM HDL backdoor (`uvm_hdl_*`) and regex `uvm_config_db` paths (the precompiled UVM is built with `UVM_NO_DPI`).
- **DPI-C flow:** build the C++ model with the host compiler (`g++ -std=c++17 -fPIC -shared -I$XILINX_VIVADO/data/xsim/include`) and load it with `xelab -sv_root <dir> -sv_lib <lib>`. The documented `xsc` flow fails to link on this host (its bundled binutils 2.37 cannot read the host `libmvec.so.1`).
- **Code coverage:** statement coverage counts lines, and `&&`/`||` terms are not condition-covered, so sign-off uses branch, condition, toggle and functional coverage, never statement coverage alone.
- **Lint:** `.rules.verible_lint` allows ALL_CAPS localparams (Verible's default allows only CamelCase), matching the UPPER_SNAKE_CASE parameter convention.

## Open items
1. Pull the ORFS image after re-login. Install KLayout once the mirror serves it.
2. xsim capability suite: done 2026-12-17 (section above).
3. `make format` scope: per-directory (`make format DIR=...`) or owner-only?
4. GPU kernel assembler: language and owner (proposed: C++ in `model/`, owned by `model-engineer`).
5. PDK choice (tapeout or GDS-only?). Decide before PD.
