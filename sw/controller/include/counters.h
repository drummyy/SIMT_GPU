/*
 * Controller cycle / instret counters (launch_protocol.md LP-TIME-0).
 *
 * 64-bit values are read with the HI-LO-HI rule: read the high half, then the
 * low half, then the high half again, and repeat if the two high reads differ.
 * Zicsr/Zicntr are enabled only inside the asm (.option arch) so the build
 * keeps -march=rv32i / rv32im unchanged.
 *
 * Host builds (TINYSIMT_HOST) have no such counters; the reads return 0.
 */
#ifndef TINYSIMT_COUNTERS_H
#define TINYSIMT_COUNTERS_H

#include <stdint.h>

/* Counter source recorded with every result (LP-TIME-0: "every result records
 * which source was used"). */
#define COUNTER_SRC_NONE 0u     /* host build, no counter */
#define COUNTER_SRC_CORE_CSR 1u /* controller core cycle / instret CSRs */

#ifndef TINYSIMT_HOST

#define COUNTER_SRC COUNTER_SRC_CORE_CSR

static inline __attribute__((always_inline)) uint64_t rd_cycle64(void) {
  uint32_t hi, lo, hi2;
  __asm__ volatile(".option push\n"
                   ".option arch, +zicsr, +zicntr\n"
                   "1:\n"
                   "  rdcycleh %0\n"
                   "  rdcycle  %1\n"
                   "  rdcycleh %2\n"
                   "  bne %0, %2, 1b\n"
                   ".option pop\n"
                   : "=&r"(hi), "=&r"(lo), "=&r"(hi2)
                   :
                   : "memory");
  return ((uint64_t)hi << 32) | lo;
}

static inline __attribute__((always_inline)) uint64_t rd_instret64(void) {
  uint32_t hi, lo, hi2;
  __asm__ volatile(".option push\n"
                   ".option arch, +zicsr, +zicntr\n"
                   "1:\n"
                   "  rdinstreth %0\n"
                   "  rdinstret  %1\n"
                   "  rdinstreth %2\n"
                   "  bne %0, %2, 1b\n"
                   ".option pop\n"
                   : "=&r"(hi), "=&r"(lo), "=&r"(hi2)
                   :
                   : "memory");
  return ((uint64_t)hi << 32) | lo;
}

#else /* TINYSIMT_HOST */

#define COUNTER_SRC COUNTER_SRC_NONE
static inline uint64_t rd_cycle64(void) { return 0; }
static inline uint64_t rd_instret64(void) { return 0; }

#endif

#endif /* TINYSIMT_COUNTERS_H */
