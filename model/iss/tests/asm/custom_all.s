# Every custom instruction (gpu_isa.md 3.2/3.3) through the macro include, for
# the decoder-vs-assembler check (test_decode.cpp, DecodeVsAssembler.Custom).
# The instruction order and operands must match the table in that test.
.include "tinysimt_macros.inc"
.text
c0:
	fxmul	x1, x2, x3		# 0
	fxmul	x31, x30, x29		# 1
	fxsqrt	x1, x2			# 2
	fxsqrt	x17, x0			# 3
	fxrsqrt	x1, x2			# 4
	fxrsqrt	x5, x31			# 5
	min	x1, x2, x3		# 6
	min	x0, x31, x16		# 7
	max	x1, x2, x3		# 8
	max	x10, x11, x12		# 9
	sreg	x5, 0			# 10
	sreg	x5, 4			# 11
	sreg	x1, SREG_LANE		# 12
	sreg	x31, SREG_WARP		# 13
	sreg	x0, SREG_NTHREADS	# 14
	join				# 15
	exit				# 16
	ssy	c0			# 17: offset -68
	ssy	cend			# 18: offset +8
	ssy	far			# 19: offset +4008
cend:
	nop				# 20
	.skip	4000
far:
	nop				# 1021
