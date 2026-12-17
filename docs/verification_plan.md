# TinySIMT verification plan

Status: **skeleton** (structure only, 2026-12-17). The owner writes the checks, coverage and tests. Claude set up the layout and the list of features to cover, but wrote no checks, so the DV learning stays with the owner (CLAUDE.md).

## How to use this file
- One row per **feature**: a behavior named by a spec rule ID. Every row must have:
  - **Check:** how a failure is detected (SVA property in `dv/sva/`, scoreboard compare, formal proof, end-of-test check);
  - **Coverage:** the covergroup/coverpoint/cover property that proves the feature was exercised;
  - **Test:** the test(s) that exercise it;
  - **Status:** ⬜ planned · 🔶 written, failing (expected, before RTL) · ✅ passing · ❌ bug open (`docs/bug_log.md` ID).
- Work only from `docs/spec/` (rule 1). If a rule can't be checked as written, that's a spec gap: report it, don't guess.
- Tests are written and fail before the RTL exists (rule 2). Checks are never weakened to pass (rule 3).
- A feature is closed when its check exists, has been shown to fail on a deliberate bug (mutation or negative test), its coverage reaches its goal, and the test passes in the seeded regression.

## Test levels
| Level | Tool | Scope |
|---|---|---|
| Block (unit) | xsim UVM, plus SVA binds | tsb checker, simt_ctrl, gpu_regs_blk, then the remaining blocks |
| Formal | SymbiYosys (sby) | small properties of the control blocks (e.g. simt_ctrl stack, TSB handshake) |
| System | xsim UVM | GPU + controller + memory; small kernels; RM_DV image (32×32) |
| Application | ISS / Spike / RTL | `make kernel-check`; bit-exact hash compare against owner-installed goldens |

## Reference models (DPI-C only)
| Model | Source of truth | Planned use |
|---|---|---|
| Fixed-point ops | `docs/spec/fixed_point.md` | expected values for FXMUL/FXSQRT/FXRSQRT/MIN/MAX |
| GPU ISS | `model/iss/` (spec-derived) | instruction-level scoreboard for system tests |
| Reconvergence stack | `docs/spec/gpu_isa.md` ISA-CF | simt_ctrl scoreboard (owner decides: DPI from ISS, or an SV model) |

## Feature table

### TSB (`docs/spec/blocks/tsb.md`)
| ID | Feature (spec rules) | Check | Coverage | Test | Status |
|---|---|---|---|---|---|
| TSB-F1 | Request handshake and stability (TSB-HS-*) | | | | ⬜ |
| TSB-F2 | Exactly one response per request (TSB-RSP-*) | | | | ⬜ |
| TSB-F3 | At most one outstanding request (TSB-OUT-*) | | | | ⬜ |
| TSB-F4 | Ordering and write visibility (TSB-ORD-*) | | | | ⬜ |
| TSB-F5 | Byte lanes and enables (TSB-DATA-*) | | | | ⬜ |
| TSB-F6 | Reset behavior (TSB-RST-*) | | | | ⬜ |

### simt_ctrl (`docs/spec/blocks/simt_ctrl.md`)
| ID | Feature (spec rules) | Check | Coverage | Test | Status |
|---|---|---|---|---|---|
| SC-F1 | Handshake and fixed latency 1 (SC-HS-*, SC-RSP-*) | | | | ⬜ |
| SC-F2 | Per-warp ordering, back-to-back same warp (SC-ORD-*) | | | | ⬜ |
| SC-F3 | WARP_INIT, SEQ, JUMP (SC-OP-*) | | | | ⬜ |
| SC-F4 | SSY push (SC-OP-*, ISA-CF) | | | | ⬜ |
| SC-F5 | BRANCH: uniform taken / not taken, divergence, break rule (SC-OP-*, ISA-CF) | | | | ⬜ |
| SC-F6 | JOIN: DIV and SYNC pops (SC-OP-*, ISA-CF) | | | | ⬜ |
| SC-F7 | EXIT: normal, stack not empty (SC-OP-*, ISA-FAULT) | | | | ⬜ |
| SC-F8 | Overflow, underflow, reserved op faults (SC-FLT-*) | | | | ⬜ |
| SC-F9 | Active mask never 0 unless exit/fault (SC-DV-*, ISA-CF-11) | | | | ⬜ |
| SC-F10 | Reset (SC-RST-*) | | | | ⬜ |

### gpu_regs_blk (`docs/spec/blocks/gpu_regs_blk.md`)
| ID | Feature (spec rules) | Check | Coverage | Test | Status |
|---|---|---|---|---|---|
| GR-F1 | Bus slave behavior, latency 1 (GR-BUS-*) | | | | ⬜ |
| GR-F2 | Read-only identity registers: ID, VERSION, CONFIG, IMEM_SIZE (GR-REG-*, REG-IMEM-1) | | | | ⬜ |
| GR-F3 | Unlisted offsets and non-word accesses (REG-ACC-*) | | | | ⬜ |
| GR-F4 | START latching and launch_o pulse (GR-START-*) | | | | ⬜ |
| GR-F5 | BAD_LAUNCH validation (GR-VAL-*, REG-LAUNCH-2) | | | | ⬜ |
| GR-F6 | BUSY / DONE / ERROR life cycle (GR-RUN-*) | | | | ⬜ |
| GR-F7 | First-fault recording, ERR_* visibility (GR-ERR-*) | | | | ⬜ |
| GR-F8 | CYCLES counting (GR-CYC-*, REG-CYC-1) | | | | ⬜ |
| GR-F9 | Core-side protocol assumptions (GR-DV-*) | | | | ⬜ |
| GR-F10 | Reset (GR-RST-*) | | | | ⬜ |

### Later blocks
Lanes and functional units (FX ops), warp scheduler, LSU, register file, IMEM, interconnect, SoC top, controller core: rows are added when their block specs exist (after ADR 0002 is complete).

### System and application
| ID | Feature | Check | Coverage | Test | Status |
|---|---|---|---|---|---|
| SYS-F1 | Launch protocol end-to-end (LP-STEP-*) | | | | ⬜ |
| SYS-F2 | Every fault code reachable and reported (ISA-FAULT-*) | | | | ⬜ |
| SYS-F3 | RM_DV image bit-exact vs golden (RM-HASH-*) | | | | ⬜ |
| SYS-F4 | Dispatch-order independence (LP-DISP) | | | | ⬜ |

## Coverage goals
To be set by the owner (functional coverage target, code coverage target, and waivers policy).

## Regression
To be defined with `make dv-unit`, `make dv-system` and `make regress` (seeds, run counts, pass criteria).
