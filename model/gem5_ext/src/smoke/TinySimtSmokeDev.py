# TinySIMT gem5 extension: smoke-test MMIO device (ADR 0003, roadmap G1).
# Throwaway: it proves that an EXTRAS SimObject builds and that an MMIO
# device on the shared bus works. It is replaced by the GPU register block.
from m5.objects.Device import BasicPioDevice
from m5.params import *


class TinySimtSmokeDev(BasicPioDevice):
    type = "TinySimtSmokeDev"
    cxx_header = "smoke/smoke_dev.hh"
    cxx_class = "gem5::TinySimtSmokeDev"

    pio_size = Param.Addr(0x1000, "Size of the register window")
