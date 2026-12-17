#!/usr/bin/env python3
"""Instruction-legality check for TinySIMT GPU kernel images (flow script).

Decodes every 32-bit word of a flat kernel binary against the legal set of
docs/spec/gpu_isa.md: ISA-BASE-1..3 (RV32I subset + MUL) and ISA-CUST-1..11
(CUSTOM_0 encodings, including the must-be-zero fields). Any other encoding is
reported with its offset and the script exits 1.

It also cross-checks the decode against `riscv64-elf-objdump` when given the ELF:
every non-custom word must disassemble to the mnemonic decoded here, so the
check does not rest on one decoder alone.

Usage: check_legal.py KERNEL.bin [KERNEL.elf]
"""
import re
import subprocess
import sys

CUSTOM_0 = 0x0B

BRANCH = {0: "beq", 1: "bne", 4: "blt", 5: "bge", 6: "bltu", 7: "bgeu"}
OPIMM = {0: "addi", 2: "slti", 3: "sltiu", 4: "xori", 6: "ori", 7: "andi"}
OP_F7_0 = {0: "add", 1: "sll", 2: "slt", 3: "sltu", 4: "xor", 5: "srl", 6: "or", 7: "and"}
OP_F7_20 = {0: "sub", 5: "sra"}
CUST_R = {0: "fxmul", 1: "fxsqrt", 2: "fxrsqrt", 3: "min", 4: "max"}


def decode(w):
    """Return the mnemonic of a legal encoding, or None if illegal."""
    op = w & 0x7F
    rd = (w >> 7) & 0x1F
    f3 = (w >> 12) & 0x7
    rs1 = (w >> 15) & 0x1F
    rs2 = (w >> 20) & 0x1F
    f7 = (w >> 25) & 0x7F
    imm12 = (w >> 20) & 0xFFF
    if op & 0x3 != 0x3:
        return None
    if op == 0x37:
        return "lui"
    if op == 0x17:
        return "auipc"
    if op == 0x6F:
        return "jal"
    if op == 0x67:
        return "jalr" if f3 == 0 else None
    if op == 0x63:
        return BRANCH.get(f3)
    if op == 0x03:
        return "lw" if f3 == 2 else None
    if op == 0x23:
        return "sw" if f3 == 2 else None
    if op == 0x13:
        if f3 in OPIMM:
            return OPIMM[f3]
        if f3 == 1:
            return "slli" if f7 == 0 else None  # imm[11:5] = 0 (shamt[5] = 0)
        if f3 == 5:
            return {0x00: "srli", 0x20: "srai"}.get(f7)
        return None
    if op == 0x33:
        if f7 == 0:
            return OP_F7_0[f3]
        if f7 == 0x20:
            return OP_F7_20.get(f3)
        if f7 == 0x01:
            return "mul" if f3 == 0 else None  # MULH*, DIV*, REM* illegal
        return None
    if op == CUSTOM_0:
        if f3 == 0:  # SSY, B-type, rs1 = rs2 = 0
            return "ssy" if rs1 == 0 and rs2 == 0 else None
        if f3 == 1:  # R-type
            name = CUST_R.get(f7)
            if name in ("fxsqrt", "fxrsqrt") and rs2 != 0:
                return None
            return name
        if f3 == 2:  # SREG, rs1 = 0, id 0..4
            return "sreg" if rs1 == 0 and imm12 <= 4 else None
        if f3 == 3:  # JOIN / EXIT, rd = rs1 = 0
            if rd != 0 or rs1 != 0:
                return None
            return {0: "join", 1: "exit"}.get(imm12)
        return None
    return None


def objdump_mnemonics(elf):
    out = subprocess.run(
        ["riscv64-elf-objdump", "-d", "-M", "no-aliases,numeric", elf],
        check=True, capture_output=True, text=True).stdout
    res = {}
    pat = re.compile(r"^\s*([0-9a-f]+):\s+([0-9a-f]{8})\s+(\S+)")
    for line in out.splitlines():
        m = pat.match(line)
        if m:
            res[int(m.group(1), 16)] = (int(m.group(2), 16), m.group(3))
    return res


def main():
    if len(sys.argv) not in (2, 3):
        print(__doc__)
        return 2
    data = open(sys.argv[1], "rb").read()
    if len(data) == 0 or len(data) % 4:
        print(f"check_legal: {sys.argv[1]}: size {len(data)} is not a positive multiple of 4")
        return 1
    words = [int.from_bytes(data[k:k + 4], "little") for k in range(0, len(data), 4)]
    dis = objdump_mnemonics(sys.argv[2]) if len(sys.argv) == 3 else None
    bad = 0
    used = {}
    for n, w in enumerate(words):
        off = 4 * n
        name = decode(w)
        if name is None:
            print(f"check_legal: ILLEGAL word 0x{w:08x} at offset 0x{off:04x}")
            bad += 1
            continue
        used[name] = used.get(name, 0) + 1
        if dis is not None and (w & 0x7F) != CUSTOM_0:
            ent = [v for k, v in dis.items() if (k & 0xFFFF) == off]
            if not ent or ent[0][0] != w or ent[0][1] != name:
                print(f"check_legal: decode/objdump mismatch at 0x{off:04x}: "
                      f"0x{w:08x} decoded {name}, objdump {ent[0] if ent else None}")
                bad += 1
    if bad:
        print(f"check_legal: {sys.argv[1]}: FAIL ({bad} problem(s))")
        return 1
    summary = " ".join(f"{k}={used[k]}" for k in sorted(used))
    print(f"check_legal: {sys.argv[1]}: OK, {len(words)} instructions ({summary})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
