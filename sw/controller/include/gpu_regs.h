/*
 * TinySIMT GPU control registers: the single header that mirrors
 * docs/spec/gpu_regs.md section 2. Offsets are from GPU_BASE (MM-REG-1).
 * All accesses are 4-aligned 32-bit word accesses (REG-ACC-1).
 */
#ifndef TINYSIMT_GPU_REGS_H
#define TINYSIMT_GPU_REGS_H

#include "tinysimt_map.h"

/* Offsets (gpu_regs.md section 2) */
#define GPU_REG_ID 0x000u          /* RO */
#define GPU_REG_VERSION 0x004u     /* RO */
#define GPU_REG_CONFIG 0x008u      /* RO */
#define GPU_REG_IMEM_SIZE 0x00Cu   /* RO, IMEM size in bytes (REG-IMEM-1) */
#define GPU_REG_CTRL 0x010u        /* WO */
#define GPU_REG_STATUS 0x014u      /* RO */
#define GPU_REG_ERR_CODE 0x018u    /* RO */
#define GPU_REG_ERR_PC 0x01Cu      /* RO */
#define GPU_REG_ERR_WARP 0x020u    /* RO */
#define GPU_REG_KERNEL_PC 0x030u   /* RW */
#define GPU_REG_NUM_THREADS 0x034u /* RW */
#define GPU_REG_ARG_PTR 0x038u     /* RW */
#define GPU_REG_CYCLES_LO 0x040u   /* RO */
#define GPU_REG_CYCLES_HI 0x044u   /* RO */

/* Constant values (REG-ID-1) */
#define GPU_ID_VALUE 0x54534D54u /* "TSMT" */
#define GPU_VERSION_VALUE 0x00010000u

/* CONFIG fields (REG-CFG-1) */
#define GPU_CONFIG_NUM_CORES(c) (((c) >> 0) & 0xFFu)
#define GPU_CONFIG_WARPS_PER_CORE(c) (((c) >> 8) & 0xFFu)
#define GPU_CONFIG_LANES(c) (((c) >> 16) & 0xFFu)
#define GPU_CONFIG_WARP_SIZE(c) (((c) >> 24) & 0xFFu)

/* IMEM_SIZE sanity bound (REG-IMEM-1, MM-IMEM-5): a power of two, at least
 * 0x00001000. The value itself is only ever taken from the register. */
#define GPU_IMEM_SIZE_MIN 0x00001000u

/* CTRL fields (REG-CTRL-1) */
#define GPU_CTRL_START (1u << 0)

/* STATUS fields (REG-STATUS-1) */
#define GPU_STATUS_BUSY (1u << 0)
#define GPU_STATUS_DONE (1u << 1)
#define GPU_STATUS_ERROR (1u << 2)

/* ERR_CODE value defined by gpu_regs.md itself (REG-LAUNCH-2). The other fault
 * codes are listed in gpu_isa.md ISA-FAULT-1; the driver only reports them. */
#define GPU_ERR_BAD_LAUNCH 9u

/* Thread-count granularity: NUM_THREADS must be a nonzero multiple of 32
 * (REG-LAUNCH-2, ISA-EXEC-1; WARP_SIZE = 32, ADR 0002 A1). */
#define GPU_WARP_SIZE 32u

#define GPU_REG_ADDR(off) (TINYSIMT_GPU_BASE + (off))

#endif /* TINYSIMT_GPU_REGS_H */
