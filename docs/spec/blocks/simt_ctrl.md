# simt_ctrl: SIMT control-flow unit

Status: Decided by the main session under the owner's delegation of 2026-12-17
("You can make any decisions needed about the specs from now through phase 3 as
needed, just go with recommended"). The owner did not decide these items
personally. First version, 2026-12-17. Revision of 2026-12-17, decided by the
main session under the same delegation: stack entries made observable by DV
(`stack_kind_q`, `stack_pc_q`, `stack_mask_q`, section 7), closing the former open
item on observing stack entries.

Conventions (clock, reset, cycle notation, naming, don't care): `README.md`
BLK-CONV-1..6.

## 1. Purpose and rules implemented

`simt_ctrl` holds the reconvergence stack of every warp slot of one core and
computes each control-flow instruction's next PC, next active mask, stack update
and stack faults. It implements, for NUM_WARPS warp slots:

- ISA-CF-1 (SSY), ISA-CF-2..5 (conditional branches: uniform taken, uniform not
  taken, break rule, DIV push), ISA-CF-6 (JOIN), ISA-CF-7 and ISA-CF-8 (JAL, JALR:
  the PC part, given an already-uniform target), ISA-CF-9 (the control-flow part of
  EXIT), ISA-CF-10 (overflow), ISA-CF-11 (non-empty active mask, as invariant
  SC-DV-3), ISA-CF-13 (which operations change the stack and mask), ISA-CF-14 (no
  fault on targets);
- the stack and mask part of ISA-EXEC-4 and ISA-EXEC-5 (initial warp state) and of
  ISA-EXEC-7 (warp end on EXIT);
- fault codes 4 STACK_OVERFLOW, 5 STACK_UNDERFLOW and 7 EXIT_STACK_NOT_EMPTY of
  ISA-FAULT-1, and code 1 ILLEGAL_INSTR for the reserved operation code.

Not in this block: instruction decode and ILLEGAL_INSTR for illegal encodings
(ISA-FAULT-2), evaluation of branch conditions per lane, the JALR uniformity check
and NONUNIFORM_JALR (code 6, ISA-CF-8), the fetch check and FETCH (code 8,
ISA-CF-12), the writes of rd by JAL and JALR (ISA-LANE-1), and where the warp's PC
and active mask are stored. These belong to the core block specs, not yet written
(`README.md` section 4). The active mask lives outside this block: the core sends
it with every request and stores `rsp_next_active_o`.

## 2. Parameters

| Name | Default | Kind | Legal range | Meaning |
|---|---|---|---|---|
| NUM_WARPS | WARPS_PER_CORE (= 4, ADR 0002 A4, proposed) | module parameter | 1..255 (REG-CFG-1 field width) | warp slots in this core |
| STACK_DEPTH | 8 (ISA §1) | `tinysimt_pkg` parameter | >= 1 | stack entries per warp |
| WARP_SIZE | 32 | fixed (`README.md` §3) | 32 | lanes per warp, width of masks |
| XLEN | 32 | fixed (`README.md` §3) | 32 | PC width |
| FAULT_CODE_W | 4 | fixed (`README.md` §3) | 4 | fault code width |
| WARP_IDX_W | (NUM_WARPS > 1) ? $clog2(NUM_WARPS) : 1 | derived | | width of a warp-slot index |
| STACK_DEPTH_W | $clog2(STACK_DEPTH + 1) (= 4 for 8) | derived | | width of a depth value 0..STACK_DEPTH |
| SC_OP_W | 3 | fixed | 3 | width of the operation code |

Operation codes (`tinysimt_pkg` names, SC_OP_W bits):

| Value | Name | ISA instruction(s) |
|---|---|---|
| 0 | SC_OP_WARP_INIT | none: warp start (ISA-EXEC-5) |
| 1 | SC_OP_SSY | SSY (ISA-CF-1) |
| 2 | SC_OP_BRANCH | BEQ, BNE, BLT, BGE, BLTU, BGEU (ISA-CF-2..5) |
| 3 | SC_OP_JOIN | JOIN (ISA-CF-6) |
| 4 | SC_OP_EXIT | EXIT (ISA-CF-9) |
| 5 | SC_OP_SEQ | any instruction that is not a control-flow instruction (SC-OP-6) |
| 6 | SC_OP_JUMP | JAL (ISA-CF-7); JALR with a uniform target (ISA-CF-8) |
| 7 | SC_OP_RSVD7 | reserved: answered with ILLEGAL_INSTR (SC-OP-8) |

## 3. Ports

| Port | Dir | Width | Reset value | Description |
|---|---|---|---|---|
| clk_i | in | 1 | | clock |
| rst_ni | in | 1 | | synchronous active-low reset |
| req_valid_i | in | 1 | 0 required (SC-RST-2) | a request is presented |
| req_ready_o | out | 1 | don't care while `rst_ni` = 0; 1 otherwise (SC-HS-2) | the request is accepted |
| req_warp_i | in | WARP_IDX_W | don't care when invalid | core-local warp slot, 0..NUM_WARPS-1 (not the global warp id) |
| req_op_i | in | SC_OP_W | don't care when invalid | operation code (section 2) |
| req_pc_i | in | XLEN | don't care when invalid | PC of the instruction (`pc` of ISA §6) |
| req_target_i | in | XLEN | don't care when invalid | SSY label L, branch target L, jump target, or entry PC for WARP_INIT |
| req_active_i | in | WARP_SIZE | don't care when invalid | the warp's current active mask (`active` of ISA §6), bit l = lane l |
| req_cond_i | in | WARP_SIZE | don't care when invalid | per-lane branch condition, bit l = lane l; only bits set in `req_active_i` are used |
| rsp_valid_o | out | 1 | 0 | a response is presented; the core always accepts it |
| rsp_warp_o | out | WARP_IDX_W | don't care when invalid | `req_warp_i` of the request answered |
| rsp_next_pc_o | out | XLEN | don't care when invalid | the warp's next PC |
| rsp_next_active_o | out | WARP_SIZE | don't care when invalid | the warp's next active mask |
| rsp_fault_o | out | 1 | don't care when invalid | 1 = the operation faulted |
| rsp_fault_code_o | out | FAULT_CODE_W | don't care when invalid | fault code (SC-FLT-1); FAULT_NONE when `rsp_fault_o` = 0 |
| rsp_exit_o | out | 1 | don't care when invalid | 1 = the warp terminated normally (EXIT with an empty stack) |
| rsp_depth_o | out | STACK_DEPTH_W | don't care when invalid | the warp's stack depth after the operation |

"Invalid" means `req_valid_i` = 0 for `req_*` inputs and `rsp_valid_o` = 0 for
`rsp_*` outputs. The `rsp_*` outputs other than `rsp_valid_o` are additionally
don't care where SC-FLT-2 says so.

## 4. Interface protocol

A request transfers in cycle t when `req_valid_i` = 1 and `req_ready_o` = 1.

| ID | Rule |
|---|---|
| SC-HS-1 | A request transfers in exactly the cycles with `req_valid_i` = 1 and `req_ready_o` = 1. At most one request transfers per cycle. |
| SC-HS-2 | `req_ready_o` = 1 in every cycle in which `rst_ni` = 1. The unit never stalls. (The port exists so that the core's interface follows the valid/ready convention; a later revision that allows stalls changes this rule, not the port list.) |
| SC-HS-3 | If `req_valid_i` = 1 and `req_ready_o` = 0 in a cycle, the core keeps `req_valid_i` = 1 and every `req_*` input unchanged in the next cycle. (Vacuous while SC-HS-2 holds; stated for a future stalling revision.) |
| SC-RSP-1 | **Fixed latency 1.** For a request transferring in cycle t, `rsp_valid_o` = 1 in cycle t + 1 with that request's response. `rsp_valid_o` = 0 in cycle t + 1 if no request transferred in cycle t. |
| SC-RSP-2 | There is no back-pressure on responses: the core accepts each response in the cycle it is presented. Responses are in request order (implied by SC-RSP-1). |
| SC-RSP-3 | The response depends only on the request's inputs in cycle t and on the state of the requested warp's stack after every earlier transferred request (SC-ORD-1). It does not depend on any input in cycle t + 1. |
| SC-ORD-1 | **Same-warp back-to-back.** Requests for the same warp may transfer in consecutive cycles. A request transferring in cycle t + 1 is evaluated against the stack as updated by the request that transferred in cycle t. |
| SC-ORD-2 | **Warp independence.** A request for warp slot w reads and changes only the stack of w and `stack_depth_q[w]`. The stacks of other warp slots are unchanged by it. |
| SC-ASM-1 | **Input assumptions** (obligations of the core; DV asserts them on the inputs): (a) `req_warp_i` < NUM_WARPS whenever `req_valid_i` = 1; (b) `req_active_i` != 0 whenever a request with `req_op_i` in {SSY, BRANCH, SEQ, JUMP} transfers; (c) after a response with `rsp_fault_o` = 1 for warp slot w, the next request for w is a WARP_INIT. If (a) is violated, the response and the state of every warp slot are undefined from then on. If (b) or (c) is violated, the block still computes its outputs by section 5, but SC-DV-3 is not guaranteed for that warp. |

## 5. Functional behavior

Notation for a request transferring in cycle t: `pc` = `req_pc_i`, `L` =
`req_target_i`, `A` = `req_active_i`, `T` = A & `req_cond_i`, `N` = A & ~`req_cond_i`,
`d` = the depth of warp `req_warp_i`'s stack before the operation (0..STACK_DEPTH),
`top` = its top entry when d > 0. "pc + 4" is computed modulo 2^32 (ISA §6). Each
stack entry is {kind in {SYNC, DIV}, pc: XLEN bits, mask: WARP_SIZE bits}. Entry
index 0 is the bottom of the stack; the top entry of a stack of depth d has index
d - 1. The entries are observable by DV (section 7); the encoding of kind there is
open item 1.

In every row, the response has `rsp_warp_o` = `req_warp_i`. Unless the row says
otherwise, `rsp_fault_o` = 0, `rsp_fault_code_o` = FAULT_NONE and `rsp_exit_o` = 0.

| ID | Operation and condition | Stack effect | rsp_next_pc_o | rsp_next_active_o | rsp_depth_o | Fault / exit | ISA |
|---|---|---|---|---|---|---|---|
| SC-OP-1 | WARP_INIT | stack emptied | L (the entry PC, KERNEL_PC latched at START) | 0xFFFFFFFF (all WARP_SIZE bits 1) | 0 | none | ISA-EXEC-5 |
| SC-OP-2a | SSY, d < STACK_DEPTH | push {SYNC, L, A} | pc + 4 | A | d + 1 | none | ISA-CF-1 |
| SC-OP-2b | SSY, d = STACK_DEPTH | (SC-FLT-2) | | | | fault 4 STACK_OVERFLOW | ISA-CF-10 |
| SC-OP-3a | BRANCH, N = 0 (uniform taken; includes L = top.pc of a SYNC top) | none | L | A | d | none | ISA-CF-3 |
| SC-OP-3b | BRANCH, N != 0 and T = 0 (uniform not taken) | none | pc + 4 | A | d | none | ISA-CF-4 |
| SC-OP-3c | BRANCH, T != 0, N != 0, d > 0, top.kind = SYNC, top.pc = L (break rule) | none (nothing pushed) | pc + 4 | N | d | none | ISA-CF-5(a) |
| SC-OP-3d | BRANCH, T != 0, N != 0, SC-OP-3c does not apply, d < STACK_DEPTH | push {DIV, pc + 4, N} | L | T | d + 1 | none | ISA-CF-5(b) |
| SC-OP-3e | BRANCH, T != 0, N != 0, SC-OP-3c does not apply, d = STACK_DEPTH | (SC-FLT-2) | | | | fault 4 STACK_OVERFLOW | ISA-CF-10 |
| SC-OP-4a | JOIN, d > 0, top.kind = DIV | pop top | top.pc | top.mask | d - 1 | none | ISA-CF-6 |
| SC-OP-4b | JOIN, d > 0, top.kind = SYNC | pop top | pc + 4 | top.mask | d - 1 | none | ISA-CF-6 |
| SC-OP-4c | JOIN, d = 0 | (SC-FLT-2) | | | | fault 5 STACK_UNDERFLOW | ISA-CF-6 |
| SC-OP-5a | EXIT, d = 0 | none (stays empty) | don't care | don't care | 0 | `rsp_exit_o` = 1 | ISA-CF-9, ISA-EXEC-7 |
| SC-OP-5b | EXIT, d > 0 | (SC-FLT-2) | | | | fault 7 EXIT_STACK_NOT_EMPTY | ISA-CF-9 |
| SC-OP-6 | SEQ | none | pc + 4 | A | d | none | ISA-CF-13 |
| SC-OP-7 | JUMP | none | L | A | d | none | ISA-CF-7, ISA-CF-8 |
| SC-OP-8 | RSVD7 (req_op_i = 7) | (SC-FLT-2) | | | | fault 1 ILLEGAL_INSTR | ISA-FAULT-1 |

Further rules:

| ID | Rule |
|---|---|
| SC-OP-9 | The conditions of BRANCH are evaluated in the order SC-OP-3a, 3b, 3c, 3d/3e; the first that applies is used. `req_cond_i` bits of lanes not in A have no effect (ISA-LANE-3). |
| SC-OP-10 | Inputs not used by an operation are don't care for it: WARP_INIT uses only L; SSY uses pc, L, A; BRANCH uses pc, L, A, `req_cond_i`; JOIN uses pc; EXIT and RSVD7 use none; SEQ uses pc, A; JUMP uses L, A. |
| SC-OP-11 | No operation faults because of the value of pc, L or any computed next PC, including misaligned values, values outside IMEM, and pc + 4 wrapping past 0xFFFFFFFC (ISA-CF-14). |
| SC-OP-12 | **Mapping from instructions (for the core).** SSY sends SSY with L = its label. A conditional branch sends BRANCH with L = pc + sext(imm) and `req_cond_i` bit l = the branch condition of lane l. JAL sends JUMP with L = pc + sext(imm). JALR whose active-lane targets are all equal sends JUMP with L = that target; a non-uniform JALR is handled by the core (code 6) without this block. JOIN sends JOIN; EXIT sends EXIT. Other instructions either send SEQ or update the PC in the core without a request; both are consistent with ISA-CF-13, because SEQ changes neither the stack nor the mask. A warp slot receives WARP_INIT before its first instruction of a launch (ISA-EXEC-5). |
| SC-FLT-1 | `rsp_fault_o` = 1 exactly in rows SC-OP-2b, 3e, 4c, 5b and 8, with `rsp_fault_code_o` = FAULT_STACK_OVERFLOW (4), FAULT_STACK_OVERFLOW (4), FAULT_STACK_UNDERFLOW (5), FAULT_EXIT_STACK_NOT_EMPTY (7) and FAULT_ILLEGAL_INSTR (1) respectively. At most one fault per operation. `rsp_exit_o` = 1 exactly in row SC-OP-5a, so `rsp_exit_o` and `rsp_fault_o` are never both 1. |
| SC-FLT-2 | **On a fault**, `rsp_next_pc_o`, `rsp_next_active_o` and `rsp_depth_o` are don't care, and the stack contents and `stack_depth_q[w]` of that warp slot w are don't care until the next WARP_INIT for w (the launch ends, ISA-FAULT-3). `rsp_valid_o`, `rsp_warp_o`, `rsp_fault_o`, `rsp_fault_code_o` and `rsp_exit_o` are defined. Other warp slots are unaffected (SC-ORD-2). |

## 6. Reset

| ID | Rule |
|---|---|
| SC-RST-1 | At a rising edge with `rst_ni` = 0: `rsp_valid_o` becomes 0 and `stack_depth_q[w]` becomes 0 for every warp slot w (every stack empty). Stack entry contents need no reset. |
| SC-RST-2 | The core drives `req_valid_i` = 0 in every cycle that follows a rising edge with `rst_ni` = 0, until its own rules issue a request after `rst_ni` has returned to 1. A request presented while `rst_ni` = 0 does not transfer (BLK-CONV-3). |

## 7. Internal signals observable by DV

| Name | Type | Meaning |
|---|---|---|
| `stack_depth_q` | `logic [STACK_DEPTH_W-1:0] stack_depth_q [NUM_WARPS]` (unpacked, indexed by warp slot) | depth of each warp slot's stack. Updated at the end of the transfer cycle t of a request for w, so in cycle t + 1 `stack_depth_q[w]` = `rsp_depth_o` when that response has `rsp_fault_o` = 0. Unchanged in every cycle in which no request for w transfers. |
| `stack_kind_q` | unpacked `[NUM_WARPS][STACK_DEPTH]`, first index = warp slot w, second index = entry e; element type and encoding: open item 1 | kind (SYNC or DIV) of entry e of warp slot w's stack |
| `stack_pc_q` | `logic [XLEN-1:0] stack_pc_q [NUM_WARPS][STACK_DEPTH]` (unpacked, first index = warp slot w, second index = entry e) | pc of entry e of warp slot w's stack |
| `stack_mask_q` | `logic [WARP_SIZE-1:0] stack_mask_q [NUM_WARPS][STACK_DEPTH]` (unpacked, first index = warp slot w, second index = entry e); bit l = lane l | mask of entry e of warp slot w's stack |

Rules for the three stack-entry arrays (SC-OBS-1):

- Entry index e = 0 is the bottom of the stack. In any cycle, `stack_kind_q[w][e]`,
  `stack_pc_q[w][e]` and `stack_mask_q[w][e]` are valid only for
  e < `stack_depth_q[w]` in the same cycle; entries with e >= `stack_depth_q[w]`
  are don't care (BLK-CONV-6).
- They are updated at the same time as `stack_depth_q`: a push by a request for w
  transferring in cycle t (SC-OP-2a, 3d) makes entry d (the old depth) hold the
  pushed {kind, pc, mask} in cycle t + 1; a pop (SC-OP-4a, 4b) leaves entries
  0 .. d - 2 unchanged; WARP_INIT (SC-OP-1) leaves no valid entry. Valid entries
  are unchanged in every cycle in which no request for w transfers, and by every
  operation that does not push or pop.
- After a faulting response for w, every entry of w is don't care until the next
  WARP_INIT for w (SC-FLT-2), together with `stack_depth_q[w]`.
- Reset gives every entry no defined value (SC-RST-1); with every depth 0 after
  reset, no entry is valid.

## 8. DV properties (normative facts, listed for the DV plan)

| ID | Property |
|---|---|
| SC-DV-1 | `rsp_valid_o` in cycle t + 1 equals (`req_valid_i` && `req_ready_o`) in cycle t (SC-RSP-1). |
| SC-DV-2 | When `rsp_valid_o` = 1 and `rsp_fault_o` = 0: `rsp_depth_o` <= STACK_DEPTH; `rsp_depth_o` = d + 1 for SC-OP-2a and 3d, d - 1 for SC-OP-4a/4b, 0 for SC-OP-1 and 5a, d otherwise. |
| SC-DV-3 | **ISA-CF-11 invariant.** If SC-ASM-1 (b) and (c) hold, then `rsp_next_active_o` != 0 in every response with `rsp_valid_o` = 1, `rsp_exit_o` = 0 and `rsp_fault_o` = 0. |
| SC-DV-4 | `rsp_exit_o` = 1 implies `rsp_fault_o` = 0 and `rsp_depth_o` = 0 (SC-FLT-1, SC-OP-5a). |
| SC-DV-5 | `rsp_fault_o` = 1 implies `rsp_fault_code_o` in {1, 4, 5, 7}; `rsp_fault_o` = 0 implies `rsp_fault_code_o` = 0 (SC-FLT-1). |
| SC-DV-6 | `req_ready_o` = 1 whenever `rst_ni` = 1 (SC-HS-2). |

A full check of `rsp_next_pc_o` and `rsp_next_active_o` needs a reference model of
the stacks (section 5); the ISS (`model/iss/`) implements the same ISA-CF rules at
the instruction level.

## 9. Open items

1. **Encoding of `stack_kind_q`.** The stack-entry arrays are observable (section
   7, SC-OBS-1), but the element type and encoding of `stack_kind_q` are not yet
   decided (for example a 1-bit `logic` with `tinysimt_pkg` constants
   SC_KIND_SYNC = 1'b0, SC_KIND_DIV = 1'b1, or a `tinysimt_pkg` enum type). DV
   cannot compare `stack_kind_q` until this is decided; `stack_pc_q` and
   `stack_mask_q` are fully defined.
2. **WARP_INIT vs global warp id.** This block knows only warp slots. The mapping
   from a slot to the global warp id it runs (needed for SREG WARP and ERR_WARP) is
   the warp scheduler's, to be specified with ADR 0002 A4/A5.
