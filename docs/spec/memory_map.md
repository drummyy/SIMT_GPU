# TinySIMT memory map

Status: Decided by the main session under the owner's delegation of 2026-12-17
("You can make any decisions needed about the specs from now through phase 3 as
needed, just go with recommended"). The owner did not decide these items
personally. First version, 2026-12-17. Revision of 2026-12-17 (same delegation):
open items resolved (tohost/fromhost, size constraints, controller IMEM and
unmapped accesses, RAM access during a launch, normative parameters); silicon boot
deferred. Revision of 2026-12-17 (same delegation): IMEM_SIZE is readable by
software at GPU register offset 0x00C (`gpu_regs.md` REG-IMEM-1). Revision of
2026-12-17, decided by the main session under the owner's delegation of
2026-12-17: informative note on MM-IMEM-4 (TSB-DATA-5).

One physical address space, shared by the RV32I/RV32IM controller and the GPU
(CLAUDE.md: "one memory system"). Related specs: `gpu_isa.md` (ISA-*),
`gpu_regs.md` (REG-*), `launch_protocol.md` (LP-*), `raymarch_app.md` (RM-*).

## 1. Parameters and constants

The names and defaults below are normative. `rtl/pkg/tinysimt_pkg.sv` and the
model's parameter file must use them (checked by the owners of those files).

| Name | Value | Kind |
|---|---|---|
| RAM_BASE | 0x8000_0000 | fixed address |
| RAM_SIZE | default 0x0004_0000 (256 KiB); a power of two, >= 0x0004_0000 (MM-RAM-5) | `tinysimt_pkg` parameter |
| GPU_BASE | 0x2000_0000 | fixed address |
| GPU_WINDOW | 0x0000_1000 (4 KiB) | fixed size |
| IMEM_BASE | 0x4000_0000 | fixed address |
| IMEM_SIZE | default 0x0000_4000 (16 KiB); a power of two, >= 0x0000_1000 (MM-IMEM-5) | `tinysimt_pkg` parameter; readable at GPU_BASE + 0x00C (REG-IMEM-1) |
| FB_BASE | 0x8002_0000 | software convention (section 4) |
| ARG_BASE | 0x8003_0000 | software convention (section 4) |

## 2. Address space

| ID | Rule |
|---|---|
| MM-AS-1 | Addresses are 32-bit byte addresses. Memory is little-endian: the byte at address a holds bits [7:0] of the word at a (a 4-aligned). |
| MM-AS-2 | The map has exactly three regions. Every other address is unmapped (MM-ACC-1, MM-ACC-2). |

| Region | Base | Last byte (defaults) | Spec |
|---|---|---|---|
| GPU control registers | GPU_BASE = 0x2000_0000 | 0x2000_0FFF | `gpu_regs.md` |
| GPU instruction memory (IMEM) | IMEM_BASE = 0x4000_0000 | IMEM_BASE + IMEM_SIZE - 1 = 0x4000_3FFF | MM-IMEM-* |
| RAM | RAM_BASE = 0x8000_0000 | RAM_BASE + RAM_SIZE - 1 = 0x8003_FFFF | MM-RAM-* |

## 3. Regions

| ID | Rule |
|---|---|
| MM-RST-1 | The controller's reset PC is 0x8000_0000 (= RAM_BASE). |
| MM-RST-2 | In simulation, the testbench or loader preloads RAM before the controller leaves reset. Spike's default boot also enters at 0x8000_0000, so the same controller image runs on Spike and on the RTL. |
| MM-RAM-1 | RAM occupies RAM_BASE .. RAM_BASE + RAM_SIZE - 1. |
| MM-RAM-2 | The controller may make byte, halfword and word accesses to RAM. |
| MM-RAM-3 | The GPU may make 4-aligned word accesses to RAM only (ISA-MEM-2, ISA-MEM-3, ISA-MEM-4). |
| MM-RAM-4 | The physical realisation of RAM (on-chip SRAM, external memory, or a mix, ADR 0002 A8) does not change this map: every address in MM-RAM-1 behaves as RAM for both agents. |
| MM-RAM-5 | RAM_SIZE is a power of two and at least 0x0004_0000 (256 KiB), the size the software layout of section 4 needs. |
| MM-RAM-6 | The controller may access RAM while a launch is running (STATUS.BUSY = 1). It must not access the framebuffer or the argument block of the running launch; if it does, the values read and the final contents of the accessed addresses are undefined. |
| MM-REG-1 | The GPU control registers occupy GPU_BASE .. GPU_BASE + 0xFFF. Their layout and access rules are `gpu_regs.md`. Only the controller can access them (ISA-MEM-3). |
| MM-IMEM-1 | IMEM occupies IMEM_BASE .. IMEM_BASE + IMEM_SIZE - 1. The GPU only fetches instructions from it (ISA-CF-12); GPU loads and stores to it raise ACCESS (ISA-MEM-3). |
| MM-IMEM-2 | The controller may read IMEM with 4-aligned word reads at any time, including while STATUS.BUSY = 1; a read returns the current content of the addressed word. |
| MM-IMEM-3 | The controller may write IMEM with 4-aligned word writes while STATUS.BUSY = 0. A controller write to IMEM while STATUS.BUSY = 1 is ignored: IMEM is unchanged. |
| MM-IMEM-4 | A controller byte, halfword or misaligned access to IMEM: a write is ignored (IMEM unchanged); a read returns 0x00000000 (all bytes read 0). No bus error is raised. (Informative: the controller traps misaligned accesses and never issues them, `blocks/tsb.md` TSB-DATA-5, so it does not produce the misaligned case. The IMEM behavior above stays as specified.) |
| MM-IMEM-5 | IMEM_SIZE is a power of two and at least 0x0000_1000 (4 KiB). Default 0x0000_4000 (16 KiB). |
| MM-ACC-1 | A controller access to an unmapped address (MM-AS-2) is a SoC interconnect rule, not a core property: a read returns 0x00000000, a write is ignored, and no bus error is raised. |
| MM-ACC-2 | A GPU load or store to any address outside RAM (unmapped, GPU registers or IMEM) raises ACCESS (code 3, ISA-MEM-3). |

## 4. Software layout convention (not hardware)

These addresses are conventions shared by the controller software, the GPU
kernels, the ISS and the testbench. The hardware does not enforce them. They need
the first 0x0004_0000 bytes of RAM (MM-RAM-5).

| ID | Range | Use |
|---|---|---|
| MM-SW-1 | 0x8000_0000 .. 0x8001_FFFF | controller code and data (including `tohost`/`fromhost`, MM-SIM-1) |
| MM-SW-2 | FB_BASE = 0x8002_0000 .. 0x8002_FFFF | framebuffer (RM-FB-3). RM_BENCH uses 128 * 128 * 4 = 0x1_0000 bytes (all of it); RM_DV uses 32 * 32 * 4 = 0x1000 bytes. |
| MM-SW-3 | ARG_BASE = 0x8003_0000 | kernel argument blocks (LP-RM-2) |
| MM-SW-4 | top of RAM (RAM_BASE + RAM_SIZE) downward | controller stack |
| MM-SW-5 | IMEM_BASE = 0x4000_0000 | the ray-marcher kernel is linked and loaded here (LP-RM-5) |

## 5. Simulation-only conventions

None of these is decoded by hardware. They are used by Spike and by the RTL
testbench.

| ID | Rule |
|---|---|
| MM-SIM-1 | The controller image contains two 64-bit, 8-byte-aligned doublewords, `tohost` and `fromhost`, placed by the controller's linker script (their addresses are the ELF symbols `tohost` and `fromhost`). This layout is HTIF-compatible with Spike. |
| MM-SIM-2 | RV32 software writes only the low word of `tohost` (address `tohost`), with the HTIF exit encoding: 1 = pass; (code << 1) \| 1 with code != 0 = fail with that code. The high word (address `tohost` + 4) stays 0. |
| MM-SIM-3 | The RTL testbench acts on any write of a nonzero value to the low word of `tohost`, decoding it by MM-SIM-2. |
| MM-SIM-4 | `fromhost` exists and is unused. HTIF console output is not used in this version. |
| MM-SIM-5 | For Spike runs, a test harness may use Spike's memory-signature dump (ELF symbols `begin_signature` and `end_signature`) to extract the framebuffer. This is simulation-only. |

## 6. Deferred (not needed before RTL)

1. **Boot on silicon.** MM-RST-2 defines only the simulation preload. How code
   reaches RAM on real hardware (boot ROM, external loader, debug port) is
   deferred to the SoC / physical-design phase.

## 7. Open items

None.
