// SHA-256 against the FIPS 180-4 / NIST example vectors.
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "sha256.hpp"

namespace {

std::string hash_str(const std::string &s) {
  const std::vector<std::uint8_t> v(s.begin(), s.end());
  return sha::to_hex(sha::sha256(v));
}

TEST(Sha256, KnownVectors) {
  EXPECT_EQ(hash_str(""),
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  EXPECT_EQ(hash_str("abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT_EQ(
      hash_str("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
      "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  EXPECT_EQ(
      hash_str("abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijk"
               "lmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu"),
      "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1");
  EXPECT_EQ(hash_str(std::string(1000000, 'a')),
            "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST(Sha256, PaddingBoundaries) {
  // n bytes of 'x' around the 55/56/64-byte padding boundaries. Expected
  // values were produced by GNU coreutils sha256sum (an independent
  // implementation): head -c n /dev/zero | tr '\0' x | sha256sum
  struct Row {
    std::size_t n;
    const char *hex;
  };
  const Row rows[] = {
      {55, "d5e285683cd4efc02d021a5c62014694958901005d6f71e89e0989fac77e4072"},
      {56, "04c26261370ee7541549d16dee320c723e3fd14671e66a099afe0a377c16888e"},
      {63, "75220b47218278e656f2013bb8f0c455a25eaf01e86c64924e9d48d89776d6f2"},
      {64, "7ce100971f64e7001e8fe5a51973ecdfe1ced42befe7ee8d5fd6219506b5393c"},
      {65, "9537c5fdf120482f7d58d25e9ed583f52c02b4e304ea814db1633ad565aed7e9"},
      {119, "000b48d4edf0fa7bee3c6236ecd2785baa5db4eeb8bb54341b029e0d9fa5fb0c"},
      {120, "13f05a0b594787f5ecd315edc96141bd3243203d1b7d4f0836f37308b276ba98"},
  };
  for (const Row &r : rows) {
    EXPECT_EQ(hash_str(std::string(r.n, 'x')), r.hex) << "n=" << r.n;
  }
}

} // namespace
