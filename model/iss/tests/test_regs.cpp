// GPU register block (gpu_regs.md REG-*) and controller-side memory map rules
// (memory_map.md MM-*).
#include "helpers.hpp"

#include <stdexcept>

using namespace tst;

namespace {
std::uint32_t R(Gpu &g, std::uint32_t off) {
  return g.mmio_read(kGpuBase + off);
}
void W(Gpu &g, std::uint32_t off, std::uint32_t v) {
  g.mmio_write(kGpuBase + off, v);
}
// A kernel that loops `n` times then exits (to keep a launch BUSY).
Prog spin(std::int32_t n) {
  Prog p;
  p << enc::addi(1, 0, n) << enc::addi(1, 1, -1) << enc::bne(1, 0, -4)
    << enc::kExit;
  return p;
}
void start(Gpu &g, const Prog &p, std::uint32_t threads) {
  g.load_imem(0, p.bytes());
  W(g, reg::kKernelPc, kImemBase);
  W(g, reg::kNumThreads, threads);
  W(g, reg::kCtrl, 1);
}
} // namespace

TEST(Regs, ResetValues) { // REG-ACC-3, REG-ID-1, REG-CFG-1, REG-IMEM-1
  Gpu g(params());
  EXPECT_EQ(R(g, reg::kId), 0x54534D54u);
  EXPECT_EQ(R(g, reg::kVersion), 0x00010000u);
  EXPECT_EQ(R(g, reg::kConfig), 0x20080401u); // {32, 8, 4, 1}
  EXPECT_EQ(R(g, reg::kImemSize), 0x00004000u);
  for (std::uint32_t off :
       {reg::kCtrl, reg::kStatus, reg::kErrCode, reg::kErrPc, reg::kErrWarp,
        reg::kKernelPc, reg::kNumThreads, reg::kArgPtr, reg::kCyclesLo,
        reg::kCyclesHi})
    EXPECT_EQ(R(g, off), 0u) << std::hex << off;
}

TEST(Regs, ConfigAndImemSizeFollowParameters) { // REG-CFG-1, REG-IMEM-1
  Params p = params();
  p.set("NUM_CORES", "3");
  p.set("WARPS_PER_CORE", "8");
  p.set("LANES", "16");
  p.set("IMEM_SIZE", "0x1000");
  Gpu g(p);
  EXPECT_EQ(R(g, reg::kConfig), 0x20100803u);
  EXPECT_EQ(R(g, reg::kImemSize), 0x00001000u);
}

TEST(Regs, ReadOnlyRegistersIgnoreWrites) { // REG-ACC-2, REG-IMEM-1
  Gpu g(params());
  for (std::uint32_t off :
       {reg::kId, reg::kVersion, reg::kConfig, reg::kImemSize, reg::kStatus,
        reg::kErrCode, reg::kErrPc, reg::kErrWarp, reg::kCyclesLo,
        reg::kCyclesHi}) {
    std::uint32_t before = R(g, off);
    W(g, off, 0xDEADBEEF);
    EXPECT_EQ(R(g, off), before) << std::hex << off;
  }
}

TEST(Regs, CtrlIsWriteOnly) { // REG-ACC-2, REG-CTRL-1
  Gpu g(params());
  W(g, reg::kCtrl, 0xFFFFFFFE); // bit 0 = 0: no effect
  EXPECT_EQ(R(g, reg::kStatus), 0u);
  EXPECT_EQ(R(g, reg::kCtrl), 0u);
}

TEST(Regs, LaunchRegistersReadWrite) { // REG-ACC-2
  Gpu g(params());
  W(g, reg::kKernelPc, 0x12345678);
  W(g, reg::kNumThreads, 0xFFFFFFFF);
  W(g, reg::kArgPtr, 0x80030000);
  EXPECT_EQ(R(g, reg::kKernelPc), 0x12345678u);
  EXPECT_EQ(R(g, reg::kNumThreads), 0xFFFFFFFFu);
  EXPECT_EQ(R(g, reg::kArgPtr), 0x80030000u);
}

TEST(Regs, UnlistedOffsetsReadZeroIgnoreWrites) { // REG-ACC-4
  Gpu g(params());
  std::vector<std::uint32_t> offs = {0x024, 0x028, 0x02C, 0x03C};
  for (std::uint32_t o = 0x048; o <= 0xFFC; o += 4)
    offs.push_back(o);
  for (std::uint32_t o : offs) {
    W(g, o, 0xFFFFFFFF);
    EXPECT_EQ(R(g, o), 0u) << std::hex << o;
  }
  // Nothing else changed.
  EXPECT_EQ(R(g, reg::kStatus), 0u);
  EXPECT_EQ(R(g, reg::kKernelPc), 0u);
  EXPECT_EQ(R(g, reg::kImemSize), 0x4000u);
}

TEST(Regs, NonWordAccessesIgnored) { // REG-ACC-1
  Gpu g(params());
  W(g, reg::kKernelPc, 0x11223344);
  for (unsigned b = 0; b < 4; ++b) {
    EXPECT_EQ(g.bus_read(kGpuBase + reg::kKernelPc + b, 1), 0u);
    g.bus_write(kGpuBase + reg::kKernelPc + b, 1, 0xFF);
  }
  for (unsigned h = 0; h < 4; h += 2) {
    EXPECT_EQ(g.bus_read(kGpuBase + reg::kId + h, 2), 0u);
    g.bus_write(kGpuBase + reg::kKernelPc + h, 2, 0xFFFF);
  }
  for (unsigned m = 1; m < 4; ++m) { // misaligned word
    EXPECT_EQ(g.bus_read(kGpuBase + reg::kId + m, 4), 0u);
    g.bus_write(kGpuBase + reg::kKernelPc + m, 4, 0xFFFFFFFF);
  }
  EXPECT_EQ(R(g, reg::kKernelPc), 0x11223344u);
  // A byte write of 1 to CTRL does not start a launch.
  W(g, reg::kNumThreads, 32);
  W(g, reg::kKernelPc, kImemBase);
  g.bus_write(kGpuBase + reg::kCtrl, 1, 1);
  EXPECT_EQ(R(g, reg::kStatus), 0u);
}

// REG-CTRL-1, REG-STATUS-1..3, REG-ERR-1, REG-CYC-1/2.
TEST(Regs, StatusCyclesAndErrLifecycle) {
  Gpu g(params());
  // First a faulting launch, so ERR_* are nonzero.
  Prog bad;
  bad << 0xFFFFFFFFu;
  start(g, bad, 32);
  g.run_until_done(100);
  ASSERT_EQ(R(g, reg::kStatus), reg::kStatusDone | reg::kStatusError);
  ASSERT_EQ(R(g, reg::kErrCode), 1u);
  ASSERT_EQ(R(g, reg::kErrPc), kImemBase);

  // START clears DONE, ERROR, ERR_*, CYCLES and sets BUSY.
  start(g, spin(50), 64);
  EXPECT_EQ(R(g, reg::kStatus), reg::kStatusBusy);
  EXPECT_EQ(R(g, reg::kErrCode), 0u);
  EXPECT_EQ(R(g, reg::kErrPc), 0u);
  EXPECT_EQ(R(g, reg::kErrWarp), 0u);
  EXPECT_EQ(R(g, reg::kCyclesLo), 0u);
  std::uint64_t last = 0;
  while (true) {
    std::uint32_t st = R(g, reg::kStatus);
    EXPECT_FALSE((st & reg::kStatusBusy) && (st & reg::kStatusDone));
    if (st & reg::kStatusError) {
      EXPECT_TRUE(st & reg::kStatusDone);
    }
    if (st & reg::kStatusDone)
      break;
    // CYCLES increments while BUSY (REG-CYC-1/2: current count).
    std::uint64_t c =
        (std::uint64_t{R(g, reg::kCyclesHi)} << 32) | R(g, reg::kCyclesLo);
    EXPECT_GE(c, last);
    last = c;
    // START while BUSY is ignored.
    W(g, reg::kCtrl, 1);
    EXPECT_TRUE(R(g, reg::kStatus) & reg::kStatusBusy);
    g.step();
  }
  EXPECT_EQ(R(g, reg::kStatus), reg::kStatusDone);
  std::uint32_t c_done = R(g, reg::kCyclesLo);
  EXPECT_GT(c_done, 0u);
  g.step(); // not BUSY: no effect, CYCLES holds
  g.step();
  EXPECT_EQ(R(g, reg::kCyclesLo), c_done);
  EXPECT_EQ(R(g, reg::kErrCode), 0u); // REG-ERR-1: no fault leaves 0
}

// REG-LAUNCH-1/4 and ISA-CUST-8: launch values are latched at START; writes
// while BUSY are visible on read-back but do not affect the running launch,
// including warps dispatched after the write.
TEST(Regs, LaunchValuesLatchedAtStart) {
  for (bool timing : {false, true}) {
    Gpu g(params());
    g.set_timing(timing);
    Prog p;
    p << enc::sreg(5, 0) << enc::slli(6, 5, 2) << enc::li(7, kOut)
      << enc::add(8, 7, 6) << enc::sreg(9, 3) << enc::sw(9, 8, 0)
      << enc::sreg(9, 4) << enc::addi(8, 8, 0x400) << enc::addi(8, 8, 0x400)
      << enc::sw(9, 8, 0) << enc::kExit;
    // A second kernel at offset 0x100 that would store a different value.
    Prog other;
    other << enc::li(9, 0xBAD) << enc::sreg(5, 0) << enc::slli(6, 5, 2)
          << enc::li(7, kOut) << enc::add(8, 7, 6) << enc::sw(9, 8, 0)
          << enc::kExit;
    g.load_imem(0, p.bytes());
    g.load_imem(0x100, other.bytes());
    const std::uint32_t threads = 32 * 16;
    W(g, reg::kKernelPc, kImemBase);
    W(g, reg::kNumThreads, threads);
    W(g, reg::kArgPtr, 0x80031000);
    W(g, reg::kCtrl, 1);
    g.step();
    W(g, reg::kKernelPc, kImemBase + 0x100);
    W(g, reg::kNumThreads, 32);
    W(g, reg::kArgPtr, 0x80032000);
    EXPECT_EQ(R(g, reg::kKernelPc), kImemBase + 0x100); // read-back
    EXPECT_EQ(R(g, reg::kNumThreads), 32u);
    EXPECT_EQ(R(g, reg::kArgPtr), 0x80032000u);
    ASSERT_TRUE(g.run_until_done(1'000'000));
    ASSERT_EQ(R(g, reg::kStatus), reg::kStatusDone);
    for (std::uint32_t t = 0; t < threads; ++t) {
      EXPECT_EQ(rd32(g, kOut + 4 * t), threads) << t;
      EXPECT_EQ(rd32(g, kOut + 0x800 + 4 * t), 0x80031000u) << t;
    }
  }
}

// ------------------------------------------------------------ memory map

TEST(MemoryMap, RamByteHalfWordLittleEndian) { // MM-AS-1, MM-RAM-2
  Gpu g(params());
  g.bus_write(0x80000100, 4, 0x11223344);
  EXPECT_EQ(g.bus_read(0x80000100, 1), 0x44u);
  EXPECT_EQ(g.bus_read(0x80000103, 1), 0x11u);
  EXPECT_EQ(g.bus_read(0x80000102, 2), 0x1122u);
  g.bus_write(0x80000101, 1, 0xAB);
  g.bus_write(0x80000102, 2, 0xCDEF);
  EXPECT_EQ(g.bus_read(0x80000100, 4), 0xCDEFAB44u);
  // Last RAM word.
  const std::uint32_t last = kRamBase + params().ram_size - 4;
  g.bus_write(last, 4, 0x01020304);
  EXPECT_EQ(g.bus_read(last + 3, 1), 0x01u);
}

TEST(MemoryMap, MisalignedControllerRamAccessIsOutsideTheSpec) {
  Gpu g(params());
  EXPECT_THROW(g.bus_read(0x80000101, 4), std::invalid_argument);
  EXPECT_THROW(g.bus_write(0x80000101, 2, 0), std::invalid_argument);
  EXPECT_THROW(g.bus_read(0x80000100, 3), std::invalid_argument);
}

TEST(MemoryMap, UnmappedReadsZeroWritesIgnored) { // MM-ACC-1, MM-AS-2
  Gpu g(params());
  const std::uint32_t ram_end = kRamBase + params().ram_size;
  const std::uint32_t imem_end = kImemBase + params().imem_size;
  for (std::uint32_t a : {0x00000000u, 0x1FFFFFFCu, kGpuBase + kGpuWindow,
                          imem_end, kImemBase - 4, ram_end, 0xFFFFFFFCu}) {
    g.bus_write(a, 4, 0xFFFFFFFF);
    g.bus_write(a, 1, 0xFF);
    EXPECT_EQ(g.bus_read(a, 4), 0u) << std::hex << a;
    EXPECT_EQ(g.bus_read(a, 1), 0u) << std::hex << a;
  }
}

TEST(MemoryMap, ImemControllerAccessRules) { // MM-IMEM-2..4
  Gpu g(params());
  g.bus_write(kImemBase + 8, 4, 0x0010300B);
  EXPECT_EQ(g.bus_read(kImemBase + 8, 4), 0x0010300Bu);
  // MM-IMEM-4: sub-word / misaligned: read 0, write ignored.
  EXPECT_EQ(g.bus_read(kImemBase + 8, 1), 0u);
  EXPECT_EQ(g.bus_read(kImemBase + 8, 2), 0u);
  EXPECT_EQ(g.bus_read(kImemBase + 9, 4), 0u);
  g.bus_write(kImemBase + 8, 1, 0xFF);
  g.bus_write(kImemBase + 10, 2, 0xFFFF);
  g.bus_write(kImemBase + 9, 4, 0xFFFFFFFF);
  EXPECT_EQ(g.bus_read(kImemBase + 8, 4), 0x0010300Bu);
  // MM-IMEM-3 / MM-IMEM-2: writes ignored while BUSY, reads still work.
  start(g, spin(100), 32);
  ASSERT_TRUE(g.busy());
  g.bus_write(kImemBase + 0x200, 4, 0x12345678);
  EXPECT_EQ(g.bus_read(kImemBase + 0x200, 4), 0u);
  EXPECT_EQ(g.bus_read(kImemBase + 0, 4), spin(100).w[0]);
  g.run_until_done();
  g.bus_write(kImemBase + 0x200, 4, 0x12345678);
  EXPECT_EQ(g.bus_read(kImemBase + 0x200, 4), 0x12345678u);
}

TEST(MemoryMap, ControllerRamAccessWhileBusy) { // MM-RAM-6
  Gpu g(params());
  start(g, spin(100), 32);
  ASSERT_TRUE(g.busy());
  g.bus_write(0x80000400, 4, 0xFEEDFACE);
  EXPECT_EQ(g.bus_read(0x80000400, 4), 0xFEEDFACEu);
}
