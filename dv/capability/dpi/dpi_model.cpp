// Capability probe: a self-contained C++ DPI-C reference model (IEEE
// 1800-2017 clause 35 and annex H). Uses C++ library types to prove that a
// C++ model with extern "C" entry points links into xsim.
#include <cstdint>
#include <cstring>
#include <numeric>
#include <string>
#include <vector>

#include "svdpi.h"

namespace {
int g_bug = 0;            // nonzero: deliberately wrong results
std::string g_greeting;   // storage for the returned string
}  // namespace

extern "C" {

// Exported from SystemVerilog.
int sv_scale(int x);
int sv_wait_cycles(int n);

void c_set_bug(int bug) { g_bug = bug; }

// Wraps modulo 2^32 like SystemVerilog int addition (no signed overflow).
int c_add(int a, int b) {
  return static_cast<int>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b) +
                          (g_bug ? 1u : 0u));
}

// bit [31:0] arguments map to svBitVecVal (a packed array is not a legal
// DPI function result, IEEE 1800-2017 35.5.5, so the result is an output).
void c_mix(const svBitVecVal* x, svBitVecVal* y) {
  uint32_t v = *x;
  v ^= v >> 13;
  v *= 0x5bd1e995u;
  v ^= v >> 15;
  *y = v ^ (g_bug ? 1u : 0u);
}

int64_t c_mul64(int64_t a, int64_t b) { return a * b + (g_bug ? 1 : 0); }

int c_strlen(const char* s) {
  return static_cast<int>(std::strlen(s)) + (g_bug ? 1 : 0);
}

const char* c_greet(const char* name) {
  g_greeting = std::string("hello ") + name + (g_bug ? "!" : "");
  return g_greeting.c_str();
}

// Open arrays: sum an input int[] and fill an output int[] with i*i.
int c_sum(const svOpenArrayHandle arr) {
  std::vector<int> v;
  for (int i = svLow(arr, 1); i <= svHigh(arr, 1); ++i) {
    v.push_back(*static_cast<int*>(svGetArrElemPtr1(arr, i)));
  }
  return std::accumulate(v.begin(), v.end(), 0) + (g_bug ? 1 : 0);
}

void c_fill(const svOpenArrayHandle arr) {
  for (int i = svLow(arr, 1); i <= svHigh(arr, 1); ++i) {
    *static_cast<int*>(svGetArrElemPtr1(arr, i)) = i * i + (g_bug ? 1 : 0);
  }
}

int c_size(const svOpenArrayHandle arr) { return svSize(arr, 1) + (g_bug ? 1 : 0); }

// Context function: calls back into SystemVerilog.
int c_call_back(int x) {
  svScope s = svGetScope();
  if (s == nullptr) return -1;
  return sv_scale(x) + 1 + (g_bug ? 1 : 0);
}

// Context task: calls an exported, time-consuming SystemVerilog task.
int c_task_wait(int n) {
  sv_wait_cycles(n + (g_bug ? 1 : 0));
  return 0;
}

}  // extern "C"
