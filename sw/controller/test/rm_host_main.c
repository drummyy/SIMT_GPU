/*
 * Host build of the controller's own ray marcher (src/rm.c, unchanged source).
 *
 * This is NOT a reference renderer and never a golden source (RM-ROLE-2): it is
 * the same implementation compiled for the host, used only to check that the
 * controller code gives the same image regardless of compiler target
 * (x86-64 host vs rv32i vs rv32im). It writes the RM-HASH-1 byte stream (each
 * framebuffer word little-endian, word 0 first) to stdout; pipe into sha256sum.
 *
 * Usage: rm_host <W>    (W = 32 or 128)
 */
#include <stdio.h>
#include <stdlib.h>

#include "rm.h"

static uint32_t fb[RM_BENCH_W * RM_BENCH_W];

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s <W>\n", argv[0]);
    return 2;
  }
  uint32_t W = (uint32_t)strtoul(argv[1], 0, 10), log2W;
  if (W == RM_DV_W) {
    log2W = RM_DV_LOG2W;
  } else if (W == RM_BENCH_W) {
    log2W = RM_BENCH_LOG2W;
  } else {
    fprintf(stderr, "W must be 32 or 128 (RM-IMG-4)\n");
    return 2;
  }
  struct rm_results res = {0};
  rm_render(W, log2W, fb, &res);
  for (uint32_t k = 0; k < W * W; k++) {
    unsigned char b[4] = {(unsigned char)(fb[k] & 0xFFu),
                          (unsigned char)((fb[k] >> 8) & 0xFFu),
                          (unsigned char)((fb[k] >> 16) & 0xFFu),
                          (unsigned char)((fb[k] >> 24) & 0xFFu)};
    fwrite(b, 1, 4, stdout);
  }
  return 0;
}
