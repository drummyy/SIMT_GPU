# TinySIMT GPU kernel: Q16.16 signed-distance-field ray marcher.
#
# Implements docs/spec/raymarch_app.md (RM-*) with the arithmetic of
# docs/spec/fixed_point.md (FX-*) and the instructions of docs/spec/gpu_isa.md
# (ISA-*). Written from the spec only (CLAUDE.md rule 1, RM-ROLE-1).
#
# One thread per pixel. Launch (launch_protocol.md LP-RM-1..5):
#   NUM_THREADS = W*W, KERNEL_PC = 0x4000_0000 (this file's first instruction,
#   LP-RM-5 / MM-SW-5), ARG_PTR = 0x8003_0000 pointing at
#   { word 0: FB_BASE, word 1: W, word 2: log2W }  (LP-RM-2).
#
# Arithmetic rules followed throughout:
#   - FX-EXPR-1..3: every Q16.16 operation is one instruction whose 32-bit result
#     is the operand of the next; grouping and order are exactly as written in
#     the spec. The only exceptions are the two folds RM-ROLE-5 permits, both
#     applied here (F1 in RM-CAM-3, F2 in RM-CAM-4; see those sections). Every
#     other operation, including ones with a known exact result (fxadd(0, x),
#     fxsub(x, 0)), is executed as written, so apart from F1/F2 the instruction
#     stream maps 1:1 onto the spec expressions.
#   - Operation -> instruction mapping (gpu_isa.md 3.5): fxadd = ADD, fxsub = SUB,
#     fxmul = FXMUL, fxsqrt = FXSQRT, fxrsqrt = FXRSQRT, fxmin = MIN, fxmax = MAX,
#     fxabs(a) = MAX(a, SUB(x0, a)), fxshr = SRA, fxfromint = SLLI 16,
#     fxlt(a, b) = BLT a, b / SLT, fxgt(a, b) = BLT b, a. No unsigned compare is
#     applied to a Q16.16 value (FX-CMP-2).
#   - FX-CONST-1/2: every constant is the raw hex of the spec, built with LUI/ADDI.
#
# Register allocation (ABI names; all values are per lane):
#   s0  d.x          s1  d.y          s2  d.z          s3  t (Q16.16)
#   s4  s (step, integer)             s5  ONE    = 0x00010000
#   s6  o.z = 0xFFFD0000              s7  cb.x   = 0xFFFE0000
#   s8  HALF = 0x00008000 (cb.y and every hb_k)
#   s9  RM_EPS = 0x00000040           s10 RM_TMAX = 0x00140000
#   s11 RM_MAX_STEPS = 64 (integer)
#   a3  pixel byte address FB_BASE + 4*(j*W + i)
#   a4 p.x  a5 p.y  a6 p.z  a7 dist   t0..t6 scratch
# Constants shared by value with o and cs/cb: o.x = cs.x = 0x00000000 (x0),
# o.y = cs.y = cs.z = rs = cb.z = 0x00010000 (s5), cb.y = hb_k = 0x00008000 (s8).

.include "tinysimt.inc"

    .section .text.entry, "ax"
    .globl  _start
_start:
# ---------------------------------------------------------------------------
# Launch arguments (LP-RM-2, ISA-CUST-8)
# ---------------------------------------------------------------------------
    sreg    t0, SREG_TID            # t0 = tid (0 <= tid < W*W, LP-RM-1)
    sreg    t1, SREG_ARGPTR         # t1 = ARG_PTR
    lw      a0, 0(t1)               # a0 = FB_BASE (word 0)
    lw      a1, 4(t1)               # a1 = W       (word 1); H = W (RM-IMG-1)
    lw      a2, 8(t1)               # a2 = log2W   (word 2)

# ---------------------------------------------------------------------------
# RM-MAP-1: tid -> pixel (i, j) by 8x4 tiles, integer arithmetic
#   t = tid >> 5, l = tid & 31
#   tx = t & (W/8 - 1), ty = t >> (log2W - 3)
#   i = 8*tx + (l & 7), j = 4*ty + (l >> 3)
# ---------------------------------------------------------------------------
    srli    t2, t0, 5               # t2 = t (warp id); tid >= 0, so SRLI = shift
    andi    t3, t0, 31              # t3 = l (lane)
    srli    t4, a1, 3               # t4 = W/8 (W is a power of two >= 8)
    addi    t4, t4, -1              # t4 = W/8 - 1 (mask)
    and     t5, t2, t4              # t5 = tx = t & (W/8 - 1)
    addi    t6, a2, -3              # t6 = log2W - 3
    srl     t6, t2, t6              # t6 = ty = t >> (log2W - 3)
    slli    t5, t5, 3               # t5 = 8*tx
    andi    t4, t3, 7               # t4 = l & 7
    add     a4, t5, t4              # a4 = i = 8*tx + (l & 7)
    slli    t6, t6, 2               # t6 = 4*ty
    srli    t4, t3, 3               # t4 = l >> 3
    add     a5, t6, t4              # a5 = j = 4*ty + (l >> 3)

# ---------------------------------------------------------------------------
# RM-FB-1/RM-FB-3: pixel byte address = FB_BASE + 4*(j*W + i)
#   j*W = j << log2W (W = 2^log2W, RM-IMG-1); exact (B9: j*W + i < 16384).
# ---------------------------------------------------------------------------
    sll     t0, a5, a2              # t0 = j*W
    add     t0, t0, a4              # t0 = j*W + i
    slli    t0, t0, 2               # t0 = 4*(j*W + i)
    add     a3, a0, t0              # a3 = FB_BASE + 4*(j*W + i)

.ifdef RM_PROBE_MAP
    # Test build only (kernels/tests, never the shipped kernel): store tid at
    # the pixel address and stop, to check RM-MAP-1/RM-FB-3 in isolation.
    sreg    t0, SREG_TID
    sw      t0, 0(a3)
    exit
.endif

# ---------------------------------------------------------------------------
# RM-CAM-2: screen coordinates (H = W)
#   u = fxshr(fxfromint(2*i + 1 - W), log2W)
#   v = fxshr(fxfromint(H - 2*j - 1), log2W)
# The integer parts (2*i + 1 - W, H - 2*j - 1) are plain integer arithmetic,
# exact by B9, so their evaluation order does not matter.
# ---------------------------------------------------------------------------
    slli    t0, a4, 1               # 2*i
    addi    t0, t0, 1               # 2*i + 1
    sub     t0, t0, a1              # n_u = 2*i + 1 - W
    slli    t0, t0, 16              # fxfromint(n_u)            (FX-CVT-1)
    sra     t0, t0, a2              # u = fxshr(., log2W)        (FX-SHR-1)
    slli    t1, a5, 1               # 2*j
    sub     t1, a1, t1              # H - 2*j
    addi    t1, t1, -1              # n_v = H - 2*j - 1
    slli    t1, t1, 16              # fxfromint(n_v)
    sra     t1, t1, a2              # v = fxshr(., log2W)
                                    # t0 = u, t1 = v
.ifdef RM_PROBE_UV
    # Test build only: store u at the pixel address and v at the same pixel
    # address + 4*W*W (a second W*W word plane), then stop (RM-CAM-2 check).
    sw      t0, 0(a3)
    sll     t2, a1, a2              # W*W
    slli    t2, t2, 2               # 4*W*W
    add     t2, a3, t2
    sw      t1, 0(t2)
    exit
.endif

# ---------------------------------------------------------------------------
# Constants (FX-CONST-1, RM-CAM-1, RM-SCN-2/3, RM-MARCH-1)
# ---------------------------------------------------------------------------
    lui     s5, 0x00010             # s5 = 0x00010000 /* 1.0 */
    lui     s6, 0xFFFD0             # s6 = 0xFFFD0000 /* -3.0 */  o.z
    lui     s7, 0xFFFE0             # s7 = 0xFFFE0000 /* -2.0 */  cb.x
    lui     s8, 0x00008             # s8 = 0x00008000 /* 0.5 */   cb.y, hb
    addi    s9, x0, 0x040           # s9 = 0x00000040 /* 2^-10 */ RM_EPS
    lui     s10, 0x00140            # s10 = 0x00140000 /* 20.0 */ RM_TMAX
    addi    s11, x0, 64             # s11 = RM_MAX_STEPS = 64 (integer)

# ---------------------------------------------------------------------------
# RM-CAM-3: len2 = fxadd(fxadd(fxmul(u, u), fxmul(v, v)), fxmul(1.0, 1.0))
# RM-ROLE-5 fold F1: fxmul(0x00010000, 0x00010000) is replaced by the constant
# 0x00010000 (s5), so the outer fxadd takes s5 directly.
# ---------------------------------------------------------------------------
    fxmul   t2, t0, t0              # fxmul(u, u)
    fxmul   t3, t1, t1              # fxmul(v, v)
    add     t2, t2, t3              # fxadd(fxmul(u,u), fxmul(v,v))
    add     t2, t2, s5              # len2 = fxadd(., 0x00010000)  (F1, RM-ROLE-5)

# ---------------------------------------------------------------------------
# RM-CAM-4: inv = fxrsqrt(len2); d = (fxmul(u, inv), fxmul(v, inv),
#           fxmul(0x00010000, inv)). len2 >= 1.0 (B2/B3).
# RM-ROLE-5 fold F2: fxmul(0x00010000, inv) is replaced by inv, i.e. d.z = inv.
# inv is computed straight into s2 (the d.z register), so no move is needed.
# ---------------------------------------------------------------------------
    fxrsqrt s2, t2                  # inv = fxrsqrt(len2) = d.z  (F2, RM-ROLE-5)
    fxmul   s0, t0, s2              # d.x = fxmul(u, inv)
    fxmul   s1, t1, s2              # d.y = fxmul(v, inv)
.ifdef RM_PROBE_DIR
    # Test build only: store len2, inv, d.x, d.y, d.z in five W*W word planes
    # (plane k at pixel address + k*4*W*W), then stop (RM-CAM-3/4 check).
    sll     t4, a1, a2              # W*W
    slli    t4, t4, 2               # plane stride 4*W*W
    add     t5, a3, x0
    sw      t2, 0(t5)
    add     t5, t5, t4
    sw      s2, 0(t5)               # inv (= d.z after F2)
    add     t5, t5, t4
    sw      s0, 0(t5)
    add     t5, t5, t4
    sw      s1, 0(t5)
    add     t5, t5, t4
    sw      s2, 0(t5)
    exit
.endif

# ---------------------------------------------------------------------------
# RM-MARCH-2 / RM-MARCH-3: march loop.
# t = 0x00000000, s = 0. One SSY brackets the loop; both exits (HIT, MISS)
# branch to its target DONE, so divergent exits use the break rule ISA-CF-5(a)
# (lanes park, nothing pushed) and the stack depth stays 1 (gpu_isa.md 6.2).
# The loop-back branch compares the step counter, which is equal in all active
# lanes, so it is always uniform (ISA-CF-3/4).
# ---------------------------------------------------------------------------
    addi    s3, x0, 0               # t = 0x00000000
    addi    s4, x0, 0               # s = 0
    ssy     DONE                    # push {SYNC, DONE, active}   (ISA-CF-1)
LOOP:
    # (1) p = o + d*t, per axis fxadd(o_k, fxmul(d_k, t))
    fxmul   t0, s0, s3              # fxmul(d.x, t)
    add     a4, x0, t0              # p.x = fxadd(o.x = 0x00000000, .)
    fxmul   t0, s1, s3              # fxmul(d.y, t)
    add     a5, s5, t0              # p.y = fxadd(o.y = 0x00010000, .)
    fxmul   t0, s2, s3              # fxmul(d.z, t)
    add     a6, s6, t0              # p.z = fxadd(o.z = 0xFFFD0000, .)

    # (2) dist = scene(p)
    # RM-SCN-1: d_plane = p.y  (a5, used directly below)

    # RM-SCN-2: sphere, cs = (0, 1.0, 1.0), rs = 1.0
    sub     t0, a4, x0              # ex = fxsub(p.x, cs.x = 0x00000000)
    sub     t1, a5, s5              # ey = fxsub(p.y, cs.y = 0x00010000)
    sub     t2, a6, s5              # ez = fxsub(p.z, cs.z = 0x00010000)
    fxmul   t0, t0, t0              # fxmul(ex, ex)
    fxmul   t1, t1, t1              # fxmul(ey, ey)
    fxmul   t2, t2, t2              # fxmul(ez, ez)
    add     t0, t0, t1              # fxadd(fxmul(ex,ex), fxmul(ey,ey))
    add     t0, t0, t2              # fxadd(., fxmul(ez,ez))
    fxsqrt  t0, t0                  # fxsqrt(.)
    sub     t0, t0, s5              # d_sphere = fxsub(., rs = 0x00010000)

    # RM-SCN-3: box, cb = (-2.0, 0.5, 1.0), hb = (0.5, 0.5, 0.5)
    #   q_k = fxsub(fxabs(fxsub(p_k, cb_k)), hb_k), fxabs(a) = MAX(a, SUB(0, a))
    sub     t1, a4, s7              # fxsub(p.x, cb.x = 0xFFFE0000)
    sub     t3, x0, t1              #   -(.)
    max     t1, t1, t3              # fxabs(.)
    sub     t1, t1, s8              # q_x = fxsub(., hb.x = 0x00008000)
    sub     t2, a5, s8              # fxsub(p.y, cb.y = 0x00008000)
    sub     t3, x0, t2              #   -(.)
    max     t2, t2, t3              # fxabs(.)
    sub     t2, t2, s8              # q_y = fxsub(., hb.y = 0x00008000)
    sub     t3, a6, s5              # fxsub(p.z, cb.z = 0x00010000)
    sub     t4, x0, t3              #   -(.)
    max     t3, t3, t4              # fxabs(.)
    sub     t3, t3, s8              # q_z = fxsub(., hb.z = 0x00008000)
    #   m_k = fxmax(q_k, 0x00000000)
    max     t4, t1, x0              # m_x
    max     t5, t2, x0              # m_y
    max     t6, t3, x0              # m_z
    #   outside = fxsqrt(fxadd(fxadd(fxmul(m_x,m_x), fxmul(m_y,m_y)), fxmul(m_z,m_z)))
    fxmul   t4, t4, t4              # fxmul(m_x, m_x)
    fxmul   t5, t5, t5              # fxmul(m_y, m_y)
    fxmul   t6, t6, t6              # fxmul(m_z, m_z)
    add     t4, t4, t5              # fxadd(fxmul(m_x,m_x), fxmul(m_y,m_y))
    add     t4, t4, t6              # fxadd(., fxmul(m_z,m_z))
    fxsqrt  t4, t4                  # outside
    #   inside = fxmin(fxmax(q_x, fxmax(q_y, q_z)), 0x00000000)
    max     t5, t2, t3              # fxmax(q_y, q_z)
    max     t5, t1, t5              # fxmax(q_x, .)
    min     t5, t5, x0              # inside = fxmin(., 0x00000000)
    add     t4, t4, t5              # d_box = fxadd(outside, inside)

    # RM-SCN-4: scene(p) = fxmin(fxmin(d_plane, d_sphere), d_box)
    min     a7, a5, t0              # fxmin(d_plane, d_sphere)
    min     a7, a7, t4              # dist = fxmin(., d_box)

    # (3) if fxlt(dist, RM_EPS): HIT at step s, stop (lane parks at DONE)
    blt     a7, s9, DONE
    # (4) t = fxadd(t, dist)
    add     s3, s3, a7
    # (5) if fxgt(t, RM_TMAX): MISS, stop (lane parks at DONE)
    blt     s10, s3, DONE
    # next step: s = s + 1; continue while s < RM_MAX_STEPS (uniform)
    addi    s4, s4, 1
    blt     s4, s11, LOOP
    # fall-through: RM-MARCH-3 EXHAUSTED (s = 64)
DONE:
    join                            # pop SYNC, restore the SSY mask (ISA-CF-6)

# ---------------------------------------------------------------------------
# RM-SHADE-1..3: gray = 255 - 4*s on HIT, 0 on MISS or EXHAUSTED.
# A lane's state at DONE identifies its result without extra per-iteration
# work:
#   HIT       : left at (3), so dist < RM_EPS holds and s is the hit step.
#   MISS      : left at (5); (3) did not stop it, so dist >= RM_EPS.
#   EXHAUSTED : every step passed (3), so the last dist >= RM_EPS.
# Hence HIT <=> fxlt(dist, RM_EPS) at DONE. hit = SLT(dist, RM_EPS) in {0, 1};
# mask = 0 - hit in {0x00000000, 0xFFFFFFFF}; gray = (255 - 4*s) & mask.
# Integer arithmetic (RM-SHADE-1): 4*s <= 252 (B9), so gray is in 3..255 on
# HIT and bits [31:8] are 0 (RM-FB-2).
# ---------------------------------------------------------------------------
    slt     t0, a7, s9              # hit = fxlt(dist, RM_EPS)
    sub     t0, x0, t0              # mask
    slli    t1, s4, 2               # 4*s
    addi    t2, x0, 255             # 255
    sub     t1, t2, t1              # 255 - 4*s
    and     t1, t1, t0              # gray
    sw      t1, 0(a3)               # framebuffer word (RM-FB-1..3)
    exit                            # stack is empty here (ISA-CF-9)
