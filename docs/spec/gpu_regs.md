# TinySIMT GPU control registers

Status: Decided by the main session under the owner's delegation of 2026-12-17
("You can make any decisions needed about the specs from now through phase 3 as
needed, just go with recommended"). The owner did not decide these items
personally. First version, 2026-12-17. Revision of 2026-12-17 (same delegation):
open items resolved (ERR_* cleared by START, launch values latched at START,
single clock domain and CYCLES behavior, BAD_LAUNCH visibility, unlisted
offsets); bus protocol and ports deferred to the register/launch block spec.
Revision of 2026-12-17 (same delegation): added the RO register IMEM_SIZE at
0x00C (VERSION unchanged, nothing released). Revision of 2026-12-17, decided by
the main session under the owner's delegation of 2026-12-17: section 5 now points
to the block specs `blocks/gpu_regs_blk.md` and `blocks/tsb.md`. Revision of
2026-12-17 (same delegation): informative note on REG-ACC-1 (TSB-DATA-5).

Programmer-visible register map of the GPU, at GPU_BASE = 0x2000_0000
(`memory_map.md`, MM-REG-1). Only the controller accesses these registers. This is
an architectural (software-visible) spec; the bus interface and ports of the
register block belong in its block spec (section 5).

## 1. Access rules

| ID | Rule |
|---|---|
| REG-ACC-1 | Registers are accessed with 4-aligned 32-bit word accesses at GPU_BASE + offset. Any other access (byte, halfword, or a misaligned word) is ignored on write and reads as 0x00000000. (Informative: the controller traps misaligned accesses and never issues them, `blocks/tsb.md` TSB-DATA-5, so it does not produce a misaligned word access. The register behavior above stays as specified.) |
| REG-ACC-2 | Access types: **RO** = read-only, a write has no effect; **WO** = write-only, a read returns 0x00000000; **RW** = a read returns the last value written (or the reset value if none). |
| REG-ACC-3 | Reset value of every register is 0x00000000 unless the table states otherwise. |
| REG-ACC-4 | An offset inside the 4 KiB window that is not listed in section 2 (0x024..0x02C, 0x03C, 0x048..0xFFC) reads as 0x00000000; a write to it is ignored. |

## 2. Register table

| Offset | Name | Access | Reset | Fields |
|---|---|---|---|---|
| 0x000 | ID | RO | 0x54534D54 | constant 0x54534D54 (ASCII "TSMT", most significant byte first) |
| 0x004 | VERSION | RO | 0x00010000 | constant 0x00010000 |
| 0x008 | CONFIG | RO | see fields | [7:0] NUM_CORES, [15:8] WARPS_PER_CORE, [23:16] LANES, [31:24] WARP_SIZE (= 32). Values are the `tinysimt_pkg` parameters of the build. |
| 0x00C | IMEM_SIZE | RO | see fields | IMEM size in bytes = the `tinysimt_pkg` parameter IMEM_SIZE (`memory_map.md` MM-IMEM-5; default 0x00004000) (REG-IMEM-1) |
| 0x010 | CTRL | WO | 0 | bit 0 START (REG-CTRL-1). Bits [31:1] ignored. |
| 0x014 | STATUS | RO | 0 | bit 0 BUSY, bit 1 DONE, bit 2 ERROR (REG-STATUS-*). Bits [31:3] read 0. |
| 0x018 | ERR_CODE | RO | 0 | fault code (`gpu_isa.md` ISA-FAULT-1) of the most recent launch, 0 if it did not fault |
| 0x01C | ERR_PC | RO | 0 | ERR_PC of the most recent launch (ISA-FAULT-3), 0 if it did not fault |
| 0x020 | ERR_WARP | RO | 0 | global warp id of the faulting warp of the most recent launch, 0 if it did not fault |
| 0x030 | KERNEL_PC | RW | 0 | entry PC of every warp (ISA-EXEC-5) |
| 0x034 | NUM_THREADS | RW | 0 | thread count of the launch (ISA-EXEC-1) |
| 0x038 | ARG_PTR | RW | 0 | value returned by SREG ARGPTR (ISA-CUST-8) |
| 0x040 | CYCLES_LO | RO | 0 | bits [31:0] of CYCLES (REG-CYC-1) |
| 0x044 | CYCLES_HI | RO | 0 | bits [63:32] of CYCLES |

The names NUM_CORES, WARPS_PER_CORE, LANES, WARP_SIZE and IMEM_SIZE are normative
`tinysimt_pkg` / model parameter names (checked by the owners of those files).

## 3. Behavior

| ID | Rule |
|---|---|
| REG-CLK-1 | The GPU, the controller and the memory system are in one clock domain. "Cycle" in this spec and in `launch_protocol.md` means a cycle of that clock. |
| REG-ID-1 | ID reads 0x54534D54 and VERSION reads 0x00010000, always. |
| REG-CFG-1 | CONFIG reads {WARP_SIZE[7:0], LANES[7:0], WARPS_PER_CORE[7:0], NUM_CORES[7:0]} (bits 31..0). WARP_SIZE = 32 (ADR 0002 A1). NUM_CORES (ADR 0002 A5), WARPS_PER_CORE (A4) and LANES, the physical lanes per core (A2), are `tinysimt_pkg` parameters; each must be in 1..255 to fit its field. |
| REG-IMEM-1 | IMEM_SIZE reads the IMEM size in bytes, equal to the IMEM_SIZE parameter of the build (a power of two, at least 0x00001000, MM-IMEM-5), always. The driver uses it to check that a kernel fits in IMEM before LP-STEP-2. |
| REG-CTRL-1 | Writing CTRL with bit 0 = 1 while STATUS.BUSY = 0 starts a launch: START clears DONE, ERROR, ERR_CODE, ERR_PC and ERR_WARP to 0, clears CYCLES to 0, latches KERNEL_PC, NUM_THREADS and ARG_PTR (REG-LAUNCH-4), and sets BUSY, except for an invalid launch (REG-LAUNCH-2). Writing CTRL with bit 0 = 1 while BUSY = 1 is ignored. Writing CTRL with bit 0 = 0 has no effect. |
| REG-STATUS-1 | For a valid launch, BUSY = 1 from START until the launch ends. DONE = 1 from the end of a launch until the next START. ERROR = 1 when the launch ended on a fault, set together with DONE. |
| REG-STATUS-2 | A launch ends when every warp has executed EXIT (DONE = 1, ERROR = 0), or on a fault (DONE = 1, ERROR = 1, ISA-FAULT-3). BUSY is cleared when DONE is set. |
| REG-STATUS-3 | BUSY and DONE are never both 1. ERROR = 1 implies DONE = 1. After reset, STATUS = 0 (no launch has run). |
| REG-ERR-1 | ERR_CODE, ERR_PC and ERR_WARP describe only the most recent launch. They are 0 after reset and after START (REG-CTRL-1). On a faulted launch they are set, together with DONE and ERROR, to the fault code, the ERR_PC of ISA-FAULT-3 and the global warp id of one faulting warp (ISA-FAULT-4). A launch that ends without a fault leaves them 0. |
| REG-LAUNCH-1 | KERNEL_PC is the initial PC of every warp; NUM_THREADS is the launch's thread count (SREG NTHREADS); ARG_PTR is the value SREG ARGPTR returns. A launch uses the values latched at its START. |
| REG-LAUNCH-2 | A START with an invalid launch, i.e. NUM_THREADS == 0, NUM_THREADS not a multiple of 32, KERNEL_PC not 4-aligned, or KERNEL_PC not in IMEM (IMEM_BASE <= KERNEL_PC <= IMEM_BASE + IMEM_SIZE - 4), runs no warp. BUSY never reads as 1 for it: the next read of STATUS after the START write returns DONE = 1, ERROR = 1 (BUSY = 0). ERR_CODE = 9 (BAD_LAUNCH), ERR_PC = KERNEL_PC, ERR_WARP = 0, and CYCLES = 0. |
| REG-LAUNCH-3 | There is no upper limit on NUM_THREADS other than REG-LAUNCH-2: every multiple of 32 from 32 to 0xFFFFFFE0 is a valid thread count. |
| REG-LAUNCH-4 | KERNEL_PC, NUM_THREADS and ARG_PTR may be written at any time, including while BUSY = 1. The register takes the written value (and reads it back, REG-ACC-2), but the running launch continues to use the values latched at its START. |
| REG-CYC-1 | CYCLES (CYCLES_HI:CYCLES_LO) is a 64-bit counter. START clears it to 0. It increments by 1 on every clock cycle (REG-CLK-1) while BUSY = 1, and holds its value from the moment DONE is set until the next START. After an invalid launch (REG-LAUNCH-2) it is 0. |
| REG-CYC-2 | A read of CYCLES_LO or CYCLES_HI while BUSY = 1 returns the current count. Reading CYCLES_LO then CYCLES_HI is not atomic. Software that reads CYCLES while BUSY reads CYCLES_HI, then CYCLES_LO, then CYCLES_HI again, and repeats the sequence if the two CYCLES_HI values differ. After DONE the value is stable and no retry is needed. |
| REG-IRQ-1 | There are no interrupts in this version. Software polls STATUS (LP-STEP-7). |

## 4. Open items

None.

## 5. Block-level spec

The ports, bus protocol (handshake, latency, back-pressure, write completion and
ordering) and cycle-level behavior of the register block are specified in
`blocks/gpu_regs_blk.md` (module `gpu_regs_blk`, rules GR-*). Its bus port uses
the TinySIMT simple bus, `blocks/tsb.md` (rules TSB-*). Where they disagree with
this document, this document wins until the conflict is resolved
(`blocks/README.md`).
