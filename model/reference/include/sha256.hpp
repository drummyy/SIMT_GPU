// SHA-256 (FIPS 180-4), used for RM-HASH-1/3.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sha {

std::array<std::uint8_t, 32> sha256(const std::uint8_t *data, std::size_t len);
std::array<std::uint8_t, 32> sha256(const std::vector<std::uint8_t> &data);

// 64 lowercase hex characters (no newline).
std::string to_hex(const std::array<std::uint8_t, 32> &digest);

} // namespace sha
