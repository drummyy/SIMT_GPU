#include "params.hpp"

#include <cctype>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <variant>
#include <vector>

#ifndef TINYSIMT_PARAMS_JSON
#error "TINYSIMT_PARAMS_JSON must be defined by the build"
#endif

namespace tinysimt {

namespace {

// Minimal JSON reader: objects, strings (no escapes other than \" and \\),
// integers, true/false. That is all the parameter file uses.
struct JValue;
using JObject = std::map<std::string, std::shared_ptr<JValue>>;
struct JValue {
  std::variant<std::int64_t, std::string, bool, JObject> v;
};

class JParser {
public:
  explicit JParser(std::string text) : s_(std::move(text)) {}
  std::shared_ptr<JValue> parse() {
    auto v = value();
    ws();
    if (i_ != s_.size())
      fail("trailing characters");
    return v;
  }

private:
  [[noreturn]] void fail(const std::string &m) {
    throw std::runtime_error("params JSON: " + m + " at offset " +
                             std::to_string(i_));
  }
  void ws() {
    while (i_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[i_])))
      ++i_;
  }
  char peek() {
    ws();
    if (i_ >= s_.size())
      fail("unexpected end");
    return s_[i_];
  }
  void expect(char c) {
    if (peek() != c)
      fail(std::string("expected '") + c + "'");
    ++i_;
  }
  std::string str() {
    expect('"');
    std::string out;
    while (true) {
      if (i_ >= s_.size())
        fail("unterminated string");
      char c = s_[i_++];
      if (c == '"')
        break;
      if (c == '\\') {
        if (i_ >= s_.size())
          fail("bad escape");
        char e = s_[i_++];
        if (e != '"' && e != '\\')
          fail("unsupported escape");
        c = e;
      }
      out += c;
    }
    return out;
  }
  std::shared_ptr<JValue> value() {
    auto v = std::make_shared<JValue>();
    char c = peek();
    if (c == '{') {
      ++i_;
      JObject obj;
      if (peek() == '}') {
        ++i_;
      } else {
        while (true) {
          std::string k = str();
          expect(':');
          if (obj.count(k))
            fail("duplicate key " + k);
          obj[k] = value();
          if (peek() == ',') {
            ++i_;
            continue;
          }
          expect('}');
          break;
        }
      }
      v->v = std::move(obj);
    } else if (c == '"') {
      v->v = str();
    } else if (s_.compare(i_, 4, "true") == 0) {
      i_ += 4;
      v->v = true;
    } else if (s_.compare(i_, 5, "false") == 0) {
      i_ += 5;
      v->v = false;
    } else if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
      std::size_t start = i_;
      if (s_[i_] == '-')
        ++i_;
      while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_])))
        ++i_;
      if (i_ < s_.size() && (s_[i_] == '.' || s_[i_] == 'e' || s_[i_] == 'E'))
        fail("only integers are supported");
      v->v = std::stoll(s_.substr(start, i_ - start));
    } else {
      fail("unexpected character");
    }
    return v;
  }
  std::string s_;
  std::size_t i_ = 0;
};

const JObject &section(const JObject &root, const char *name) {
  auto it = root.find(name);
  if (it == root.end() || !std::holds_alternative<JObject>(it->second->v))
    throw std::runtime_error(std::string("params JSON: missing section '") +
                             name + "'");
  return std::get<JObject>(it->second->v);
}

const JValue &entry_value(const JObject &sec, const std::string &key) {
  auto it = sec.find(key);
  if (it == sec.end())
    throw std::runtime_error("params JSON: missing parameter '" + key + "'");
  if (!std::holds_alternative<JObject>(it->second->v))
    throw std::runtime_error("params JSON: '" + key + "' must be an object");
  const auto &o = std::get<JObject>(it->second->v);
  auto vit = o.find("value");
  if (vit == o.end())
    throw std::runtime_error("params JSON: '" + key + "' has no 'value'");
  return *vit->second;
}

std::int64_t get_int(const JObject &sec, const std::string &key) {
  const JValue &v = entry_value(sec, key);
  if (!std::holds_alternative<std::int64_t>(v.v))
    throw std::runtime_error("params JSON: '" + key + "' must be an integer");
  return std::get<std::int64_t>(v.v);
}

std::string get_str(const JObject &sec, const std::string &key) {
  const JValue &v = entry_value(sec, key);
  if (!std::holds_alternative<std::string>(v.v))
    throw std::runtime_error("params JSON: '" + key + "' must be a string");
  return std::get<std::string>(v.v);
}

std::uint32_t to_u32(std::int64_t v, const std::string &key) {
  if (v < 0 || v > 0xFFFFFFFFll)
    throw std::runtime_error("parameter " + key + " out of 32-bit range");
  return static_cast<std::uint32_t>(v);
}

std::uint64_t parse_uint(const std::string &name, const std::string &text) {
  try {
    std::size_t pos = 0;
    unsigned long long v = std::stoull(text, &pos, 0);
    if (pos != text.size() || text.empty() || text[0] == '-')
      throw std::invalid_argument("x");
    return v;
  } catch (const std::exception &) {
    throw std::runtime_error("parameter " + name + ": bad value '" + text +
                             "'");
  }
}

SqrtUnit parse_sqrt_unit(const std::string &s) {
  if (s == "pipelined")
    return SqrtUnit::kPipelined;
  if (s == "iterative")
    return SqrtUnit::kIterative;
  throw std::runtime_error("SQRT_UNIT must be 'pipelined' or 'iterative'");
}

bool pow2(std::uint64_t v) { return v != 0 && (v & (v - 1)) == 0; }

} // namespace

std::string Params::default_path() { return TINYSIMT_PARAMS_JSON; }

Params Params::load(const std::string &path) {
  std::ifstream f(path);
  if (!f)
    throw std::runtime_error("cannot open parameter file " + path);
  std::stringstream ss;
  ss << f.rdbuf();
  auto root_v = JParser(ss.str()).parse();
  if (!std::holds_alternative<JObject>(root_v->v))
    throw std::runtime_error("params JSON: root must be an object");
  const auto &root = std::get<JObject>(root_v->v);

  const auto &c = section(root, "constants");
  const std::pair<const char *, std::uint32_t> fixed[] = {
      {"RAM_BASE", kRamBase},     {"GPU_BASE", kGpuBase},
      {"GPU_WINDOW", kGpuWindow}, {"IMEM_BASE", kImemBase},
      {"FB_BASE", kFbBase},       {"ARG_BASE", kArgBase},
      {"GPU_ID", kGpuId},         {"GPU_VERSION", kGpuVersion}};
  for (const auto &[name, val] : fixed)
    if (get_int(c, name) != val)
      throw std::runtime_error(std::string("params JSON: constant ") + name +
                               " disagrees with the spec");

  Params p;
  const auto &n = section(root, "params");
  p.warp_size = to_u32(get_int(n, "WARP_SIZE"), "WARP_SIZE");
  p.stack_depth = to_u32(get_int(n, "STACK_DEPTH"), "STACK_DEPTH");
  p.ram_size = to_u32(get_int(n, "RAM_SIZE"), "RAM_SIZE");
  p.imem_size = to_u32(get_int(n, "IMEM_SIZE"), "IMEM_SIZE");
  p.num_cores = to_u32(get_int(n, "NUM_CORES"), "NUM_CORES");
  p.warps_per_core = to_u32(get_int(n, "WARPS_PER_CORE"), "WARPS_PER_CORE");
  p.lanes = to_u32(get_int(n, "LANES"), "LANES");

  const auto &t = section(root, "timing");
  p.l_alu = to_u32(get_int(t, "L_ALU"), "L_ALU");
  p.l_mul = to_u32(get_int(t, "L_MUL"), "L_MUL");
  p.l_sqrt = to_u32(get_int(t, "L_SQRT"), "L_SQRT");
  p.sqrt_unit = parse_sqrt_unit(get_str(t, "SQRT_UNIT"));
  p.l_branch = to_u32(get_int(t, "L_BRANCH"), "L_BRANCH");
  p.l_mem = to_u32(get_int(t, "L_MEM"), "L_MEM");
  p.burst_bytes = to_u32(get_int(t, "BURST_BYTES"), "BURST_BYTES");
  p.burst_cycles = to_u32(get_int(t, "BURST_CYCLES"), "BURST_CYCLES");
  p.mem_queue_bursts =
      to_u32(get_int(t, "MEM_QUEUE_BURSTS"), "MEM_QUEUE_BURSTS");
  p.t_dispatch = to_u32(get_int(t, "T_DISPATCH"), "T_DISPATCH");
  p.validate();
  return p;
}

void Params::set(const std::string &name, const std::string &value) {
  if (name == "SQRT_UNIT") {
    sqrt_unit = parse_sqrt_unit(value);
    return;
  }
  std::uint64_t v = parse_uint(name, value);
  if (v > 0xFFFFFFFFull)
    throw std::runtime_error("parameter " + name + " out of range");
  auto u = static_cast<std::uint32_t>(v);
  if (name == "WARP_SIZE")
    warp_size = u;
  else if (name == "STACK_DEPTH")
    stack_depth = u;
  else if (name == "RAM_SIZE")
    ram_size = u;
  else if (name == "IMEM_SIZE")
    imem_size = u;
  else if (name == "NUM_CORES")
    num_cores = u;
  else if (name == "WARPS_PER_CORE")
    warps_per_core = u;
  else if (name == "LANES")
    lanes = u;
  else if (name == "L_ALU")
    l_alu = u;
  else if (name == "L_MUL")
    l_mul = u;
  else if (name == "L_SQRT")
    l_sqrt = u;
  else if (name == "L_BRANCH")
    l_branch = u;
  else if (name == "L_MEM")
    l_mem = u;
  else if (name == "BURST_BYTES")
    burst_bytes = u;
  else if (name == "BURST_CYCLES")
    burst_cycles = u;
  else if (name == "MEM_QUEUE_BURSTS")
    mem_queue_bursts = u;
  else if (name == "T_DISPATCH")
    t_dispatch = u;
  else
    throw std::runtime_error("unknown parameter " + name);
  validate();
}

void Params::validate() const {
  auto bad = [](const std::string &m) { throw std::runtime_error(m); };
  if (warp_size != kWarpSize)
    bad("WARP_SIZE must be 32 (ADR 0002 A1)");
  if (stack_depth < 1)
    bad("STACK_DEPTH must be >= 1");
  if (!pow2(ram_size) || ram_size < 0x00040000u || ram_size > 0x80000000u)
    bad("RAM_SIZE must be a power of two >= 0x40000 (MM-RAM-5)");
  if (!pow2(imem_size) || imem_size < 0x1000u || imem_size > 0x40000000u)
    bad("IMEM_SIZE must be a power of two >= 0x1000 (MM-IMEM-5)");
  for (auto [v, nm] :
       {std::pair{num_cores, "NUM_CORES"},
        std::pair{warps_per_core, "WARPS_PER_CORE"}, std::pair{lanes, "LANES"}})
    if (v < 1 || v > 255)
      bad(std::string(nm) + " must be in 1..255 (REG-CFG-1)");
  if (!pow2(burst_bytes) || burst_bytes < 4)
    bad("BURST_BYTES must be a power of two >= 4");
  if (burst_cycles < 1)
    bad("BURST_CYCLES must be >= 1");
  if (l_alu < 1 || l_mul < 1 || l_sqrt < 1 || l_branch < 1)
    bad("L_ALU, L_MUL, L_SQRT and L_BRANCH must be >= 1");
}

std::string Params::canonical() const {
  std::map<std::string, std::string> m;
  m["WARP_SIZE"] = std::to_string(warp_size);
  m["STACK_DEPTH"] = std::to_string(stack_depth);
  m["RAM_SIZE"] = std::to_string(ram_size);
  m["IMEM_SIZE"] = std::to_string(imem_size);
  m["NUM_CORES"] = std::to_string(num_cores);
  m["WARPS_PER_CORE"] = std::to_string(warps_per_core);
  m["LANES"] = std::to_string(lanes);
  m["L_ALU"] = std::to_string(l_alu);
  m["L_MUL"] = std::to_string(l_mul);
  m["L_SQRT"] = std::to_string(l_sqrt);
  m["SQRT_UNIT"] =
      sqrt_unit == SqrtUnit::kPipelined ? "pipelined" : "iterative";
  m["L_BRANCH"] = std::to_string(l_branch);
  m["L_MEM"] = std::to_string(l_mem);
  m["BURST_BYTES"] = std::to_string(burst_bytes);
  m["BURST_CYCLES"] = std::to_string(burst_cycles);
  m["MEM_QUEUE_BURSTS"] = std::to_string(mem_queue_bursts);
  m["T_DISPATCH"] = std::to_string(t_dispatch);
  std::string out;
  for (const auto &[k, v] : m)
    out += k + "=" + v + "\n";
  return out;
}

} // namespace tinysimt
