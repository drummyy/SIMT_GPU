// Normative Q16.16 ray marcher (raymarch_app.md, RM-ROLE-2).
//
// Every operation goes through fx::Checked so that FX-APP-3/5/6 events stop
// the render (FX-APP-2). Compound expressions are written one operation per
// statement, innermost first and left to right, in the grouping written in
// the spec (FX-EXPR-1/2). This also fixes which event is reported first.
#include <stdexcept>
#include <string>

#include "raymarch.hpp"

namespace rm {

namespace {

constexpr fx::raw kZero = 0x00000000;
constexpr fx::raw kOne = 0x00010000; /* 1.0 */

// RM-CAM-1.
constexpr Vec3 kOrigin{0x00000000 /* 0.0 */, 0x00010000 /* 1.0 */,
                       static_cast<fx::raw>(0xFFFD0000) /* -3.0 */};

// RM-SCN-2.
constexpr Vec3 kSphereC{0x00000000, 0x00010000 /* 1.0 */, 0x00010000 /* 1.0 */};
constexpr fx::raw kSphereR = 0x00010000; /* 1.0 */

// RM-SCN-3.
constexpr Vec3 kBoxC{static_cast<fx::raw>(0xFFFE0000) /* -2.0 */,
                     0x00008000 /* 0.5 */, 0x00010000 /* 1.0 */};
constexpr Vec3 kBoxH{0x00008000, 0x00008000, 0x00008000}; /* 0.5 each */

// fxadd(fxadd(fxmul(a,a), fxmul(b,b)), fxmul(c,c)), in that grouping.
fx::raw sum_squares(fx::raw a, fx::raw b, fx::raw c, const fx::Checked &k) {
  const fx::raw a2 = k.mul(a, a);
  const fx::raw b2 = k.mul(b, b);
  const fx::raw ab = k.add(a2, b2);
  const fx::raw c2 = k.mul(c, c);
  return k.add(ab, c2);
}

} // namespace

ImageConfig config_for_width(int w) {
  if (w == kRmDv.w) {
    return kRmDv;
  }
  if (w == kRmBench.w) {
    return kRmBench;
  }
  throw std::invalid_argument("image width " + std::to_string(w) +
                              " not permitted (RM-IMG-4: only 32 or 128)");
}

const char *outcome_name(Outcome o) noexcept {
  switch (o) {
  case Outcome::Hit:
    return "HIT";
  case Outcome::Miss:
    return "MISS";
  case Outcome::Exhausted:
    return "EXHAUSTED";
  }
  return "?";
}

// RM-CAM-2: u = fxshr(fxfromint(2*i + 1 - W), log2W). Integer part in int.
fx::raw screen_u(int i, const ImageConfig &cfg, const fx::Checked &c) {
  const std::int32_t n = 2 * i + 1 - cfg.w;
  const fx::raw f = c.fromint(n);
  return c.shr(f, static_cast<std::uint32_t>(cfg.log2w));
}

// RM-CAM-2: v = fxshr(fxfromint(H - 2*j - 1), log2W).
fx::raw screen_v(int j, const ImageConfig &cfg, const fx::Checked &c) {
  const std::int32_t n = cfg.w - 2 * j - 1;
  const fx::raw f = c.fromint(n);
  return c.shr(f, static_cast<std::uint32_t>(cfg.log2w));
}

Vec3 ray_dir(int i, int j, const ImageConfig &cfg, const fx::Checked &c) {
  const fx::raw u = screen_u(i, cfg, c);
  const fx::raw v = screen_v(j, cfg, c);
  // RM-CAM-3: len2 = fxadd(fxadd(fxmul(u,u), fxmul(v,v)), fxmul(1.0, 1.0)).
  const fx::raw len2 = sum_squares(u, v, kOne, c);
  // RM-CAM-4.
  const fx::raw inv = c.rsqrt(len2);
  const fx::raw dx = c.mul(u, inv);
  const fx::raw dy = c.mul(v, inv);
  const fx::raw dz = c.mul(kOne, inv);
  return Vec3{dx, dy, dz};
}

fx::raw scene(const Vec3 &p, const fx::Checked &c) {
  // RM-SCN-1.
  const fx::raw d_plane = p.y;

  // RM-SCN-2.
  const fx::raw ex = c.sub(p.x, kSphereC.x);
  const fx::raw ey = c.sub(p.y, kSphereC.y);
  const fx::raw ez = c.sub(p.z, kSphereC.z);
  const fx::raw s_sum = sum_squares(ex, ey, ez, c);
  const fx::raw s_root = c.sqrt(s_sum);
  const fx::raw d_sphere = c.sub(s_root, kSphereR);

  // RM-SCN-3, per axis: q_k = fxsub(fxabs(fxsub(p_k, cb_k)), hb_k);
  // m_k = fxmax(q_k, 0).
  const fx::raw bx = c.sub(p.x, kBoxC.x);
  const fx::raw ax = c.abs(bx);
  const fx::raw qx = c.sub(ax, kBoxH.x);
  const fx::raw mx = c.max(qx, kZero);
  const fx::raw by = c.sub(p.y, kBoxC.y);
  const fx::raw ay = c.abs(by);
  const fx::raw qy = c.sub(ay, kBoxH.y);
  const fx::raw my = c.max(qy, kZero);
  const fx::raw bz = c.sub(p.z, kBoxC.z);
  const fx::raw az = c.abs(bz);
  const fx::raw qz = c.sub(az, kBoxH.z);
  const fx::raw mz = c.max(qz, kZero);
  const fx::raw o_sum = sum_squares(mx, my, mz, c);
  const fx::raw outside = c.sqrt(o_sum);
  // inside = fxmin(fxmax(q_x, fxmax(q_y, q_z)), 0).
  const fx::raw qyz = c.max(qy, qz);
  const fx::raw qxyz = c.max(qx, qyz);
  const fx::raw inside = c.min(qxyz, kZero);
  const fx::raw d_box = c.add(outside, inside);

  // RM-SCN-4: fxmin(fxmin(d_plane, d_sphere), d_box).
  const fx::raw ps = c.min(d_plane, d_sphere);
  return c.min(ps, d_box);
}

std::uint32_t shade_word(Outcome o, int step) {
  if (o == Outcome::Hit) {
    // RM-SHADE-1: gray = 255 - 4*s; RM-FB-2: bits [31:8] = 0.
    return static_cast<std::uint32_t>(255 - 4 * step);
  }
  return 0; // RM-SHADE-2.
}

PixelResult march_fixed(int i, int j, const ImageConfig &cfg,
                        const fx::Checked &c) {
  const Vec3 d = ray_dir(i, j, cfg, c);
  fx::raw t = 0x00000000;
  for (int s = 0; s < kMaxSteps; ++s) {
    // (1) p = o + d*t, per component: fxadd(o_k, fxmul(d_k, t)).
    const fx::raw tx = c.mul(d.x, t);
    const fx::raw px = c.add(kOrigin.x, tx);
    const fx::raw ty = c.mul(d.y, t);
    const fx::raw py = c.add(kOrigin.y, ty);
    const fx::raw tz = c.mul(d.z, t);
    const fx::raw pz = c.add(kOrigin.z, tz);
    // (2)
    const fx::raw dist = scene(Vec3{px, py, pz}, c);
    // (3)
    if (c.lt(dist, kEps)) {
      return PixelResult{Outcome::Hit, s, shade_word(Outcome::Hit, s)};
    }
    // (4)
    t = c.add(t, dist);
    // (5)
    if (c.gt(t, kTmax)) {
      return PixelResult{Outcome::Miss, -1, shade_word(Outcome::Miss, -1)};
    }
  }
  // RM-MARCH-3.
  return PixelResult{Outcome::Exhausted, -1,
                     shade_word(Outcome::Exhausted, -1)};
}

std::vector<PixelResult> render_fixed(const ImageConfig &cfg) {
  std::vector<PixelResult> out;
  out.reserve(static_cast<std::size_t>(cfg.w) *
              static_cast<std::size_t>(cfg.w));
  fx::Checked c;
  for (int j = 0; j < cfg.w; ++j) {
    for (int i = 0; i < cfg.w; ++i) {
      c.set_pixel(i, j);
      out.push_back(march_fixed(i, j, cfg, c));
    }
  }
  return out;
}

std::vector<std::uint8_t>
framebuffer_bytes(const std::vector<PixelResult> &pixels) {
  std::vector<std::uint8_t> bytes;
  bytes.reserve(pixels.size() * 4);
  for (const PixelResult &p : pixels) {
    for (int b = 0; b < 4; ++b) {
      bytes.push_back(static_cast<std::uint8_t>((p.word >> (8 * b)) & 0xFFu));
    }
  }
  return bytes;
}

} // namespace rm
