#!/usr/bin/env bash
# Writes candidates/README.md (to stdout) describing the candidate golden
# hashes: renderer commit, spec versions, parameters, command and hashes.
# Run from model/reference/ after the candidate .sha256 files exist.
# Usage: write_candidates_readme.sh "<command that produced the candidates>"
set -euo pipefail

cmd="$1"
here="$(pwd)"
root="$(git rev-parse --show-toplevel)"
head="$(git rev-parse HEAD)"
branch="$(git rev-parse --abbrev-ref HEAD)"
# Only renderer sources count. candidates/ (rewritten by the render step
# itself) and build/ (gitignored output) are deliberately excluded.
src_paths=(Makefile include src tools scripts tests)
dirty_list="$(cd "$here" && git status --porcelain --untracked-files=all -- "${src_paths[@]}")"
if [ -n "$dirty_list" ]; then
  dirty="yes: renderer sources differ from this commit: $(printf '%s' "$dirty_list" | awk '{print $2}' | tr '\n' ' ')"
else
  dirty="no"
fi
src_hash="$(cd "$here" && cat Makefile include/*.hpp src/*.cpp tools/*.cpp | sha256sum | cut -d' ' -f1)"
cxx="$(${CXX:-g++} --version | head -1)"

cat <<EOF
# Candidate golden hashes (ray marcher)

Produced by the host fixed-point reference renderer (\`model/reference/\`,
RM-ROLE-2). These are **candidates**. Per RM-HASH-4 and CLAUDE.md decision 1,
only the owner installs them as goldens (\`kernels/golden/raymarch_32.sha256\`,
\`kernels/golden/raymarch_128.sha256\`). Each file is in RM-HASH-3 format:
64 lowercase hex characters of the SHA-256 of the RM-HASH-1 byte stream,
followed by one newline.

| File | Configuration | Image | SHA-256 |
|---|---|---|---|
| raymarch_32.sha256 | RM_DV | W = H = 32, log2W = 5 | \`$(cat "$here/candidates/raymarch_32.sha256")\` |
| raymarch_128.sha256 | RM_BENCH | W = H = 128, log2W = 7 | \`$(cat "$here/candidates/raymarch_128.sha256")\` |

FX-APP-3/5/6 events during both renders: none (the renderer stops and writes
nothing on any event, FX-APP-2/4/5/6).

Each digest was computed by the renderer's own SHA-256 and cross-checked
against coreutils \`sha256sum\` over the same byte stream before this file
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

- Renderer git commit (HEAD when rendered): \`$head\` (branch \`$branch\`)
- Uncommitted renderer changes at render time: $dirty
  (checked with \`git status\` over the renderer sources only: Makefile,
  include/, src/, tools/, scripts/, tests/; candidates/, which the render
  step rewrites, and build/ are excluded)
- Renderer source digest (sha256 of Makefile, include/*.hpp, src/*.cpp,
  tools/*.cpp concatenated): \`$src_hash\`
- Compiler: $cxx
- Command: \`$cmd\` (from the repository root, after \`source scripts/env.sh\`)

### Spec versions implemented

\`git log --format='%h %ad %s' --date=short -- docs/spec/fixed_point.md\`:

\`\`\`
$(cd "$root" && git log --format='%h %ad %s' --date=short -- docs/spec/fixed_point.md)
\`\`\`

\`git log --format='%h %ad %s' --date=short -- docs/spec/raymarch_app.md\`:

\`\`\`
$(cd "$root" && git log --format='%h %ad %s' --date=short -- docs/spec/raymarch_app.md)
\`\`\`

Spec working-tree status at render time:
\`$(cd "$root" && git status --porcelain -- docs/spec/fixed_point.md docs/spec/raymarch_app.md | tr '\n' ' ')\` (empty = clean)
EOF
