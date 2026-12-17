# Ray-marcher application

Status: owner pre-approved the recommended design, 2026-12-17 (the owner accepted
the recommended design as a whole without reviewing each item). A walkthrough was
then given to the owner, and the owner decided the four follow-up items (golden
hash format, float renderer role, permitted image sizes, framebuffer base address
as a dependency) as recommended (owner decisions 2026-12-17). Change of 2026-12-17,
decided by the main session under the owner's delegation of 2026-12-17: added
RM-MAP-1 (GPU 8x4-tile pixel mapping, ADR 0002 D3), resolved RM-FB-3 to
FB_BASE = 0x8002_0000, and updated RM-ROLE-4 and the Dependencies. Revision of
2026-12-17 (same delegation): Dependencies now cite LP-TIME-0..6. Revision of
2026-12-17, decided by the main session under the owner's delegation of
2026-12-17: added RM-ROLE-5 (constant folding of exact operations). Revision of
2026-12-17 (same delegation): RM-ROLE-5(f) extended to cycle counts and every
timing figure; informative note now says all three non-reference implementations
apply F1 and F2. This is the specification of the fixed-point (Q16.16)
signed-distance-field ray marcher that runs on the GPU and on the controller CPU
and must produce bit-identical images on both.

All arithmetic uses the operations of `fixed_point.md` (fxadd, fxsub, fxmul, fxabs,
fxmin, fxmax, fxlt, fxgt, fxsqrt, fxrsqrt, fxshr, fxfromint) and follows FX-EXPR-1
to FX-EXPR-3: every operation rounds and wraps individually, the grouping and
order written here are normative, and no fused, wider or reassociated form is
allowed. Every Q16.16 constant is raw hex (FX-CONST-1); decimal values in comments
are informative only. fxdiv is not used anywhere (FX-DIV-6). The only permitted
departure from executing every operation as written is the folding of RM-ROLE-5.

"Integer arithmetic" below means signed 32-bit integer arithmetic on plain
integers (not Q16.16). Every integer expression in this spec stays far inside the
signed 32-bit range.

## 1. Image and framebuffer

| ID | Rule |
|---|---|
| RM-IMG-1 | Images are square, W = H, with W a power of two. log2W = log2(W). |
| RM-IMG-2 | Two named configurations exist: RM_DV: W = H = 32 (log2W = 5), used by dv-system tests; RM_BENCH: W = H = 128 (log2W = 7), used for the CPU-vs-GPU comparison. |
| RM-IMG-3 | Pixel (i, j): i is the column, 0..W-1, counted from the left; j is the row, 0..H-1, counted from the top. |
| RM-IMG-4 | Only RM_DV and RM_BENCH are permitted. Any new size requires a spec change that redoes the RM-BND-1 argument (B1 assumes W <= 128 and W dividing 2^16). |
| RM-FB-1 | The framebuffer holds one 32-bit word per pixel, row-major: pixel (i, j) is at word index j*W + i. |
| RM-FB-2 | Bits [7:0] of the word hold the pixel's gray level 0..255 (section 5). Bits [31:8] are 0. Rationale: whole-word stores mean the GPU needs no byte-store support. |
| RM-FB-3 | The framebuffer base address is FB_BASE = 0x8002_0000 (`memory_map.md`, MM-SW-2). Pixel (i, j) is at byte address FB_BASE + 4*(j*W + i). |
| RM-HASH-1 | Image identity: SHA-256 over the W*H*4 bytes of the framebuffer in memory order, from word 0 to word W*H-1, with each word serialized little-endian (bits [7:0] first). Images are compared only by this hash or bit-exactly (CLAUDE.md rule 6). |
| RM-HASH-2 | Conversion to a viewable image (for example PGM from the low byte of each word) is a flow-script concern and is never part of a comparison. |
| RM-HASH-3 | Golden hash files: one per configuration, `kernels/golden/raymarch_32.sha256` (RM_DV) and `kernels/golden/raymarch_128.sha256` (RM_BENCH). Each file contains exactly the 64-character lowercase hex SHA-256 digest of the RM-HASH-1 byte stream, followed by a single newline (0x0A), and nothing else. |
| RM-HASH-4 | Golden hash files are produced from the host fixed-point reference renderer (RM-ROLE-2) and are installed only by the owner. |

## 2. Camera and ray generation

| ID | Rule |
|---|---|
| RM-CAM-1 | Ray origin o = (0x00000000 /* 0.0 */, 0x00010000 /* 1.0 */, 0xFFFD0000 /* -3.0 */), the same for every pixel. The camera looks along +z with a 90-degree field of view (tan(fov/2) = 1, so no scale factor) and square aspect. |
| RM-CAM-2 | Screen coordinates, with the integer expressions evaluated in integer arithmetic: u = fxshr(fxfromint(2*i + 1 - W), log2W); v = fxshr(fxfromint(H - 2*j - 1), log2W). |
| RM-CAM-3 | len2 = fxadd(fxadd(fxmul(u, u), fxmul(v, v)), fxmul(0x00010000, 0x00010000)), grouped and ordered exactly as written. |
| RM-CAM-4 | inv = fxrsqrt(len2). Ray direction d = (fxmul(u, inv), fxmul(v, inv), fxmul(0x00010000, inv)). |

Notes (informative, derived from the rules above; proofs in section 6):

- u and v are exact (no rounding): (2i + 1 - W) * 2^16 / W is an integer because
  W divides 2^16 for both configurations, and |2i + 1 - W| <= W - 1.
- len2 >= 0x00010000 > 0, so fxrsqrt never sees 0 or a negative input
  (FX-APP-5, FX-APP-6).
- d.z = inv exactly, because floor(0x00010000 * inv / 2^16) = inv.

Examples of u for RM_DV (W = 32, log2W = 5):

| i | 2i + 1 - W | fxfromint (exact n * 2^16) | fxshr by 5 (exact / 32) | u | Meaning |
|---|---|---|---|---|---|
| 0 | -31 | 0xFFE10000 (-2031616) | -63488 | 0xFFFF0800 | -0.96875 |
| 15 | -1 | 0xFFFF0000 (-65536) | -2048 | 0xFFFFF800 | -0.03125 |
| 31 | 31 | 0x001F0000 (2031616) | 63488 | 0x0000F800 | 0.96875 |

## 3. Scene

The scene is a union, by minimum, of three signed distance functions evaluated at a
point p = (p.x, p.y, p.z).

| ID | Rule |
|---|---|
| RM-SCN-1 | Ground plane y = 0: d_plane = p.y. |
| RM-SCN-2 | Sphere with center cs = (0x00000000, 0x00010000 /* 1.0 */, 0x00010000 /* 1.0 */) and radius rs = 0x00010000 /* 1.0 */. ex = fxsub(p.x, cs.x), ey = fxsub(p.y, cs.y), ez = fxsub(p.z, cs.z). d_sphere = fxsub(fxsqrt(fxadd(fxadd(fxmul(ex, ex), fxmul(ey, ey)), fxmul(ez, ez))), rs). |
| RM-SCN-3 | Box with center cb = (0xFFFE0000 /* -2.0 */, 0x00008000 /* 0.5 */, 0x00010000 /* 1.0 */) and half-extents hb = (0x00008000, 0x00008000, 0x00008000) /* 0.5 each */. For each axis k in {x, y, z}: q_k = fxsub(fxabs(fxsub(p_k, cb_k)), hb_k) and m_k = fxmax(q_k, 0x00000000). outside = fxsqrt(fxadd(fxadd(fxmul(m_x, m_x), fxmul(m_y, m_y)), fxmul(m_z, m_z))). inside = fxmin(fxmax(q_x, fxmax(q_y, q_z)), 0x00000000). d_box = fxadd(outside, inside). |
| RM-SCN-4 | scene(p) = fxmin(fxmin(d_plane, d_sphere), d_box), grouped exactly as written. |

## 4. March loop

| ID | Rule |
|---|---|
| RM-MARCH-1 | Constants: RM_MAX_STEPS = 64 (integer); RM_EPS = 0x00000040 /* 2^-10 */; RM_TMAX = 0x00140000 /* 20.0 */. |
| RM-MARCH-2 | Per pixel, t starts at 0x00000000. For s = 0, 1, ..., RM_MAX_STEPS - 1, in order: (1) p = (fxadd(o.x, fxmul(d.x, t)), fxadd(o.y, fxmul(d.y, t)), fxadd(o.z, fxmul(d.z, t))); (2) dist = scene(p); (3) if fxlt(dist, RM_EPS): result HIT at step s, stop; (4) t = fxadd(t, dist); (5) if fxgt(t, RM_TMAX): result MISS, stop. |
| RM-MARCH-3 | If all RM_MAX_STEPS iterations complete with neither HIT nor MISS, the result is EXHAUSTED. |

## 5. Shading

| ID | Rule |
|---|---|
| RM-SHADE-1 | HIT at step s: gray = 255 - 4*s (integer arithmetic). For s in 0..63 this gives 255..3. |
| RM-SHADE-2 | MISS or EXHAUSTED: gray = 0. |
| RM-SHADE-3 | FX-CVT-3 is satisfied by RM-SHADE-1/2: no Q16.16-to-pixel conversion is used; gray comes only from the integer step count. Rationale: there are no surface normals, so there is no normalization of a possibly zero-length gradient (FX-APP-6), and the cost per pixel depends on the step count, which produces the warp divergence the GPU study needs. |

## 6. Bounds (FX-APP-1)

| ID | Rule |
|---|---|
| RM-BND-1 | For every pixel of RM_DV and RM_BENCH, no operation in sections 2 to 5 overflows (FX-APP-3), no fxsqrt or fxrsqrt receives a negative input (FX-APP-5), and fxrsqrt never receives 0 (FX-APP-6). The argument is B1 to B9 below. Any change to the camera, scene, constants or image sizes must redo it. |

The argument works in real values (raw / 2^16). All bounds are deliberately loose
and are rigorous: each floor is accounted for directly, not approximated. Two
facts about fxmul (FX-MUL-1) are used throughout:

- (M1) If |x| <= X and |y| <= Y, X and Y are multiples of 2^-16, and X*Y <= 32767,
  then the exact x*y lies in [-X*Y, X*Y], and its floor to a multiple of 2^-16
  also lies in [-X*Y, X*Y], because -X*Y is itself a multiple of 2^-16 for every
  X, Y used below. This holds only for the two uses in this argument,
  X*Y = (W - 1)/W * 1.0 (B4) and X*Y = 1.0 * 20.0 (B6), the first because W
  divides 2^16; it is not true for arbitrary multiples of 2^-16, and any new use
  of M1 must check it again. So no wrap occurs and |fxmul(x, y)| <= X*Y.
- (M2) fxmul(x, x) >= 0, because the exact x*x >= 0 and the floor of a
  non-negative value is non-negative. With |x| <= X, it is at most X^2, so no
  wrap occurs when X^2 <= 32767.

**B1 (screen coordinates).** |2i + 1 - W| <= W - 1 <= 127, so fxfromint is exact,
with magnitude <= 127.0. fxshr by log2W is exact because W divides 2^16. Hence
|u|, |v| <= (W - 1)/W < 1.0.

**B2 (len2).** By M2 and B1, fxmul(u, u) and fxmul(v, v) each lie in [0, 1.0).
fxmul(0x00010000, 0x00010000) = 0x00010000 exactly. So
1.0 <= len2 < 3.0: no overflow, and len2 > 0.

**B3 (rsqrt input).** len2 >= 0x00010000 > 0, so FX-APP-5 and FX-APP-6 cannot
occur.

**B4 (inv and d).** By FX-RSQRT-1, r^2 * len2 <= 2^48 with len2 >= 2^16 gives
inv <= 2^16 raw, i.e. 0 < inv <= 1.0. (inv > 0 because len2 < 3.0 gives
inv >= 0.57.) By M1 with X < 1.0 and Y = 1.0, |d.x|, |d.y| <= 1.0. d.z = inv, so
0 < d.z <= 1.0. In short, |d_k| <= 1.0 for every k.

**B5 (t stays in [0, 20.0] at the start of every step).** At s = 0, t = 0. Step
(4) runs only when step (3) did not stop, i.e. when dist >= RM_EPS > 0, so t
never decreases and t >= 0 always. A negative dist (a point inside an object or
below the plane) always ends the loop as HIT before the update. Step s + 1 is
reached only when step (5) of step s did not stop, i.e. t <= RM_TMAX = 20.0.

**B6 (sample point).** By M1 with X = 1.0 and Y = 20.0, |fxmul(d_k, t)| <= 20.0.
|o_k| <= 3.0. So |p_k| <= 23.0 with no overflow in the fxadd.

**B7 (distances).**
- Plane: d_plane = p.y, |d_plane| <= 23.0.
- Sphere: |cs_k| <= 1.0, so |e_k| <= 24.0. By M2, each square is in
  [0, 576.0]. The sum of three squares is in [0, 1728.0], so the fxsqrt input is
  >= 0 (no FX-APP-5 event) and nothing overflows. fxsqrt output is in
  [0, 41.6] (sqrt(1728) = 41.57), so d_sphere is in [-1.0, 41.6].
- Box: |cb_k| <= 2.0, so |p_k - cb_k| <= 25.0. fxabs therefore never sees
  0x80000000, and its result is in [0, 25.0]. q_k is in [-0.5, 24.5] and m_k in
  [0, 24.5]. By M2, each square is in [0, 600.25], and the sum is in
  [0, 1800.75] (fxsqrt input >= 0). outside is in [0, 42.5], inside is in
  [-0.5, 0], and d_box is in [-0.5, 42.5].
- Scene: fxmin never overflows, and dist <= d_plane <= 23.0, dist >= -23.0.

**B8 (t update).** Step (4) runs with t <= 20.0 (B5) and RM_EPS <= dist <= 23.0
(B7), so t after the update is in (0, 43.0]: no overflow.

**B9 (integers).** 4*s <= 252, 2*i + 1 - W and H - 2*j - 1 are in [-127, 127],
and j*W + i < 16384.

**Margin.** The largest magnitude of any Q16.16 intermediate is 1800.75 (a sum of
squares in the box SDF), against the limit 32767.99998: a factor of more than 18.

The argument holds for both RM_DV and RM_BENCH. B1 is the only step that uses
W; it relies on W <= 128 for the bound 127 and on W dividing 2^16 for exactness.

## 7. Implementations and roles

| ID | Rule |
|---|---|
| RM-ROLE-1 | The GPU kernel (`kernels/raymarch/`), the CPU ray marcher (`sw/controller/`) and the host fixed-point reference renderer (`model/reference/`) each implement exactly this spec, independently of each other (CLAUDE.md rule 1). |
| RM-ROLE-2 | The image of the host fixed-point reference renderer is the golden source, subject to FX-APP-2 and FX-APP-4. |
| RM-ROLE-3 | The host float renderer uses the same camera, scene, march loop and shading as this spec, computed in IEEE double precision. It is non-normative: it is used only to measure fixed-point error and as a sanity check, is never compared bit-for-bit, and is never a golden source. |
| RM-ROLE-4 | The mapping of GPU threads to pixels is RM-MAP-1 (section 8). Out of scope for this spec: launch parameters and timing measurement (`launch_protocol.md`, LP-RM-* and LP-TIME-*). |
| RM-ROLE-5 | **Folding exact operations.** (a) An implementation may replace an operation of sections 2 to 5 by its result only where this spec shows that result to be exact and independent of the varying input. The permitted folds are exactly these two: F1, fxmul(0x00010000, 0x00010000) in RM-CAM-3 replaced by the constant 0x00010000 (B2); F2, fxmul(0x00010000, inv) in RM-CAM-4 replaced by inv, i.e. d.z = inv (note after RM-CAM-4; FX-MUL-1 gives fxmul(0x00010000, x) = x for every 32-bit x). Any other fold requires a spec change that adds it here with its proof. (b) Folding never changes a pixel bit, and an implementation that folds must still give the RM-HASH-1 hash of the golden image. (c) Folding by a compiler or assembler counts as folding. (d) The host fixed-point reference renderer (RM-ROLE-2) folds nothing: it executes every operation as written, so its FX-APP-2/5/6 checks see every operation. (e) In a CPU-vs-GPU comparison, the GPU kernel and the CPU ray marcher (both RV32I and RV32IM builds) apply the same subset of {F1, F2}. (f) Every reported instruction count, cycle count and other timing figure (including every LP-TIME-* figure and every CPU-vs-GPU comparison) states, for each implementation it covers, which of F1 and F2 that implementation folded. |

Informative: all three non-reference implementations (the GPU kernel and the
RV32I and RV32IM builds of the CPU ray marcher) apply F1 and F2; the reference
applies neither.

## 8. GPU pixel-to-thread mapping

| ID | Rule |
|---|---|
| RM-MAP-1 | The GPU kernel maps its global thread id tid (SREG TID, `gpu_isa.md` ISA-CUST-8), 0 <= tid < W*W, to pixel (i, j) by 8x4 tiles (ADR 0002 D3), in integer arithmetic: t = tid >> 5 and l = tid & 31 (t is the warp id, l the lane); tx = t mod (W/8) and ty = t div (W/8), computed with a mask and a shift (tx = t & (W/8 - 1), ty = t >> (log2W - 3)), since W is a power of two; i = 8*tx + (l & 7); j = 4*ty + (l >> 3). Each warp therefore covers one 8-column by 4-row tile; tiles are numbered row-major. |
| RM-MAP-2 | For W in {32, 128} (RM-IMG-4), RM-MAP-1 is a bijection from 0..W*W-1 onto the W*W pixels: t ranges over 0..(W/8)*(W/4) - 1, (tx, ty) ranges over 0..W/8 - 1 by 0..W/4 - 1, (l & 7, l >> 3) ranges over 0..7 by 0..3, so i = 8*tx + (l & 7) covers 0..W-1 and j = 4*ty + (l >> 3) covers 0..W-1, each pixel exactly once. (This requires W to be a multiple of 8, true for both configurations.) |
| RM-MAP-3 | The mapping affects performance only, never the image: every pixel's value depends only on (i, j) (sections 2 to 5). The CPU ray marcher may visit pixels in any order. |

## 9. Dependencies

- Framebuffer base address (RM-FB-3): FB_BASE = 0x8002_0000, `memory_map.md`
  MM-SW-2.
- Launch parameters, argument block and timing (RM-ROLE-4): `launch_protocol.md`
  LP-RM-1..5 and LP-TIME-0..6 (LP-TIME-4 is the CPU ray marcher's timed region).
- GPU instructions used by the kernel: `gpu_isa.md`.

## 10. Open items

None.
