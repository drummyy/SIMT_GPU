# TinySIMT launch protocol

Status: Decided by the main session under the owner's delegation of 2026-12-17
("You can make any decisions needed about the specs from now through phase 3 as
needed, just go with recommended"). The owner did not decide these items
personally. First version, 2026-12-17. Revision of 2026-12-17 (same delegation):
open items resolved (cycle measurement, CPU timed region, ray-marcher kernel
location, single clock domain, access during a launch). Revision of 2026-12-17
(same delegation): controller must implement Zicsr/Zicntr; "immediately
before/after" defined; skipped IMEM load reported as 0; ERROR may come from the
DONE-observing read.

How the controller runs a GPU kernel, what ordering the SoC guarantees, how warps
are dispatched, how GPU time is measured, and the ray-marcher launch. Related
specs: `gpu_isa.md` (ISA-*), `memory_map.md` (MM-*), `gpu_regs.md` (REG-*),
`raymarch_app.md` (RM-*).

## 1. Controller sequence

| ID | Step |
|---|---|
| LP-STEP-1 | Wait until STATUS.BUSY = 0. |
| LP-STEP-2 | Write the kernel into IMEM with aligned word stores (MM-IMEM-3; BUSY = 0 by LP-STEP-1). This step may be skipped if IMEM already holds this kernel. |
| LP-STEP-3 | Write the kernel argument block into RAM. |
| LP-STEP-4 | Write KERNEL_PC, NUM_THREADS and ARG_PTR (REG-LAUNCH-1). |
| LP-STEP-5 | Execute FENCE. |
| LP-STEP-6 | Write CTRL with bit 0 (START) = 1 (REG-CTRL-1). |
| LP-STEP-7 | Poll STATUS until DONE = 1. |
| LP-STEP-8 | If STATUS.ERROR = 1, read ERR_CODE, ERR_PC and ERR_WARP. ERROR may be taken from the same STATUS read that observed DONE = 1: ERROR is set together with DONE (REG-STATUS-1, REG-STATUS-3), so that read already holds the final ERROR value. RAM results of a faulted launch are undefined (ISA-FAULT-4). |
| LP-STEP-9 | Only then read the results from RAM. |

## 2. Ordering guarantees the SoC must provide

| ID | Rule |
|---|---|
| LP-ORD-1 | The controller's accesses take effect in program order, across RAM, IMEM and the GPU registers. The FENCE of LP-STEP-5 is required in software anyway, for portability to controller cores with write buffers. |
| LP-ORD-2 | Every GPU store of a launch is visible to the controller before the controller can read STATUS.DONE = 1 for that launch. |
| LP-ORD-3 | Every controller write (RAM, IMEM, GPU registers) performed before the START write is visible to the GPU for the whole launch. |
| LP-ORD-4 | During a launch the controller may access RAM, but not the framebuffer or argument block of the running launch (MM-RAM-6). It may rewrite KERNEL_PC, NUM_THREADS and ARG_PTR for the next launch without affecting the running one (REG-LAUNCH-4); IMEM writes are ignored while BUSY (MM-IMEM-3). |

## 3. Dispatch

| ID | Rule |
|---|---|
| LP-DISP-1 | Warps 0 .. NUM_THREADS/32 - 1 may run in any order, on any core, and interleaved in any way. |
| LP-DISP-2 | The results of a correct kernel do not depend on that order. A correct kernel does not communicate between warps (ISA-MEM-7) and cannot observe which core runs it (ISA-CUST-9). |
| LP-DISP-3 | The ISS and the RTL may dispatch in different orders. For a correct kernel their results (the RAM contents the kernel writes) must match; for a faulted launch only ISA-FAULT-4 applies. |

## 4. Timing (CLAUDE.md fairness rules)

| ID | Rule |
|---|---|
| LP-TIME-0 | **Cycle counter.** The controller core must implement Zicsr and Zicntr (including the `cycle` and `instret` counters, with `cycleh` and `instreth` on RV32). Controller cycles are read from `cycle` (`rdcycle` / `rdcycleh`) with the HI-LO-HI rule: read `cycleh`, then `cycle`, then `cycleh` again, and repeat if the two `cycleh` values differ. Only if the controller core does not implement the counter does the testbench supply an equivalent count of the same clock (REG-CLK-1); every result records which source was used. An interval is reported as cycle(read after) - cycle(read before), with no correction for the cost of the reads. |
| LP-TIME-5 | The software base ISA stays rv32i / rv32im (CLAUDE.md). Spike treats the counters as a separate extension, so Spike must be run with `_zicntr` in `--isa` (for example `rv32i_zicntr`, `rv32im_zicntr`). |
| LP-TIME-6 | "Immediately before" a point means that no instruction lies between the completion of the before-read sequence (LP-TIME-0) and that point. "Immediately after" a load means that only the polling loop's own exit control flow (the conditional branch on the observed DONE bit) lies between that load and the start of the after-read sequence. For other end points ("immediately after the last store") nothing lies between the store and the after-read sequence. |
| LP-TIME-1 | **GPU time** = cycle(read after) - cycle(read before), where the "before" read is made immediately before the first store of LP-STEP-3 and the "after" read immediately after the load in LP-STEP-7 that observes DONE = 1 (LP-TIME-6). It therefore includes argument setup, register programming, the FENCE, the launch and the polling overhead. |
| LP-TIME-2 | The IMEM load time (LP-STEP-2, a before read immediately before the first IMEM store and an after read immediately after the last) is reported separately, and also as part of a second figure, "GPU time including kernel load" (before read immediately before LP-STEP-2, after read as in LP-TIME-1). If LP-STEP-2 is skipped, the IMEM load time is reported as 0. |
| LP-TIME-3 | CYCLES_LO/HI (REG-CYC-1) is a secondary, GPU-internal figure, used for model/RTL correlation. It is not the GPU time of a CPU-vs-GPU comparison. |
| LP-TIME-4 | **CPU-only ray marcher time** = cycle(read after) - cycle(read before), where the "before" read is made immediately before the computation of the first pixel and the "after" read immediately after the last framebuffer store. Nothing else is inside the timed region. RV32I and RV32IM builds are timed and reported separately. |

## 5. Ray-marcher launch

| ID | Rule |
|---|---|
| LP-RM-1 | NUM_THREADS = W * W (1024 for RM_DV, 16384 for RM_BENCH; RM-IMG-2). Both are multiples of 32. |
| LP-RM-2 | The argument block is at ARG_BASE = 0x8003_0000 (MM-SW-3) and ARG_PTR = ARG_BASE. It holds three 32-bit words, in order: word 0 (ARG_BASE + 0x0) = FB_BASE (0x8002_0000, MM-SW-2); word 1 (ARG_BASE + 0x4) = W; word 2 (ARG_BASE + 0x8) = log2W. |
| LP-RM-3 | The kernel maps thread ids to pixels by RM-MAP-1 (8x4 tiles, ADR 0002 D3) and writes the framebuffer of RM-FB-1/RM-FB-2 at FB_BASE. |
| LP-RM-4 | The CPU-only ray marcher writes the same framebuffer (same layout, RM-FB-1/2) at the same FB_BASE. |
| LP-RM-5 | The ray-marcher kernel is linked at IMEM_BASE = 0x4000_0000, loaded at IMEM offset 0, and launched with KERNEL_PC = 0x4000_0000: its first instruction is its entry point (MM-SW-5). |

## 6. Open items

None.
