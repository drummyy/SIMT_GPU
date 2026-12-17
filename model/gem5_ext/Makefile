# TinySIMT gem5 extension (ADR 0003). Run inside scripts/env.sh.
#
#   make gem5    build gem5 (pinned commit, ADR 0001) with this extension (EXTRAS)
#                into build/RISCV/gem5.opt. The pinned install is not modified.
#                A full build takes a long time; later builds are incremental.
#   make smoke   G1 smoke test: RV32 bare-metal boot, Zicntr, EXTRAS SimObject,
#                MMIO on the shared bus, on MinorCPU and TimingSimpleCPU, plus a
#                known-failing variant that must fail with code 6.

ROOT      := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
SHELL     := /bin/bash
GEM5_SRC  ?= $(HOME)/.local/opt/gem5-v26.0.0.0
GEM5_JOBS ?= 18
HERE      := $(ROOT)/model/gem5_ext
GEM5      := $(HERE)/build/RISCV/gem5.opt
SMOKE_ELF := $(HERE)/smoke/build/smoke.elf
# gem5's embedded Python is the system Python and does not see the project
# venv; give it the venv's packages (pydot, for the system diagram in m5out).
VENV_SITE := $(shell $(ROOT)/.venv/bin/python -c 'import sysconfig; print(sysconfig.get_paths()["purelib"])')
GEM5_RUN  := PYTHONPATH=$(VENV_SITE) $(GEM5)
SMOKE_BAD := $(HERE)/smoke/build/smoke_bad_instret.elf
SMOKE_CC  := riscv64-elf-gcc -march=rv32i_zicsr_zicntr -mabi=ilp32 -nostdlib -nostartfiles

.PHONY: gem5 smoke

gem5:
	cd $(GEM5_SRC) && scons $(GEM5) EXTRAS=$(HERE)/src --ignore-style -j$(GEM5_JOBS)

$(SMOKE_ELF): $(HERE)/smoke/smoke.S $(HERE)/smoke/link.ld
	@mkdir -p $(dir $@)
	$(SMOKE_CC) -T $(HERE)/smoke/link.ld $< -o $@

# Known-failing variant: expects 203 instead of 202 retired instructions.
$(SMOKE_BAD): $(HERE)/smoke/smoke.S $(HERE)/smoke/link.ld
	@mkdir -p $(dir $@)
	$(SMOKE_CC) -DSMOKE_INSTRET_EXPECT=203 -T $(HERE)/smoke/link.ld $< -o $@

smoke: $(SMOKE_ELF) $(SMOKE_BAD)
	@if [ ! -x $(GEM5) ]; then echo "smoke: $(GEM5) not built; run 'make gem5' first"; exit 2; fi
	$(HERE)/smoke/check_no_m.sh $(SMOKE_ELF)
	@set -e; for cpu in minor timing; do \
	  echo "== smoke on $$cpu"; \
	  $(GEM5_RUN) -q --outdir=$(HERE)/smoke/build/m5out_$$cpu \
	    $(ROOT)/model/configs/gem5/smoke.py --elf $(SMOKE_ELF) --cpu $$cpu; \
	  echo "== known-failing variant on $$cpu"; \
	  $(GEM5_RUN) -q --outdir=$(HERE)/smoke/build/m5out_bad_$$cpu \
	    $(ROOT)/model/configs/gem5/smoke.py --elf $(SMOKE_BAD) --cpu $$cpu --expect-fail-code 6; \
	done
	@echo "smoke: PASS on minor and timing"
