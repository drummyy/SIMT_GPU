// TinySIMT tohost monitor for gem5 (ADR 0003, roadmap G3).
//
// A pass-through between the memory bus and RAM. The controller images end a
// run by writing tohost (MM-SIM-1..3), which lives in RAM, so the monitor
// watches every timing and atomic write: a write that sets the low word of
// tohost to a nonzero value ends the simulation with that value as the exit
// code (HTIF encoding, MM-SIM-2: 1 = pass, (c << 1) | 1 = fail c). Before
// exiting it writes [sig_begin, sig_end) in Spike's +signature-granularity=4
// format (one 32-bit word per line, 8 hex digits), so the same flow scripts
// read gem5 and Spike runs. Functional accesses (the ELF loader) are only
// forwarded.
#ifndef TINYSIMT_GEM5_TOHOST_HH
#define TINYSIMT_GEM5_TOHOST_HH

#include "mem/port.hh"
#include "params/TinySimtTohost.hh"
#include "sim/sim_object.hh"

namespace gem5
{

class TinySimtTohost : public SimObject
{
  public:
    PARAMS(TinySimtTohost);
    explicit TinySimtTohost(const Params &p);
    Port &getPort(const std::string &if_name,
                  PortID idx = InvalidPortID) override;
    void init() override;

  private:
    class CpuSidePort : public ResponsePort
    {
      public:
        CpuSidePort(const std::string &n, TinySimtTohost &m)
            : ResponsePort(n), mon(m)
        {}
        AddrRangeList getAddrRanges() const override;

      protected:
        bool recvTimingReq(PacketPtr pkt) override;
        Tick recvAtomic(PacketPtr pkt) override;
        void recvFunctional(PacketPtr pkt) override;
        void recvRespRetry() override;

      private:
        TinySimtTohost &mon;
    };

    class MemSidePort : public RequestPort
    {
      public:
        MemSidePort(const std::string &n, TinySimtTohost &m)
            : RequestPort(n), mon(m)
        {}

      protected:
        bool recvTimingResp(PacketPtr pkt) override;
        void recvReqRetry() override;
        void recvRangeChange() override;

      private:
        TinySimtTohost &mon;
    };

    void inspect(PacketPtr pkt);
    void dumpSignature();

    CpuSidePort cpuSide;
    MemSidePort memSide;
    bool exiting = false;
};

} // namespace gem5

#endif // TINYSIMT_GEM5_TOHOST_HH
