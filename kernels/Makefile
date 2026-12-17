# TinySIMT GPU kernels. Run inside `source scripts/env.sh` (the top-level
# `make kernel-check` does this).
#
#   make all     assemble + link every kernel at IMEM_BASE, objcopy to flat
#                binaries, check the custom-instruction encodings against
#                gpu_isa.md 3.3 and the legality of every kernel word (ISA-BASE)
#   make test    kernel-level tests on the ISS (kernels/tests/*.expect,
#                expected values derived by hand from docs/spec)
#   make check   ray-marcher W = 32 and 128 on the ISS under three dispatch
#                orders (LP-DISP), SHA-256 of the framebuffer (RM-HASH-1)
#                compared with kernels/golden/raymarch_<W>.sha256 (RM-HASH-3).
#                Exit 2 if a golden is not installed. Never writes kernels/golden/.
#   make clean
SHELL    := /bin/bash
ROOT     := $(abspath ..)
BUILD    := build
ISS      ?= $(ROOT)/model/iss/build/tinysimt_iss

AS       := riscv64-elf-as
LD       := riscv64-elf-ld
OBJCOPY  := riscv64-elf-objcopy
OBJDUMP  := riscv64-elf-objdump
PY       := python3
ASFLAGS  := -march=rv32im -mabi=ilp32 -mno-relax -I include
LDFLAGS  := -m elf32lriscv -T link.ld --no-relax

INC      := include/tinysimt.inc

# Shipped kernel.
RM       := $(BUILD)/raymarch/raymarch
# Test kernels: standalone tests plus probe builds of raymarch.S.
TESTS_SA := fx_ops simt_cf
PROBES   := rm_map rm_uv rm_dir
PROBE_SYM_rm_map := RM_PROBE_MAP
PROBE_SYM_rm_uv  := RM_PROBE_UV
PROBE_SYM_rm_dir := RM_PROBE_DIR
TEST_BINS := $(TESTS_SA:%=$(BUILD)/tests/%.bin) $(PROBES:%=$(BUILD)/tests/%.bin)
# Hand-written expectations: <kernel>[_<W>].expect
EXPECTS  := $(sort $(wildcard tests/*.expect))
EXPECTS_RUN := $(filter-out tests/enc_check.expect,$(EXPECTS))

.PHONY: all legal test check clean
.DELETE_ON_ERROR:
.SECONDARY:

all: $(RM).bin $(RM).lst $(TEST_BINS) $(BUILD)/enc_check.ok $(BUILD)/legal_neg.ok legal

# ---- build ---------------------------------------------------------------
$(BUILD)/raymarch/%.o: raymarch/%.S $(INC)
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD)/tests/%.o: tests/%.S $(INC)
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD)/tests/rm_%.o: raymarch/raymarch.S $(INC)
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) --defsym $(PROBE_SYM_rm_$*)=1 $< -o $@

$(BUILD)/%.elf: $(BUILD)/%.o link.ld
	$(LD) $(LDFLAGS) $< -o $@

$(BUILD)/%.bin: $(BUILD)/%.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/%.lst: $(BUILD)/%.elf
	$(OBJDUMP) -d $< > $@

# Encodings of include/tinysimt.inc against the spec's example words.
$(BUILD)/enc_check.ok: tests/enc_check.S tests/enc_check.expect $(INC)
	@mkdir -p $(BUILD)
	$(AS) $(ASFLAGS) $< -o $(BUILD)/enc_check.o
	$(OBJCOPY) -O binary -j .text $(BUILD)/enc_check.o $(BUILD)/enc_check.bin
	@od -An -v -tx4 -w4 $(BUILD)/enc_check.bin | tr -d ' ' > $(BUILD)/enc_check.got
	@if diff -u tests/enc_check.expect $(BUILD)/enc_check.got; then \
	  echo "enc_check: tinysimt.inc encodings match gpu_isa.md 3.3 (9 words)"; touch $@; \
	else echo "enc_check: FAIL (encodings differ from gpu_isa.md 3.3)"; exit 1; fi

# Legality (ISA-BASE-1..3, ISA-CUST-1..11) of every word of every kernel image,
# cross-checked against objdump's disassembly.
LEGAL_BINS := $(RM).bin $(TEST_BINS)
legal: $(LEGAL_BINS) $(LEGAL_BINS:.bin=.elf)
	@set -e; for b in $(LEGAL_BINS); do $(PY) scripts/check_legal.py $$b $${b%.bin}.elf; done

# The legality check must reject every word of tests/legal_neg.S.
LEGAL_NEG_COUNT := 15
$(BUILD)/legal_neg.ok: $(BUILD)/tests/legal_neg.bin scripts/check_legal.py
	@out=$$($(PY) scripts/check_legal.py $< 2>&1); rc=$$?; \
	n=$$(grep -c ILLEGAL <<<"$$out"); \
	if [ $$rc -eq 1 ] && [ $$n -eq $(LEGAL_NEG_COUNT) ]; then \
	  echo "legal_neg: check_legal rejects all $(LEGAL_NEG_COUNT) illegal words (negative test OK)"; touch $@; \
	else echo "$$out"; echo "legal_neg: FAIL (exit $$rc, $$n of $(LEGAL_NEG_COUNT) words rejected)"; exit 1; fi

# ---- tests on the ISS -----------------------------------------------------
test: all
	@bash scripts/run_tests.sh "$(ISS)" $(BUILD) $(EXPECTS_RUN)

# ---- ray-marcher golden-hash check -----------------------------------------
check: $(RM).bin legal
	@bash scripts/kernel_check.sh "$(ISS)" $(RM).bin $(BUILD)/check $(ROOT)/kernels/golden

clean:
	rm -rf $(BUILD)
