# Toy kernel for the --rm launch path (LP-RM-1..5). It is NOT the ray
# marcher: it maps tid to pixel (i, j) by RM-MAP-1 using the LP-RM-2 argument
# block {FB_BASE, W, log2W} and stores (i + 3*j) & 0xFF at
# FB_BASE + 4*(j*W + i) (RM-FB-1..3).
.include "tinysimt_macros.inc"
.text
	sreg	x5, SREG_TID
	sreg	x6, SREG_ARGPTR
	lw	x7, 0(x6)		# FB_BASE
	lw	x8, 4(x6)		# W
	lw	x9, 8(x6)		# log2W
	srli	x10, x5, 5		# t = tid >> 5
	andi	x11, x5, 31		# l = tid & 31
	srli	x12, x8, 3
	addi	x12, x12, -1		# W/8 - 1
	and	x13, x10, x12		# tx
	addi	x14, x9, -3
	srl	x15, x10, x14		# ty = t >> (log2W - 3)
	andi	x16, x11, 7
	slli	x17, x13, 3
	add	x17, x17, x16		# i = 8*tx + (l & 7)
	srli	x18, x11, 3
	slli	x19, x15, 2
	add	x19, x19, x18		# j = 4*ty + (l >> 3)
	slli	x20, x19, 1
	add	x20, x20, x19
	add	x20, x20, x17
	andi	x20, x20, 0xFF		# value
	sll	x21, x19, x9
	add	x21, x21, x17
	slli	x21, x21, 2
	add	x21, x21, x7
	sw	x20, 0(x21)
	exit
