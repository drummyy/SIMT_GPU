# gpu_regs_blk: GPU register and launch block

Status: Decided by the main session under the owner's delegation of 2026-12-17
("You can make any decisions needed about the specs from now through phase 3 as
needed, just go with recommended"). The owner did not decide these items
personally. First version, 2026-12-17. Revision of 2026-12-17, decided by the
main session under the same delegation: former open items 1 and 2 resolved as
GR-RUN-6 (combining several cores) and GR-RUN-7 with GR-DV-10 (fault-to-done
bound, new parameter FAULT_DRAIN_MAX); former open item 3 done (`gpu_regs.md`
section 5 now points here). Revision of 2026-12-17 (same delegation):
FAULT_DRAIN_MAX is a build parameter (default 1024), not fixed.

Conventions (clock, reset, cycle notation, naming, don't care): `README.md`
BLK-CONV-1..6. Bus protocol: `tsb.md`.

## 1. Purpose and rules implemented

`gpu_regs_blk` is the controller-visible GPU register block at GPU_BASE
(MM-REG-1). It decodes register accesses, starts launches, validates them,
tracks BUSY/DONE/ERROR, records the first fault of a launch and counts CYCLES.
It implements all of `gpu_regs.md`:

- REG-ACC-1..4 (access rules, unlisted offsets): GR-BUS-*;
- REG-ID-1, REG-CFG-1, REG-IMEM-1 (constant registers): GR-REG-1;
- REG-CTRL-1, REG-LAUNCH-1..4 (START, latching, validation, BAD_LAUNCH): GR-START-*, GR-VAL-1, GR-OUT-*;
- REG-STATUS-1..3, REG-ERR-1 (status and error reporting): GR-RUN-*, GR-REG-1;
- REG-CYC-1, REG-CYC-2 (cycle counter): GR-CYC-1;
- REG-IRQ-1 (no interrupts): the block has no interrupt output;
- at the register level, ISA-EXEC-1 (thread-count check) and ISA-FAULT-3 (fault
  reporting); and it provides BUSY to the IMEM write gating of MM-IMEM-3 (`busy_o`).

It does not dispatch warps. The GPU core (or, with NUM_CORES > 1, the logic that
combines the cores, GR-RUN-6) receives `launch_o` and the latched launch values
and reports `done_i` and `fault_i` (`README.md` section 4).

## 2. Parameters

All are `tinysimt_pkg` parameters read by the block (not module parameters), so
that CONFIG and IMEM_SIZE always report the build.

| Name | Default | Kind | Legal range | Used for |
|---|---|---|---|---|
| NUM_CORES | 1 (ADR 0002 A5, TAPEOUT_SMALL; proposed) | build | 1..255 (REG-CFG-1) | CONFIG[7:0] |
| WARPS_PER_CORE | 4 (ADR 0002 A4; proposed) | build | 1..255 (REG-CFG-1) | CONFIG[15:8] |
| LANES | 8 (ADR 0002 A2; proposed) | build | 1..255 (REG-CFG-1) | CONFIG[23:16] |
| WARP_SIZE | 32 | fixed (ADR 0002 A1) | 32 | CONFIG[31:24]; thread-count check (GR-VAL-1) |
| IMEM_BASE | 0x4000_0000 | fixed (MM §1) | | KERNEL_PC range check (GR-VAL-1) |
| IMEM_SIZE | 0x0000_4000 | build (MM-IMEM-5) | a power of two, 0x0000_1000 .. 0x4000_0000 | IMEM_SIZE register; KERNEL_PC range check |
| GPU_WINDOW | 0x0000_1000 | fixed (MM §1) | | register window size |
| GPU_REG_ADDR_W | $clog2(GPU_WINDOW) = 12 | derived | | width of `bus_req_addr_i` |
| GPU_ID | 0x5453_4D54 | fixed (REG-ID-1) | | ID register |
| GPU_VERSION | 0x0001_0000 | fixed (REG-ID-1) | | VERSION register |
| XLEN, FAULT_CODE_W, TSB_DATA_W, TSB_BE_W | 32, 4, 32, 4 | fixed (`README.md` §3) | | port widths |
| CYCLES_W | 64 | fixed (REG-CYC-1) | | width of the cycle counter |
| FAULT_DRAIN_MAX | 1024 | build | >= 1 | bound in cycles from a core's first `fault_i` to `done_i` (GR-RUN-7). Not used by this block's logic; used by DV (GR-DV-10). |

The upper bound 0x4000_0000 on IMEM_SIZE keeps IMEM below RAM_BASE, so that the
three regions of MM-AS-2 do not overlap and IMEM_BASE + IMEM_SIZE - 4 does not
overflow 32 bits.

## 3. Ports

| Port | Dir | Width | Reset value | Description |
|---|---|---|---|---|
| clk_i | in | 1 | | clock |
| rst_ni | in | 1 | | synchronous active-low reset |
| bus_req_valid_i | in | 1 | 0 required (TSB-RST-1) | TSB slave port (`tsb.md`) from the controller, via the interconnect |
| bus_req_ready_o | out | 1 | don't care while `rst_ni` = 0; 1 otherwise (GR-BUS-1) | |
| bus_req_addr_i | in | GPU_REG_ADDR_W | don't care when invalid | byte offset within the GPU window; the interconnect has decoded GPU_BASE |
| bus_req_we_i | in | 1 | don't care when invalid | 1 = write |
| bus_req_wdata_i | in | TSB_DATA_W | don't care when invalid or a read | write data |
| bus_req_be_i | in | TSB_BE_W | don't care when invalid | byte enables (TSB-DATA-2, TSB-DATA-3) |
| bus_rsp_valid_o | out | 1 | 0 | response, exactly 1 cycle after each transfer (GR-BUS-2) |
| bus_rsp_rdata_o | out | TSB_DATA_W | don't care when invalid or for a write | read data (GR-BUS-3) |
| launch_o | out | 1 | 0 | 1-cycle pulse: a valid launch starts (GR-OUT-2) |
| launch_kernel_pc_o | out | XLEN | 0 | KERNEL_PC latched at START (GR-OUT-3) |
| launch_num_threads_o | out | XLEN | 0 | NUM_THREADS latched at START (GR-OUT-3) |
| launch_arg_ptr_o | out | XLEN | 0 | ARG_PTR latched at START (GR-OUT-3) |
| done_i | in | 1 | none required: ignored while `busy_o` = 0, which holds after reset (GR-RUN-4) | 1-cycle pulse from the core: every warp has executed EXIT, or the launch was aborted after a fault |
| fault_i | in | 1 | none required: ignored while `busy_o` = 0 (GR-RUN-4) | 1-cycle pulse per fault report from the core; several may occur in one launch |
| fault_code_i | in | FAULT_CODE_W | don't care when `fault_i` = 0 | fault code (ISA-FAULT-1), valid with `fault_i` |
| fault_pc_i | in | XLEN | don't care when `fault_i` = 0 | ERR_PC value of the fault (ISA-FAULT-3), valid with `fault_i` |
| fault_warp_i | in | XLEN | don't care when `fault_i` = 0 | global warp id of the faulting warp, valid with `fault_i` |
| busy_o | out | 1 | 0 | STATUS.BUSY (= `busy_q`, GR-OUT-1); the BUSY that gates IMEM writes (MM-IMEM-3) |

## 4. Bus interface

Let a bus request transfer in cycle t.

| ID | Rule |
|---|---|
| GR-BUS-1 | `bus_req_ready_o` = 1 in every cycle in which `rst_ni` = 1. |
| GR-BUS-2 | **Latency 1 for every access**, including ignored and non-word accesses: `bus_rsp_valid_o` = 1 in cycle t + 1 if and only if a request transferred in cycle t (TSB-RSP-1, TSB-RSP-2). |
| GR-BUS-3 | **Read data.** For a read, `bus_rsp_rdata_o` in cycle t + 1 is the read value of section 5 computed from the block's state in cycle t (before any update made at the end of cycle t, for example by `done_i` in cycle t). For a write, `bus_rsp_rdata_o` is don't care. |
| GR-BUS-4 | **Write effect.** A write's effect (section 5, section 6) takes place at the end of cycle t and is visible in cycle t + 1, the response cycle. This satisfies TSB-ORD-1. |
| GR-BUS-5 | **Non-word accesses** (TSB-DATA-2: `bus_req_addr_i[1:0]` != 0 or `bus_req_be_i` != 4'b1111) at any offset: a write has no effect (including at CTRL: it never starts a launch) and a read returns 0x00000000 (REG-ACC-1). |
| GR-BUS-6 | A word access selects the register at offset `bus_req_addr_i` (section 5). Offsets not listed in section 5 (0x024..0x02C, 0x03C, 0x048..0xFFC) read 0x00000000 and ignore writes (REG-ACC-4). |

## 5. Registers

Read value of a word read transferring in cycle t (from state in cycle t), and the
effect of a word write:

| ID | Offset | Name | Read value | Word write |
|---|---|---|---|---|
| GR-REG-1 | 0x000 | ID | GPU_ID | ignored |
| | 0x004 | VERSION | GPU_VERSION | ignored |
| | 0x008 | CONFIG | {WARP_SIZE[7:0], LANES[7:0], WARPS_PER_CORE[7:0], NUM_CORES[7:0]} | ignored |
| | 0x00C | IMEM_SIZE | IMEM_SIZE | ignored |
| | 0x010 | CTRL | 0x00000000 | START if `bus_req_wdata_i[0]` = 1 (GR-START-1); bits [31:1] ignored |
| | 0x014 | STATUS | {29'b0, `error_q`, `done_q`, `busy_q`} | ignored |
| | 0x018 | ERR_CODE | zero-extended ERR_CODE value (GR-ERR-1) | ignored |
| | 0x01C | ERR_PC | ERR_PC value (GR-ERR-1) | ignored |
| | 0x020 | ERR_WARP | ERR_WARP value (GR-ERR-1) | ignored |
| | 0x030 | KERNEL_PC | KERNEL_PC register | KERNEL_PC register = `bus_req_wdata_i`, at any time including BUSY (REG-LAUNCH-4) |
| | 0x034 | NUM_THREADS | NUM_THREADS register | NUM_THREADS register = `bus_req_wdata_i`, at any time |
| | 0x038 | ARG_PTR | ARG_PTR register | ARG_PTR register = `bus_req_wdata_i`, at any time |
| | 0x040 | CYCLES_LO | `cycles_q[31:0]` | ignored |
| | 0x044 | CYCLES_HI | `cycles_q[63:32]` | ignored |

| ID | Rule |
|---|---|
| GR-ERR-1 | The ERR_CODE, ERR_PC and ERR_WARP values change only: to 0 at reset; to 0 at the end of an accepted START cycle, or to the BAD_LAUNCH values for an invalid one (GR-START-2, GR-START-4); and to the recorded fault at the end of the done cycle of a faulted launch (GR-RUN-3). Consequently they read 0 whenever `error_q` = 0, including while BUSY after a fault has been recorded but before `done_i` (REG-ERR-1: set together with DONE and ERROR). |

## 6. Launch and run

Let an **accepted START** be a bus write that transfers in cycle s, is a word access
(TSB-DATA-2) to offset 0x010 with `bus_req_wdata_i[0]` = 1, with `busy_q` = 0 in
cycle s. Let d be the first cycle after s in which `busy_q` = 1 and `done_i` = 1
(for a valid launch).

| ID | Rule |
|---|---|
| GR-START-1 | A word write to CTRL with `bus_req_wdata_i[0]` = 1 while `busy_q` = 1 has no effect. A word write to CTRL with `bus_req_wdata_i[0]` = 0 has no effect. Only an accepted START starts anything (REG-CTRL-1). |
| GR-START-2 | **Every accepted START**, valid or invalid, does at the end of cycle s: `done_q` = 0, `error_q` = 0, ERR_CODE = ERR_PC = ERR_WARP = 0, `cycles_q` = 0, clears the fault record (GR-RUN-2), and latches the KERNEL_PC, NUM_THREADS and ARG_PTR register values of cycle s into `launch_kernel_pc_o`, `launch_num_threads_o`, `launch_arg_ptr_o` (REG-CTRL-1, REG-LAUNCH-1). GR-START-4 then overrides some of these for an invalid launch. |
| GR-VAL-1 | **Validation.** With KP and NT the KERNEL_PC and NUM_THREADS register values in cycle s, the launch is invalid if and only if NT = 0, or NT mod WARP_SIZE != 0 (NT[4:0] != 0), or KP[1:0] != 0, or KP < IMEM_BASE, or KP > IMEM_BASE + IMEM_SIZE - 4 (unsigned 32-bit comparisons) (REG-LAUNCH-2, ISA-EXEC-1). Every other NT, up to 0xFFFFFFE0, is valid (REG-LAUNCH-3). |
| GR-START-3 | **Valid launch:** at the end of cycle s, `busy_q` = 1. `launch_o` = 1 in cycle s + 1 (GR-OUT-2). |
| GR-START-4 | **Invalid launch (BAD_LAUNCH):** at the end of cycle s, `busy_q` stays 0, `done_q` = 1, `error_q` = 1, ERR_CODE = 9 (FAULT_BAD_LAUNCH), ERR_PC = KP, ERR_WARP = 0, `cycles_q` = 0. `launch_o` stays 0. Hence every STATUS read transferring in cycle s + 1 or later, until the next accepted START, returns 0x00000006, and BUSY is never 1 for this START (REG-LAUNCH-2). |
| GR-RUN-1 | **BUSY interval.** For a valid launch, `busy_q` = 1 in cycles s + 1 .. d inclusive. At the end of cycle d: `busy_q` = 0 and `done_q` = 1 (REG-STATUS-1, REG-STATUS-2). `done_i` in cycle s + 1 is legal (then d = s + 1). |
| GR-RUN-2 | **Fault record.** In a cycle c with `busy_q` = 1 and `fault_i` = 1, if no fault has been recorded since the accepted START, the block records `fault_code_i`, `fault_pc_i` and `fault_warp_i` of cycle c. Later `fault_i` pulses of the same launch are ignored (ISA-FAULT-4: one faulting warp is reported). The record is not visible on the bus until GR-RUN-3. |
| GR-RUN-3 | **End of launch.** At the end of cycle d: if a fault was recorded in cycles s + 1 .. d (including a `fault_i` in cycle d itself), `error_q` = 1 and ERR_CODE, ERR_PC, ERR_WARP = the recorded values; otherwise `error_q` stays 0 and ERR_* stay 0 (REG-STATUS-2, REG-ERR-1). The recorded values are copied unchanged; the block does not check them (GR-DV-8 does). |
| GR-RUN-4 | **Core protocol violations are ignored:** `done_i` = 1 or `fault_i` = 1 in a cycle with `busy_q` = 0 changes no state. Such a pulse violates the core's protocol and is flagged by GR-DV-6. |
| GR-RUN-5 | **Obligations of the core** (not checkable inside this block; stated so that the core spec and DV inherit them): exactly one `done_i` pulse per valid launch; `done_i` only after every warp has executed EXIT or after the launch was aborted following a fault (ISA-EXEC-7, ISA-FAULT-3); `done_i` only once every GPU store of the launch has taken effect in RAM (TSB-ORD-1), so that LP-ORD-2 holds for the STATUS read that observes DONE; `fault_code_i` in 1..8 and `fault_pc_i`, `fault_warp_i` as defined by ISA-FAULT-3 for that fault. |
| GR-RUN-6 | **Several cores** (NUM_CORES > 1). The inputs `done_i`, `fault_i`, `fault_code_i`, `fault_pc_i` and `fault_warp_i` are driven by a GPU-top combiner, specified with the SoC top (`README.md` section 4), which obeys GR-RUN-5 and GR-RUN-7 towards this block. Faults: `fault_i` = 1 in a cycle if and only if at least one core reports a fault in that cycle (OR of the cores' fault reports, as presented by the combiner); `fault_code_i`, `fault_pc_i` and `fault_warp_i` are then those of the lowest-indexed core reporting a fault in that cycle. With GR-RUN-2, the reported fault is therefore the earliest one, and among faults in the same cycle the one of the lowest-indexed core. Done: the combiner raises a single `done_i` pulse for the launch, once every core has reported done for it. With NUM_CORES = 1 the core drives these inputs directly. |
| GR-RUN-7 | **Fault-to-done bound** (obligation of the core, or of the combiner of GR-RUN-6 towards this block). If the first `fault_i` pulse after a `launch_o` is in cycle c, then `done_i` = 1 in some cycle in c .. c + FAULT_DRAIN_MAX (`done_i` in cycle c itself is allowed, GR-RUN-3). This block does not check it; it is GR-DV-10. |
| GR-CYC-1 | **Cycle counter** (REG-CYC-1). At the end of each cycle c: if c is an accepted START cycle, `cycles_q` = 0; else if `busy_q` = 1 in cycle c, `cycles_q` = `cycles_q` + 1 modulo 2^64; else `cycles_q` is unchanged. Hence, after a valid launch, CYCLES = d - s = the number of cycles in which `busy_o` = 1 during that launch; after an invalid launch, CYCLES = 0. A read of CYCLES_LO/HI transferring in cycle r returns the bits of `cycles_q` in cycle r (REG-CYC-2). |
| GR-OUT-1 | `busy_o` = `busy_q` in every cycle. |
| GR-OUT-2 | `launch_o` = 1 exactly in the cycle s + 1 following an accepted START that is valid; 0 in every other cycle. In that cycle `busy_o` = 1 and the `launch_*_o` outputs already hold the values latched at the end of cycle s. |
| GR-OUT-3 | `launch_kernel_pc_o`, `launch_num_threads_o` and `launch_arg_ptr_o` change only at the end of an accepted START cycle (GR-START-2) and at reset (to 0). They are therefore stable from `launch_o` until the next accepted START, regardless of later writes to the KERNEL_PC, NUM_THREADS and ARG_PTR registers (REG-LAUNCH-4). After an invalid START they hold that START's values, and the core must not use them (there is no `launch_o`). |

## 7. Reset

| ID | Rule |
|---|---|
| GR-RST-1 | At a rising edge with `rst_ni` = 0: `busy_q`, `done_q`, `error_q` = 0; `cycles_q` = 0; ERR_CODE, ERR_PC, ERR_WARP = 0; the fault record is cleared; KERNEL_PC, NUM_THREADS, ARG_PTR registers = 0 (REG-ACC-3); `launch_o` = 0; `launch_*_o` = 0; `bus_rsp_valid_o` = 0. After reset STATUS reads 0 (REG-STATUS-3). |
| GR-RST-2 | A request outstanding at a reset edge gets no response (TSB-RST-2). |

## 8. Internal signals observable by DV

| Name | Type | Meaning |
|---|---|---|
| `busy_q` | `logic` | STATUS.BUSY (GR-RUN-1, GR-START-3); equal to `busy_o` |
| `done_q` | `logic` | STATUS.DONE |
| `error_q` | `logic` | STATUS.ERROR |
| `cycles_q` | `logic [CYCLES_W-1:0]` | the CYCLES counter (GR-CYC-1) |

## 9. DV properties (normative facts, listed for the DV plan)

| ID | Property |
|---|---|
| GR-DV-1 | `busy_q` && `done_q` is never 1 (REG-STATUS-3). |
| GR-DV-2 | `error_q` = 1 implies `done_q` = 1 (REG-STATUS-3). |
| GR-DV-3 | `launch_o` = 1 implies `busy_o` = 1 in the same cycle and `busy_o` = 0 in the previous cycle; every rising edge of `busy_o` coincides with `launch_o` = 1. |
| GR-DV-4 | `busy_o` falls only at the end of a cycle with `done_i` = 1, and `done_q` = 1 in the next cycle. |
| GR-DV-5 | CYCLES read after DONE (with no accepted START in between) equals the number of cycles with `busy_o` = 1 since the last accepted START (GR-CYC-1). `cycles_q` is unchanged in every cycle with `busy_q` = 0 that is not an accepted START cycle. |
| GR-DV-6 | **Core-side assertion:** `done_i` = 1 implies `busy_o` = 1; `fault_i` = 1 implies `busy_o` = 1 (GR-RUN-4). |
| GR-DV-7 | **Core-side assertion:** after each `launch_o`, exactly one `done_i` pulse occurs before the next `launch_o` (GR-RUN-5). |
| GR-DV-8 | **Core-side assertion:** `fault_i` = 1 implies `fault_code_i` in 1..8 (GR-RUN-5). |
| GR-DV-9 | Every bus transfer gets `bus_rsp_valid_o` = 1 exactly one cycle later (GR-BUS-2), and `bus_req_ready_o` = 1 whenever `rst_ni` = 1 (GR-BUS-1). |
| GR-DV-10 | **Core-side assumption, checked at the core and SoC level** (GR-RUN-7): if the first `fault_i` = 1 after a `launch_o` is in cycle c, then `done_i` = 1 in some cycle in c .. c + FAULT_DRAIN_MAX. In a test or formal run of `gpu_regs_blk` alone this is an assumption on the inputs; it is asserted on the core (NUM_CORES = 1) and on the combiner output (GR-RUN-6) in core- and SoC-level environments. |

## 10. Open items

1. **Abort across cores.** GR-RUN-6 raises `done_i` once every core has reported
   done, and GR-RUN-7 bounds `done_i` from the first fault. With NUM_CORES > 1,
   both can hold only if a fault in one core makes the other cores abort (or
   finish) within the bound. How the abort reaches the other cores, and the
   combiner's own latency, are to be specified with the SoC top.
2. **Achievability of FAULT_DRAIN_MAX = 1024.** The abort includes waiting for
   the launch's outstanding GPU stores to take effect (GR-RUN-5). Whether 1024
   cycles suffice depends on the memory latency, open in ADR 0002 A7/A8 (an
   external framebuffer memory). To be re-checked when those are decided.
