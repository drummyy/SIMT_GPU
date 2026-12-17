# gpu_isa.md 6.2 worked example (loop with two exits), at the example's exact
# addresses. Entry point is SETUP (KERNEL_PC = 0x40000038), which initializes
# the registers and jumps to 0x40000000.
#   x20 per-lane distance base (RAM table at 0x80001000, indexed by lane)
#   x11 dist = x20 - s, x12 s, x13 t, x14 tmax = 50, x15 maxs (ARG word 0),
#   x16 eps = 1. Each lane stores its final t to 0x80009000 + 4*tid.
.include "tinysimt_macros.inc"
.text
START:					# 0x40000000
	ssy	DONE
LOOP:					# 0x40000004
	sub	x11, x20, x12		# compute dist (branch-free)
	blt	x11, x16, DONE		# 0x40000008 exit 1: HIT
	add	x13, x13, x11		# 0x4000000C t = t + dist
	blt	x14, x13, DONE		# 0x40000010 exit 2: MISS
	addi	x12, x12, 1		# 0x40000014
	blt	x12, x15, LOOP		# 0x40000018 uniform
DONE:
	join				# 0x4000001C
	sreg	x5, SREG_TID		# 0x40000020
	slli	x5, x5, 2
	lui	x6, 0x80009
	add	x5, x5, x6
	sw	x13, 0(x5)
	exit				# 0x40000034
SETUP:					# 0x40000038
	sreg	x1, SREG_LANE
	slli	x2, x1, 2
	lui	x3, 0x80001
	add	x2, x2, x3
	lw	x20, 0(x2)
	addi	x16, x0, 1
	addi	x14, x0, 50
	sreg	x9, SREG_ARGPTR
	lw	x15, 0(x9)
	jal	x0, START
