// Analytic model driver (ADR 0002, Modeling plan step 1).
//
// Usage:
//   analytic_model --print-config
//       Prints the canonical configuration text (hashed by run.sh).
//   analytic_model --out DIR --config-hash H --git-commit C --git-dirty D
//       Computes every metric and writes DIR/metrics.csv and DIR/summary.md.
//
// Only aggregate metrics are written. Per-pixel iteration counts stay in
// memory (no maps, images or hashes are produced).
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "efficiency.hpp"
#include "fx.hpp"
#include "raymarch_count.hpp"

namespace {

constexpr const char *kModelVersion = "analytic-0.2.0";

const std::vector<int> kLog2W = {7, 5}; // RM_BENCH, RM_DV
const std::vector<int> kWarpWidths = {8, 16, 32};
struct Tile {
  int tw, th;
};
const std::vector<Tile> kTiles32 = {{32, 1}, {16, 2}, {8, 4}};
const std::vector<int> kCSetup = {1, 2};
constexpr int kPtWarps = 4;      // K
constexpr int kCompactGroup = 4; // R
const std::vector<int> kBatchN = {4, 8, 16};

std::string config_text() {
  std::ostringstream o;
  o << "model_version=" << kModelVersion << "\n"
    << "spec=raymarch_app.md;fixed_point.md\n"
    << "sizes_log2w=7,5\n"
    << "baseline_row_warp_widths=8,16,32\n"
    << "tile_mappings_wt32=32x1,16x2,8x4;tile_order=row-major tiles, "
       "row-major pixels in tile\n"
    << "c_setup=1,2\n"
    << "persistent_threads=wt32,K=" << kPtWarps
    << ",orders=row-major|tile8x4,round-robin,lane-order fetch\n"
    << "persistent_batched=wt32,K=" << kPtWarps
    << ",N=4,8,16,orders=row-major|tile8x4,refill if idle>=N or no active "
       "lane or remaining<N\n"
    << "compaction=wt32,R=" << kCompactGroup
    << ",orders=row-major|tile8x4,c_setup once per group\n";
  return o.str();
}

std::string fmt(double v, int prec = 4) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.*f", prec, v);
  return buf;
}

struct Row {
  std::string size, group, mapping;
  int wt = 0, param = 0, c_setup = 0;
  eff::Result r;
  double speedup = 0.0; // vs ref, 0 = n/a
  std::string speedup_ref;
  int n_batch = 0;                // persistent threads: N (1 = unbatched)
  std::string beats_tile8x4 = ""; // persistent threads: yes/no vs 8x4 tiles
};

const char *size_name(int log2w) { return log2w == 7 ? "RM_BENCH" : "RM_DV"; }

} // namespace

int main(int argc, char **argv) {
  std::map<std::string, std::string> args;
  for (int a = 1; a < argc; ++a) {
    std::string k = argv[a];
    if (k == "--print-config") {
      std::cout << config_text();
      return 0;
    }
    if (a + 1 < argc)
      args[k] = argv[++a];
  }
  for (const char *req :
       {"--out", "--config-hash", "--git-commit", "--git-dirty"})
    if (!args.count(req)) {
      std::cerr << "missing " << req << "\n";
      return 2;
    }

  std::vector<Row> rows;
  std::ostringstream stats;
  try {
    for (int log2w : kLog2W) {
      const int w = 1 << log2w;
      const std::string sz = size_name(log2w);
      const auto px = rm::count_image(log2w); // in memory only
      std::vector<int> iters;
      iters.reserve(px.size());
      long hit = 0, miss = 0, exh = 0, sum = 0;
      int mn = 1 << 30, mxv = 0;
      for (const auto &p : px) {
        iters.push_back(p.iterations);
        sum += p.iterations;
        mn = std::min(mn, p.iterations);
        mxv = std::max(mxv, p.iterations);
        if (p.outcome == rm::Outcome::kHit)
          ++hit;
        else if (p.outcome == rm::Outcome::kMiss)
          ++miss;
        else
          ++exh;
      }
      stats << "| " << sz << " | " << px.size() << " | " << hit << " | " << miss
            << " | " << exh << " | " << mn << " | " << mxv << " | "
            << fmt(static_cast<double>(sum) / static_cast<double>(px.size()), 2)
            << " |\n";

      const auto row_order = eff::order_tiles(w, w, 32, 1);
      const auto tile_order = eff::order_tiles(w, w, 8, 4);
      const auto it_row = eff::apply_order(iters, row_order);
      const auto it_tile = eff::apply_order(iters, tile_order);

      for (int c : kCSetup) {
        const eff::Result base32 = eff::baseline(it_row, 32, c);
        const double base_slots = static_cast<double>(base32.total_slots());
        for (int wt : kWarpWidths) {
          const auto ord =
              eff::apply_order(iters, eff::order_tiles(w, w, wt, 1));
          Row rw{sz,  "baseline", "row", wt, 0, c, eff::baseline(ord, wt, c),
                 0.0, {}};
          rows.push_back(rw);
        }
        for (const Tile &t : kTiles32) {
          const auto ord =
              eff::apply_order(iters, eff::order_tiles(w, w, t.tw, t.th));
          Row rw{sz,
                 "tile",
                 std::to_string(t.tw) + "x" + std::to_string(t.th),
                 32,
                 0,
                 c,
                 eff::baseline(ord, 32, c),
                 0.0,
                 {}};
          rw.speedup = base_slots / static_cast<double>(rw.r.total_slots());
          rw.speedup_ref = "baseline_row_wt32";
          rows.push_back(rw);
        }
        double best_pt_slots = 0.0;
        std::string best_pt;
        for (const auto &[name, ord] :
             {std::pair{std::string("row"), &it_row},
              std::pair{std::string("tile8x4"), &it_tile}}) {
          Row rw{sz,
                 "persistent",
                 name,
                 32,
                 kPtWarps,
                 c,
                 eff::persistent(*ord, 32, kPtWarps, c),
                 0.0,
                 {}};
          const double s = static_cast<double>(rw.r.total_slots());
          rw.speedup = base_slots / s;
          rw.speedup_ref = "baseline_row_wt32";
          if (best_pt.empty() || s < best_pt_slots) {
            best_pt_slots = s;
            best_pt = "persistent_" + name;
          }
          rows.push_back(rw);
        }
        for (const auto &[name, ord] :
             {std::pair{std::string("row"), &it_row},
              std::pair{std::string("tile8x4"), &it_tile}}) {
          Row rw{sz,
                 "compaction",
                 name,
                 32,
                 kCompactGroup,
                 c,
                 eff::compaction(*ord, 32, kCompactGroup, c),
                 0.0,
                 {}};
          rw.speedup = best_pt_slots / static_cast<double>(rw.r.total_slots());
          rw.speedup_ref = best_pt;
          rows.push_back(rw);
        }
        // P-006: batched-refill persistent threads. The compaction rows above
        // keep the unbatched (N = 1) reference so P-005's numbers reproduce.
        const std::int64_t tile_slots =
            eff::baseline(it_tile, 32, c).total_slots();
        for (Row &rw : rows)
          if (rw.size == sz && rw.c_setup == c && rw.group == "persistent") {
            rw.n_batch = 1;
            rw.beats_tile8x4 = rw.r.total_slots() < tile_slots ? "yes" : "no";
          }
        for (int nb : kBatchN) {
          for (const auto &[name, ord] :
               {std::pair{std::string("row"), &it_row},
                std::pair{std::string("tile8x4"), &it_tile}}) {
            Row rw{sz,
                   "persistent_batched",
                   name,
                   32,
                   kPtWarps,
                   c,
                   eff::persistent(*ord, 32, kPtWarps, c, nb),
                   0.0,
                   {}};
            rw.speedup = base_slots / static_cast<double>(rw.r.total_slots());
            rw.speedup_ref = "baseline_row_wt32";
            rw.n_batch = nb;
            rw.beats_tile8x4 = rw.r.total_slots() < tile_slots ? "yes" : "no";
            rows.push_back(rw);
          }
        }
      }
    }
  } catch (const fx::FxAppError &e) {
    std::cerr << "ABORT: " << e.what() << "\n";
    return 1;
  }

  const std::string out = args["--out"];
  {
    std::ofstream csv(out + "/metrics.csv");
    csv << "size,group,mapping,wt,k_or_r,c_setup,useful_lane_iters,loop_slots,"
           "setup_slots,total_slots,simd_eff,utilization,speedup,speedup_ref,"
           "n_batch,refill_events,beats_tile8x4,"
           "config_hash,model_version,git_commit,git_dirty\n";
    for (const Row &r : rows)
      csv << r.size << "," << r.group << "," << r.mapping << "," << r.wt << ","
          << r.param << "," << r.c_setup << "," << r.r.useful << ","
          << r.r.loop_slots << "," << r.r.setup_slots << ","
          << r.r.total_slots() << "," << fmt(r.r.simd_eff(), 6) << ","
          << fmt(r.r.utilization(), 6) << ","
          << (r.speedup > 0 ? fmt(r.speedup, 6) : std::string()) << ","
          << r.speedup_ref << ","
          << (r.n_batch ? std::to_string(r.n_batch) : std::string()) << ","
          << (r.n_batch ? std::to_string(r.r.refill_events) : std::string())
          << "," << r.beats_tile8x4 << "," << args["--config-hash"] << ","
          << kModelVersion << "," << args["--git-commit"] << ","
          << args["--git-dirty"] << "\n";
  }
  {
    std::ofstream md(out + "/summary.md");
    md << "# Analytic model results (ADR 0002 step 1)\n\n"
       << "Non-normative. Definitions: `model/analytic/README.md`.\n\n"
       << "## Provenance\n\n"
       << "- model version: `" << kModelVersion << "`\n"
       << "- config hash (sha256 of `analytic_model --print-config`): `"
       << args["--config-hash"] << "`\n"
       << "- git commit: `" << args["--git-commit"] << "`\n"
       << "- working tree dirty: " << args["--git-dirty"] << "\n\n"
       << "## Per-pixel outcome statistics\n\n"
       << "| size | pixels | HIT | MISS | EXHAUSTED | min iters | max iters | "
          "mean iters |\n|---|---|---|---|---|---|---|---|\n"
       << stats.str() << "\nNo FX-APP-3/5/6 event occurred for either size.\n\n"
       << "## Metrics\n\n"
       << "| size | group | mapping | Wt | K/R | N | c_setup | SIMD eff | "
          "utilization | loop slots | setup slots | refill events | "
          "total slots | speedup | vs | beats 8x4 tiles |\n"
          "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n";
    for (const Row &r : rows)
      md << "| " << r.size << " | " << r.group << " | " << r.mapping << " | "
         << r.wt << " | " << (r.param ? std::to_string(r.param) : "") << " | "
         << (r.n_batch ? std::to_string(r.n_batch) : "") << " | " << r.c_setup
         << " | " << fmt(100.0 * r.r.simd_eff(), 1) << "% | "
         << fmt(100.0 * r.r.utilization(), 1) << "% | " << r.r.loop_slots
         << " | " << r.r.setup_slots << " | "
         << (r.n_batch ? std::to_string(r.r.refill_events) : "") << " | "
         << r.r.total_slots() << " | "
         << (r.speedup > 0 ? fmt(r.speedup, 3) + "x" : "") << " | "
         << r.speedup_ref << " | " << r.beats_tile8x4 << " |\n";
  }
  std::cout << "wrote " << out << "/metrics.csv and " << out << "/summary.md\n";
  return 0;
}
