# gpu_isa.md 6.3 worked example (if/else, DIV path), at the example's exact
# addresses. Entry point is SETUP (KERNEL_PC = 0x40000030): a = x10 = lane,
# b = x11 = 16, so lanes 0..15 have a < b. x7 = 1 (then) or 2 (else) is stored
# to 0x80009000 + 4*tid.
.include "tinysimt_macros.inc"
.text
START:					# 0x40000000
	ssy	END
	blt	x10, x11, ELSE		# 0x40000004
	addi	x7, x0, 1		# 0x40000008 then-part
	jal	x0, END			# 0x4000000C
ELSE:
	addi	x7, x0, 2		# 0x40000010 else-part
END:
	join				# 0x40000014
	sreg	x5, SREG_TID		# 0x40000018
	slli	x5, x5, 2
	lui	x6, 0x80009
	add	x5, x5, x6
	sw	x7, 0(x5)
	exit				# 0x4000002C
SETUP:					# 0x40000030
	sreg	x10, SREG_LANE
	addi	x11, x0, 16
	jal	x0, START
