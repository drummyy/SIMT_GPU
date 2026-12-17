// See raymarch_count.hpp. Every operation follows raymarch_app.md in the
// stated grouping and order (FX-EXPR-1..3). Each operation result is bound to
// a named local before the next is evaluated, so the evaluation sequence (and
// thus which event would be reported first) is fixed, not left to C++'s
// unspecified argument evaluation order.
#include "raymarch_count.hpp"

#include <stdexcept>

#include "fx.hpp"

namespace rm {
namespace {

using fx::raw;

struct Vec3 {
  raw x, y, z;
};

// RM-CAM-1.
constexpr Vec3 kOrigin{0x00000000 /* 0.0 */, 0x00010000 /* 1.0 */,
                       static_cast<raw>(0xFFFD0000u) /* -3.0 */};
// RM-SCN-2.
constexpr Vec3 kSphereC{0x00000000, 0x00010000 /* 1.0 */, 0x00010000 /* 1.0 */};
constexpr raw kSphereR = 0x00010000; /* 1.0 */
// RM-SCN-3.
constexpr Vec3 kBoxC{static_cast<raw>(0xFFFE0000u) /* -2.0 */,
                     0x00008000 /* 0.5 */, 0x00010000 /* 1.0 */};
constexpr Vec3 kBoxH{0x00008000, 0x00008000, 0x00008000}; /* 0.5 each */
// RM-MARCH-1.
constexpr int kMaxSteps = 64;
constexpr raw kEps = 0x00000040;  /* 2^-10 */
constexpr raw kTmax = 0x00140000; /* 20.0 */

// RM-SCN-2.
raw sdf_sphere(const Vec3 &p) {
  const raw ex = fx::fxsub(p.x, kSphereC.x);
  const raw ey = fx::fxsub(p.y, kSphereC.y);
  const raw ez = fx::fxsub(p.z, kSphereC.z);
  const raw xx = fx::fxmul(ex, ex);
  const raw yy = fx::fxmul(ey, ey);
  const raw s1 = fx::fxadd(xx, yy);
  const raw zz = fx::fxmul(ez, ez);
  const raw s2 = fx::fxadd(s1, zz);
  const raw r = fx::fxsqrt(s2);
  return fx::fxsub(r, kSphereR);
}

// RM-SCN-3.
raw sdf_box(const Vec3 &p) {
  const raw dx = fx::fxsub(p.x, kBoxC.x);
  const raw ax = fx::fxabs(dx);
  const raw qx = fx::fxsub(ax, kBoxH.x);
  const raw mx = fx::fxmax(qx, 0x00000000);
  const raw dy = fx::fxsub(p.y, kBoxC.y);
  const raw ay = fx::fxabs(dy);
  const raw qy = fx::fxsub(ay, kBoxH.y);
  const raw my = fx::fxmax(qy, 0x00000000);
  const raw dz = fx::fxsub(p.z, kBoxC.z);
  const raw az = fx::fxabs(dz);
  const raw qz = fx::fxsub(az, kBoxH.z);
  const raw mz = fx::fxmax(qz, 0x00000000);

  const raw mxx = fx::fxmul(mx, mx);
  const raw myy = fx::fxmul(my, my);
  const raw s1 = fx::fxadd(mxx, myy);
  const raw mzz = fx::fxmul(mz, mz);
  const raw s2 = fx::fxadd(s1, mzz);
  const raw outside = fx::fxsqrt(s2);

  const raw qyz = fx::fxmax(qy, qz);
  const raw qxyz = fx::fxmax(qx, qyz);
  const raw inside = fx::fxmin(qxyz, 0x00000000);
  return fx::fxadd(outside, inside);
}

// RM-SCN-4 (with RM-SCN-1 d_plane = p.y).
raw scene(const Vec3 &p) {
  const raw d_plane = p.y;
  const raw d_sphere = sdf_sphere(p);
  const raw d_box = sdf_box(p);
  const raw m1 = fx::fxmin(d_plane, d_sphere);
  return fx::fxmin(m1, d_box);
}

} // namespace

PixelResult count_pixel(int i, int j, int log2w) {
  if (log2w != 5 && log2w != 7)
    throw std::invalid_argument("RM-IMG-4: only W = 32 or W = 128 permitted");
  const int w = 1 << log2w;
  const int h = w; // RM-IMG-1
  fx::g_pixel = fx::PixelCtx{i, j};

  // RM-CAM-2 (integer expressions in plain integer arithmetic).
  const raw fu = fx::fxfromint(2 * i + 1 - w);
  const raw u = fx::fxshr(fu, static_cast<std::uint32_t>(log2w));
  const raw fv = fx::fxfromint(h - 2 * j - 1);
  const raw v = fx::fxshr(fv, static_cast<std::uint32_t>(log2w));

  // RM-CAM-3.
  const raw uu = fx::fxmul(u, u);
  const raw vv = fx::fxmul(v, v);
  const raw s1 = fx::fxadd(uu, vv);
  const raw one = fx::fxmul(0x00010000, 0x00010000);
  const raw len2 = fx::fxadd(s1, one);

  // RM-CAM-4.
  const raw inv = fx::fxrsqrt(len2);
  const Vec3 d{fx::fxmul(u, inv), fx::fxmul(v, inv),
               fx::fxmul(0x00010000, inv)};
  // Note: braced-init-list elements are evaluated left to right in C++.

  // RM-MARCH-2 / RM-MARCH-3.
  raw t = 0x00000000;
  for (int s = 0; s < kMaxSteps; ++s) {
    const raw tx = fx::fxmul(d.x, t);
    const raw px = fx::fxadd(kOrigin.x, tx);
    const raw ty = fx::fxmul(d.y, t);
    const raw py = fx::fxadd(kOrigin.y, ty);
    const raw tz = fx::fxmul(d.z, t);
    const raw pz = fx::fxadd(kOrigin.z, tz);
    const raw dist = scene(Vec3{px, py, pz});
    if (fx::fxlt(dist, kEps))
      return PixelResult{s + 1, Outcome::kHit};
    t = fx::fxadd(t, dist);
    if (fx::fxgt(t, kTmax))
      return PixelResult{s + 1, Outcome::kMiss};
  }
  return PixelResult{kMaxSteps, Outcome::kExhausted};
}

std::vector<PixelResult> count_image(int log2w) {
  const int w = 1 << log2w;
  std::vector<PixelResult> out;
  out.reserve(static_cast<std::size_t>(w) * static_cast<std::size_t>(w));
  for (int j = 0; j < w; ++j)
    for (int i = 0; i < w; ++i)
      out.push_back(count_pixel(i, j, log2w));
  return out;
}

} // namespace rm
