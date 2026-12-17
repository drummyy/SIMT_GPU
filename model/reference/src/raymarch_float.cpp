// Non-normative IEEE double ray marcher (raymarch_app.md RM-ROLE-3).
// Same camera, scene, march loop and shading as the fixed-point renderer, with
// every Q16.16 constant converted from its raw spec value (raw / 2^16), so the
// constants are identical. Used only to measure fixed-point error.
#include <algorithm>
#include <cmath>

#include "raymarch.hpp"

namespace rm {

namespace {

constexpr double from_raw(fx::raw r) {
  return static_cast<double>(r) / 65536.0;
}

struct V3 {
  double x, y, z;
};

double scene_f(const V3 &p) {
  const V3 cs{from_raw(0x00000000), from_raw(0x00010000), from_raw(0x00010000)};
  const double rs = from_raw(0x00010000);
  const V3 cb{from_raw(static_cast<fx::raw>(0xFFFE0000)), from_raw(0x00008000),
              from_raw(0x00010000)};
  const V3 hb{from_raw(0x00008000), from_raw(0x00008000), from_raw(0x00008000)};

  const double d_plane = p.y;

  const double ex = p.x - cs.x, ey = p.y - cs.y, ez = p.z - cs.z;
  const double d_sphere = std::sqrt((ex * ex + ey * ey) + ez * ez) - rs;

  const double qx = std::abs(p.x - cb.x) - hb.x;
  const double qy = std::abs(p.y - cb.y) - hb.y;
  const double qz = std::abs(p.z - cb.z) - hb.z;
  const double mx = std::max(qx, 0.0), my = std::max(qy, 0.0),
               mz = std::max(qz, 0.0);
  const double outside = std::sqrt((mx * mx + my * my) + mz * mz);
  const double inside = std::min(std::max(qx, std::max(qy, qz)), 0.0);
  const double d_box = outside + inside;

  return std::min(std::min(d_plane, d_sphere), d_box);
}

} // namespace

std::vector<PixelResult> render_float(const ImageConfig &cfg) {
  const V3 o{from_raw(0x00000000), from_raw(0x00010000),
             from_raw(static_cast<fx::raw>(0xFFFD0000))};
  const double eps = from_raw(kEps);
  const double tmax = from_raw(kTmax);
  const double w = static_cast<double>(cfg.w);

  std::vector<PixelResult> out;
  out.reserve(static_cast<std::size_t>(cfg.w) *
              static_cast<std::size_t>(cfg.w));
  for (int j = 0; j < cfg.w; ++j) {
    for (int i = 0; i < cfg.w; ++i) {
      const double u = static_cast<double>(2 * i + 1 - cfg.w) / w;
      const double v = static_cast<double>(cfg.w - 2 * j - 1) / w;
      const double len2 = (u * u + v * v) + 1.0;
      const double inv = 1.0 / std::sqrt(len2);
      const V3 d{u * inv, v * inv, inv};

      PixelResult r{Outcome::Exhausted, -1, 0};
      double t = 0.0;
      for (int s = 0; s < kMaxSteps; ++s) {
        const V3 p{o.x + d.x * t, o.y + d.y * t, o.z + d.z * t};
        const double dist = scene_f(p);
        if (dist < eps) {
          r = PixelResult{Outcome::Hit, s, shade_word(Outcome::Hit, s)};
          break;
        }
        t = t + dist;
        if (t > tmax) {
          r = PixelResult{Outcome::Miss, -1, shade_word(Outcome::Miss, -1)};
          break;
        }
      }
      out.push_back(r);
    }
  }
  return out;
}

} // namespace rm
