// TinySIMT GPU model for gem5 (ADR 0003 section 2, roadmap G3).
//
// - Controller side: the register block (GPU_BASE) and IMEM (IMEM_BASE) are
//   served by the ISS's Gpu class (gpu_regs.md, memory_map.md), so register
//   and launch behaviour is the ISS's, unchanged.
// - Execution: the ISS Executor runs each warp instruction when it issues
//   (functional-first, TIMING.md T-0.1; ADR 0003 "Main choices").
// - Timing: the issue logic of model/iss/TIMING.md T-1..T-6 (slots, dispatch,
//   round-robin issue, scoreboard, sqrt unit, control latency), except memory:
//   every LW/SW becomes one request per touched BURST_BYTES block (T-5.2) on
//   mem_port, and their timing comes from the gem5 memory system.
// - Data: RAM data is read and written through gem5's functional path (the
//   ISS RamBackend), at issue. A store's timing request carries the burst's
//   contents read at send time, so it writes back what memory already holds.
//   This is exact for programs that follow ISA-MEM-7, LP-DISP-2 and MM-RAM-6
//   (no other agent writes the same burst while the request is in flight).
#ifndef TINYSIMT_GEM5_GPU_MODEL_HH
#define TINYSIMT_GEM5_GPU_MODEL_HH

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "dev/io_device.hh"
#include "mem/port.hh"
#include "mem/port_proxy.hh"
#include "params/TinySimtGpu.hh"
#include "sim/eventq.hh"
#include "tinysimt/iss/gpu.hpp"

namespace gem5
{

class TinySimtGpu : public PioDevice
{
  public:
    PARAMS(TinySimtGpu);
    explicit TinySimtGpu(const Params &p);
    ~TinySimtGpu() override;

    AddrRangeList getAddrRanges() const override;
    Tick read(PacketPtr pkt) override;
    Tick write(PacketPtr pkt) override;
    Port &getPort(const std::string &if_name,
                  PortID idx = InvalidPortID) override;
    void startup() override;

  private:
    // ---- Memory side.
    class MemPort : public RequestPort
    {
      public:
        MemPort(const std::string &name, TinySimtGpu &gpu)
            : RequestPort(name), gpu(gpu)
        {}

      protected:
        bool recvTimingResp(PacketPtr pkt) override;
        void recvReqRetry() override;

      private:
        TinySimtGpu &gpu;
    };

    // ISS RAM storage = gem5 memory, through the functional path.
    class ProxyBackend : public tinysimt::RamBackend
    {
      public:
        explicit ProxyBackend(PortProxy &proxy) : proxy(proxy) {}
        std::uint32_t read(std::uint32_t addr, unsigned n) override;
        void write(std::uint32_t addr, unsigned n, std::uint32_t v) override;

      private:
        PortProxy &proxy;
    };

    // Identifies the load a response belongs to.
    struct LoadState : public Packet::SenderState
    {
        std::uint64_t launch;
        unsigned core;
        unsigned slot;
        std::uint32_t warp;
        unsigned rd;
        std::shared_ptr<std::uint64_t> remaining; // bursts not yet back
        std::uint64_t issued;                     // launch cycle of issue
    };

    // ---- Timing state (TIMING.md T-1..T-6).
    enum class Block { Ready, Control, Dependency, Unit, Memory };
    struct Slot
    {
        std::unique_ptr<tinysimt::Warp> warp;
        std::uint64_t next_issue = 0;
        std::uint64_t release_at = 0;
        std::array<std::uint64_t, 32> reg_ready{};
    };
    struct Core
    {
        std::vector<Slot> slots;
        std::uint64_t port_free = 0;
        std::uint64_t sqrt_free = 0;
        unsigned rr = 0;
    };
    struct Stats
    {
        double issue = 0, busy = 0;
        double stall_control = 0, stall_dependency = 0, stall_unit = 0;
        double stall_memory = 0, stall_no_warp = 0;
        std::uint64_t load_bursts = 0, store_bursts = 0;
        std::uint64_t load_latency_sum = 0; // cycles, issue to data ready
        std::uint64_t loads = 0;
    };

    void busWrite(Addr addr, unsigned size, std::uint32_t data);
    void beginLaunch();
    void endLaunch(const tinysimt::ExecInfo *fault);
    void tick();
    Block blocked(const Core &c, const Slot &s) const;
    void dispatch();
    std::vector<Addr> bursts(const tinysimt::ExecInfo &info) const;
    void issueMemory(unsigned core, unsigned slot,
                     const tinysimt::ExecInfo &info, bool load);
    void trySend();
    void recvResponse(PacketPtr pkt);
    std::uint64_t launchCycle() const;
    void writeOutputs(const tinysimt::ExecInfo *fault);

    MemPort memPort;
    PortProxy proxy;
    ProxyBackend backend;
    tinysimt::Params tp;
    tinysimt::Gpu gpu;
    const Cycles pioLatency;
    RequestorID requestorId;
    EventFunctionWrapper tickEvent;

    // Launch state.
    std::uint64_t launchId = 0;
    Cycles launchStart{0};
    unsigned issueCycles = 0;
    std::vector<Core> cores;
    std::uint64_t now = 0;
    std::uint64_t nextWarp = 0;
    std::uint64_t numWarps = 0;
    std::uint64_t exited = 0;
    std::uint64_t lastExitEnd = 0;
    Stats stats;

    // Memory requests: built at issue, sent in order (one arbiter port).
    std::deque<PacketPtr> pending;
    bool waitingRetry = false;
    std::uint64_t inflight = 0;
};

} // namespace gem5

#endif // TINYSIMT_GEM5_GPU_MODEL_HH
