#include "cli.hpp"

#include "gpu.hpp"
#include "sha256.hpp"

#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace tinysimt {

namespace {

const char *kUsage =
    R"(usage: tinysimt_iss [options] KERNEL.bin

Loads a flat kernel binary into GPU IMEM and runs one launch through the GPU
register interface exactly as the controller would (launch_protocol.md LP-STEP).

Kernel and launch:
  --imem-offset N       IMEM byte offset to load the kernel at (default 0)
  --kernel-pc N         KERNEL_PC (default IMEM_BASE + imem-offset)
  --threads N           NUM_THREADS (required unless --rm)
  --arg WORD            argument word, repeatable; written in order to
                        ARG_BASE (0x80030000) + 4*i before START
  --arg-ptr N           ARG_PTR (default ARG_BASE)
  --ram-init ADDR:FILE  preload FILE into RAM at ADDR (repeatable; MM-RST-2)
  --dump ADDR:LEN:FILE  after the launch, write LEN bytes of RAM at ADDR
                        to FILE (repeatable)
  --rm W                ray-marcher launch (LP-RM-1..5): W in {32, 128};
                        NUM_THREADS = W*W, args {FB_BASE, W, log2W},
                        KERNEL_PC = IMEM_BASE, kernel at IMEM offset 0; dumps
                        the framebuffer (RM-HASH-1 byte order) to --fb-out
  --fb-out FILE         framebuffer output for --rm (default raymarch_W.fb)

Model:
  --config FILE         parameter file (default: the repository's
                        model/configs/tinysimt_params.json)
  --param NAME=VALUE    override one parameter (repeatable), e.g. LANES=16
  --timing              cycle-approximate timing mode (model/iss/TIMING.md)
  --dispatch ORDER      functional mode: in-order | reverse | random
  --seed N              seed for --dispatch random (default 1)
  --window N            resident warps for --dispatch random (default 8)
  --max-steps N         stop after N steps (exit 3 if not DONE)
  --stats FILE          write statistics and provenance as JSON
  --git-commit SHA      provenance: recorded in --stats output
  --git-dirty yes|no    provenance: recorded in --stats output
  --print-config        print the effective parameters and exit
  -h, --help

Exit status: 0 DONE without ERROR; 1 DONE with ERROR; 2 usage or I/O error;
3 step limit reached.
)";

struct UsageError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

std::uint64_t parse_num(const std::string &s, const std::string &what) {
  try {
    std::size_t pos = 0;
    if (s.empty() || s[0] == '-')
      throw std::invalid_argument("neg");
    unsigned long long v = std::stoull(s, &pos, 0);
    if (pos != s.size())
      throw std::invalid_argument("trail");
    return v;
  } catch (const std::exception &) {
    throw UsageError("bad number for " + what + ": '" + s + "'");
  }
}

std::uint32_t parse_u32(const std::string &s, const std::string &what) {
  std::uint64_t v = parse_num(s, what);
  if (v > 0xFFFFFFFFull)
    throw UsageError(what + " does not fit in 32 bits");
  return static_cast<std::uint32_t>(v);
}

std::vector<std::uint8_t> read_file(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  if (!f)
    throw std::runtime_error("cannot read " + path);
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
}

void write_file(const std::string &path, const std::vector<std::uint8_t> &b) {
  std::ofstream f(path, std::ios::binary);
  if (!f)
    throw std::runtime_error("cannot write " + path);
  f.write(reinterpret_cast<const char *>(b.data()),
          static_cast<std::streamsize>(b.size()));
  if (!f)
    throw std::runtime_error("write failed: " + path);
}

std::string hex32(std::uint32_t v) {
  std::ostringstream o;
  o << "0x" << std::hex << std::setw(8) << std::setfill('0') << std::uppercase
    << v;
  return o.str();
}

struct Dump {
  std::uint32_t addr;
  std::uint32_t len;
  std::string file;
};

std::string json_escape(const std::string &s) {
  std::string o;
  for (char c : s) {
    if (c == '"' || c == '\\')
      o += '\\';
    o += c;
  }
  return o;
}

} // namespace

int run_cli(const std::vector<std::string> &args, std::ostream &out,
            std::ostream &err) {
  std::string kernel_path;
  std::string config_path = Params::default_path();
  std::vector<std::pair<std::string, std::string>> overrides;
  std::uint32_t imem_offset = 0;
  bool have_kpc = false, have_threads = false;
  std::uint32_t kernel_pc = 0, threads = 0, arg_ptr = kArgBase;
  std::vector<std::uint32_t> arg_words;
  std::vector<std::pair<std::uint32_t, std::string>> ram_inits;
  std::vector<Dump> dumps;
  unsigned rm_w = 0;
  std::string fb_out;
  bool timing = false, print_config = false;
  DispatchOrder order = DispatchOrder::kInOrder;
  std::string order_name = "in-order";
  std::uint64_t seed = 1;
  unsigned window = 8;
  std::uint64_t max_steps = UINT64_MAX;
  std::string stats_path, git_commit = "unknown", git_dirty = "unknown";

  try {
    for (std::size_t i = 0; i < args.size(); ++i) {
      const std::string &a = args[i];
      auto val = [&]() -> const std::string & {
        if (i + 1 >= args.size())
          throw UsageError("missing value for " + a);
        return args[++i];
      };
      if (a == "-h" || a == "--help") {
        out << kUsage;
        return kExitDone;
      } else if (a == "--imem-offset") {
        imem_offset = parse_u32(val(), a);
      } else if (a == "--kernel-pc") {
        kernel_pc = parse_u32(val(), a);
        have_kpc = true;
      } else if (a == "--threads") {
        threads = parse_u32(val(), a);
        have_threads = true;
      } else if (a == "--arg") {
        arg_words.push_back(parse_u32(val(), a));
      } else if (a == "--arg-ptr") {
        arg_ptr = parse_u32(val(), a);
      } else if (a == "--ram-init") {
        const std::string &v = val();
        auto c = v.find(':');
        if (c == std::string::npos)
          throw UsageError("--ram-init expects ADDR:FILE");
        ram_inits.emplace_back(parse_u32(v.substr(0, c), a), v.substr(c + 1));
      } else if (a == "--dump") {
        const std::string &v = val();
        auto c1 = v.find(':');
        auto c2 = c1 == std::string::npos ? c1 : v.find(':', c1 + 1);
        if (c2 == std::string::npos)
          throw UsageError("--dump expects ADDR:LEN:FILE");
        dumps.push_back({parse_u32(v.substr(0, c1), a),
                         parse_u32(v.substr(c1 + 1, c2 - c1 - 1), a),
                         v.substr(c2 + 1)});
      } else if (a == "--rm") {
        rm_w = parse_u32(val(), a);
        if (rm_w != 32 && rm_w != 128)
          throw UsageError("--rm W: W must be 32 or 128 (RM-IMG-2, RM-IMG-4)");
      } else if (a == "--fb-out") {
        fb_out = val();
      } else if (a == "--config") {
        config_path = val();
      } else if (a == "--param") {
        const std::string &v = val();
        auto e = v.find('=');
        if (e == std::string::npos)
          throw UsageError("--param expects NAME=VALUE");
        overrides.emplace_back(v.substr(0, e), v.substr(e + 1));
      } else if (a == "--timing") {
        timing = true;
      } else if (a == "--dispatch") {
        order_name = val();
        if (order_name == "in-order")
          order = DispatchOrder::kInOrder;
        else if (order_name == "reverse")
          order = DispatchOrder::kReverse;
        else if (order_name == "random")
          order = DispatchOrder::kRandom;
        else
          throw UsageError("--dispatch must be in-order, reverse or random");
      } else if (a == "--seed") {
        seed = parse_num(val(), a);
      } else if (a == "--window") {
        window = parse_u32(val(), a);
        if (window == 0)
          throw UsageError("--window must be >= 1");
      } else if (a == "--max-steps") {
        max_steps = parse_num(val(), a);
      } else if (a == "--stats") {
        stats_path = val();
      } else if (a == "--git-commit") {
        git_commit = val();
      } else if (a == "--git-dirty") {
        git_dirty = val();
      } else if (a == "--print-config") {
        print_config = true;
      } else if (!a.empty() && a[0] == '-') {
        throw UsageError("unknown option " + a);
      } else if (kernel_path.empty()) {
        kernel_path = a;
      } else {
        throw UsageError("more than one kernel file given");
      }
    }

    Params p = Params::load(config_path);
    for (const auto &[k, v] : overrides)
      p.set(k, v);
    if (print_config) {
      out << p.canonical();
      return kExitDone;
    }
    if (kernel_path.empty())
      throw UsageError("no kernel file given");

    if (rm_w) { // LP-RM-1..5
      if (have_threads || have_kpc || !arg_words.empty() || imem_offset != 0)
        throw UsageError("--rm sets the threads, kernel PC, IMEM offset and "
                         "arguments itself; do not combine them with --rm");
      unsigned log2w = rm_w == 32 ? 5 : 7;
      threads = rm_w * rm_w;
      kernel_pc = kImemBase;
      arg_ptr = kArgBase;
      arg_words = {kFbBase, rm_w, log2w};
      if (fb_out.empty())
        fb_out = "raymarch_" + std::to_string(rm_w) + ".fb";
      have_threads = have_kpc = true;
    }
    if (!have_threads)
      throw UsageError("--threads is required (or use --rm)");
    if (!have_kpc)
      kernel_pc = kImemBase + imem_offset;

    std::vector<std::uint8_t> kernel = read_file(kernel_path);
    while (kernel.size() % 4)
      kernel.push_back(0);
    Gpu gpu(p);
    // REG-IMEM-1: the driver checks the kernel fits before LP-STEP-2.
    const std::uint32_t imem_size = gpu.mmio_read(kGpuBase + reg::kImemSize);
    if (std::uint64_t{imem_offset} + kernel.size() > imem_size ||
        (imem_offset & 3u))
      throw UsageError("kernel does not fit in IMEM at that offset (or the "
                       "offset is not 4-aligned)");

    gpu.set_timing(timing);
    gpu.set_dispatch(order, seed, window);
    for (const auto &[addr, file] : ram_inits) // MM-RST-2 preload
      gpu.load_ram(addr, read_file(file));

    // LP-STEP-1: wait until BUSY = 0 (true after reset).
    while (gpu.mmio_read(kGpuBase + reg::kStatus) & reg::kStatusBusy)
      gpu.step();
    // LP-STEP-2: kernel into IMEM with aligned word stores.
    for (std::size_t k = 0; k < kernel.size(); k += 4) {
      std::uint32_t w = std::uint32_t{kernel[k]} |
                        (std::uint32_t{kernel[k + 1]} << 8) |
                        (std::uint32_t{kernel[k + 2]} << 16) |
                        (std::uint32_t{kernel[k + 3]} << 24);
      gpu.bus_write(kImemBase + imem_offset + static_cast<std::uint32_t>(k), 4,
                    w);
    }
    // LP-STEP-3: argument block into RAM.
    for (std::size_t k = 0; k < arg_words.size(); ++k)
      gpu.bus_write(kArgBase + 4 * static_cast<std::uint32_t>(k), 4,
                    arg_words[k]);
    // LP-STEP-4: launch registers.
    gpu.mmio_write(kGpuBase + reg::kKernelPc, kernel_pc);
    gpu.mmio_write(kGpuBase + reg::kNumThreads, threads);
    gpu.mmio_write(kGpuBase + reg::kArgPtr, arg_ptr);
    // LP-STEP-5: FENCE. The ISS applies controller accesses in program order
    // (LP-ORD-1), so the fence has nothing to do here.
    // LP-STEP-6: START.
    gpu.mmio_write(kGpuBase + reg::kCtrl, 1);
    // LP-STEP-7: poll STATUS until DONE, stepping the GPU in between.
    std::uint32_t status = 0;
    std::uint64_t n = 0;
    while (!((status = gpu.mmio_read(kGpuBase + reg::kStatus)) &
             reg::kStatusDone)) {
      if (n++ >= max_steps)
        break;
      gpu.step();
    }
    const bool done = status & reg::kStatusDone;
    const bool error = status & reg::kStatusError;
    // LP-STEP-8.
    std::uint32_t ec = gpu.mmio_read(kGpuBase + reg::kErrCode);
    std::uint32_t epc = gpu.mmio_read(kGpuBase + reg::kErrPc);
    std::uint32_t ew = gpu.mmio_read(kGpuBase + reg::kErrWarp);
    // REG-CYC-2 HI-LO-HI read.
    std::uint32_t hi, lo, hi2;
    do {
      hi = gpu.mmio_read(kGpuBase + reg::kCyclesHi);
      lo = gpu.mmio_read(kGpuBase + reg::kCyclesLo);
      hi2 = gpu.mmio_read(kGpuBase + reg::kCyclesHi);
    } while (hi != hi2);
    std::uint64_t cycles = (std::uint64_t{hi} << 32) | lo;

    out << "STATUS=" << hex32(status) << " ("
        << (done ? (error ? "DONE, ERROR" : "DONE") : "NOT DONE: step limit")
        << ")\n";
    out << "ERR_CODE=" << ec << " (" << fault_name(static_cast<Fault>(ec))
        << ") ERR_PC=" << hex32(epc) << " ERR_WARP=" << ew << "\n";
    out << "CYCLES=" << cycles
        << (timing ? " (timing model)" : " (functional: warp instructions)")
        << "\n";

    // LP-STEP-9: results (only for a launch that finished without a fault;
    // RAM after a faulted launch is undefined, ISA-FAULT-4).
    if (done && !error) {
      auto read_ram = [&](std::uint32_t addr, std::uint32_t len) {
        if (len == 0)
          return std::vector<std::uint8_t>{};
        gpu.dump_ram(addr, len); // range check (throws out_of_range)
        std::vector<std::uint8_t> b(len);
        for (std::uint32_t k = 0; k < len; ++k)
          b[k] = static_cast<std::uint8_t>(gpu.bus_read(addr + k, 1));
        return b;
      };
      for (const auto &d : dumps)
        write_file(d.file, read_ram(d.addr, d.len));
      if (rm_w) {
        auto fb = read_ram(kFbBase, rm_w * rm_w * 4); // RM-HASH-1 order
        write_file(fb_out, fb);
        out << "framebuffer " << fb_out << " sha256 " << sha256_hex(fb)
            << " (informative; compare against the golden hash with "
               "kernel-check)\n";
      }
    } else if (!dumps.empty() || rm_w) {
      out << "no RAM dumped: the launch did not finish without a fault\n";
    }

    if (!stats_path.empty()) {
      std::vector<std::uint8_t> kbytes = read_file(kernel_path);
      std::string cfg = p.canonical() + "timing=" + (timing ? "1" : "0") +
                        "\ndispatch=" + order_name +
                        "\nseed=" + std::to_string(seed) +
                        "\nwindow=" + std::to_string(window) + "\n";
      const ExecStats &es = gpu.exec_stats();
      const TimingStats &ts = gpu.timing_stats();
      std::ofstream f(stats_path);
      if (!f)
        throw std::runtime_error("cannot write " + stats_path);
      f << std::setprecision(10);
      f << "{\n  \"provenance\": {\n"
        << "    \"model_version\": \"" << kModelVersion << "\",\n"
        << "    \"config_hash\": \"" << sha256_hex(cfg) << "\",\n"
        << "    \"kernel_sha256\": \"" << sha256_hex(kbytes) << "\",\n"
        << "    \"kernel_file\": \"" << json_escape(kernel_path) << "\",\n"
        << "    \"git_commit\": \"" << json_escape(git_commit) << "\",\n"
        << "    \"git_dirty\": \"" << json_escape(git_dirty) << "\"\n  },\n";
      f << "  \"config\": {\n";
      std::istringstream cs(cfg);
      std::string line;
      bool first = true;
      while (std::getline(cs, line)) {
        auto e = line.find('=');
        f << (first ? "" : ",\n") << "    \"" << line.substr(0, e) << "\": \""
          << json_escape(line.substr(e + 1)) << "\"";
        first = false;
      }
      f << "\n  },\n";
      f << "  \"launch\": {\"num_threads\": " << threads
        << ", \"kernel_pc\": " << kernel_pc << ", \"done\": " << done
        << ", \"error\": " << error << ", \"err_code\": " << ec
        << ", \"err_pc\": " << epc << ", \"err_warp\": " << ew
        << ", \"cycles\": " << cycles << "},\n";
      double eff = es.warp_insts
                       ? static_cast<double>(es.thread_insts) /
                             (32.0 * static_cast<double>(es.warp_insts))
                       : 0.0;
      f << "  \"exec\": {\"warp_instructions\": " << es.warp_insts
        << ", \"thread_instructions\": " << es.thread_insts
        << ", \"simd_efficiency\": " << eff << ",\n    \"mix\": {";
      first = true;
      for (std::size_t k = 0; k < es.mix.size(); ++k) {
        if (!es.mix[k])
          continue;
        f << (first ? "" : ", ") << "\"" << op_name(static_cast<Op>(k))
          << "\": " << es.mix[k];
        first = false;
      }
      f << "}},\n";
      f << "  \"timing\": {\"enabled\": " << timing
        << ", \"cycles\": " << ts.cycles << ", \"issue\": " << ts.issue
        << ", \"busy\": " << ts.busy
        << ", \"stall_control\": " << ts.stall_control
        << ", \"stall_dependency\": " << ts.stall_dependency
        << ", \"stall_unit\": " << ts.stall_unit
        << ", \"stall_memory\": " << ts.stall_memory
        << ", \"stall_no_warp\": " << ts.stall_no_warp
        << ", \"load_bursts\": " << ts.load_bursts
        << ", \"store_bursts\": " << ts.store_bursts
        << ", \"mem_port_busy\": " << ts.mem_port_busy << "}\n}\n";
    }

    if (!done)
      return kExitStepLimit;
    return error ? kExitError : kExitDone;
  } catch (const UsageError &e) {
    err << "tinysimt_iss: " << e.what() << "\n(see --help)\n";
    return kExitUsage;
  } catch (const std::invalid_argument &e) {
    err << "tinysimt_iss: " << e.what() << "\n";
    return kExitUsage;
  } catch (const std::out_of_range &e) {
    err << "tinysimt_iss: " << e.what() << "\n";
    return kExitUsage;
  } catch (const std::runtime_error &e) {
    err << "tinysimt_iss: " << e.what() << "\n";
    return kExitUsage;
  }
}

} // namespace tinysimt
