# TinySIMT gem5 extension (ADR 0003, roadmap G3).
from m5.objects.Device import PioDevice
from m5.params import *
from m5.proxy import *
from m5.SimObject import SimObject


class TinySimtGpu(PioDevice):
    """The TinySIMT GPU: register block (GPU_BASE) and IMEM (IMEM_BASE) on the
    controller bus, warp execution by the ISS, timing per model/iss/TIMING.md
    with RAM traffic as real memory requests on mem_port (ADR 0003 section 2)."""

    type = "TinySimtGpu"
    cxx_header = "tinysimt/gpu_model.hh"
    cxx_class = "gem5::TinySimtGpu"

    mem_port = RequestPort("LSU port to the shared memory system (RAM)")

    params_json = Param.String("TinySIMT parameter file (tinysimt_params.json)")
    param_overrides = VectorParam.String(
        [], "Parameter overrides, NAME=VALUE (as tinysimt_iss --param)"
    )
    pio_latency = Param.Cycles(1, "Controller register/IMEM access latency")

    # Direct launch (ISS-matched cross-check, ADR 0003 section 3): at startup
    # the model loads the kernel and arguments itself (loader backdoor,
    # MM-RST-2) and starts one launch, with no controller involved.
    direct_kernel = Param.String("", "Kernel image for a direct launch")
    direct_threads = Param.UInt32(0, "NUM_THREADS of the direct launch")
    direct_args = VectorParam.UInt32([], "Argument words at ARG_BASE")
    exit_on_done = Param.Bool(False, "End the simulation when a launch ends")

    # Outputs written when a launch ends (empty: not written).
    result_json = Param.String("", "Launch statistics (JSON)")
    dump_addr = Param.Addr(0, "RAM address to dump when a launch ends")
    dump_len = Param.UInt32(0, "Bytes to dump")
    dump_file = Param.String("", "Dump file")


class TinySimtTohost(SimObject):
    """Pass-through between the bus and RAM. Ends the simulation when the
    controller writes a nonzero value to the low word of tohost (MM-SIM-2/3)
    and writes the signature region in Spike's +signature-granularity=4
    format."""

    type = "TinySimtTohost"
    cxx_header = "tinysimt/tohost.hh"
    cxx_class = "gem5::TinySimtTohost"

    cpu_side = ResponsePort("From the bus")
    mem_side = RequestPort("To RAM")
    tohost_addr = Param.Addr("Address of the tohost doubleword (ELF symbol)")
    sig_begin = Param.Addr(0, "begin_signature (0: no dump)")
    sig_end = Param.Addr(0, "end_signature")
    sig_file = Param.String("", "Signature output file")
