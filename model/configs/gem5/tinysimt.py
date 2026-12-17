# TinySIMT gem5 platform (ADR 0003, roadmap G3/G4).
#
# One shared memory system (ADR 0003 section 2.4): RAM (memory_map.md) behind
# one bus, which is the single arbiter for the controller and every GPU core.
# The GPU (TinySimtGpu) serves GPU_BASE and IMEM_BASE on the same bus.
#
# Modes:
#   direct  GPU only. The GPU model loads the kernel and starts one launch
#           itself (no controller). Used for the ISS-matched cross-check
#           (ADR 0003 section 3).
#   soc     Controller (MinorCPU, ADR 0003 Q2) runs a controller image from
#           sw/controller (GPU launch image or CPU-only ray marcher). The run
#           ends at the tohost write (MM-SIM-2/3); the signature region is
#           written in Spike's format.
#
# Memory timing comes from the parameter file: RAM latency L_MEM cycles,
# bandwidth BURST_BYTES per BURST_CYCLES; the bus adds no latency. These are
# the ISS timing-model placeholders (TIMING.md T-5), not measurements.
#
# Every run writes OUTDIR/run.json: the result and its provenance (ADR 0003
# section 5).
import argparse
import hashlib
import json
import os
import subprocess
import sys

import m5
from m5.objects import *

MODEL_VERSION = "gem5ext-0.1.0"
CLOCK_HZ = 100_000_000  # one cycle = 10 ns; all figures are in cycles
CYCLE_NS = 1e9 / CLOCK_HZ

RAM_BASE = 0x80000000
FB_BASE = 0x80020000
ARG_BASE = 0x80030000
IMEM_BASE = 0x40000000

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, "..", "..", ".."))

ap = argparse.ArgumentParser()
ap.add_argument("--mode", choices=["direct", "soc"], required=True)
ap.add_argument("--params", default=os.path.join(root, "model", "configs",
                                                 "tinysimt_params.json"))
ap.add_argument("--param", action="append", default=[],
                help="override NAME=VALUE (as tinysimt_iss --param)")
ap.add_argument("--kernel", help="direct: kernel image (flat, IMEM offset 0)")
ap.add_argument("--rm", type=int, choices=[32, 128],
                help="direct: ray-marcher launch (LP-RM-1..5)")
ap.add_argument("--elf", help="soc: controller image")
ap.add_argument("--isa", choices=["rv32i", "rv32im"], default="rv32im",
                help="soc: controller ISA (gem5 decodes M either way)")
ap.add_argument("--git-commit", default="unknown")
ap.add_argument("--git-dirty", default="unknown")
ap.add_argument("--gem5-version", default="unknown")
ap.add_argument("--max-ticks", type=int, default=10**15)
args = ap.parse_args()
outdir = m5.options.outdir


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        h.update(f.read())
    return h.hexdigest()


# ---- parameters (the same file and override syntax as the ISS)
with open(args.params) as f:
    pj = json.load(f)
values = {}
for sect in ("constants", "params", "timing"):
    for k, v in pj[sect].items():
        values[k] = v["value"]
for kv in args.param:
    k, v = kv.split("=", 1)
    values[k] = type(values[k])(v) if k in values else v

L_MEM = int(values["L_MEM"])
BURST_BYTES = int(values["BURST_BYTES"])
BURST_CYCLES = int(values["BURST_CYCLES"])
RAM_SIZE = int(values["RAM_SIZE"])

# ---- system
system = System()
system.clk_domain = SrcClockDomain(
    clock=f"{CLOCK_HZ}Hz", voltage_domain=VoltageDomain()
)
system.mem_mode = "timing"
system.mem_ranges = [AddrRange(RAM_BASE, size=RAM_SIZE)]
system.cache_line_size = BURST_BYTES

system.membus = NoncoherentXBar(
    frontend_latency=0, forward_latency=0, response_latency=0,
    width=BURST_BYTES,
)
system.system_port = system.membus.cpu_side_ports

bandwidth = int(BURST_BYTES * CLOCK_HZ / BURST_CYCLES)
system.ram = SimpleMemory(
    range=system.mem_ranges[0],
    latency=f"{L_MEM * CYCLE_NS}ns",
    bandwidth=f"{bandwidth}B/s",
)

gpu_kw = dict(params_json=args.params, param_overrides=args.param)
gpu_kw["result_json"] = os.path.join(outdir, "gpu_launch.json")

binaries = {}
if args.mode == "direct":
    if not args.kernel or not args.rm:
        sys.exit("direct mode needs --kernel and --rm")
    w = args.rm
    log2w = {32: 5, 128: 7}[w]
    gpu_kw.update(
        direct_kernel=args.kernel, direct_threads=w * w,
        direct_args=[FB_BASE, w, log2w], exit_on_done=True,
        dump_addr=FB_BASE, dump_len=w * w * 4,
        dump_file=os.path.join(outdir, f"fb_{w}.bin"),
    )
    binaries["kernel"] = {"file": args.kernel, "sha256": sha256_file(args.kernel)}
    system.ram.port = system.membus.mem_side_ports
else:
    if not args.elf:
        sys.exit("soc mode needs --elf")
    syms = {}
    nm = subprocess.run(["riscv64-elf-nm", args.elf], check=True,
                        capture_output=True, text=True).stdout
    for line in nm.splitlines():
        parts = line.split()
        if len(parts) == 3:
            syms[parts[2]] = int(parts[0], 16)
    for s in ("tohost", "begin_signature", "end_signature"):
        if s not in syms:
            sys.exit(f"{args.elf}: no symbol {s}")
    binaries["controller"] = {"file": args.elf, "sha256": sha256_file(args.elf)}

    system.workload = RiscvBareMetal(bootloader=args.elf)
    system.cpu = RiscvMinorCPU()
    ext = ["Zicsr", "Zicntr"] + (["M"] if args.isa == "rv32im" else [])
    system.cpu.isa = [RiscvISA(riscv_profile="RVI20U32",
                               extra_extensions=ext,
                               privilege_mode_set="M")]
    # Everything outside RAM (GPU registers, IMEM, unmapped space) is device
    # space: uncacheable and strictly ordered, so the CPU never buffers or
    # forwards those accesses (a STATUS poll must reach the GPU every time).
    system.cpu.mmu.pma_checker = PMAChecker(uncacheable=[
        AddrRange(0, size=RAM_BASE),
        AddrRange(RAM_BASE + RAM_SIZE, size=2**32 - (RAM_BASE + RAM_SIZE)),
    ])
    system.cpu.createInterruptController()
    system.cpu.createThreads()
    system.cpu.icache_port = system.membus.cpu_side_ports
    system.cpu.dcache_port = system.membus.cpu_side_ports
    system.cpu.mmu.connectWalkerPorts(system.membus.cpu_side_ports,
                                      system.membus.cpu_side_ports)

    system.tohost = TinySimtTohost(
        tohost_addr=syms["tohost"],
        sig_begin=syms["begin_signature"], sig_end=syms["end_signature"],
        sig_file=os.path.join(outdir, "signature.txt"),
    )
    system.tohost.cpu_side = system.membus.mem_side_ports
    system.ram.port = system.tohost.mem_side

    # MM-ACC-1: an unmapped controller access reads 0, writes are ignored.
    system.unmapped = IsaFake(pio_addr=0, pio_size=2**32, ret_data8=0,
                              ret_data16=0, ret_data32=0, ret_data64=0,
                              update_data=False)
    system.membus.default = system.unmapped.pio

system.gpu = TinySimtGpu(**gpu_kw)
system.gpu.pio = system.membus.mem_side_ports
system.gpu.mem_port = system.membus.cpu_side_ports

root_obj = Root(full_system=(args.mode == "soc"), system=system)

# ---- provenance (ADR 0003 section 5)
cfg = {
    "mode": args.mode, "params": values, "overrides": args.param,
    "rm": args.rm, "isa": args.isa if args.mode == "soc" else None,
    "clock_hz": CLOCK_HZ, "config_script_sha256": sha256_file(__file__),
}
config_hash = hashlib.sha256(
    json.dumps(cfg, sort_keys=True).encode()).hexdigest()

m5.instantiate()
event = m5.simulate(args.max_ticks)
cause, code = event.getCause(), event.getCode()
ticks = m5.curTick()

run = {
    "provenance": {
        "model_version": MODEL_VERSION, "iss_version": "iss-0.1.0",
        "gem5_version": args.gem5_version, "config_hash": config_hash,
        "git_commit": args.git_commit, "git_dirty": args.git_dirty,
        "binaries": binaries, "calibrated": False,
        "controller_timing": "unspecified (MinorCPU defaults, ADR 0003 Q2)"
        if args.mode == "soc" else None,
    },
    "config": cfg,
    "exit": {"cause": cause, "code": code,
             "cycles": int(ticks // int(1e12 / CLOCK_HZ))},
}
gpu_json = gpu_kw["result_json"]
if os.path.exists(gpu_json):
    with open(gpu_json) as f:
        run["gpu"] = json.load(f)
with open(os.path.join(outdir, "run.json"), "w") as f:
    json.dump(run, f, indent=2, sort_keys=True)
    f.write("\n")

print(f"tinysimt: mode={args.mode} exit cause '{cause}' code {code}")
if args.mode == "direct":
    g = run.get("gpu", {}).get("launch", {})
    print(f"tinysimt: STATUS={g.get('status')} CYCLES={g.get('cycles')}")
    ok = cause == "tinysimt gpu done" and code == 0
else:
    ok = cause == "tinysimt tohost" and code == 1
sys.exit(0 if ok else 1)
