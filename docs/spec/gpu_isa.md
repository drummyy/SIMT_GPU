# TinySIMT GPU instruction set architecture

Status: Decided by the main session under the owner's delegation of 2026-12-17
("You can make any decisions needed about the specs from now through phase 3 as
needed, just go with recommended"). The owner did not decide these items
personally. First version, 2026-12-17. Revision of 2026-12-17 (same delegation):
open items resolved (fetch-fault PC, LW/SW fault priority, launch values latched
at START); encoding examples verified against `riscv64-elf-as`.

This is the source of truth for what a GPU warp executes. It is shared by the GPU
ISS (`model/iss/`), the GPU RTL, the GPU kernels and DV. It defines architectural
behavior only; it defines no timing (ISA-TIME-1).

Related specs: `fixed_point.md` (FX-*), `memory_map.md` (MM-*), `gpu_regs.md`
(REG-*), `launch_protocol.md` (LP-*), `raymarch_app.md` (RM-*). Architecture
decisions: ADR 0002 (A1 warp size 32, A3/D3 reconvergence stack).

## 1. Parameters

These names and defaults are normative: `rtl/pkg/tinysimt_pkg.sv` and the model's
parameter file must use them (checked by the owners of those files).

| Name | Default | Meaning |
|---|---|---|
| WARP_SIZE | 32 (fixed by ADR 0002 A1) | threads per warp |
| STACK_DEPTH | 8 | reconvergence-stack entries per warp |

## 2. Execution model

| ID | Rule |
|---|---|
| ISA-EXEC-1 | A launch runs NUM_THREADS threads (NUM_THREADS register, `gpu_regs.md`). NUM_THREADS is a multiple of 32 and > 0; otherwise the launch is rejected with BAD_LAUNCH (REG-LAUNCH-2) and no warp runs. |
| ISA-EXEC-2 | The launch has NUM_THREADS / 32 warps, with global warp ids 0 .. NUM_THREADS/32 - 1. Warp w holds the threads with global thread ids 32w .. 32w + 31. A thread's lane is tid mod 32; lane l of warp w has tid = 32w + l. Every warp has all 32 lanes populated. |
| ISA-EXEC-3 | Per-thread state: 32 general registers x0..x31, each 32 bits. x0 always reads as 0. |
| ISA-EXEC-4 | Per-warp state: one PC (32 bits), one 32-bit active mask (bit l = lane l), and a reconvergence stack of at most STACK_DEPTH entries (section 6). |
| ISA-EXEC-5 | Initial state of every warp at launch: all registers x1..x31 of every lane = 0x00000000; PC = the KERNEL_PC value latched at START (REG-LAUNCH-1); active mask = 0xFFFFFFFF; stack empty. |
| ISA-EXEC-6 | Data is little-endian. PC values are byte addresses in the GPU instruction memory (IMEM, MM-IMEM-1). Instructions are 32 bits; there is no compressed (16-bit) instruction set. |
| ISA-EXEC-7 | A warp ends when it executes EXIT (ISA-CF-9) or when the launch ends on a fault (section 8). The launch finishes normally when every warp has executed EXIT. |
| ISA-EXEC-8 | Each instruction executes once per warp. Its per-lane effects (sections 4 and 5) apply to the lanes set in the active mask when it executes; its warp-level effects (PC, active mask, stack, warp termination, faults) apply to the warp. |

## 3. Instruction set

### 3.1 Instructions taken from RV32I / RV32M

| ID | Rule |
|---|---|
| ISA-BASE-1 | The following instructions are supported with encodings and integer semantics exactly as in The RISC-V Instruction Set Manual, Volume I: Unprivileged ISA, version 20191213, applied per active lane (ISA-LANE-1), except where sections 5 and 6 of this spec say otherwise: LUI, AUIPC, JAL, JALR; BEQ, BNE, BLT, BGE, BLTU, BGEU; LW, SW; ADDI, SLTI, SLTIU, XORI, ORI, ANDI, SLLI, SRLI, SRAI; ADD, SUB, SLL, SLT, SLTU, XOR, SRL, SRA, OR, AND; MUL. |
| ISA-BASE-2 | MUL writes the low 32 bits of the product (RV32M MUL). |
| ISA-BASE-3 | Every other 32-bit encoding is illegal (ILLEGAL_INSTR, ISA-FAULT-1), except the custom encodings of section 3.2. This includes in particular LB, LH, LBU, LHU, SB, SH, FENCE, FENCE.I, ECALL, EBREAK, all CSR instructions, MULH, MULHSU, MULHU, DIV, DIVU, REM, REMU, any encoding whose bits [1:0] are not 0b11 (including 0x00000000), and SLLI/SRLI/SRAI encodings with imm[5] = 1 (shamt[5] set, reserved in RV32I). |
| ISA-BASE-4 | AUIPC adds to the PC of the AUIPC instruction itself (an IMEM byte address, ISA-EXEC-6). |

### 3.2 Custom instructions

All custom instructions use major opcode CUSTOM_0 = 0b0001011 (bits [6:0] = 0x0B).
Field positions are the standard RISC-V R/I/B formats.

| ID | Rule |
|---|---|
| ISA-CUST-1 | **SSY target** (funct3 = 0, B-type). The target is pc + sext(imm) with the B-type immediate exactly as for BEQ. The rs1 field [19:15] and the rs2 field [24:20] must both be 0; otherwise the encoding is illegal. Semantics: ISA-CF-1. |
| ISA-CUST-2 | funct3 = 1, R-type, selected by funct7 [31:25]: 0 = FXMUL, 1 = FXSQRT, 2 = FXRSQRT, 3 = MIN, 4 = MAX. funct7 = 5 is reserved for FXDIV and is illegal (FX-DIV-5: until an ADR adds it). Every other funct7 value is illegal. |
| ISA-CUST-3 | **FXMUL rd, rs1, rs2**: rd = fxmul(rs1, rs2) per lane, exactly FX-MUL-1 / FX-MUL-2 (bits [47:16] of the signed 64-bit product). |
| ISA-CUST-4 | **FXSQRT rd, rs1**: rd = fxsqrt(rs1) per lane, exactly FX-SQRT-1..3 (0 for rs1 <= 0). The rs2 field must be 0; otherwise illegal. |
| ISA-CUST-5 | **FXRSQRT rd, rs1**: rd = fxrsqrt(rs1) per lane, exactly FX-RSQRT-1..3 (0x7FFFFFFF for rs1 <= 0). The rs2 field must be 0; otherwise illegal. |
| ISA-CUST-6 | **MIN rd, rs1, rs2**: rd = rs1 if rs1 <= rs2 (signed), else rs2 (FX-MIN-1). **MAX rd, rs1, rs2**: rd = rs1 if rs1 >= rs2 (signed), else rs2 (FX-MAX-1). |
| ISA-CUST-7 | None of FXMUL, FXSQRT, FXRSQRT, MIN, MAX sets a flag or faults for any operand value (FX-FLAG-1). |
| ISA-CUST-8 | **SREG rd, id** (funct3 = 2, I-type). The rs1 field must be 0. The 12-bit immediate field imm[11:0] (bits [31:20]), read as an unsigned number, is the id; ids 0..4 are legal and every other value (5..4095) is illegal. Per active lane, rd receives: id 0 TID = the lane's global thread id (32w + l); id 1 LANE = l; id 2 WARP = w (global warp id); id 3 NTHREADS = the NUM_THREADS value latched at START of this launch; id 4 ARGPTR = the ARG_PTR value latched at START of this launch (REG-LAUNCH-1). Writes to those registers while BUSY do not change these values (REG-LAUNCH-4). |
| ISA-CUST-9 | There is deliberately no core-id, SM-id or cycle register: no SREG value depends on which core runs a warp or when (LP-DISP-2). |
| ISA-CUST-10 | **JOIN** and **EXIT** (funct3 = 3, I-type). The rd field and the rs1 field must be 0. imm[11:0] = 0 is JOIN (ISA-CF-6), imm[11:0] = 1 is EXIT (ISA-CF-9). Any other immediate, or a nonzero rd or rs1 field, is illegal. |
| ISA-CUST-11 | funct3 values 4, 5, 6 and 7 under CUSTOM_0 are illegal. |

### 3.3 Custom encoding table

| Mnemonic | Format | [31:25] | [24:20] | [19:15] | [14:12] | [11:7] | [6:0] | Example word |
|---|---|---|---|---|---|---|---|---|
| ssy L | B | imm[12\|10:5] | 00000 | 00000 | 000 | imm[4:1\|11] | 0001011 | depends on offset |
| fxmul rd, rs1, rs2 | R | 0000000 | rs2 | rs1 | 001 | rd | 0001011 | fxmul x1, x2, x3 = 0x0031108B |
| fxsqrt rd, rs1 | R | 0000001 | 00000 | rs1 | 001 | rd | 0001011 | fxsqrt x1, x2 = 0x0201108B |
| fxrsqrt rd, rs1 | R | 0000010 | 00000 | rs1 | 001 | rd | 0001011 | fxrsqrt x1, x2 = 0x0401108B |
| min rd, rs1, rs2 | R | 0000011 | rs2 | rs1 | 001 | rd | 0001011 | min x1, x2, x3 = 0x0631108B |
| max rd, rs1, rs2 | R | 0000100 | rs2 | rs1 | 001 | rd | 0001011 | max x1, x2, x3 = 0x0831108B |
| (reserved FXDIV) | R | 0000101 | any | any | 001 | any | 0001011 | illegal |
| sreg rd, id | I | imm[11:0] = id (0..4) | | 00000 | 010 | rd | 0001011 | sreg x5, 0 = 0x0000228B; sreg x5, 4 = 0x0040228B |
| join | I | imm[11:0] = 0 | | 00000 | 011 | 00000 | 0001011 | 0x0000300B |
| exit | I | imm[11:0] = 1 | | 00000 | 011 | 00000 | 0001011 | 0x0010300B |

Canonical lowercase mnemonics: `ssy`, `fxmul`, `fxsqrt`, `fxrsqrt`, `min`, `max`,
`sreg`, `join`, `exit`. TinySIMT `min`/`max` are custom encodings and are not the
RISC-V Zbb MIN/MAX encodings.

The nine example words above were verified to match `riscv64-elf-as` output for
the `.insn` forms of section 3.4 (main session, 2026-12-17).

### 3.4 Assembler (informative)

The stock `riscv64-elf` binutils (ADR 0001) can emit every custom instruction with
`.insn`, so no custom assembler is required:

| Instruction | `.insn` form |
|---|---|
| fxmul rd, rs1, rs2 | `.insn r CUSTOM_0, 1, 0, rd, rs1, rs2` |
| fxsqrt rd, rs1 | `.insn r CUSTOM_0, 1, 1, rd, rs1, x0` |
| fxrsqrt rd, rs1 | `.insn r CUSTOM_0, 1, 2, rd, rs1, x0` |
| min rd, rs1, rs2 | `.insn r CUSTOM_0, 1, 3, rd, rs1, rs2` |
| max rd, rs1, rs2 | `.insn r CUSTOM_0, 1, 4, rd, rs1, rs2` |
| ssy label | `.insn b CUSTOM_0, 0, x0, x0, label` |
| sreg rd, id | `.insn i CUSTOM_0, 2, rd, x0, id` |
| join / exit | `.insn i CUSTOM_0, 3, x0, x0, 0` / `.insn i CUSTOM_0, 3, x0, x0, 1` |

### 3.5 Q16.16 operations (informative)

The `fixed_point.md` operations map to instructions as follows; each mapping is
bit-exact by the cited rules.

| Operation | Instruction(s) | Basis |
|---|---|---|
| fxadd(a, b) | ADD | FX-ADD-1 (wrap32) |
| fxsub(a, b) | SUB | FX-SUB-1 |
| fxneg(a) | SUB rd, x0, a | FX-NEG-1 |
| fxmul(a, b) | FXMUL (not MUL) | FX-MUL-1 |
| fxshr(a, k) | SRA / SRAI | FX-SHR-1; FX-SHIFT-1 low-5-bit rule matches RISC-V |
| fxshl(a, k) | SLL / SLLI | FX-SHL-1, FX-SHIFT-1 |
| fxfromint(n) | SLLI rd, n, 16 | FX-CVT-1 |
| fxtoint(a) | SRAI rd, a, 16 | FX-CVT-2 (floor) |
| fxlt / fxge / fxgt / fxle | SLT, BLT, BGE (operands swapped for gt/le) | FX-CMP-1. SLTU, SLTIU, BLTU, BGEU must not be used on Q16.16 values (FX-CMP-2). |
| fxmin / fxmax | MIN / MAX | FX-MIN-1, FX-MAX-1 |
| fxclamp(x, lo, hi) | MAX then MIN | FX-CLAMP-1 |
| fxabs(a) | t = SUB(x0, a); MAX(a, t) | FX-ABS-1. For a = 0x80000000, t = 0x80000000 and MAX gives 0x80000000, matching FX-ABS-2. |
| fxsqrt / fxrsqrt | FXSQRT / FXRSQRT | FX-SQRT-1..3, FX-RSQRT-1..3 |

There is no fxdiv instruction (FX-DIV-5, FX-DIV-6).

## 4. Per-lane semantics

| ID | Rule |
|---|---|
| ISA-LANE-1 | An instruction that writes rd (ALU, MUL, custom R-type, SREG, LUI, AUIPC, LW, JAL, JALR) writes rd only in lanes that are active at issue. The registers of inactive lanes are unchanged. |
| ISA-LANE-2 | A write to x0 is discarded in every lane; x0 still reads 0 afterwards. Such an instruction is legal (for example `sreg x0, 0`). |
| ISA-LANE-3 | Source operands of inactive lanes have no architectural effect: they cannot cause a fault and do not take part in any uniformity check (ISA-CF-8). |

## 5. Memory access

| ID | Rule |
|---|---|
| ISA-MEM-1 | LW and SW access memory only for active lanes. Each active lane computes its address as wrap32(rs1 + sext(imm12)), read as an unsigned 32-bit address (as RISC-V). |
| ISA-MEM-2 | Each active lane's address must be 4-aligned; otherwise MISALIGNED fault (code 2). |
| ISA-MEM-3 | Each active lane's address must lie in the RAM region: RAM_BASE <= addr <= RAM_BASE + RAM_SIZE - 4 (MM-RAM-1). Otherwise ACCESS fault (code 3). The GPU cannot load or store to MMIO (GPU registers), IMEM, or any unmapped address (MM-ACC-2). |
| ISA-MEM-4 | Only 32-bit word accesses exist on the GPU (ISA-BASE-3). |
| ISA-MEM-5 | If several active lanes of one SW instruction store to the same address, the value stored is the one from the highest-numbered of those lanes. |
| ISA-MEM-6 | A warp's own loads and stores take effect in its program order: a lane's LW returns the value stored by the most recent earlier SW of the same warp to that address (after ISA-MEM-5), provided no other warp stored to that address during the launch. If another warp did, the value returned is not defined by this spec (ISA-MEM-7). |
| ISA-MEM-7 | No ordering or visibility is defined between the memory accesses of different warps during a launch. A kernel must not communicate between warps; there are no atomics, fences or barriers in this version. A kernel whose results depend on inter-warp ordering is incorrect, and ISS and RTL results for it may legitimately differ. |
| ISA-MEM-8 | Visibility to and from the controller is defined only at launch boundaries (LP-ORD-2, LP-ORD-3). |
| ISA-MEM-9 | **Fault priority within a lane:** if an active lane's address is both misaligned (ISA-MEM-2) and outside RAM (ISA-MEM-3), the fault is MISALIGNED. |
| ISA-MEM-10 | **Fault priority across lanes:** if one or more active lanes of a LW or SW fault, the fault code is that of the lowest-numbered active lane that faults (after ISA-MEM-9). |
| ISA-MEM-11 | **A faulting LW or SW has no effect:** it performs no memory access for any lane (no lane of a SW stores, no lane of a LW writes rd), and the launch ends with that fault (ISA-FAULT-3). |

## 6. SIMT control flow

Immediate post-dominator reconvergence stack (ADR 0002 A3, D3). Each stack entry is
{kind, pc, mask} with kind in {SYNC, DIV}, a 32-bit pc and a 32-bit mask. "Push"
places an entry on top; "pop" removes the top entry. In this section `pc` is the
PC of the instruction being executed, `active` is the warp's active mask, and
"pc+4" wraps modulo 2^32.

| ID | Rule |
|---|---|
| ISA-CF-1 | **SSY L**: push {SYNC, L, active}; pc = pc + 4. |
| ISA-CF-2 | **Conditional branch to L** (BEQ, BNE, BLT, BGE, BLTU, BGEU; L = pc + sext(imm) as RISC-V): the condition is evaluated per active lane. T = the set of active lanes where it holds; N = active & ~T. |
| ISA-CF-3 | Uniform taken: if N == 0, then pc = L. Active mask and stack are unchanged. This holds also when L equals the pc of the top SYNC entry: nothing special happens, pc = L, and the JOIN located there then executes normally. |
| ISA-CF-4 | Uniform not taken: else if T == 0, then pc = pc + 4. Active mask and stack are unchanged. |
| ISA-CF-5 | Divergent (T != 0 and N != 0): **(a) break rule:** if the stack is non-empty, the top entry's kind is SYNC and top.pc == L, then the taken lanes park: active = N, pc = pc + 4, and nothing is pushed. **(b) otherwise:** push {DIV, pc + 4, N}; active = T; pc = L. |
| ISA-CF-6 | **JOIN** is a warp-level instruction: it executes regardless of the active mask (including an empty mask, see ISA-CF-11). If the stack is empty: STACK_UNDERFLOW fault (code 5). Otherwise pop the top entry e. If e.kind == DIV: active = e.mask, pc = e.pc. If e.kind == SYNC: active = e.mask, pc = pc + 4. |
| ISA-CF-7 | **JAL**: the target is pc + sext(imm) (as RISC-V); it is warp-uniform. pc = target; rd = pc + 4 (the JAL's own pc + 4) in the active lanes (ISA-LANE-1). Active mask and stack are unchanged. |
| ISA-CF-8 | **JALR**: each active lane computes target = wrap32(rs1 + sext(imm12)) with bit 0 cleared, using the value of rs1 before rd is written (as RISC-V). If the targets of the active lanes are not all equal: NONUNIFORM_JALR fault (code 6). Otherwise pc = target and rd = pc + 4 (the JALR's own pc + 4) in the active lanes. Active mask and stack are unchanged. |
| ISA-CF-9 | **EXIT** terminates the whole warp regardless of the active mask. If the stack is non-empty when EXIT executes: EXIT_STACK_NOT_EMPTY fault (code 7) instead. |
| ISA-CF-10 | **Stack overflow:** an SSY (ISA-CF-1) or a divergent branch under ISA-CF-5(b) that would push when the stack already holds STACK_DEPTH entries raises STACK_OVERFLOW (code 4). The break rule ISA-CF-5(a) never pushes and never overflows. |
| ISA-CF-11 | **Active mask is never empty (derived invariant).** At launch active = 0xFFFFFFFF. ISA-CF-5(a) sets active = N with N != 0; ISA-CF-5(b) sets active = T with T != 0 and pushes mask N != 0; ISA-CF-1 pushes the current (non-empty) mask; ISA-CF-6 restores a pushed mask; no other instruction changes active. Hence every stack entry's mask and the active mask are non-zero at every instruction boundary of a running warp. DV may assert this. In particular the break rule can never leave active == 0, because it applies only when N != 0. |
| ISA-CF-12 | **Fetch:** before an instruction is fetched, if the PC is not 4-aligned or does not lie in IMEM (IMEM_BASE <= pc <= IMEM_BASE + IMEM_SIZE - 4, MM-IMEM-1): FETCH fault (code 8), with ERR_PC = that unfetchable PC and ERR_WARP = that warp. |
| ISA-CF-13 | Only conditional branches, JAL, JALR, JOIN and EXIT change control flow other than pc = pc + 4. Only SSY, divergent branches and JOIN change the stack. Only divergent branches and JOIN change the active mask. |
| ISA-CF-14 | Branches, JAL, JALR and JOIN never fault because of their target or resulting PC. A transfer to a misaligned or out-of-IMEM PC (including pc + 4 running past the end of IMEM) completes normally; the fault is raised by ISA-CF-12 when that PC is fetched. A target that is never fetched (for example the pc of a SYNC entry, or the target of a branch no lane takes) causes no fault. |

### 6.1 Programming notes (informative, derived from ISA-CF-1..14)

- A potentially divergent region is bracketed as `ssy L` ... `L: join`. The JOIN
  at L restores the mask saved by the SSY, so every lane that was active at the
  SSY continues after the JOIN, including lanes parked by the break rule.
- The break rule recognizes only a branch whose target equals the pc of the **top**
  stack entry, and only if that entry is SYNC. A branch from inside a nested
  SSY region (or while a DIV entry is on top) to an outer SSY label is handled by
  ISA-CF-5(b) instead, and the lanes that took it rejoin at the inner JOIN, not
  after the outer one. Kernels must not rely on breaking out of more than the
  innermost SSY region.
- A DIV entry pushed with no enclosing SSY region leads, after both paths reach a
  JOIN, to STACK_UNDERFLOW on the second JOIN.

### 6.2 Worked example: loop with two exits (ray-marcher pattern)

```
40000000  ssy   DONE              # push {SYNC, 0x4000001C, 0xFFFFFFFF}
LOOP:
40000004  ...                     # compute dist (branch-free)
40000008  blt   dist, eps, DONE   # exit 1: HIT
4000000C  ...                     # t = t + dist
40000010  blt   tmax, t, DONE     # exit 2: MISS (fxgt(t, tmax))
40000014  addi  s, s, 1
40000018  blt   s, maxs, LOOP     # all active lanes hold the same s: uniform
DONE:
4000001C  join
40000020  ...                     # shade, store, exit
```

| Step | Event | T | N | Rule | Active after | Stack after (top first) |
|---|---|---|---|---|---|---|
| 1 | ssy at 0x40000000 | | | CF-1 | 0xFFFFFFFF | {SYNC, 0x4000001C, 0xFFFFFFFF} |
| 2 | blt at 0x40000008, lanes 0..3 hit | 0x0000000F | 0xFFFFFFF0 | CF-5(a): top is SYNC, top.pc == DONE | 0xFFFFFFF0, pc = 0x4000000C | unchanged (depth 1) |
| 3 | blt at 0x40000010, lanes 4..7 miss | 0x000000F0 | 0xFFFFFF00 | CF-5(a) | 0xFFFFFF00, pc = 0x40000014 | unchanged (depth 1) |
| 4 | blt at 0x40000018, s < maxs | 0xFFFFFF00 | 0 | CF-3 | 0xFFFFFF00, pc = 0x40000004 | unchanged |
| 5 | later iterations park more lanes | | | CF-5(a) | shrinking, never 0 | unchanged (depth 1) |
| 6 | blt at 0x40000008, every remaining active lane hits | = active | 0 | CF-3: pc = DONE | unchanged, pc = 0x4000001C | unchanged |
| 7 | join at 0x4000001C | | | CF-6, SYNC | 0xFFFFFFFF, pc = 0x40000020 | empty |

If instead the remaining lanes exhaust the step budget, the branch at 0x40000018
is uniformly not taken (CF-4) and they reach the JOIN at 0x4000001C by
fall-through, with the same result at step 7. The stack depth never exceeds 1.

### 6.3 Worked example: if/else (DIV path)

```
40000000  ssy   END               # push {SYNC, 0x40000014, 0xFFFFFFFF}
40000004  blt   a, b, ELSE
40000008  ...                     # then-part
4000000C  jal   x0, END
ELSE:
40000010  ...                     # else-part
END:
40000014  join
40000018  ...
```

Lanes 0..15 have a < b (T = 0x0000FFFF), lanes 16..31 do not (N = 0xFFFF0000).

| Step | Event | Rule | Active after | pc after | Stack after (top first) |
|---|---|---|---|---|---|
| 1 | ssy | CF-1 | 0xFFFFFFFF | 0x40000004 | {SYNC, 0x40000014, 0xFFFFFFFF} |
| 2 | blt, divergent; top.pc 0x40000014 != ELSE 0x40000010 | CF-5(b) | 0x0000FFFF | 0x40000010 | {DIV, 0x40000008, 0xFFFF0000}, {SYNC, ...} |
| 3 | else-part runs for lanes 0..15, then join | CF-6, DIV | 0xFFFF0000 | 0x40000008 | {SYNC, 0x40000014, 0xFFFFFFFF} |
| 4 | then-part runs for lanes 16..31, jal to END | CF-7 | 0xFFFF0000 | 0x40000014 | unchanged |
| 5 | join | CF-6, SYNC | 0xFFFFFFFF | 0x40000018 | empty |

Maximum depth 2. If the branch is uniform, no DIV entry is pushed and the single
JOIN pops the SYNC entry. An if without else (`blt a, b, END`) takes the break
rule ISA-CF-5(a) instead: the taken lanes park until the JOIN.

## 7. Faults

| ID | Rule |
|---|---|
| ISA-FAULT-1 | Fault codes (reported in ERR_CODE, `gpu_regs.md`): 1 ILLEGAL_INSTR, 2 MISALIGNED, 3 ACCESS, 4 STACK_OVERFLOW, 5 STACK_UNDERFLOW, 6 NONUNIFORM_JALR, 7 EXIT_STACK_NOT_EMPTY, 8 FETCH, 9 BAD_LAUNCH (raised by the launch logic, REG-LAUNCH-2, not by an instruction). Code 0 means no fault. |
| ISA-FAULT-2 | ILLEGAL_INSTR is raised for every encoding that ISA-BASE-3, ISA-CUST-1..11 call illegal. |
| ISA-FAULT-3 | Any fault ends the launch: STATUS.DONE and STATUS.ERROR are set, and ERR_CODE, ERR_PC and ERR_WARP describe one faulting warp (REG-ERR-*). ERR_PC is the PC of the faulting instruction, except for FETCH, where it is the unfetchable PC (ISA-CF-12). ERR_WARP is the global warp id of that warp. |
| ISA-FAULT-4 | Allowed nondeterminism: if more than one warp faults, which one is reported is implementation-defined. After a faulted launch, the contents of RAM are undefined, because other warps may or may not have executed further instructions. (The faulting instruction itself performs no access, ISA-MEM-11.) DV and the ISS must not compare RAM, or the choice of reported warp, after a faulted launch. For the reported warp, ERR_CODE and ERR_PC are exact: they are the values the rules of this spec give for that warp's fault, so a checker can verify them against the ISS run of the same warp. |

## 8. Timing

| ID | Rule |
|---|---|
| ISA-TIME-1 | This ISA defines no timing. Instruction latencies, issue rates and the interleaving of warps are implementation properties (ADR 0002) and are not architecturally visible, except through CYCLES (REG-CYC-1), which is for measurement only. |

## 9. Open items

None.
