# Q16.16 fixed-point arithmetic

Status: owner decisions of 2026-12-17, five rounds: (1) representation, constants,
add/sub, neg/abs, fxmul, fxdiv and application overflow requirements; (2)
comparisons, shifts, conversions, min/max/clamp, compound expressions, flags and
the overflow definition for the reference renderer; (3) shift amounts outside
0..31, fxclamp with lo > hi, and fxsqrt/fxrsqrt; (4) fxrsqrt(0) as a reference
renderer error event; (5) FX-EXPR-1 scoped to Q16.16-valued results, and FX-APP-1
extended to FX-APP-5 / FX-APP-6 events. Revision of 2026-12-17, decided by the
main session under the owner's delegation of 2026-12-17: FX-APP-7 defines the
"first event" order for FX-APP-2/5/6 reporting (diagnostics only). No open items remain. Source of truth for Q16.16
arithmetic in the GPU, the RV32I/RV32IM controller software, the C++ ISS and the
host fixed-point reference renderer. These are written independently and must
produce bit-identical results, so every operation below is defined mathematically
on integers. No language operator (`>>`, `/`, casts) defines any result in this
document.

## 1. Notation

- `a`, `b`, `x`, `lo`, `hi`: operands as **raw** values, i.e. signed 32-bit
  two's-complement integers in [-2^31, 2^31 - 1]. Hex values (`0x...`) are 32-bit
  raw bit patterns.
- `n`: a signed 32-bit integer (not Q16.16). `k`: a shift amount, a 32-bit value interpreted as unsigned (FX-SHIFT-1).
- All arithmetic inside a definition (`+`, `-`, `*`, `/`) is exact arithmetic on
  mathematical integers or rationals, with no width limit.
- `floor(q)`: the greatest integer <= q.
- `trunc(q)`: q rounded toward zero (floor(q) for q >= 0, -floor(-q) for q < 0).
- `wrap32(n)`: the unique integer r in [-2^31, 2^31 - 1] with r congruent to n
  modulo 2^32. Equivalently, the low 32 bits of n in two's complement, reinterpreted
  as signed.

## 2. Rules for every operation and expression

**These rules apply on every platform (GPU, controller CPU, ISS, reference
renderer). They are what make the platforms bit-identical.**

| ID | Rule |
|---|---|
| FX-EXPR-1 | Every operation in a compound expression whose result is a Q16.16 value produces a 32-bit raw result, rounded and wrapped by that operation's own rule, before that result is used by the next operation. (Comparison results are covered by FX-CMP-1; fxtoint results by FX-CVT-2.) |
| FX-EXPR-2 | The evaluation order of compound expressions (operand grouping and sequence, e.g. of a dot product or a sum of more than two terms) is fixed by the application spec. Implementations follow it exactly. |
| FX-EXPR-3 | No fused, wider-accumulator or reassociated form is permitted on any platform. Example consequence: a GPU multiply-accumulate unit is legal only if its result is bit-identical to fxmul followed by fxadd (FX-MUL-1 then FX-ADD-1) for all inputs. |
| FX-FLAG-1 | No Q16.16 operation in this document sets any flag or traps, for any input, including overflow and fxdiv by zero. (FX-ADD-2 and FX-DIV-4 are instances of this rule.) |

## 3. Representation

| ID | Rule |
|---|---|
| FX-REP-1 | A Q16.16 value is a signed 32-bit two's-complement integer x (the raw value) and represents the real number x / 2^16. |
| FX-REP-2 | Minimum value: raw 0x80000000 = -32768.0. Maximum value: raw 0x7FFFFFFF = 32767.9999847 (= 32768 - 2^-16). Resolution: 2^-16. |

## 4. Constants

| ID | Rule |
|---|---|
| FX-CONST-1 | Every constant in any TinySIMT spec is given as a raw hex Q16.16 value. A decimal approximation may appear only as a comment, e.g. `0x00018000 /* 1.5 */`. |
| FX-CONST-2 | No implementation (GPU kernel, controller software, ISS, reference renderer) converts decimal or floating-point literals to fixed point. The raw hex value from the spec is used directly. |

## 5. Add and subtract

| ID | Rule |
|---|---|
| FX-ADD-1 | fxadd(a, b) = wrap32(a + b). |
| FX-SUB-1 | fxsub(a, b) = wrap32(a - b). |
| FX-ADD-2 | Overflow of fxadd or fxsub wraps as defined by FX-ADD-1 / FX-SUB-1. There is no saturation and no overflow flag. |

Examples:

| Operation | a | b | Exact a op b (decimal) | Result | Meaning |
|---|---|---|---|---|---|
| fxadd | 0x00018000 (1.5) | 0x00028000 (2.5) | 262144 | 0x00040000 | 4.0 |
| fxadd | 0x00010000 (1.0) | 0xFFFE0000 (-2.0) | -65536 | 0xFFFF0000 | -1.0 |
| fxsub | 0x00010000 (1.0) | 0x00028000 (2.5) | -98304 | 0xFFFE8000 | -1.5 |
| fxadd (overflow) | 0x7FFFFFFF | 0x00000001 | 2147483648 (= 2^31) | 0x80000000 | -32768.0 |
| fxsub (overflow) | 0x80000000 | 0x00000001 | -2147483649 (= -2^31 - 1) | 0x7FFFFFFF | 32767.9999847 |

## 6. Negate and absolute value

| ID | Rule |
|---|---|
| FX-NEG-1 | fxneg(a) = wrap32(-a). |
| FX-NEG-2 | fxneg(0x80000000) = 0x80000000 (exact -a = 2^31 wraps to -2^31). |
| FX-ABS-1 | fxabs(a) = a if a >= 0, otherwise wrap32(-a). |
| FX-ABS-2 | fxabs(0x80000000) = 0x80000000. This result is negative (-32768.0); fxabs does not guarantee a non-negative result for this one input. |

Examples:

| Operation | a | Exact -a or \|a\| | Result | Meaning |
|---|---|---|---|---|
| fxneg | 0x00010000 (1.0) | -65536 | 0xFFFF0000 | -1.0 |
| fxneg | 0x00000000 | 0 | 0x00000000 | 0.0 |
| fxneg (wrap) | 0x80000000 (-32768.0) | 2147483648 (= 2^31) | 0x80000000 | -32768.0 |
| fxabs | 0xFFFF0000 (-1.0) | 65536 | 0x00010000 | 1.0 |
| fxabs (wrap) | 0x80000000 (-32768.0) | 2147483648 (= 2^31) | 0x80000000 | -32768.0 |

## 7. Multiply (fxmul)

| ID | Rule |
|---|---|
| FX-MUL-1 | fxmul(a, b) = wrap32( floor( (a * b) / 2^16 ) ), where a * b is the exact product (it fits in a signed 64-bit integer). Rounding is floor (toward negative infinity). |
| FX-MUL-2 | Overflow wraps as defined by FX-MUL-1. Equivalently, the result is bits [47:16] of the exact 64-bit two's-complement product a * b. |

Examples (P = exact product a * b; Q = floor(P / 2^16) before wrap32):

| a | b | P (decimal) | P / 2^16 | Q | Result | Meaning |
|---|---|---|---|---|---|---|
| 0x00018000 (1.5) | 0x00020000 (2.0) | 12884901888 | 196608 | 196608 | 0x00030000 | 3.0 (exact) |
| 0xFFFFFFFF (-2^-16) | 0x00008000 (0.5) | -32768 | -0.5 | -1 | 0xFFFFFFFF | -2^-16 (trunc would give 0x00000000) |
| 0xFFFF8000 (-0.5) | 0x00000003 (3 * 2^-16) | -98304 | -1.5 | -2 | 0xFFFFFFFE | -2 * 2^-16 (trunc would give 0xFFFFFFFF) |
| 0x00C80000 (200.0) | 0x00C80000 (200.0) | 171798691840000 | 2621440000 | 2621440000 | 0x9C400000 | -25536.0 (overflow: 40000.0 wraps) |
| 0x80000000 (-32768.0) | 0xFFFF0000 (-1.0) | 140737488355328 (= 2^47) | 2147483648 | 2147483648 (= 2^31) | 0x80000000 | -32768.0 (overflow: +32768.0 wraps) |
| 0x01000000 (256.0) | 0x01000000 (256.0) | 281474976710656 (= 2^48) | 4294967296 | 4294967296 (= 2^32) | 0x00000000 | 0.0 (overflow: 65536.0 wraps) |

### Implementer note (fxmul)

Do not implement FX-MUL-1 as "`(int64_t)a * b >> 16`" and assume it is correct. In C,
right shift of a negative signed integer is implementation-defined, and converting
an out-of-range value to a 32-bit signed type is implementation-defined; signed
overflow on add/sub is undefined behavior. Each implementation must show that its
code produces exactly the floor and wrap32 results above, e.g. by doing the
shift and narrowing on unsigned types or by relying on a language standard that
defines them (C++20 defines arithmetic right shift and modular narrowing). In RTL,
FX-MUL-2 (bits [47:16] of the signed 64-bit product) is the direct form. The same
caution applies to fxshr, fxshl, fxfromint and fxtoint below.

## 8. Divide (fxdiv)

| ID | Rule |
|---|---|
| FX-DIV-1 | For b != 0: fxdiv(a, b) = wrap32( trunc( (a * 2^16) / b ) ). The dividend a * 2^16 is exact (at least 48 bits). Rounding is toward zero (same as RISC-V DIV and C integer division). |
| FX-DIV-2 | For b = 0: fxdiv(a, 0) = 0xFFFFFFFF for every a (same as RISC-V DIV by zero). This is raw -1, i.e. the ordinary value -2^-16, not a distinguished error value. |
| FX-DIV-3 | Quotient overflow wraps as defined by FX-DIV-1. In particular fxdiv(0x80000000, 0xFFFFFFFF) = 0x00000000: the exact quotient is (-2^47) / (-1) = 2^47, and wrap32(2^47) = 0. |
| FX-DIV-4 | fxdiv never traps and sets no flag, including for b = 0 and on overflow. |
| FX-DIV-5 | Status: semantics are defined now. A GPU divide instruction is approved in principle by the owner, but per CLAUDE.md rule 8 the GPU ISA spec includes it only after an ADR and a model result justify it. Until then the GPU ISA has no fxdiv instruction. |
| FX-DIV-6 | The ray-marcher application (`raymarch_app.md`) must not use fxdiv, on any platform. fxdiv is for later projects. |

Note the intentional asymmetry: fxmul rounds by floor (FX-MUL-1), fxdiv rounds
toward zero (FX-DIV-1).

Examples (D = a * 2^16; T = trunc(D / b) before wrap32):

| a | b | D (decimal) | D / b | T | Result | Meaning |
|---|---|---|---|---|---|---|
| 0x00030000 (3.0) | 0x00020000 (2.0) | 12884901888 | 98304 | 98304 | 0x00018000 | 1.5 (exact) |
| 0x00010000 (1.0) | 0x00030000 (3.0) | 4294967296 | 21845.333... | 21845 | 0x00005555 | 0.33333 |
| 0xFFFF0000 (-1.0) | 0x00030000 (3.0) | -4294967296 | -21845.333... | -21845 | 0xFFFFAAAB | -0.33333 (floor would give 0xFFFFAAAA) |
| 0x00010000 (1.0) | 0x00000000 | n/a | n/a | n/a | 0xFFFFFFFF | -2^-16 (FX-DIV-2) |
| 0x80000000 (-32768.0) | 0x00000000 | n/a | n/a | n/a | 0xFFFFFFFF | -2^-16 (FX-DIV-2) |
| 0x40000000 (16384.0) | 0x00008000 (0.5) | 70368744177664 (= 2^46) | 2147483648 (= 2^31) | 2147483648 | 0x80000000 | -32768.0 (overflow: +32768.0 wraps) |
| 0x80000000 (-32768.0) | 0xFFFFFFFF (-2^-16) | -140737488355328 (= -2^47) | 140737488355328 (= 2^47) | 2^47 | 0x00000000 | 0.0 (overflow, FX-DIV-3) |

### Implementer note (fxdiv)

The exact quotient can need 49 signed bits (2^47 in FX-DIV-3), so it must be
computed at a width that holds it before wrap32 is applied; signed 64-bit division
with truncation toward zero (C99 and later, C++11 and later) is sufficient. A
single RISC-V 32-bit DIV cannot implement FX-DIV-1 because the dividend is 48 bits
wide.

## 9. Comparisons

| ID | Rule |
|---|---|
| FX-CMP-1 | fxeq, fxne, fxlt, fxle, fxgt, fxge compare a and b as signed integers on their raw values (a = b, a != b, a < b, a <= b, a > b, a >= b). The result is true or false; its encoding in a register is defined by the ISA spec or the programming language, not here. |
| FX-CMP-2 | No unsigned comparison is ever applied to Q16.16 values. |

Examples:

| Operation | a | b | Result | Note |
|---|---|---|---|---|
| fxlt | 0xFFFF0000 (-1.0) | 0x00010000 (1.0) | true | an unsigned compare would give false |
| fxlt | 0x80000000 (-32768.0) | 0x7FFFFFFF (32767.9999847) | true | |
| fxge | 0x00008000 (0.5) | 0x00008000 (0.5) | true | |
| fxgt | 0xFFFFFFFF (-2^-16) | 0x00000000 (0.0) | false | |

## 10. Shifts

| ID | Rule |
|---|---|
| FX-SHR-1 | fxshr(a, k) = floor(a / 2^k_eff), with k_eff from FX-SHIFT-1 (arithmetic right shift, rounding toward negative infinity). The result is always in range; fxshr never overflows. |
| FX-SHL-1 | fxshl(a, k) = wrap32(a * 2^k_eff), with k_eff from FX-SHIFT-1. Overflow wraps. |
| FX-SHIFT-1 | The shift amount k is a 32-bit value interpreted as unsigned; only its low 5 bits are used: k_eff = k mod 32, in 0..31 (same as RISC-V SRA/SLL). There is no other restriction on k. |

Examples (E = exact a / 2^k_eff or a * 2^k_eff before floor / wrap32):

| Operation | a | k | E | Result | Meaning |
|---|---|---|---|---|---|
| fxshl (k >= 32) | 0x00010000 (1.0) | 33 (k_eff = 1) | 131072 | 0x00020000 | 2.0 (same as fxshl(0x00010000, 1)) |
| fxshr | 0x00030000 (3.0) | 1 | 98304 | 0x00018000 | 1.5 |
| fxshr | 0xFFFFFFFD (-3 * 2^-16) | 1 | -1.5 | 0xFFFFFFFE (floor = -2) | trunc would give 0xFFFFFFFF |
| fxshr | 0xFFFFFFFF (-2^-16) | 1 | -0.5 | 0xFFFFFFFF (floor = -1) | trunc would give 0x00000000 |
| fxshr | 0x80000000 (-32768.0) | 31 | -1 | 0xFFFFFFFF | -2^-16 |
| fxshl | 0x00018000 (1.5) | 2 | 393216 | 0x00060000 | 6.0 |
| fxshl | 0xFFFF0000 (-1.0) | 4 | -1048576 | 0xFFF00000 | -16.0 |
| fxshl (overflow) | 0x40000000 (16384.0) | 1 | 2147483648 (= 2^31) | 0x80000000 | -32768.0 |
| fxshl (overflow) | 0x00010000 (1.0) | 16 | 4294967296 (= 2^32) | 0x00000000 | 0.0 |

## 11. Conversions

| ID | Rule |
|---|---|
| FX-CVT-1 | fxfromint(n) = wrap32(n * 2^16), for a signed 32-bit integer n. Overflow (n outside -32768..32767) wraps. |
| FX-CVT-2 | fxtoint(a) = floor(a / 2^16). The result is a signed 32-bit integer in -32768..32767; fxtoint never overflows. |
| FX-CVT-3 | Conversion of a Q16.16 value to a pixel value is defined in `raymarch_app.md`, not here. |

Examples (E = exact n * 2^16 or a / 2^16 before wrap32 / floor):

| Operation | Input | E | Result | Meaning |
|---|---|---|---|---|
| fxfromint | n = 3 (0x00000003) | 196608 | 0x00030000 | 3.0 |
| fxfromint | n = -2 (0xFFFFFFFE) | -131072 | 0xFFFE0000 | -2.0 |
| fxfromint (overflow) | n = 32768 (0x00008000) | 2147483648 (= 2^31) | 0x80000000 | -32768.0 |
| fxfromint (overflow) | n = 65536 (0x00010000) | 4294967296 (= 2^32) | 0x00000000 | 0.0 |
| fxtoint | 0x00018000 (1.5) | 1.5 | 0x00000001 | integer 1 |
| fxtoint | 0xFFFE8000 (-1.5) | -1.5 | 0xFFFFFFFE | integer -2 (trunc would give -1) |
| fxtoint | 0xFFFFFFFF (-2^-16) | -0.0000153 | 0xFFFFFFFF | integer -1 (trunc would give 0) |
| fxtoint | 0x80000000 (-32768.0) | -32768 | 0xFFFF8000 | integer -32768 |

## 12. Minimum, maximum and clamp

| ID | Rule |
|---|---|
| FX-MIN-1 | fxmin(a, b) = a if a <= b, else b (signed comparison of raw values, FX-CMP-1). |
| FX-MAX-1 | fxmax(a, b) = a if a >= b, else b (signed comparison of raw values, FX-CMP-1). |
| FX-CLAMP-1 | fxclamp(x, lo, hi) = fxmin(fxmax(x, lo), hi) for all x, lo, hi, with no special case. When lo > hi the result is hi. |

Examples:

| Operation | Inputs | Intermediate | Result | Meaning |
|---|---|---|---|---|
| fxmin | a = 0x00010000 (1.0), b = 0xFFFF0000 (-1.0) | a <= b is false | 0xFFFF0000 | -1.0 (unsigned compare would pick 0x00010000) |
| fxmax | a = 0x00010000 (1.0), b = 0xFFFF0000 (-1.0) | a >= b is true | 0x00010000 | 1.0 |
| fxmax | a = 0x80000000 (-32768.0), b = 0x7FFFFFFF | a >= b is false | 0x7FFFFFFF | 32767.9999847 |
| fxclamp | x = 0x00028000 (2.5), lo = 0x00000000, hi = 0x00010000 | fxmax = 0x00028000 | 0x00010000 | 1.0 |
| fxclamp | x = 0xFFFF0000 (-1.0), lo = 0x00000000, hi = 0x00010000 | fxmax = 0x00000000 | 0x00000000 | 0.0 |
| fxclamp | x = 0x00008000 (0.5), lo = 0x00000000, hi = 0x00010000 | fxmax = 0x00008000 | 0x00008000 | 0.5 |
| fxclamp (lo > hi) | x = 0x00008000 (0.5), lo = 0x00020000 (2.0), hi = 0x00010000 (1.0) | fxmax = 0x00020000 | 0x00010000 | 1.0 (= hi) |

## 13. Square root and reciprocal square root

| ID | Rule |
|---|---|
| FX-SQRT-1 | For a >= 0: fxsqrt(a) = floor(sqrt(a * 2^16)), i.e. the largest integer s >= 0 with s^2 <= a * 2^16. Real-value meaning: sqrt(a / 2^16) in Q16.16, rounded down. The result is at most 0x00B504F3 and never overflows. |
| FX-SQRT-2 | fxsqrt(0) = 0x00000000. |
| FX-SQRT-3 | For a < 0: fxsqrt(a) = 0x00000000. |
| FX-RSQRT-1 | For a > 0: fxrsqrt(a) = floor(2^24 / sqrt(a)), i.e. the largest integer r >= 0 with r^2 * a <= 2^48. Real-value meaning: 1 / sqrt(a / 2^16) in Q16.16, rounded down. For every a > 0 the result fits (maximum 0x01000000 = 256.0 at a = 0x00000001), so fxrsqrt never overflows for a positive input. |
| FX-RSQRT-2 | fxrsqrt(0) = 0x7FFFFFFF. |
| FX-RSQRT-3 | For a < 0: fxrsqrt(a) = 0x7FFFFFFF. |
| FX-SQRT-4 | Any algorithm may implement fxsqrt and fxrsqrt if it gives the FX-SQRT-1..3 / FX-RSQRT-1..3 result bit-exactly for every 32-bit input. The inequality forms (s^2 <= a * 2^16 < (s+1)^2; r^2 * a <= 2^48 < (r+1)^2 * a) are the defining check. No flag is set for any input, including 0 and negative inputs (FX-FLAG-1). |
| FX-SQRT-5 | Whether the GPU provides sqrt/rsqrt instructions or computes them in software is an architecture decision (model result plus ADR) and is not part of this spec. This spec defines only the results. |

fxsqrt examples (R = a * 2^16; s = result):

| a | R (decimal) | sqrt(R) (exact real) | s | Check s^2 <= R < (s+1)^2 | Result | Meaning |
|---|---|---|---|---|---|---|
| 0x00040000 (4.0) | 17179869184 (= 2^34) | 131072 | 131072 | 17179869184 <= 17179869184 < 17180131329 | 0x00020000 | 2.0 (exact) |
| 0x00020000 (2.0) | 8589934592 (= 2^33) | 92681.900... | 92681 | 8589767761 <= 8589934592 < 8589953124 | 0x00016A09 | 1.41420 (floor) |
| 0x00000001 (2^-16) | 65536 | 256 | 256 | 65536 <= 65536 < 66049 | 0x00000100 | 0.00390625 |
| 0x7FFFFFFF (largest) | 140737488289792 (= 2^47 - 2^16) | 11863283.20... | 11863283 | 140737483538089 <= 140737488289792 < 140737507264656 | 0x00B504F3 | 181.0193 |
| 0x00000000 | 0 | 0 | 0 | FX-SQRT-2 | 0x00000000 | 0.0 |
| 0xFFFF0000 (-1.0) | n/a | n/a | n/a | FX-SQRT-3 | 0x00000000 | 0.0 |

fxrsqrt examples (r = result; check r^2 * a <= 2^48 = 281474976710656 < (r+1)^2 * a):

| a | 2^24 / sqrt(a) (exact real) | r | r^2 * a | (r+1)^2 * a | Result | Meaning |
|---|---|---|---|---|---|---|
| 0x00040000 (4.0) | 32768 | 32768 | 2^48 | (32769^2) * 2^18 > 2^48 | 0x00008000 | 0.5 (exact) |
| 0x00010000 (1.0) | 65536 | 65536 | 2^48 | (65537^2) * 2^16 > 2^48 | 0x00010000 | 1.0 (exact) |
| 0x00000001 (2^-16) | 16777216 | 16777216 | 2^48 | (16777217^2) * 1 > 2^48 | 0x01000000 | 256.0 (maximum) |
| 0x00020000 (2.0) | 46340.950... | 46340 | 2147395600 * 2^17 <= 2^31 * 2^17 | 2147488281 * 2^17 > 2^31 * 2^17 | 0x0000B504 | 0.70709 (floor) |
| 0x7FFFFFFF (largest) | 362.0387... | 362 | 131044 * (2^31 - 1) < 131072 * 2^31 = 2^48 | 131769 * (2^31 - 1) > 2^48 | 0x0000016A | 0.0055237 |
| 0x00000000 | n/a | n/a | n/a | n/a | 0x7FFFFFFF | FX-RSQRT-2 |
| 0xFFFF0000 (-1.0) | n/a | n/a | n/a | n/a | 0x7FFFFFFF | FX-RSQRT-3 |

## 14. Requirements on application specs and the reference renderer

| ID | Rule |
|---|---|
| FX-APP-1 | Because add, subtract, multiply, negate, absolute value, left shift and int-to-fixed conversion wrap, every application spec (for example `raymarch_app.md`) must choose its value ranges (scene bounds, distances, intermediate quantities) and its logic so that, in normal operation, no overflow (FX-APP-3), no negative fxsqrt/fxrsqrt input (FX-APP-5) and no fxrsqrt(0) (FX-APP-6) occurs. The bounds themselves are defined in the application spec, not here. |
| FX-APP-2 | The host fixed-point reference renderer detects every overflow (FX-APP-3). On the first overflow (order defined by FX-APP-7) it stops with a failure and reports the pixel coordinates, the operation and its operands. |
| FX-APP-3 | An overflow is any operation whose exact mathematical result before wrap32 lies outside [-2^31, 2^31 - 1]. This includes fxneg(0x80000000), fxabs(0x80000000), fxshl overflow and fxfromint overflow. fxdiv is excluded (the ray marcher does not use it, FX-DIV-6). |
| FX-APP-4 | An image whose reference render had an overflow (FX-APP-3), a negative-root event (FX-APP-5) or an rsqrt-of-zero event (FX-APP-6) cannot be used as a golden image. |
| FX-APP-5 | A call of fxsqrt or fxrsqrt with a negative input (a < 0) is an error event for the host fixed-point reference renderer. It is handled like an overflow under FX-APP-2: on the first such event the renderer stops with a failure and reports the pixel coordinates, the operation and its operand. |
| FX-APP-6 | A call of fxrsqrt with input a = 0 is an error event for the host fixed-point reference renderer, handled exactly as in FX-APP-5 (stop with a failure on the first such event; report pixel coordinates, operation and operand). Rationale: in the ray marcher it arises only from normalizing a zero-length vector, which application specs must rule out. This rule does not change the result value: fxrsqrt(0) = 0x7FFFFFFF (FX-RSQRT-2) in all other implementations, and no flag is set (FX-FLAG-1). |
| FX-APP-7 | "First" in FX-APP-2, FX-APP-5 and FX-APP-6 means first in this order: pixels are processed in row-major order (row j outer, column i inner); within a pixel, operations are evaluated in the application spec's sequence of steps, and within one expression innermost operations first, then left to right in the written grouping. The first event in that order is the one reported. This order affects diagnostics only, never any pixel value. |

## 15. Open items

None. All items raised for this document were decided by the owner on 2026-12-17.
