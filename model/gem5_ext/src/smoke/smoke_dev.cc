// TinySIMT gem5 extension: smoke-test MMIO device (ADR 0003, roadmap G1).
#include "smoke/smoke_dev.hh"

#include <iostream>

#include "base/logging.hh"
#include "mem/packet_access.hh"
#include "sim/sim_exit.hh"

namespace gem5
{

TinySimtSmokeDev::TinySimtSmokeDev(const Params &p)
    : BasicPioDevice(p, p.pio_size)
{
}

Tick
TinySimtSmokeDev::read(PacketPtr pkt)
{
    const Addr off = pkt->getAddr() - pioAddr;
    panic_if(pkt->getSize() != 4, "smoke dev: %d-byte read at 0x%x",
             pkt->getSize(), off);
    uint32_t value = 0;
    if (off == 0x000) {
        value = ID_VALUE;
    } else if (off == 0x004) {
        value = scratch;
    }
    pkt->setLE<uint32_t>(value);
    pkt->makeAtomicResponse();
    return pioDelay;
}

Tick
TinySimtSmokeDev::write(PacketPtr pkt)
{
    const Addr off = pkt->getAddr() - pioAddr;
    panic_if(pkt->getSize() != 4, "smoke dev: %d-byte write at 0x%x",
             pkt->getSize(), off);
    const uint32_t value = pkt->getLE<uint32_t>();
    if (off == 0x004) {
        scratch = value;
    } else if (off >= 0x010 && off <= 0x01C) {
        std::cout << "smoke-dev: LOG" << (off - 0x010) / 4 << " = " << value
                  << " (0x" << std::hex << value << std::dec << ")"
                  << std::endl;
    } else if (off == 0x020) {
        exitSimulationLoopClassic("tinysimt smoke exit", static_cast<int>(value));
    }
    pkt->makeAtomicResponse();
    return pioDelay;
}

} // namespace gem5
