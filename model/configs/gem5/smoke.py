# TinySIMT gem5 smoke test (ADR 0003 section 2.6, roadmap G1).
#
# Checks the gem5 facts ADR 0003 relies on:
#   - an RV32 (RVI20U32 + Zicsr + Zicntr) bare-metal program boots at RAM_BASE
#     on the controller CPU model (MinorCPU by default, ADR 0003 Q2);
#   - a SimObject built with EXTRAS (TinySimtSmokeDev) works as an MMIO device
#     on the shared memory bus at GPU_BASE.
# The program checks itself and ends the run through the device's EXIT register.
#
# Usage: gem5.opt smoke.py --elf smoke.elf [--cpu minor|timing]
# Exit status: 0 = pass, 1 = fail or the program did not finish.
# With --expect-fail-code N: 0 only if the program fails with code N.
import argparse
import sys

import m5
from m5.objects import *

RAM_BASE = 0x80000000
RAM_SIZE = 0x40000  # 256 KiB (memory_map.md)
GPU_BASE = 0x20000000  # the smoke device stands in for the GPU registers
GPU_WINDOW = 0x1000

parser = argparse.ArgumentParser()
parser.add_argument("--elf", required=True)
parser.add_argument("--cpu", choices=["minor", "timing"], default="minor")
parser.add_argument("--max-ticks", type=int, default=10**10)
parser.add_argument(
    "--expect-fail-code",
    type=int,
    default=0,
    help="known-failing variant: pass only if the program fails with this code",
)
args = parser.parse_args()

system = System()
system.clk_domain = SrcClockDomain(
    clock="100MHz", voltage_domain=VoltageDomain()
)
system.mem_mode = "timing"
system.mem_ranges = [AddrRange(RAM_BASE, size=RAM_SIZE)]
system.workload = RiscvBareMetal(bootloader=args.elf)

cpu_class = RiscvMinorCPU if args.cpu == "minor" else RiscvTimingSimpleCPU
system.cpu = cpu_class()
system.cpu.isa = [
    RiscvISA(
        riscv_profile="RVI20U32",
        extra_extensions=["Zicsr", "Zicntr"],
        privilege_mode_set="M",
    )
]
system.cpu.createInterruptController()
system.cpu.createThreads()

system.membus = SystemXBar()
system.cpu.icache_port = system.membus.cpu_side_ports
system.cpu.dcache_port = system.membus.cpu_side_ports
system.cpu.mmu.connectWalkerPorts(
    system.membus.cpu_side_ports, system.membus.cpu_side_ports
)

system.ram = SimpleMemory(range=system.mem_ranges[0])
system.ram.port = system.membus.mem_side_ports

system.smoke = TinySimtSmokeDev(pio_addr=GPU_BASE, pio_size=GPU_WINDOW)
system.smoke.pio = system.membus.mem_side_ports

system.system_port = system.membus.cpu_side_ports

root = Root(full_system=True, system=system)
m5.instantiate()

print(f"smoke: cpu={args.cpu} elf={args.elf}")
event = m5.simulate(args.max_ticks)
cause = event.getCause()
code = event.getCode()
print(f"smoke: exit cause '{cause}', code {code}, tick {m5.curTick()}")

if args.expect_fail_code:
    expected = (args.expect_fail_code << 1) | 1
    if cause == "tinysimt smoke exit" and code == expected:
        print(f"smoke: known-failing variant failed as expected (code {args.expect_fail_code})")
        sys.exit(0)
    print(f"smoke: FAIL, known-failing variant did not fail with code {args.expect_fail_code}")
    sys.exit(1)
if cause == "tinysimt smoke exit" and code == 1:
    print("smoke: PASS")
    sys.exit(0)
if cause == "tinysimt smoke exit":
    print(f"smoke: FAIL, program fail code {code >> 1}")
else:
    print("smoke: FAIL, program did not reach EXIT")
sys.exit(1)
