// TinySIMT GPU model for gem5 (ADR 0003 section 2, roadmap G3). See the header.
#include "tinysimt/gpu_model.hh"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>

#include "base/logging.hh"
#include "base/trace.hh"
#include "mem/packet_access.hh"
#include "sim/sim_exit.hh"
#include "sim/system.hh"

namespace gem5
{

namespace
{

constexpr std::uint64_t kNotReady = std::numeric_limits<std::uint64_t>::max();

tinysimt::Params
loadParams(const TinySimtGpuParams &p)
{
    tinysimt::Params tp = tinysimt::Params::load(p.params_json);
    for (const auto &kv : p.param_overrides) {
        auto eq = kv.find('=');
        fatal_if(eq == std::string::npos, "TinySimtGpu: bad override '%s'",
                 kv);
        tp.set(kv.substr(0, eq), kv.substr(eq + 1));
    }
    tp.validate();
    return tp;
}

std::vector<std::uint8_t>
readFile(const std::string &path)
{
    std::ifstream f(path, std::ios::binary);
    fatal_if(!f, "TinySimtGpu: cannot read %s", path);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
}

} // namespace

// ------------------------------------------------------------ backend

std::uint32_t
TinySimtGpu::ProxyBackend::read(std::uint32_t addr, unsigned n)
{
    std::uint8_t b[4] = {0, 0, 0, 0};
    proxy.readBlob(addr, b, n);
    std::uint32_t v = 0;
    for (unsigned i = 0; i < n; ++i)
        v |= std::uint32_t{b[i]} << (8 * i);
    return v;
}

void
TinySimtGpu::ProxyBackend::write(std::uint32_t addr, unsigned n,
                                 std::uint32_t v)
{
    std::uint8_t b[4];
    for (unsigned i = 0; i < n; ++i)
        b[i] = static_cast<std::uint8_t>(v >> (8 * i));
    proxy.writeBlob(addr, b, n);
}

// --------------------------------------------------------------- setup

TinySimtGpu::TinySimtGpu(const Params &p)
    : PioDevice(p),
      memPort(name() + ".mem_port", *this),
      proxy(memPort, p.system->cacheLineSize()),
      backend(proxy),
      tp(loadParams(p)),
      gpu(tp),
      pioLatency(p.pio_latency),
      requestorId(p.system->getRequestorId(this)),
      tickEvent([this] { tick(); }, name() + ".tick")
{
    gpu.set_ram_backend(&backend);
    gpu.set_external(true);
}

TinySimtGpu::~TinySimtGpu()
{
    for (PacketPtr pkt : pending)
        delete pkt;
}

Port &
TinySimtGpu::getPort(const std::string &if_name, PortID idx)
{
    if (if_name == "mem_port")
        return memPort;
    return PioDevice::getPort(if_name, idx);
}

AddrRangeList
TinySimtGpu::getAddrRanges() const
{
    return {RangeSize(tinysimt::kGpuBase, tinysimt::kGpuWindow),
            RangeSize(tinysimt::kImemBase, tp.imem_size)};
}

void
TinySimtGpu::startup()
{
    PioDevice::startup();
    if (params().direct_kernel.empty())
        return;
    // Direct launch: the LP-STEP sequence through the register interface, as
    // tinysimt_iss does (ADR 0003 section 3), with no controller.
    auto kernel = readFile(params().direct_kernel);
    while (kernel.size() % 4)
        kernel.push_back(0);
    fatal_if(kernel.size() > tp.imem_size,
             "TinySimtGpu: kernel does not fit in IMEM");
    for (std::size_t k = 0; k < kernel.size(); k += 4) {
        std::uint32_t w = std::uint32_t{kernel[k]} |
                          (std::uint32_t{kernel[k + 1]} << 8) |
                          (std::uint32_t{kernel[k + 2]} << 16) |
                          (std::uint32_t{kernel[k + 3]} << 24);
        busWrite(tinysimt::kImemBase + k, 4, w);
    }
    const auto &args = params().direct_args;
    for (std::size_t k = 0; k < args.size(); ++k)
        busWrite(tinysimt::kArgBase + 4 * k, 4, args[k]);
    using namespace tinysimt::reg;
    busWrite(tinysimt::kGpuBase + kKernelPc, 4, tinysimt::kImemBase);
    busWrite(tinysimt::kGpuBase + kNumThreads, 4, params().direct_threads);
    busWrite(tinysimt::kGpuBase + kArgPtr, 4, tinysimt::kArgBase);
    busWrite(tinysimt::kGpuBase + kCtrl, 4, 1);
}

// ------------------------------------------------------ controller bus

Tick
TinySimtGpu::read(PacketPtr pkt)
{
    const unsigned size = pkt->getSize();
    fatal_if(size != 1 && size != 2 && size != 4,
             "TinySimtGpu: %d-byte read at %#x", size, pkt->getAddr());
    std::uint32_t v = gpu.bus_read(pkt->getAddr(), size);
    switch (size) {
      case 1: pkt->setLE<std::uint8_t>(v); break;
      case 2: pkt->setLE<std::uint16_t>(v); break;
      default: pkt->setLE<std::uint32_t>(v); break;
    }
    pkt->makeAtomicResponse();
    return cyclesToTicks(pioLatency);
}

Tick
TinySimtGpu::write(PacketPtr pkt)
{
    const unsigned size = pkt->getSize();
    fatal_if(size != 1 && size != 2 && size != 4,
             "TinySimtGpu: %d-byte write at %#x", size, pkt->getAddr());
    std::uint32_t v = 0;
    switch (size) {
      case 1: v = pkt->getLE<std::uint8_t>(); break;
      case 2: v = pkt->getLE<std::uint16_t>(); break;
      default: v = pkt->getLE<std::uint32_t>(); break;
    }
    busWrite(pkt->getAddr(), size, v);
    pkt->makeAtomicResponse();
    return cyclesToTicks(pioLatency);
}

void
TinySimtGpu::busWrite(Addr addr, unsigned size, std::uint32_t data)
{
    const bool was_busy = gpu.busy();
    gpu.bus_write(static_cast<std::uint32_t>(addr), size, data);
    if (!was_busy && gpu.busy())
        beginLaunch();
    else if (!was_busy && !gpu.busy() &&
             addr == tinysimt::kGpuBase + tinysimt::reg::kCtrl && (data & 1)) {
        // BAD_LAUNCH (REG-LAUNCH-2): DONE|ERROR at START, nothing runs.
        writeOutputs(nullptr);
        if (params().exit_on_done)
            exitSimulationLoopClassic("tinysimt gpu done", 1);
    }
}

// ------------------------------------------------------------- launch

std::uint64_t
TinySimtGpu::launchCycle() const
{
    return static_cast<std::uint64_t>(curCycle() - launchStart);
}

void
TinySimtGpu::beginLaunch()
{
    ++launchId;
    issueCycles = (tinysimt::kWarpSize + tp.lanes - 1) / tp.lanes;
    cores.clear();
    cores.resize(tp.num_cores);
    for (auto &c : cores) {
        c.slots.resize(tp.warps_per_core);
        c.rr = tp.warps_per_core - 1; // first search starts at slot 0
    }
    numWarps = gpu.executor()->ctx().num_warps();
    now = 0;
    nextWarp = 0;
    exited = 0;
    lastExitEnd = 0;
    stats = Stats{};
    // T-2.2: the launch's first cycle is the cycle after START.
    launchStart = curCycle() + Cycles(1);
    schedule(tickEvent, clockEdge(Cycles(1)));
}

void
TinySimtGpu::endLaunch(const tinysimt::ExecInfo *fault)
{
    // T-0.3: a fault ends the launch; requests not yet sent are dropped,
    // responses still in flight are ignored when they arrive.
    for (PacketPtr pkt : pending) {
        delete pkt->popSenderState();
        delete pkt;
    }
    pending.clear();
    gpu.external_finish(fault, now);
    writeOutputs(fault);
    if (params().exit_on_done)
        exitSimulationLoopClassic("tinysimt gpu done", fault ? 1 : 0);
}

// T-2.1, T-2.3.
void
TinySimtGpu::dispatch()
{
    auto *ex = gpu.executor();
    for (unsigned s = 0; s < tp.warps_per_core; ++s) {
        for (auto &c : cores) {
            Slot &sl = c.slots[s];
            if (sl.warp && sl.warp->exited && sl.release_at <= now)
                sl.warp.reset();
            if (!sl.warp && nextWarp < numWarps) {
                sl.warp = ex->make_warp(static_cast<std::uint32_t>(nextWarp++));
                sl.next_issue = now + tp.t_dispatch; // T-2.2
                sl.reg_ready.fill(0);
            }
        }
    }
}

// T-3.5, checked in order. Memory backpressure (T-5.3): a new LW/SW waits
// while more than MEM_QUEUE_BURSTS bursts are queued or in flight.
TinySimtGpu::Block
TinySimtGpu::blocked(const Core &c, const Slot &s) const
{
    if (now < s.next_issue)
        return Block::Control;
    tinysimt::Insn d;
    if (!const_cast<TinySimtGpu *>(this)->gpu.executor()->peek(*s.warp, &d))
        return Block::Ready; // fetch fault: issues and ends the launch
    if ((d.reads_rs1 && s.reg_ready[d.rs1] > now) ||
        (d.reads_rs2 && s.reg_ready[d.rs2] > now) ||
        (d.writes_rd && s.reg_ready[d.rd] > now))
        return Block::Dependency;
    auto u = tinysimt::unit_class(d.op);
    if (u == tinysimt::UnitClass::kSqrt &&
        tp.sqrt_unit == tinysimt::SqrtUnit::kIterative && c.sqrt_free > now)
        return Block::Unit;
    if ((u == tinysimt::UnitClass::kLoad ||
         u == tinysimt::UnitClass::kStore) &&
        pending.size() + inflight > tp.mem_queue_bursts)
        return Block::Memory;
    return Block::Ready;
}

// T-5.2: the distinct BURST_BYTES-aligned blocks touched by the active lanes.
std::vector<Addr>
TinySimtGpu::bursts(const tinysimt::ExecInfo &info) const
{
    std::vector<Addr> ids;
    for (unsigned l = 0; l < tinysimt::kWarpSize; ++l)
        if (info.mem_lanes & (1u << l))
            ids.push_back(info.addr[l] / tp.burst_bytes * tp.burst_bytes);
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}

void
TinySimtGpu::issueMemory(unsigned core, unsigned slot,
                         const tinysimt::ExecInfo &info, bool load)
{
    const auto blocks = bursts(info);
    std::shared_ptr<std::uint64_t> remaining;
    if (load) {
        stats.load_bursts += blocks.size();
        ++stats.loads;
        remaining = std::make_shared<std::uint64_t>(blocks.size());
        if (info.insn.writes_rd)
            cores[core].slots[slot].reg_ready[info.insn.rd] = kNotReady;
    } else {
        stats.store_bursts += blocks.size();
    }
    for (Addr a : blocks) {
        auto req = std::make_shared<Request>(a, tp.burst_bytes, 0,
                                             requestorId);
        auto *pkt = new Packet(req, load ? MemCmd::ReadReq : MemCmd::WriteReq);
        pkt->allocate();
        auto *st = new LoadState;
        st->launch = launchId;
        st->core = core;
        st->slot = slot;
        st->warp = info.warp;
        st->rd = info.insn.writes_rd ? info.insn.rd : 0;
        st->remaining = load ? remaining : nullptr;
        st->issued = now;
        pkt->pushSenderState(st);
        pending.push_back(pkt);
    }
    trySend();
}

void
TinySimtGpu::trySend()
{
    while (!pending.empty() && !waitingRetry) {
        PacketPtr pkt = pending.front();
        if (pkt->isWrite()) {
            // The burst's current contents (the ISS already wrote the
            // store's data at issue): the request writes back what memory
            // holds now.
            std::vector<std::uint8_t> buf(pkt->getSize());
            proxy.readBlob(pkt->getAddr(), buf.data(), buf.size());
            pkt->setData(buf.data());
        }
        if (!memPort.sendTimingReq(pkt)) {
            waitingRetry = true;
            return;
        }
        pending.pop_front();
        ++inflight;
    }
}

bool
TinySimtGpu::MemPort::recvTimingResp(PacketPtr pkt)
{
    gpu.recvResponse(pkt);
    return true;
}

void
TinySimtGpu::MemPort::recvReqRetry()
{
    gpu.waitingRetry = false;
    gpu.trySend();
}

void
TinySimtGpu::recvResponse(PacketPtr pkt)
{
    auto *st = dynamic_cast<LoadState *>(pkt->popSenderState());
    panic_if(!st, "TinySimtGpu: response without sender state");
    panic_if(inflight == 0, "TinySimtGpu: unexpected response");
    --inflight;
    if (st->launch == launchId && gpu.busy() && st->remaining) {
        if (--*st->remaining == 0) {
            Slot &s = cores[st->core].slots[st->slot];
            // T-5.5: the register is ready once all its bursts are back,
            // unless the slot now holds another warp.
            const std::uint64_t ready = launchCycle();
            if (s.warp && s.warp->id == st->warp && st->rd != 0)
                s.reg_ready[st->rd] = ready;
            stats.load_latency_sum += ready - st->issued;
        }
    }
    delete st;
    delete pkt;
}

// One cycle (TIMING.md T-3, T-6). Mirrors TimingScheduler::tick in
// model/iss/src/sched.cpp except for memory (see the header).
void
TinySimtGpu::tick()
{
    dispatch();
    auto *ex = gpu.executor();
    for (unsigned ci = 0; ci < cores.size(); ++ci) {
        Core &c = cores[ci];
        if (c.port_free > now) { // T-1.2
            stats.busy += 1;
            continue;
        }
        const unsigned ns = tp.warps_per_core;
        int pick = -1;
        unsigned resident = 0;
        unsigned counts[5] = {0, 0, 0, 0, 0};
        for (unsigned k = 1; k <= ns; ++k) {
            unsigned si = (c.rr + k) % ns;
            const Slot &s = c.slots[si];
            if (!s.warp || s.warp->exited)
                continue;
            ++resident;
            Block b = blocked(c, s);
            if (b == Block::Ready) {
                pick = static_cast<int>(si);
                break;
            }
            ++counts[static_cast<int>(b)];
        }
        if (pick < 0) { // T-7.4
            if (resident == 0) {
                stats.stall_no_warp += 1;
            } else {
                double inv = 1.0 / resident;
                stats.stall_control += counts[1] * inv;
                stats.stall_dependency += counts[2] * inv;
                stats.stall_unit += counts[3] * inv;
                stats.stall_memory += counts[4] * inv;
            }
            continue;
        }

        Slot &s = c.slots[static_cast<unsigned>(pick)];
        c.rr = static_cast<unsigned>(pick);
        stats.issue += 1;
        tinysimt::ExecInfo info = ex->step(*s.warp);
        if (info.fault != tinysimt::Fault::kNone) { // T-0.3
            ++now;
            endLaunch(&info);
            return;
        }
        const std::uint64_t t = now;
        const unsigned ic = issueCycles;
        c.port_free = t + ic;
        s.next_issue = t + ic; // T-3.3
        const tinysimt::Insn &d = info.insn;
        switch (tinysimt::unit_class(d.op)) {
          case tinysimt::UnitClass::kAlu:
            if (d.writes_rd)
                s.reg_ready[d.rd] = t + tp.l_alu;
            break;
          case tinysimt::UnitClass::kMul:
            if (d.writes_rd)
                s.reg_ready[d.rd] = t + tp.l_mul;
            break;
          case tinysimt::UnitClass::kSqrt:
            if (d.writes_rd)
                s.reg_ready[d.rd] = t + tp.l_sqrt;
            if (tp.sqrt_unit == tinysimt::SqrtUnit::kIterative)
                c.sqrt_free = t + tp.l_sqrt;
            break;
          case tinysimt::UnitClass::kLoad:
            issueMemory(ci, static_cast<unsigned>(pick), info, true);
            break;
          case tinysimt::UnitClass::kStore:
            issueMemory(ci, static_cast<unsigned>(pick), info, false);
            break;
          case tinysimt::UnitClass::kControl: // T-3.4
            if (d.writes_rd)
                s.reg_ready[d.rd] = t + tp.l_alu;
            s.next_issue = t + std::max<std::uint64_t>(ic, tp.l_branch);
            break;
          case tinysimt::UnitClass::kExit: // T-2.3
            s.release_at = t + ic;
            ++exited;
            lastExitEnd = std::max(lastExitEnd, t + ic);
            break;
          case tinysimt::UnitClass::kNone:
            panic("TinySimtGpu: illegal instruction issued without fault");
        }
    }
    ++now;
    gpu.set_external_cycles(now);
    // T-6.1: all warps exited and left the issue port, memory drained.
    if (exited == numWarps && lastExitEnd <= now && pending.empty() &&
        inflight == 0) {
        endLaunch(nullptr);
        return;
    }
    schedule(tickEvent, clockEdge(Cycles(1)));
}

// -------------------------------------------------------------- outputs

void
TinySimtGpu::writeOutputs(const tinysimt::ExecInfo *fault)
{
    (void)fault;
    using namespace tinysimt::reg;
    const auto r = [this](std::uint32_t off) {
        return gpu.bus_read(tinysimt::kGpuBase + off, 4);
    };
    if (!params().result_json.empty()) {
        const auto &es = gpu.exec_stats();
        const std::uint64_t cycles =
            (std::uint64_t{r(kCyclesHi)} << 32) | r(kCyclesLo);
        std::ofstream f(params().result_json);
        fatal_if(!f, "TinySimtGpu: cannot write %s", params().result_json);
        f << std::setprecision(10);
        f << "{\n  \"launch\": {\"index\": " << launchId
          << ", \"status\": " << r(kStatus) << ", \"err_code\": "
          << r(kErrCode) << ", \"err_pc\": " << r(kErrPc)
          << ", \"err_warp\": " << r(kErrWarp) << ", \"cycles\": " << cycles
          << "},\n";
        f << "  \"exec\": {\"warp_instructions\": " << es.warp_insts
          << ", \"thread_instructions\": " << es.thread_insts
          << ", \"simd_efficiency\": "
          << (es.warp_insts ? double(es.thread_insts) /
                                  (32.0 * double(es.warp_insts))
                            : 0.0)
          << "},\n";
        f << "  \"timing\": {\"issue\": " << stats.issue
          << ", \"busy\": " << stats.busy
          << ", \"stall_control\": " << stats.stall_control
          << ", \"stall_dependency\": " << stats.stall_dependency
          << ", \"stall_unit\": " << stats.stall_unit
          << ", \"stall_memory\": " << stats.stall_memory
          << ", \"stall_no_warp\": " << stats.stall_no_warp
          << ", \"load_bursts\": " << stats.load_bursts
          << ", \"store_bursts\": " << stats.store_bursts
          << ", \"loads\": " << stats.loads
          << ", \"load_latency_sum\": " << stats.load_latency_sum << "}\n}\n";
    }
    if (!params().dump_file.empty() && params().dump_len) {
        auto bytes = gpu.dump_ram(static_cast<std::uint32_t>(params().dump_addr),
                                  params().dump_len);
        std::ofstream f(params().dump_file, std::ios::binary);
        fatal_if(!f, "TinySimtGpu: cannot write %s", params().dump_file);
        f.write(reinterpret_cast<const char *>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
    }
}

} // namespace gem5
