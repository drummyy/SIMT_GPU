// tinysimt_iss command-line driver: --rm launch (LP-RM-1..5, RM-MAP-1,
// RM-FB-1..3, RM-HASH-1 byte order), exit codes, dumps and stats.
#include "cli.hpp"
#include "helpers.hpp"
#include "sha256.hpp"

#include <filesystem>
#include <sstream>

using namespace tst;

namespace {

std::string out_dir() {
  std::string d = std::string(TINYSIMT_ASM_DIR) + "/../test_out";
  std::filesystem::create_directories(d);
  return d;
}

int cli(const std::vector<std::string> &args, std::string *out = nullptr) {
  std::ostringstream o, e;
  int rc = run_cli(args, o, e);
  if (out)
    *out = o.str() + e.str();
  return rc;
}

std::string asm_bin(const std::string &n) {
  return std::string(TINYSIMT_ASM_DIR) + "/" + n + ".bin";
}

std::vector<std::uint8_t> slurp(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
}

std::string write_prog(const std::string &name, const Prog &p) {
  std::string path = out_dir() + "/" + name;
  std::ofstream f(path, std::ios::binary);
  auto b = p.bytes();
  f.write(reinterpret_cast<const char *>(b.data()),
          static_cast<std::streamsize>(b.size()));
  return path;
}

} // namespace

TEST(Cli, RayMarcherLaunchConvenience) {
  for (unsigned w : {32u, 128u}) {
    for (bool timing : {false, true}) {
      std::string fb = out_dir() + "/fb_" + std::to_string(w) + ".bin";
      std::vector<std::string> args = {asm_bin("rm_toy"), "--rm",
                                       std::to_string(w), "--fb-out", fb};
      if (timing)
        args.push_back("--timing");
      std::string out;
      ASSERT_EQ(cli(args, &out), kExitDone) << out;
      auto bytes = slurp(fb);
      ASSERT_EQ(bytes.size(), w * w * 4u);
      // Expected framebuffer computed directly from (i, j).
      std::vector<std::uint8_t> want(w * w * 4, 0);
      for (unsigned j = 0; j < w; ++j)
        for (unsigned i = 0; i < w; ++i)
          want[4 * (j * w + i)] = static_cast<std::uint8_t>((i + 3 * j) & 0xFF);
      EXPECT_TRUE(bytes == want) << "W=" << w;
      EXPECT_NE(out.find(sha256_hex(want)), std::string::npos);
    }
  }
}

TEST(Cli, RmRejectsOtherSizesAndConflicts) {
  EXPECT_EQ(cli({asm_bin("rm_toy"), "--rm", "64"}), kExitUsage);
  EXPECT_EQ(cli({asm_bin("rm_toy"), "--rm", "32", "--threads", "32"}),
            kExitUsage);
  EXPECT_EQ(cli({asm_bin("rm_toy"), "--rm", "32", "--imem-offset", "4"}),
            kExitUsage);
}

TEST(Cli, ExitCodes) {
  Prog ok;
  ok << enc::kExit;
  Prog bad;
  bad << 0u;
  Prog loop;
  loop << enc::jal(0, 0);
  std::string pok = write_prog("ok.bin", ok);
  std::string pbad = write_prog("bad.bin", bad);
  std::string ploop = write_prog("loop.bin", loop);
  std::string out;
  EXPECT_EQ(cli({pok, "--threads", "64"}, &out), kExitDone) << out;
  EXPECT_EQ(cli({pbad, "--threads", "64"}, &out), kExitError);
  EXPECT_NE(out.find("ERR_CODE=1 (ILLEGAL_INSTR)"), std::string::npos) << out;
  EXPECT_EQ(cli({pok, "--threads", "33"}, &out), kExitError); // BAD_LAUNCH
  EXPECT_NE(out.find("ERR_CODE=9 (BAD_LAUNCH)"), std::string::npos) << out;
  EXPECT_EQ(cli({ploop, "--threads", "32", "--max-steps", "100"}),
            kExitStepLimit);
  EXPECT_EQ(cli({}), kExitUsage);
  EXPECT_EQ(cli({pok}), kExitUsage); // no --threads
  EXPECT_EQ(cli({pok, "--threads", "32", "--bogus"}), kExitUsage);
  EXPECT_EQ(cli({"/nonexistent.bin", "--threads", "32"}), kExitUsage);
  EXPECT_EQ(cli({pok, "--threads", "32", "--imem-offset", "0x4000"}),
            kExitUsage); // REG-IMEM-1 fit check
  EXPECT_EQ(cli({pok, "--threads", "32", "--param", "LANES=0"}), kExitUsage);
  EXPECT_EQ(cli({pok, "--threads", "32", "--config", "/nonexistent"}),
            kExitUsage);
}

TEST(Cli, ArgsDumpAndOffset) {
  // Kernel at IMEM offset 0x100: stores ARG words 0 and 1 to RAM.
  Prog p;
  p << enc::sreg(1, 4) << enc::lw(2, 1, 0) << enc::lw(3, 1, 4)
    << enc::li(4, kOut) << enc::sw(2, 4, 0) << enc::sw(3, 4, 4) << enc::kExit;
  std::string k = write_prog("args.bin", p);
  std::string init = out_dir() + "/init.bin";
  {
    std::ofstream f(init, std::ios::binary);
    f.write("\x01\x02\x03\x04", 4);
  }
  std::string dump = out_dir() + "/dump.bin";
  std::string out;
  ASSERT_EQ(cli({k, "--threads", "32", "--imem-offset", "0x100", "--arg",
                 "0x11111111", "--arg", "0x22222222", "--ram-init",
                 "0x80009008:" + init, "--dump", "0x80009000:12:" + dump},
                &out),
            kExitDone)
      << out;
  auto d = slurp(dump);
  std::vector<std::uint8_t> want = {0x11, 0x11, 0x11, 0x11, 0x22, 0x22,
                                    0x22, 0x22, 1,    2,    3,    4};
  EXPECT_EQ(d, want);
}

TEST(Cli, StatsHaveProvenance) {
  std::string stats = out_dir() + "/stats.json";
  std::string out;
  ASSERT_EQ(cli({asm_bin("dispatch_kernel"), "--threads", "320", "--arg",
                 "0x80009000", "--arg", "0x8000D000", "--timing", "--param",
                 "LANES=16", "--stats", stats, "--git-commit", "abc123",
                 "--git-dirty", "no"},
                &out),
            kExitDone)
      << out;
  auto s = slurp(stats);
  std::string js(s.begin(), s.end());
  for (const char *k :
       {"\"model_version\": \"iss-0.1.0\"", "\"config_hash\": \"",
        "\"kernel_sha256\": \"", "\"git_commit\": \"abc123\"",
        "\"git_dirty\": \"no\"", "\"LANES\": \"16\"", "\"simd_efficiency\"",
        "\"stall_dependency\"", "\"mix\""})
    EXPECT_NE(js.find(k), std::string::npos) << k;
}

TEST(Cli, PrintConfig) {
  std::string out;
  ASSERT_EQ(cli({"--print-config", "--param", "NUM_CORES=2"}, &out), kExitDone);
  EXPECT_NE(out.find("NUM_CORES=2\n"), std::string::npos);
  EXPECT_NE(out.find("WARP_SIZE=32\n"), std::string::npos);
}
