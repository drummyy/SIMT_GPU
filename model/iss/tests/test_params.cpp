// Parameter file (model/configs/tinysimt_params.json) and SHA-256 helper.
#include "helpers.hpp"
#include "sha256.hpp"

#include <stdexcept>

using namespace tst;

// Names and defaults from gpu_isa.md section 1, memory_map.md section 1,
// gpu_regs.md REG-CFG-1 and ADR 0002 (A1 32, A2 LANES 8, A4 4, A5 1).
TEST(Params, DefaultsMatchSpecs) {
  Params p = params();
  EXPECT_EQ(p.warp_size, 32u);
  EXPECT_EQ(p.stack_depth, 8u);
  EXPECT_EQ(p.ram_size, 0x00040000u);
  EXPECT_EQ(p.imem_size, 0x00004000u);
  EXPECT_EQ(p.num_cores, 1u);
  EXPECT_EQ(p.warps_per_core, 4u);
  EXPECT_EQ(p.lanes, 8u);
}

TEST(Params, OverridesAndValidation) {
  Params p = params();
  p.set("LANES", "16");
  EXPECT_EQ(p.lanes, 16u);
  p.set("SQRT_UNIT", "iterative");
  EXPECT_EQ(p.sqrt_unit, SqrtUnit::kIterative);
  p.set("RAM_SIZE", "0x80000");
  EXPECT_EQ(p.ram_size, 0x80000u);
  EXPECT_THROW(p.set("WARP_SIZE", "16"), std::runtime_error); // A1 fixed
  Params q = params();
  EXPECT_THROW(q.set("RAM_SIZE", "0x20000"), std::runtime_error); // MM-RAM-5
  q = params();
  EXPECT_THROW(q.set("RAM_SIZE", "0x50000"), std::runtime_error); // pow2
  q = params();
  EXPECT_THROW(q.set("IMEM_SIZE", "0x800"), std::runtime_error); // MM-IMEM-5
  q = params();
  EXPECT_THROW(q.set("LANES", "0"), std::runtime_error); // REG-CFG-1
  q = params();
  EXPECT_THROW(q.set("NUM_CORES", "256"), std::runtime_error);
  q = params();
  EXPECT_THROW(q.set("NO_SUCH", "1"), std::runtime_error);
  EXPECT_THROW(q.set("SQRT_UNIT", "magic"), std::runtime_error);
}

TEST(Params, CanonicalIsStableAndComplete) {
  Params p = params();
  std::string c = p.canonical();
  EXPECT_EQ(c, params().canonical());
  for (const char *k :
       {"WARP_SIZE=32", "STACK_DEPTH=8", "RAM_SIZE=262144", "IMEM_SIZE=16384",
        "NUM_CORES=", "WARPS_PER_CORE=", "LANES=", "L_ALU=", "L_MUL=",
        "L_SQRT=", "SQRT_UNIT=", "L_BRANCH=", "L_MEM=", "BURST_BYTES=",
        "BURST_CYCLES=", "MEM_QUEUE_BURSTS=", "T_DISPATCH="})
    EXPECT_NE(c.find(k), std::string::npos) << k;
}

TEST(Params, MissingFileIsAnError) {
  EXPECT_THROW(Params::load("/nonexistent/params.json"), std::runtime_error);
}

// FIPS 180-4 example vectors.
TEST(Sha256, Fips180Vectors) {
  EXPECT_EQ(sha256_hex(std::string("abc")),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT_EQ(sha256_hex(std::string("")),
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  EXPECT_EQ(sha256_hex(std::string(
                "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")),
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}
