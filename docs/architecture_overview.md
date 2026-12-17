# TinySIMT architecture overview

Written 2026-12-17 for the owner, at the hand-off to phase 4 (verification). This is a summary. The **specs in `docs/spec/` and the ADRs are normative**; if this file disagrees with them, they win.

Who decided: items marked **(owner)** are your own choices. Items marked **(delegated)** were decided by Claude overnight under your instruction "make any decisions needed about the specs through phase 3, go with recommended". Please review those; changing any of them is a normal spec/ADR edit.

## 1. The system in one picture

```
            +---------------------- one clock domain ----------------------+
            |                                                               |
  RV32I(M) controller ──TSB──┐                                              |
  (Zicsr + Zicntr)           │        +-----------+    256 KiB RAM          |
                             ├──arb───┤  shared   │    0x8000_0000          |
  GPU register block ──TSB───┤        │  SRAM     │    code / FB / args     |
  0x2000_0000                │        +-----------+                         |
                             │                                              |
  IMEM 16 KiB ──TSB──────────┘  (controller writes the kernel; GPU fetches) |
  0x4000_0000                                                               |
                                                                            |
  GPU: NUM_CORES x [ 4 warps x 32 threads, 8 lanes, reconvergence stack,   |
                     iterative sqrt/rsqrt unit, LSU with store coalescing ] |
            +---------------------------------------------------------------+
```

- The controller loads the kernel into IMEM, writes the arguments into RAM, programs the launch registers and sets START, then polls STATUS until DONE (`launch_protocol.md`, LP-STEP-1..9).
- The GPU and the controller share the RAM and the framebuffer, so the CPU-vs-GPU comparison uses the same memory system (CLAUDE.md fairness rules).

## 2. Numbers: Q16.16 fixed point (`fixed_point.md`)
| Decision | Choice | Why |
|---|---|---|
| Format | Q16.16, two's complement **(owner)** | Range ±32768, resolution 2^-16; enough for a small scene |
| Overflow | Wraps, never saturates **(owner)** | Matches plain integer hardware; the spec proves the ray marcher never wraps (RM-BND-1) |
| Rounding | Floor for mul, shifts and conversions; toward zero for div **(owner)** | Floor is an arithmetic shift in hardware; division (spec only) follows RISC-V |
| sqrt / rsqrt | Exact floor results; defined results for 0 and negative inputs (delegated, you agreed) | Bit-exact across three implementations; no approximation tables |
| Evaluation order | Every operation rounds and wraps separately; no fused or reordered forms (FX-EXPR) | So three independent implementations produce identical bits |

## 3. The application (`raymarch_app.md`)
- Signed-distance-field scene (plane, sphere, box), up to 64 march steps, gray = 255 − 4·step on a hit (delegated, "all recommended").
- Image sizes: RM_DV 32×32 (for DV) and RM_BENCH 128×128 (for performance).
- Thread mapping: **8×4 pixel tiles** (RM-MAP-1), so the 32 threads of a warp are neighbouring pixels and diverge less (the analytic model measured 1.12x over row order).
- Two folds of exact operations are allowed (RM-ROLE-5); the GPU kernel and both CPU builds apply both, and the reference applies neither.

**Status:** the reference renderer, the CPU ray marcher (rv32i and rv32im on Spike) and the GPU kernel (on the ISS) were each written from the spec without reading the others. They produce **bit-identical images** for both sizes:
- 32×32: `cde3acaa…dafb`
- 128×128: `838cc3e7…402a`

## 4. GPU architecture (ADR 0002)
| # | Item | Decision | Evidence |
|---|---|---|---|
| A1 | Warp width | **32 threads (owner)** | Costs some SIMD efficiency (81% vs 90.5% at width 8); your choice, made knowing that |
| A3 | Divergence | **Immediate post-dominator reconvergence stack** + 8×4 tiles; **no hardware compaction** | Ideal compaction ≤ 1.18x over the best software option, below the 1.3x bar set before measuring |
| A2 | Lanes per core | **8** (a warp instruction issues over 4 cycles) (delegated) | Speed is linear in total lanes; at 8 lanes every latency is hidden; smaller area |
| A4 | Warps per core | **4** (delegated) | 2 would do in the model, but the latencies are placeholders; 4 is margin. Register file 16 KiB per core |
| A5 | Cores | **Parameter; TAPEOUT_SMALL = 1, PERF = 4** (delegated) | 2 cores 2.00x, 4 cores 3.98x |
| A6 | Arithmetic units | FXMUL on each lane's multiplier; **one iterative sqrt/rsqrt unit per core**, ≤ 24 cycles (delegated) | Pipelined sqrt gained nothing at 8 lanes |
| A7 | Memory | Shared on-chip SRAM, one arbiter, no GPU caches, 16-byte store bursts (delegated) | Memory port busy 0.3% of the time |
| A8 | Framebuffer | On-chip RAM (delegated) | Simplest; revisit only if tapeout area requires |

**Timing-model caveat:** fetch, decode and register-file ports are free in the model, and its latencies are placeholders (`model/iss/TIMING.md`). It ranks *how much* each item matters, not absolute speed. One rule follows for the RTL: **ALU latency ≤ 4 cycles**, or the 8-lane conclusion no longer holds.

**Prediction record:** 12 predictions were logged before measuring (`docs/predictions_log.md`). The analytic ones mostly missed; on the timing side P-008 and P-011 missed (lanes scaled linearly; the sqrt style didn't matter). The misses are kept, not edited.

## 5. ISA (`gpu_isa.md`)
- An **RV32I subset + MUL**, plus custom instructions on opcode CUSTOM_0:
  - SSY and JOIN (reconvergence), EXIT;
  - FXMUL, FXSQRT, FXRSQRT, MIN, MAX;
  - SREG (TID, LANE, WARP, NTHREADS, ARGPTR).
- Assembled with the stock GNU assembler through `.insn` macros (`kernels/include/tinysimt.inc`). No custom toolchain.
- **Loops use the "break rule":** a branch whose target is the SYNC pc on top of the stack parks the lane instead of pushing a new entry. The ray-marcher loop therefore uses one stack entry.
- Nine fault codes (illegal instruction, misaligned, stack overflow/underflow, non-uniform JALR, …). Each is reported through ERR_CODE/ERR_PC/ERR_WARP.

## 6. Interfaces you will verify first (`docs/spec/blocks/`)
| Block | What it is | Why it's a good first DV target |
|---|---|---|
| `tsb` | Simple valid/ready request + fixed-order response bus, one outstanding request | Protocol checker (SVA), reusable by every later block |
| `simt_ctrl` | The reconvergence-stack unit: one request per cycle, response 1 cycle later | Rich control logic, an exact reference (ISA-CF), good for constrained random + scoreboard + formal |
| `gpu_regs_blk` | Register block and launch/status state machine | Classic register/CSR verification; BAD_LAUNCH, CYCLES counting, first-fault capture |

Each block spec defines ports, widths (as `tinysimt_pkg` expressions), reset values, cycle-level protocol, internal signals DV may observe, and numbered rules. The DV properties are listed in each spec, but the checks themselves are yours to write.

## 7. Tooling and flow decisions (ADR 0001; owner)
- **Simulation and coverage:** xsim 2025.2 for UVM and coverage. Verilator 5.052 for lint and smoke tests. Verible for format and lint.
- **Formal:** SymbiYosys.
- **Models and software:** gem5 is installed; the cycle model actually used is the ISS's timing mode. Spike for the controller software.
- **Physical design:** OpenROAD, Magic and Netgen.
- **Independence:** RTL, DV, kernel, reference and controller software are each written by separate agents from the spec only. A hook enforces which files each one may read and write. Goldens are installed only by you.

## 8. What is still open
- **gpu_regs_blk:** cross-core abort after a fault when NUM_CORES > 1 (to settle with the SoC spec), and whether FAULT_DRAIN_MAX = 1024 is enough.
- **simt_ctrl:** mapping a warp slot to its global warp id (warp scheduler spec).
- **tsb:** RAM and IMEM latency (to settle with the memory and SoC block specs).
- **Block specs not yet written:** lanes and FX units, warp scheduler, LSU, register file, IMEM, interconnect, SoC top, controller core.
- **PDK** choice and a real area estimate for TAPEOUT_SMALL.
