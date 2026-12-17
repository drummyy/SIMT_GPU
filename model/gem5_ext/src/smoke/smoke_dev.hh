// TinySIMT gem5 extension: smoke-test MMIO device (ADR 0003, roadmap G1).
//
// Register window (32-bit registers, word accesses only):
//   0x000 ID       RO  0x54534D4B ("TSMK")
//   0x004 SCRATCH  RW  reset 0
//   0x010 LOG0..   WO  0x010, 0x014, 0x018, 0x01C: value is printed
//   0x020 EXIT     WO  ends the simulation; exit code = value written
//                      (HTIF encoding, MM-SIM-2: 1 = pass, (c << 1) | 1 = fail c)
// Any other offset reads 0 and ignores writes.
#ifndef TINYSIMT_GEM5_SMOKE_DEV_HH
#define TINYSIMT_GEM5_SMOKE_DEV_HH

#include <cstdint>

#include "dev/io_device.hh"
#include "params/TinySimtSmokeDev.hh"

namespace gem5
{

class TinySimtSmokeDev : public BasicPioDevice
{
  public:
    static constexpr uint32_t ID_VALUE = 0x54534D4B;

    PARAMS(TinySimtSmokeDev);
    explicit TinySimtSmokeDev(const Params &p);

    Tick read(PacketPtr pkt) override;
    Tick write(PacketPtr pkt) override;

  private:
    uint32_t scratch = 0;
};

} // namespace gem5

#endif // TINYSIMT_GEM5_SMOKE_DEV_HH
