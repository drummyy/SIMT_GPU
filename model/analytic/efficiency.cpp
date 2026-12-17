#include "efficiency.hpp"

#include <algorithm>
#include <stdexcept>

namespace eff {

double Result::simd_eff() const {
  return loop_slots == 0
             ? 0.0
             : static_cast<double>(useful) /
                   (static_cast<double>(wt) * static_cast<double>(loop_slots));
}

double Result::utilization() const {
  const std::int64_t tot = total_slots();
  return tot == 0 ? 0.0
                  : static_cast<double>(useful) /
                        (static_cast<double>(wt) * static_cast<double>(tot));
}

std::vector<int> order_tiles(int w, int h, int tw, int th) {
  if (tw <= 0 || th <= 0 || w % tw != 0 || h % th != 0)
    throw std::invalid_argument("order_tiles: tile must divide image");
  std::vector<int> order;
  order.reserve(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
  for (int ty = 0; ty < h / th; ++ty)
    for (int tx = 0; tx < w / tw; ++tx)
      for (int y = 0; y < th; ++y)
        for (int x = 0; x < tw; ++x)
          order.push_back((ty * th + y) * w + (tx * tw + x));
  return order;
}

std::vector<int> apply_order(const std::vector<int> &iters,
                             const std::vector<int> &order) {
  std::vector<int> out;
  out.reserve(order.size());
  for (int idx : order)
    out.push_back(iters.at(static_cast<std::size_t>(idx)));
  return out;
}

Result baseline(const std::vector<int> &ordered, int wt, int c_setup) {
  if (wt <= 0 || c_setup < 0)
    throw std::invalid_argument("baseline: bad parameters");
  Result r;
  r.wt = wt;
  const std::size_t n = ordered.size();
  for (std::size_t base = 0; base < n; base += static_cast<std::size_t>(wt)) {
    const std::size_t end = std::min(n, base + static_cast<std::size_t>(wt));
    int mx = 0;
    for (std::size_t k = base; k < end; ++k) {
      mx = std::max(mx, ordered[k]);
      r.useful += ordered[k];
    }
    r.loop_slots += mx;
    r.setup_slots += c_setup;
  }
  return r;
}

Result persistent(const std::vector<int> &ordered, int wt, int k, int c_setup,
                  int n_batch) {
  if (wt <= 0 || k <= 0 || c_setup < 0 || n_batch <= 0)
    throw std::invalid_argument("persistent: bad parameters");
  for (int v : ordered)
    if (v <= 0)
      throw std::invalid_argument("persistent: iterations must be >= 1");
  Result r;
  r.wt = wt;
  const std::size_t n = ordered.size();
  std::size_t next = 0; // global pixel counter
  // remaining[w][lane]: loop iterations left for the lane's pixel; 0 = free.
  std::vector<std::vector<int>> remaining(
      static_cast<std::size_t>(k),
      std::vector<int>(static_cast<std::size_t>(wt), 0));
  std::vector<bool> done(static_cast<std::size_t>(k), false);
  int live = k;
  while (live > 0) {
    for (std::size_t w = 0; w < static_cast<std::size_t>(k); ++w) {
      if (done[w])
        continue;
      auto &lanes = remaining[w];
      int idle = 0;
      for (int rem : lanes)
        idle += rem == 0 ? 1 : 0;
      const int busy = wt - idle;
      const std::size_t left = n - next;
      const bool refill = left > 0 && idle > 0 &&
                          (idle >= n_batch || busy == 0 ||
                           left < static_cast<std::size_t>(n_batch));
      bool fetched = false;
      if (refill) {
        for (auto &rem : lanes) {
          if (rem == 0 && next < n) {
            rem = ordered[next++];
            fetched = true;
          }
        }
      }
      int active = 0;
      for (int rem : lanes)
        active += rem > 0 ? 1 : 0;
      if (active == 0) { // no work left anywhere for this warp
        done[w] = true;
        --live;
        continue;
      }
      if (fetched) {
        r.setup_slots += c_setup;
        r.refill_events += 1;
      }
      r.loop_slots += 1;
      r.useful += active;
      for (auto &rem : lanes)
        if (rem > 0)
          --rem;
    }
  }
  return r;
}

Result compaction(const std::vector<int> &ordered, int wt, int rr,
                  int c_setup) {
  if (wt <= 0 || rr <= 0 || c_setup < 0)
    throw std::invalid_argument("compaction: bad parameters");
  Result r;
  r.wt = wt;
  const std::size_t n = ordered.size();
  const std::size_t gsize =
      static_cast<std::size_t>(wt) * static_cast<std::size_t>(rr);
  for (std::size_t base = 0; base < n; base += gsize) {
    const std::size_t end = std::min(n, base + gsize);
    int mx = 0;
    for (std::size_t q = base; q < end; ++q) {
      mx = std::max(mx, ordered[q]);
      r.useful += ordered[q];
    }
    for (int it = 0; it < mx; ++it) {
      std::int64_t active = 0;
      for (std::size_t q = base; q < end; ++q)
        active += ordered[q] > it ? 1 : 0;
      r.loop_slots += (active + wt - 1) / wt;
    }
    r.setup_slots += c_setup;
  }
  return r;
}

} // namespace eff
