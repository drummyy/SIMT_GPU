# TinySIMT controller software (bare-metal RV32I / RV32IM).
#
#   make                 build every controller ELF for rv32i and rv32im:
#                          rm_32.elf, rm_128.elf   CPU-only ray marcher (RM_DV, RM_BENCH)
#                          fx_selftest.elf         fixed_point.md worked examples on target
#                        and compile the GPU driver objects (gpu_launch.o, rm_gpu.o).
#   make test-host       host unit test of include/fx.h (UBSan) + host build of rm.c
#   make run             run fx_selftest and the four ray-marcher builds on Spike,
#                        print SHA-256 (RM-HASH-1) and cycle/instret per build, and
#                        check rv32i == rv32im per size
#   make gpu KERNEL_BIN=<kernel.bin>
#                        link rm_gpu_{32,128}.elf (GPU launch via the driver). Not
#                        runnable on Spike (no GPU device); for the ISS / RTL SoC.
#   make gpu-linkcheck   link the GPU programs against an empty placeholder kernel
#                        image, only to prove they link for both ISAs (not runnable)
#   make clean
#
# Every recipe runs inside the pinned tool environment (scripts/env.sh, ADR 0001).

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
CTRL := $(ROOT)/sw/controller
SHELL := /bin/bash
ENV := source $(ROOT)/scripts/env.sh &&

CC := riscv64-elf-gcc
OBJDUMP := riscv64-elf-objdump
SIZE := riscv64-elf-size
HOSTCC := gcc

ISAS := rv32i rv32im
SIZES := 32 128
B := $(CTRL)/build

# Spike memory: RAM_BASE .. RAM_BASE + RAM_SIZE (memory_map.md MM-RAM-1, default size)
SPIKE_MEM := -m0x80000000:0x40000
# Spike models the cycle/instret counters as the separate Zicntr extension; with
# a bare --isa=rv32i / rv32im the rdcycle of LP-TIME-0 is an illegal instruction
# (crt0 reports fail code 0x102). The core ISA (RV32I vs RV32IM) is unchanged.
SPIKE_ISA_EXT := _zicntr

COMMON_CFLAGS := -mabi=ilp32 -std=c99 -O2 -g -ffreestanding -fno-common \
  -ffunction-sections -fdata-sections -Wall -Wextra -Werror \
  -I$(CTRL)/include -I$(CTRL)/test
LDFLAGS := -nostdlib -nostartfiles -T $(CTRL)/link.ld -Wl,--gc-sections -Wl,--no-warn-rwx-segments
LDLIBS := -lgcc

HOST_CFLAGS := -std=c99 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all \
  -DTINYSIMT_HOST -I$(CTRL)/include -I$(CTRL)/test

fb_bytes = $(shell printf '0x%x' $$(( $(1) * $(1) * 4 )))

RM_ELFS := $(foreach i,$(ISAS),$(foreach s,$(SIZES),$(B)/$(i)/rm_$(s).elf))
FX_ELFS := $(foreach i,$(ISAS),$(B)/$(i)/fx_selftest.elf)
GPU_OBJS := $(foreach i,$(ISAS),$(B)/$(i)/gpu_launch.o $(B)/$(i)/rm_gpu.o)

.PHONY: all test-host run gpu gpu-linkcheck clean
.DELETE_ON_ERROR:

all: $(RM_ELFS) $(FX_ELFS) $(GPU_OBJS)
	@$(ENV) $(SIZE) $(RM_ELFS) $(FX_ELFS)

# ---------------------------------------------------------------- target objects
define ISA_RULES
$(B)/$(1)/%.o: $(CTRL)/src/%.c $(wildcard $(CTRL)/include/*.h) $(wildcard $(CTRL)/test/*.h) | $(B)/$(1)
	$$(ENV) $$(CC) -march=$(1) $$(COMMON_CFLAGS) -c $$< -o $$@
$(B)/$(1)/libc_min.o: $(CTRL)/src/libc_min.c | $(B)/$(1)
	$$(ENV) $$(CC) -march=$(1) $$(COMMON_CFLAGS) -fno-tree-loop-distribute-patterns -c $$< -o $$@
$(B)/$(1)/crt0.o: $(CTRL)/src/crt0.S | $(B)/$(1)
	$$(ENV) $$(CC) -march=$(1) -mabi=ilp32 -c $$< -o $$@
$(B)/$(1)/rm_main_%.o: $(CTRL)/src/rm_main.c $(wildcard $(CTRL)/include/*.h) | $(B)/$(1)
	$$(ENV) $$(CC) -march=$(1) $$(COMMON_CFLAGS) -DRM_SIZE=$$* -c $$< -o $$@
$(B)/$(1)/rm_gpu_main_%.o: $(CTRL)/src/rm_gpu_main.c $(wildcard $(CTRL)/include/*.h) | $(B)/$(1)
	$$(ENV) $$(CC) -march=$(1) $$(COMMON_CFLAGS) -DRM_SIZE=$$* -c $$< -o $$@
$(B)/$(1)/rm_%.elf: $(B)/$(1)/crt0.o $(B)/$(1)/rm_main_%.o $(B)/$(1)/rm.o $(B)/$(1)/libc_min.o $(CTRL)/link.ld
	$$(ENV) $$(CC) -march=$(1) -mabi=ilp32 $$(LDFLAGS) -Wl,--defsym=RM_FB_BYTES=$$(call fb_bytes,$$*) \
	  $$(filter %.o,$$^) $$(LDLIBS) -o $$@
	$$(ENV) $$(OBJDUMP) -d $$@ > $$(@:.elf=.dis)
$(B)/$(1)/fx_selftest.elf: $(B)/$(1)/crt0.o $(B)/$(1)/fx_selftest_main.o $(B)/$(1)/libc_min.o $(CTRL)/link.ld
	$$(ENV) $$(CC) -march=$(1) -mabi=ilp32 $$(LDFLAGS) $$(filter %.o,$$^) $$(LDLIBS) -o $$@
$(B)/$(1)/rm_kernel_blob.o: $(CTRL)/src/rm_kernel_blob.S $$(KERNEL_IMAGE) | $(B)/$(1)
	$$(ENV) $$(CC) -march=$(1) -mabi=ilp32 -DKERNEL_BIN_PATH='"$$(KERNEL_IMAGE)"' -c $$< -o $$@
$(B)/$(1)/rm_gpu_%.elf: $(B)/$(1)/crt0.o $(B)/$(1)/rm_gpu_main_%.o $(B)/$(1)/gpu_launch.o $(B)/$(1)/rm_gpu.o $(B)/$(1)/rm_kernel_blob.o $(B)/$(1)/libc_min.o $(CTRL)/link.ld
	$$(ENV) $$(CC) -march=$(1) -mabi=ilp32 $$(LDFLAGS) -Wl,--defsym=RM_FB_BYTES=$$(call fb_bytes,$$*) \
	  $$(filter %.o,$$^) $$(LDLIBS) -o $$@
$(B)/$(1):
	mkdir -p $$@
endef
$(foreach i,$(ISAS),$(eval $(call ISA_RULES,$(i))))

.PRECIOUS: $(B)/%.o

# ---------------------------------------------------------------- host tests
$(B)/host:
	mkdir -p $@
$(B)/host/test_fx_host: $(CTRL)/test/test_fx_host.c $(CTRL)/include/fx.h $(CTRL)/test/fx_examples.h | $(B)/host
	$(HOSTCC) $(HOST_CFLAGS) $< -o $@
$(B)/host/rm_host: $(CTRL)/test/rm_host_main.c $(CTRL)/src/rm.c $(wildcard $(CTRL)/include/*.h) | $(B)/host
	$(HOSTCC) $(HOST_CFLAGS) $(CTRL)/test/rm_host_main.c $(CTRL)/src/rm.c -o $@

test-host: $(B)/host/test_fx_host $(B)/host/rm_host
	$(B)/host/test_fx_host
	@for s in $(SIZES); do \
	  h=$$($(B)/host/rm_host $$s | sha256sum | cut -d' ' -f1) || exit 1; \
	  echo "host build of rm.c: W=$$s sha256=$$h"; \
	done

# ---------------------------------------------------------------- Spike runs
# Spike exits with status (tohost >> 1): 0 = pass (tohost = 1, MM-SIM-2).
run: $(RM_ELFS) $(FX_ELFS)
	@set -e; $(ENV) true; \
	for i in $(ISAS); do \
	  echo "== spike --isa=$${i}$(SPIKE_ISA_EXT) fx_selftest.elf"; \
	  $(ENV) spike --isa=$${i}$(SPIKE_ISA_EXT) $(SPIKE_MEM) $(B)/$$i/fx_selftest.elf \
	    && echo "fx_selftest $$i: PASS (tohost = 1)" \
	    || { echo "fx_selftest $$i: FAIL (exit $$?)"; exit 1; }; \
	done; \
	for s in $(SIZES); do \
	  for i in $(ISAS); do \
	    echo "== spike --isa=$${i}$(SPIKE_ISA_EXT) rm_$$s.elf"; \
	    rm -f $(B)/$$i/rm_$$s.sig; \
	    $(ENV) spike --isa=$${i}$(SPIKE_ISA_EXT) $(SPIKE_MEM) +signature=$(B)/$$i/rm_$$s.sig +signature-granularity=4 \
	      $(B)/$$i/rm_$$s.elf || { echo "rm_$$s $$i: FAIL (spike exit $$?)"; exit 1; }; \
	    echo "rm_$$s $$i: PASS (tohost = 1)"; \
	    $(ENV) python3 -I $(CTRL)/scripts/sig2hash.py $(B)/$$i/rm_$$s.sig $$s $(B)/$$i/rm_$$s.fb.bin \
	      | tee $(B)/$$i/rm_$$s.result; \
	  done; \
	  h1=$$(grep sha256= $(B)/rv32i/rm_$$s.result); h2=$$(grep sha256= $(B)/rv32im/rm_$$s.result); \
	  if [ "$$h1" = "$$h2" ]; then echo "W=$$s: rv32i and rv32im images identical ($$h1)"; \
	  else echo "W=$$s: MISMATCH rv32i $$h1 vs rv32im $$h2"; exit 1; fi; \
	done; \
	echo "Note: on Spike, mcycle advances once per retired instruction, so 'cycles' = instructions (no timing model)."

# ---------------------------------------------------------------- GPU programs
gpu:
	@if [ -z "$(KERNEL_BIN)" ]; then echo "gpu: set KERNEL_BIN=<ray-marcher kernel image, linked at IMEM_BASE>"; exit 2; fi
	$(MAKE) --no-print-directory KERNEL_IMAGE=$(abspath $(KERNEL_BIN)) \
	  $(foreach i,$(ISAS),$(foreach s,$(SIZES),$(B)/$(i)/rm_gpu_$(s).elf))

$(B)/placeholder_empty_kernel.bin: | $(B)/host
	: > $@

gpu-linkcheck: $(B)/placeholder_empty_kernel.bin
	rm -f $(foreach i,$(ISAS),$(B)/$(i)/rm_kernel_blob.o)
	$(MAKE) --no-print-directory KERNEL_IMAGE=$(B)/placeholder_empty_kernel.bin \
	  $(foreach i,$(ISAS),$(foreach s,$(SIZES),$(B)/$(i)/rm_gpu_$(s).elf))
	rm -f $(foreach i,$(ISAS),$(B)/$(i)/rm_kernel_blob.o $(foreach s,$(SIZES),$(B)/$(i)/rm_gpu_$(s).elf))
	@echo "gpu-linkcheck: rm_gpu_{32,128}.elf link for $(ISAS) (placeholder image; outputs deleted, not runnable)"

clean:
	rm -rf $(B)
