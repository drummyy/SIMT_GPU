# TinySIMT roadmap and progress

Status keys: ✅ done · 🔶 in progress · ⬜ not started. Updated as work lands. Overnight run (2026-12-17): the owner delegated every spec and architecture decision through phase 3 ("go with recommended"). Each such decision is recorded as Claude's in the relevant spec, ADR or predictions-log entry.

## Phase 0: Project setup
- ✅ CLAUDE.md rules and decisions; 7 lane agents plus the lane-guard hook
- ✅ Toolchain (ADR 0001)
- ✅ Top-level Makefile
- ⬜ (owner) KLayout install, OpenROAD Docker image pull

## Phase 1: Application specs
- ✅ `docs/spec/fixed_point.md`
- ✅ `docs/spec/raymarch_app.md`

## Phase 2: Architecture
- ✅ ADR 0002 baseline; analytic model; P-001..P-006
- ✅ Accepted: 32-thread warps, reconvergence stack, 8x4 tiles, no hardware compaction
- ✅ GPU ISA spec (`docs/spec/gpu_isa.md`); encodings verified against riscv64-elf-as
- ✅ Memory map, register map, launch protocol specs
- ⬜ Cycle-approximate timing model; predictions; remaining ADR 0002 items (lanes, warps/core, cores, sqrt/rsqrt units, memory, framebuffer)

## Phase 3: Software and reference models
- ✅ Fixed-point + float reference renderers (`model/reference/`); candidate hashes in `model/reference/candidates/`, independently reproduced
- 🔶 GPU ISS + timing mode (`model/iss/`)
- 🔶 GPU ray-marcher kernel (`kernels/raymarch/`); `make kernel-check`
- 🔶 Controller software: startup, linker script, driver, CPU ray marcher (RV32I and RV32IM, run on Spike)
- ⬜ Cross-check: reference vs ISS kernel vs CPU (Spike) images, bit-exact

## Handoff to phase 4 (verification, owner-led)
- ⬜ Block specs with ports and interfaces for the first DV targets
- ⬜ `docs/architecture_overview.md`: overview of every architecture decision, for the owner
- ⬜ `docs/verification_plan.md` skeleton (structure only; the owner fills in checks and coverage)

## Phases 4–7 (later)
Verification setup (xsim capability suite, verification plan, UVM env) → RTL + DV block by block → system results (CPU vs GPU) → physical design.

## Resume notes
If a session pauses: continue from the first ⬜/🔶 item above. All work is on branch `setup/subagents`.
