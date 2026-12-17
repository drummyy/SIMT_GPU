# TinySIMT top-level build. Every recipe runs inside the pinned tool environment
# (scripts/env.sh, ADR 0001). Targets whose inputs do not exist yet say so and
# fail; they never pretend to pass.

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
SHELL := /bin/bash
ENV := source $(ROOT)/scripts/env.sh &&

SV_SRCS := $(shell find $(ROOT)/rtl $(ROOT)/dv -name '*.sv' -o -name '*.svh' 2>/dev/null)
RTL_SRCS := $(shell find $(ROOT)/rtl -name '*.sv' 2>/dev/null)
CXX_SRCS := $(shell find $(ROOT)/model $(ROOT)/dv/dpi -path '*/build' -prune -o \( -name '*.cpp' -o -name '*.hpp' -o -name '*.h' -o -name '*.cc' \) -print 2>/dev/null)

# Sub-builds that exist so far (added as components land).
MODEL_DIRS := $(foreach d,model/analytic model/reference model/iss,$(if $(wildcard $(ROOT)/$(d)/Makefile),$(d)))

.PHONY: help lint rtl-build dv-unit dv-system model-test kernel-check regress format gem5-smoke gem5-check dv-capability

help:
	@echo "targets: lint rtl-build dv-unit dv-system model-test kernel-check regress format gem5-smoke gem5-check dv-capability"

lint:
	@if [ -z "$(SV_SRCS)" ]; then echo "lint: no SystemVerilog sources under rtl/ or dv/ yet; nothing to lint"; \
	else $(ENV) verible-verilog-lint --rules_config=$(ROOT)/.rules.verible_lint $(SV_SRCS) && \
	  if [ -n "$(RTL_SRCS)" ]; then verilator --lint-only -Wall $(RTL_SRCS); fi; fi

rtl-build:
	@if [ -z "$(RTL_SRCS)" ]; then echo "rtl-build: not available yet (no RTL under rtl/)"; exit 2; fi
	$(ENV) verilator --lint-only -Wall $(RTL_SRCS)

# xsim capability suite (ADR 0001 decision 5): every DV construct is shown to
# work, and to fail when it should. Results and the banned list:
# dv/capability/RESULTS.md.
dv-capability:
	$(ENV) timeout 3000 bash $(ROOT)/dv/capability/run.sh

dv-unit dv-system regress:
	@echo "$@: not available yet (verification environment not built; phase 4)"; exit 2

model-test:
	@if [ -z "$(MODEL_DIRS)" ]; then echo "model-test: no model components yet"; exit 2; fi
	@set -e; for d in $(MODEL_DIRS); do echo "== $$d"; $(ENV) $(MAKE) --no-print-directory -C $(ROOT)/$$d test; done

kernel-check:
	@if [ ! -f $(ROOT)/kernels/Makefile ]; then echo "kernel-check: not available yet (no kernels/Makefile)"; exit 2; fi
	$(ENV) $(MAKE) --no-print-directory -C $(ROOT)/kernels check

# gem5 platform smoke test (ADR 0003, G1). Needs the extension build:
# make -C model/gem5_ext gem5 (long; not part of model-test).
gem5-smoke:
	$(ENV) $(MAKE) --no-print-directory -C $(ROOT)/model/gem5_ext smoke

# gem5 platform checks (ADR 0003 G3): controller images on the gem5 SoC.
gem5-check:
	$(ENV) $(MAKE) --no-print-directory -C $(ROOT)/model/gem5_ext soc-check

format:
	@if [ -n "$(CXX_SRCS)" ]; then $(ENV) clang-format -i $(CXX_SRCS); fi
	@if [ -n "$(SV_SRCS)" ]; then $(ENV) verible-verilog-format --inplace $(SV_SRCS); fi
	@echo "format: done"
