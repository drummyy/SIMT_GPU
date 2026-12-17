# A correct (no inter-warp communication) kernel with data-dependent loop
# trip counts, a divergent if/else inside the loop, and every custom
# arithmetic instruction. Used to show that results do not depend on the
# dispatch order or on the timing mode (LP-DISP-2, TIMING.md T-0.2).
# Args: word 0 = output base A, word 1 = output base B. Thread tid writes
# A[tid] = accumulator and B[tid] = its trip count.
.include "tinysimt_macros.inc"
.text
	sreg	x5, SREG_TID
	sreg	x6, SREG_ARGPTR
	lw	x7, 0(x6)		# A
	lw	x22, 4(x6)		# B
	addi	x8, x0, 7
	mul	x9, x5, x8
	andi	x9, x9, 31
	srli	x10, x5, 5
	andi	x10, x10, 7
	add	x9, x9, x10		# n = (7*tid & 31) + (warp & 7)
	slli	x11, x5, 12		# acc
	addi	x12, x0, 0		# i
	lui	x13, 0x10		# multiplier = 1.0
	ssy	DONE
LOOP:
	bge	x12, x9, DONE		# divergent exit (break rule)
	fxmul	x14, x11, x13
	addi	x13, x13, 0x123
	fxsqrt	x15, x14
	add	x11, x11, x15
	ssy	ENDIF
	andi	x16, x11, 0x100
	beq	x16, x0, ELSE		# divergent if/else (DIV path)
	max	x11, x11, x15
	xori	x11, x11, 0x55
	jal	x0, ENDIF
ELSE:
	min	x17, x11, x14
	add	x11, x11, x17
	fxrsqrt	x18, x15
	add	x11, x11, x18
ENDIF:
	join
	addi	x12, x12, 1
	jal	x0, LOOP
DONE:
	join
	slli	x19, x5, 2
	add	x20, x19, x7
	sw	x11, 0(x20)
	add	x21, x19, x22
	sw	x9, 0(x21)
	exit
