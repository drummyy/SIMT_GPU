# One of each RV32I/M instruction the GPU supports (ISA-BASE-1), for the
# encoder/decoder-vs-assembler check (test_decode.cpp,
# DecodeVsAssembler.Standard). Order and operands must match that test.
.include "tinysimt_macros.inc"
.text
_start:
	lui	x1, 0x12345		# 0
	lui	x31, 0xfffff		# 1
	auipc	x2, 0x80000		# 2
	jal	x1, l_fwd		# 3
	jalr	x3, -4(x4)		# 4
	beq	x5, x6, _start		# 5
	bne	x7, x8, l_fwd		# 6
	blt	x9, x10, _start		# 7
	bge	x11, x12, l_fwd		# 8
	bltu	x13, x14, _start	# 9
	bgeu	x15, x16, l_fwd		# 10
	lw	x17, -2048(x18)		# 11
	sw	x19, 2047(x20)		# 12
	addi	x21, x22, -1		# 13
	slti	x23, x24, 2047		# 14
	sltiu	x25, x26, -2048		# 15
	xori	x27, x28, 0x555		# 16
	ori	x29, x30, -1		# 17
	andi	x31, x1, 0xff		# 18
	slli	x2, x3, 31		# 19
	srli	x4, x5, 1		# 20
	srai	x6, x7, 16		# 21
	add	x8, x9, x10		# 22
	sub	x11, x12, x13		# 23
	sll	x14, x15, x16		# 24
	slt	x17, x18, x19		# 25
	sltu	x20, x21, x22		# 26
	xor	x23, x24, x25		# 27
	srl	x26, x27, x28		# 28
	sra	x29, x30, x31		# 29
	or	x1, x2, x3		# 30
	and	x4, x5, x6		# 31
	mul	x7, x8, x9		# 32
l_fwd:
	nop				# 33
