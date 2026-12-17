// TinySIMT ISS parameters, loaded from model/configs/tinysimt_params.json.
//
// The JSON file is the single source of defaults (no default values are
// compiled in here); rtl/pkg/tinysimt_pkg.sv must match its 'constants' and
// 'params' sections.
#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace tinysimt {

inline constexpr const char *kModelVersion = "iss-0.1.0";

// Fixed by the specs (memory_map.md section 1, gpu_regs.md REG-ID-1). The
// parameter file repeats them; the loader checks that it agrees.
inline constexpr std::uint32_t kRamBase = 0x80000000u;
inline constexpr std::uint32_t kGpuBase = 0x20000000u;
inline constexpr std::uint32_t kGpuWindow = 0x00001000u;
inline constexpr std::uint32_t kImemBase = 0x40000000u;
inline constexpr std::uint32_t kFbBase = 0x80020000u;
inline constexpr std::uint32_t kArgBase = 0x80030000u;
inline constexpr std::uint32_t kGpuId = 0x54534D54u;
inline constexpr std::uint32_t kGpuVersion = 0x00010000u;
inline constexpr unsigned kWarpSize = 32; // ADR 0002 A1, fixed.

enum class SqrtUnit { kPipelined, kIterative };

struct Params {
  // Normative (gpu_isa.md section 1, memory_map.md section 1, REG-CFG-1).
  unsigned warp_size = 0;
  unsigned stack_depth = 0;
  std::uint32_t ram_size = 0;
  std::uint32_t imem_size = 0;
  unsigned num_cores = 0;
  unsigned warps_per_core = 0;
  unsigned lanes = 0;
  // Timing model (model/iss/TIMING.md). Not normative.
  unsigned l_alu = 0;
  unsigned l_mul = 0;
  unsigned l_sqrt = 0;
  SqrtUnit sqrt_unit = SqrtUnit::kPipelined;
  unsigned l_branch = 0;
  unsigned l_mem = 0;
  unsigned burst_bytes = 0;
  unsigned burst_cycles = 0;
  unsigned mem_queue_bursts = 0;
  unsigned t_dispatch = 0;

  // Loads every parameter from the JSON file; throws std::runtime_error on a
  // missing key, a malformed file or a value that violates the specs.
  static Params load(const std::string &path);
  // Path of the repository's parameter file (compiled in by the Makefile).
  static std::string default_path();

  // Override one parameter by its spec name (e.g. "LANES", "SQRT_UNIT").
  // Throws std::runtime_error for an unknown name or a bad value.
  void set(const std::string &name, const std::string &value);
  // Throws std::runtime_error if a value violates the specs' constraints.
  void validate() const;
  // Canonical text "NAME=value\n" for every parameter, sorted by name. Used for
  // the config hash (provenance) and --print-config.
  std::string canonical() const;
};

} // namespace tinysimt
