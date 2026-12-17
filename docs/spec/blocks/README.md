# TinySIMT block specs

Status: Decided by the main session under the owner's delegation of 2026-12-17
("You can make any decisions needed about the specs from now through phase 3 as
needed, just go with recommended"). The owner did not decide these items
personally. First version, 2026-12-17. Revision of 2026-12-17, decided by the
main session under the same delegation: section 4 list updated for GR-RUN-6/7
and TSB-DATA-4/5 (SoC combiner, controller TSB master).

Block specs define the ports, interfaces, cycle-level protocol and DV-observable
internal signals of individual RTL blocks (CLAUDE.md Decision 3). They refine the
architectural specs one level up (`../gpu_isa.md`, `../gpu_regs.md`,
`../memory_map.md`, `../launch_protocol.md`); where a block spec and an
architectural spec disagree, that is a spec bug to report, and the architectural
spec wins until it is resolved.

## 1. Blocks specified

| File | Module / interface | Rule IDs | Implements or supports |
|---|---|---|---|
| `tsb.md` | TinySIMT simple bus (TSB): a request/response protocol, not a module | TSB-* | LP-ORD-1, LP-ORD-3 (write completion, TSB-ORD-1); the word / non-word access classification used by REG-ACC-1, MM-IMEM-4, MM-RAM-2 (TSB-DATA-2) |
| `simt_ctrl.md` | module `simt_ctrl`: SIMT control-flow unit (reconvergence stack) | SC-* | ISA-CF-1..11, ISA-CF-13, ISA-CF-14; the control-flow part of ISA-EXEC-4, ISA-EXEC-5, ISA-EXEC-7; fault codes 4, 5, 7 of ISA-FAULT-1 |
| `gpu_regs_blk.md` | module `gpu_regs_blk`: GPU register and launch block | GR-* | all of `gpu_regs.md` (REG-ACC-1..4, REG-ID-1, REG-CFG-1, REG-IMEM-1, REG-CTRL-1, REG-STATUS-1..3, REG-ERR-1, REG-LAUNCH-1..4, REG-CYC-1, REG-CYC-2, REG-IRQ-1); ISA-EXEC-1 and ISA-FAULT-3 at the register level; the BUSY signal used by MM-IMEM-3 |

## 2. Conventions shared by every block spec

| ID | Rule |
|---|---|
| BLK-CONV-1 | Every block has one clock input `clk_i` and one synchronous, active-low reset input `rst_ni`. All flops of a block update only on the rising edge of `clk_i` (single clock domain, REG-CLK-1). |
| BLK-CONV-2 | **Cycle notation.** "Cycle t" is the interval between two consecutive rising edges of `clk_i`. "The value of s in cycle t" is the value s holds just before the rising edge that ends cycle t (the value that edge samples). "At the end of cycle t" means at the rising edge that ends cycle t; a flop updated at the end of cycle t shows its new value in cycle t + 1. |
| BLK-CONV-3 | **Reset.** A flop takes its reset value at every rising edge at which `rst_ni` = 0. "Reset value" in a port table is the value of that output in every cycle that follows such an edge, until the block's rules change it after `rst_ni` has returned to 1. Before the first rising edge with `rst_ni` = 0, outputs are undefined. Requirements on inputs (for example "req_valid_i = 0") do not apply in cycles in which `rst_ni` = 0, and every DV assertion on a block is disabled while `rst_ni` = 0. |
| BLK-CONV-4 | **Naming.** Ports are lower_snake_case with suffix `_i` (input) or `_o` (output). Internal flops that DV may observe end in `_q`. Parameters are UPPER_SNAKE_CASE. The module name of a block is the stem of its spec file (`simt_ctrl.md` specifies module `simt_ctrl`). DV binds to the module name, the port names and the observable internal signal names given in the block spec, and to nothing else (CLAUDE.md Decision 3). |
| BLK-CONV-5 | **Widths and parameters.** Every width is a `tinysimt_pkg` parameter expression. A parameter marked "fixed" is a constant of the architecture that a build must not change; the others are build parameters with the stated default and legal range. A build with a parameter outside its legal range is illegal, and the RTL stops elaboration for it (`$error` or `$fatal` in an elaboration-time check). |
| BLK-CONV-6 | **Don't care.** "Don't care" for an output means the block may drive any value, including X in simulation, and DV must not check it. "Don't care" for an input means the block's behavior must not depend on it. The valid/ready handshake signals named in a block spec are never X or Z in any cycle that follows the first rising edge with `rst_ni` = 0 (DV may assert this). |

## 3. Common parameters

Used by more than one block. Block-specific parameters are in each block spec.

| Name | Value | Kind | Source |
|---|---|---|---|
| XLEN | 32 | fixed | ISA-EXEC-3 (register width), MM-AS-1 (32-bit addresses), ISA-EXEC-6 (32-bit PC) |
| WARP_SIZE | 32 | fixed (ADR 0002 A1) | ISA §1 |
| FAULT_CODE_W | 4 | fixed | ISA-FAULT-1 (codes 0..9) |
| TSB_ADDR_W | 32 | fixed | `tsb.md` |
| TSB_DATA_W | 32 | fixed | `tsb.md` |
| TSB_BE_W | TSB_DATA_W / 8 = 4 | fixed | `tsb.md` |

The fault codes of ISA-FAULT-1 are given these `tinysimt_pkg` names (values fixed
by ISA-FAULT-1): FAULT_NONE = 0, FAULT_ILLEGAL_INSTR = 1, FAULT_MISALIGNED = 2,
FAULT_ACCESS = 3, FAULT_STACK_OVERFLOW = 4, FAULT_STACK_UNDERFLOW = 5,
FAULT_NONUNIFORM_JALR = 6, FAULT_EXIT_STACK_NOT_EMPTY = 7, FAULT_FETCH = 8,
FAULT_BAD_LAUNCH = 9, each FAULT_CODE_W bits wide.

## 4. Blocks not yet specified

The remaining blocks will be specified after the remaining items of ADR 0002
(A2 lanes per core, A4 warps per core, A5 cores, A6 sqrt/rsqrt/mul units, A7
memory system, A8 framebuffer location) are decided with cycle-model results:

- lanes and functional units (ALU, MUL/FXMUL, FXSQRT/FXRSQRT, MIN/MAX);
- warp scheduler, fetch and decode (including ISA-CF-12 fetch checks, ILLEGAL_INSTR decode, NONUNIFORM_JALR detection);
- load/store unit (ISA-MEM-*, store coalescing per ADR 0002 A7);
- register file;
- IMEM (MM-IMEM-*), including its controller write port and the MM-IMEM-3 gating by `busy_o` of `gpu_regs_blk`;
- interconnect and arbiter (address decode of MM-AS-2, MM-ACC-1 for unmapped addresses, RAM arbitration between controller and GPU);
- SoC top, including the GPU-top combiner of the done/fault reports of NUM_CORES cores into the single `done_i` / `fault_i` inputs of `gpu_regs_blk` (its required behavior towards `gpu_regs_blk` is fixed by GR-RUN-6 and GR-RUN-7; its latency and the abort of the other cores after a fault are not yet specified);
- controller core and its TSB master port (its sub-word encoding and misaligned-access trap are fixed by TSB-DATA-4 and TSB-DATA-5).

The blocks of section 1 depend on the accepted ADR 0002 items only (A1 warp size,
A3 reconvergence stack). The still-proposed items A2, A4 and A5 enter them only as
parameter defaults (LANES, WARPS_PER_CORE, NUM_CORES), which change no rule of
these specs.
