# TinySIMT roadmap and progress

Status keys: ✅ done · 🔶 in progress · ⬜ not started. Updated as work lands. 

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
- ✅ Cycle-approximate timing model (ISS timing mode); P-007..P-012; ADR 0002 fully accepted (D5–D10)

## Phase 3: Software and reference models
- ✅ Fixed-point + float reference renderers (`model/reference/`); candidate hashes in `model/reference/candidates/`, independently reproduced
- ✅ GPU ISS + timing mode (`model/iss/`), 88 tests
- ✅ GPU ray-marcher kernel (`kernels/raymarch/`); `make kernel-check` (exits 2 until owner installs goldens)
- ✅ Controller software: startup, linker script, driver, CPU ray marcher (RV32I and RV32IM, run on Spike)
- ✅ Cross-check: reference, CPU (rv32i+rv32im) and GPU kernel on ISS all give 32: cde3acaa…, 128: 838cc3e7… (bit-exact)

## Handoff to phase 4 (verification)
- ✅ Block specs (uncommitted review pending → committed): docs/spec/blocks/ tsb, simt_ctrl, gpu_regs_blk
- ✅ `docs/architecture_overview.md`: overview of every architecture decision
- ✅ `docs/verification_plan.md` skeleton (structure only)

## Phases 4–7 (later)
Verification setup (xsim capability suite, verification plan, UVM env) → RTL + DV block by block → system results (CPU vs GPU; timing from RTL where the configuration is built, calibrated gem5 otherwise, ADR 0003) → physical design.

## gem5 track (alongside phase 4; model-engineer lane; ADR 0003)
Runs in parallel with verification.
- ✅ ADR 0003 accepted (2026-12-17), with the draft defaults for Q1–Q5
- ⬜ Controller core block spec (gives the MinorCPU parameters, ADR 0003 Q2)
- ⬜ ADR 0002 wording updated: line 28 (A7 "gem5 stage") and line 36 (modelling plan step 2) point to ADR 0003
- ✅ G1 Smoke test (`make gem5-smoke`, after `make -C model/gem5_ext gem5`): RV32 bare-metal boot (profile RVI20U32), Zicntr (instret delta exact), `EXTRAS` build into `model/gem5_ext/build/`, MMIO device at GPU_BASE; MinorCPU and TimingSimpleCPU; known-failing variant fails as intended
  - Carried to G3 and done there: `tohost` monitor (MM-SIM-2/3); MM-ACC-1 responder, tested
- ✅ G2 ISS refactor: RAM backend (`RamBackend`) and externally timed mode (`Gpu::set_external`); 8 new tests; `make model-test` and `make kernel-check` pass; timing-mode cycles identical before and after
- ✅ G3 GPU model (`TinySimtGpu`, ISS execution, TIMING.md issue logic, RAM traffic as gem5 requests), MinorCPU controller, one shared bus and RAM, `tohost` monitor, MM-ACC-1 responder; `make gem5-check`: controller GPU and CPU-only images (RV32I, RV32IM, RM_DV) give the golden framebuffer; bus-rules test with a known-failing variant
  - Device space (everything outside RAM) is uncacheable and strictly ordered for the controller (gem5 PMA checker); without it MinorCPU forwarded a store to a later load of the same unmapped address
- ✅ G4 Cross-check (`make -C model/gem5_ext crosscheck OUT=...`): gem5 direct mode vs ISS timing mode, RM_DV 143,130 vs 143,119 (+0.008%), RM_BENCH 1,832,748 vs 1,832,737 (+0.0006%), all framebuffers golden; `model/results/gem5_crosscheck_2026-12-17/` (git c73d161, clean)
- ⬜ G5 Re-validate ADR 0002 on gem5, predictions first: A7 → A5 → A4 → A6 (uncalibrated)
- ⬜ G6 Calibration against RTL (CAL-1..CAL-10; needs phase 5 RTL); calibrated model version tagged
- ⬜ G7 Phase 6 CPU-vs-GPU timing (RV32I, RV32IM, GPU) from calibrated gem5, for configurations not built in RTL (RTL-built configurations are measured on RTL, ADR 0003 section 4a)

## Resume notes
- Phases 0–3 complete (2026-12-17). Next: owner installs goldens, then phase 4 starts with the xsim capability suite (ADR 0001) and the first DV targets in `docs/spec/blocks/`.
If a session pauses: continue from the first ⬜/🔶 item above. All work is on branch `setup/subagents`.
