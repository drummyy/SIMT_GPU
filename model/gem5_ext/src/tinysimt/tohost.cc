// TinySIMT tohost monitor for gem5 (ADR 0003, roadmap G3). See the header.
#include "tinysimt/tohost.hh"

#include <cstdio>
#include <fstream>
#include <vector>

#include "base/logging.hh"
#include "mem/packet_access.hh"
#include "mem/port_proxy.hh"
#include "sim/sim_exit.hh"

namespace gem5
{

TinySimtTohost::TinySimtTohost(const Params &p)
    : SimObject(p), cpuSide(name() + ".cpu_side", *this),
      memSide(name() + ".mem_side", *this)
{
    fatal_if(p.tohost_addr % 8 != 0,
             "TinySimtTohost: tohost must be 8-byte aligned (MM-SIM-1)");
}

Port &
TinySimtTohost::getPort(const std::string &if_name, PortID idx)
{
    if (if_name == "cpu_side")
        return cpuSide;
    if (if_name == "mem_side")
        return memSide;
    return SimObject::getPort(if_name, idx);
}

void
TinySimtTohost::init()
{
    SimObject::init();
    fatal_if(!cpuSide.isConnected() || !memSide.isConnected(),
             "TinySimtTohost: both ports must be connected");
    cpuSide.sendRangeChange();
}

AddrRangeList
TinySimtTohost::CpuSidePort::getAddrRanges() const
{
    return mon.memSide.getAddrRanges();
}

// A write overlapping the low word of tohost with a nonzero result there.
void
TinySimtTohost::inspect(PacketPtr pkt)
{
    if (exiting || !pkt->isWrite() || !pkt->hasData())
        return;
    const Addr lo = params().tohost_addr;
    const Addr a = pkt->getAddr();
    const Addr end = a + pkt->getSize();
    if (end <= lo || a >= lo + 4)
        return;
    // MM-SIM-2: RV32 software writes the whole low word with one sw.
    fatal_if(a != lo || pkt->getSize() < 4,
             "TinySimtTohost: partial write to tohost (%#x, %d bytes)", a,
             pkt->getSize());
    const std::uint32_t v = pkt->getLE<std::uint32_t>();
    if (v == 0)
        return;
    exiting = true;
    dumpSignature();
    exitSimulationLoopClassic("tinysimt tohost", static_cast<int>(v));
}

void
TinySimtTohost::dumpSignature()
{
    const auto &p = params();
    if (p.sig_file.empty() || p.sig_end <= p.sig_begin)
        return;
    std::vector<std::uint8_t> buf(p.sig_end - p.sig_begin);
    PortProxy proxy(memSide, 64);
    proxy.readBlob(p.sig_begin, buf.data(), buf.size());
    std::ofstream f(p.sig_file);
    fatal_if(!f, "TinySimtTohost: cannot write %s", p.sig_file);
    char line[16];
    for (std::size_t k = 0; k + 3 < buf.size(); k += 4) {
        std::uint32_t w = std::uint32_t{buf[k]} |
                          (std::uint32_t{buf[k + 1]} << 8) |
                          (std::uint32_t{buf[k + 2]} << 16) |
                          (std::uint32_t{buf[k + 3]} << 24);
        std::snprintf(line, sizeof(line), "%08x\n", w);
        f << line;
    }
}

bool
TinySimtTohost::CpuSidePort::recvTimingReq(PacketPtr pkt)
{
    // Inspect before forwarding: the memory turns the packet into a response.
    const bool is_write = pkt->isWrite();
    Addr a = pkt->getAddr();
    unsigned n = pkt->getSize();
    std::uint32_t v = 0;
    bool hit = false;
    const Addr lo = mon.params().tohost_addr;
    if (is_write && pkt->hasData() && a == lo && n >= 4) {
        v = pkt->getLE<std::uint32_t>();
        hit = true;
    }
    if (!mon.memSide.sendTimingReq(pkt))
        return false;
    if (hit && v != 0 && !mon.exiting) {
        mon.exiting = true;
        mon.dumpSignature();
        exitSimulationLoopClassic("tinysimt tohost", static_cast<int>(v));
    } else if (is_write && !hit && a < lo + 4 && a + n > lo) {
        fatal("TinySimtTohost: partial write to tohost (%#x, %d bytes)", a, n);
    }
    return true;
}

Tick
TinySimtTohost::CpuSidePort::recvAtomic(PacketPtr pkt)
{
    Tick t = mon.memSide.sendAtomic(pkt);
    mon.inspect(pkt);
    return t;
}

void
TinySimtTohost::CpuSidePort::recvFunctional(PacketPtr pkt)
{
    mon.memSide.sendFunctional(pkt);
}

void
TinySimtTohost::CpuSidePort::recvRespRetry()
{
    mon.memSide.sendRetryResp();
}

bool
TinySimtTohost::MemSidePort::recvTimingResp(PacketPtr pkt)
{
    return mon.cpuSide.sendTimingResp(pkt);
}

void
TinySimtTohost::MemSidePort::recvReqRetry()
{
    mon.cpuSide.sendRetryReq();
}

void
TinySimtTohost::MemSidePort::recvRangeChange()
{
    mon.cpuSide.sendRangeChange();
}

} // namespace gem5
