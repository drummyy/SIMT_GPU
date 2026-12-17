# Candidate golden hashes (ray marcher)

Produced by the host fixed-point reference renderer (`model/reference/`,
RM-ROLE-2). These are **candidates**. Per RM-HASH-4 and CLAUDE.md decision 1,
only the owner installs them as goldens (`kernels/golden/raymarch_32.sha256`,
`kernels/golden/raymarch_128.sha256`). Each file is in RM-HASH-3 format:
64 lowercase hex characters of the SHA-256 of the RM-HASH-1 byte stream,
followed by one newline.

| File | Configuration | Image | SHA-256 |
|---|---|---|---|
| raymarch_32.sha256 | RM_DV | W = H = 32, log2W = 5 | `cde3acaae8fc37fe759e5fb823fc17be7cfd3d0a90f374d38451c3e73ac2dafb` |
| raymarch_128.sha256 | RM_BENCH | W = H = 128, log2W = 7 | `838cc3e783cf0d4be892e1491c5ed45be613615892a7c14c11e64a69c5d3402a` |

FX-APP-3/5/6 events during both renders: none (the renderer stops and writes
nothing on any event, FX-APP-2/4/5/6).

Each digest was computed by the renderer's own SHA-256 and cross-checked
against coreutils `sha256sum` over the same byte stream before this file
was written.

## Scene and image parameters (raymarch_app.md)

- Camera (RM-CAM-1..4): origin (0x00000000, 0x00010000, 0xFFFD0000), 90-degree
  FOV, u/v per RM-CAM-2.
- Scene (RM-SCN-1..4): plane y = 0; sphere center (0x00000000, 0x00010000,
  0x00010000) radius 0x00010000; box center (0xFFFE0000, 0x00008000,
  0x00010000) half-extents 0x00008000 each.
- March (RM-MARCH-1..3): RM_MAX_STEPS = 64, RM_EPS = 0x00000040,
  RM_TMAX = 0x00140000.
- Shading (RM-SHADE-1/2): HIT at step s -> 255 - 4*s; MISS/EXHAUSTED -> 0.
- Framebuffer (RM-FB-1/2, RM-HASH-1): one 32-bit word per pixel, row-major,
  bits [31:8] = 0, each word serialized little-endian.

## Provenance

- Renderer git commit (HEAD when rendered): `31281f87b1afa0d2fb098b4778150a8fcc2028c6` (branch `setup/subagents`)
- Uncommitted renderer changes at render time: no
  (checked with `git status` over the renderer sources only: Makefile,
  include/, src/, tools/, scripts/, tests/; candidates/, which the render
  step rewrites, and build/ are excluded)
- Renderer source digest (sha256 of Makefile, include/*.hpp, src/*.cpp,
  tools/*.cpp concatenated): `83deb86cffc26d293bd65d4c0d97fc2413879bcf13b644cedbe01e0ff862f761`
- Compiler: g++ (GCC) 16.2.1 20260810
- Command: `make -C model/reference render` (from the repository root, after `source scripts/env.sh`)

### Spec versions implemented

`git log --format='%h %ad %s' --date=short -- docs/spec/fixed_point.md`:

```
24652ec 2026-12-17 Add Q16.16 fixed-point arithmetic spec
```

`git log --format='%h %ad %s' --date=short -- docs/spec/raymarch_app.md`:

```
3dcb4cb 2026-12-17 Add GPU ISA, memory map, register map and launch protocol specs
801fc36 2026-12-17 raymarch_app.md: close open items (hash files, float renderer, sizes)
64d1cff 2026-12-17 Add ray-marcher application spec
```

Spec working-tree status at render time:
`` (empty = clean)
