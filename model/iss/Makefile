# TinySIMT GPU ISS (model/iss/). Run inside `source scripts/env.sh`.
#   make         build tinysimt_iss, the tests and the test kernels
#   make test    build and run the GoogleTest suite (top-level `make model-test`)
#   make clean   remove build/
#   make format  clang-format the C++ sources (LLVM style)
CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -Wpedantic -Werror
ROOT     := $(abspath ../..)
PARAMS   := $(ROOT)/model/configs/tinysimt_params.json
BUILD    := build
DEFS     := -DTINYSIMT_PARAMS_JSON='"$(PARAMS)"'

AS       := riscv64-elf-as
LD       := riscv64-elf-ld
OBJCOPY  := riscv64-elf-objcopy
ASFLAGS  := -march=rv32im -mabi=ilp32 -mno-relax -I tests

LIB_SRC  := src/params.cpp src/decode.cpp src/machine.cpp src/sched.cpp \
            src/gpu.cpp src/cli.cpp
LIB_OBJ  := $(LIB_SRC:src/%.cpp=$(BUILD)/%.o)
HDRS     := $(wildcard src/*.hpp)
TEST_SRC := $(wildcard tests/*.cpp)
TEST_OBJ := $(TEST_SRC:tests/%.cpp=$(BUILD)/tests/%.o)
TEST_HDR := $(wildcard tests/*.hpp)
ASM_SRC  := $(wildcard tests/asm/*.s)
ASM_BIN  := $(ASM_SRC:tests/asm/%.s=$(BUILD)/asm/%.bin)

.PHONY: all test clean format
all: $(BUILD)/tinysimt_iss $(BUILD)/iss_tests $(ASM_BIN)

$(BUILD)/%.o: src/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(DEFS) -c $< -o $@

$(BUILD)/tests/%.o: tests/%.cpp $(HDRS) $(TEST_HDR)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(DEFS) -Isrc -Itests \
	  -DTINYSIMT_ASM_DIR='"$(abspath $(BUILD))/asm"' \
	  -DTINYSIMT_ISS_BIN='"$(abspath $(BUILD))/tinysimt_iss"' -c $< -o $@

$(BUILD)/tinysimt_iss: $(BUILD)/main.o $(LIB_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD)/iss_tests: $(TEST_OBJ) $(LIB_OBJ)
	$(CXX) $(CXXFLAGS) $^ -lgtest -lgtest_main -pthread -o $@

# Test kernels: assembled with stock binutils (.insn, ADR 0001), linked at
# IMEM_BASE, flattened to a raw binary loaded at IMEM offset 0.
$(BUILD)/asm/%.o: tests/asm/%.s tests/tinysimt_macros.inc
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD)/asm/%.elf: $(BUILD)/asm/%.o
	$(LD) -m elf32lriscv --no-relax -Ttext=0x40000000 -e 0x40000000 $< -o $@

$(BUILD)/asm/%.bin: $(BUILD)/asm/%.elf
	$(OBJCOPY) -O binary -j .text $< $@

.PRECIOUS: $(BUILD)/asm/%.o $(BUILD)/asm/%.elf

test: all
	./$(BUILD)/iss_tests

format:
	clang-format --style=LLVM -i src/*.cpp src/*.hpp tests/*.cpp tests/*.hpp

clean:
	rm -rf $(BUILD)
