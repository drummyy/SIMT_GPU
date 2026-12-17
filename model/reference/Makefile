# Host reference renderers (docs/spec/fixed_point.md, docs/spec/raymarch_app.md).
#
#   make all      build library, tools and tests
#   make test     run the GoogleTest suite (built with UBSan + ASan)
#   make render   render RM_DV and RM_BENCH, cross-check SHA-256 with sha256sum,
#                 write candidates/raymarch_{32,128}.sha256 + candidates/README.md,
#                 and print the float-vs-fixed comparison
#   make clean    remove build/
#
# Candidates only: goldens under kernels/ are installed by the owner (RM-HASH-4).

CXX      ?= g++
STD      := -std=c++20
WARN     := -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror
OPT      := -O2
SAN      := -fsanitize=undefined,address -fno-sanitize-recover=all -fno-omit-frame-pointer
INC      := -Iinclude
GTEST    := -lgtest -lgtest_main -pthread

B        := build
LIB_SRC  := src/fx.cpp src/raymarch_fixed.cpp src/raymarch_float.cpp src/sha256.cpp
HDRS     := $(wildcard include/*.hpp)
TEST_SRC := tests/test_fx.cpp tests/test_raymarch.cpp tests/test_sha256.cpp

LIB_OBJ  := $(patsubst src/%.cpp,$(B)/obj/%.o,$(LIB_SRC))
SAN_OBJ  := $(patsubst src/%.cpp,$(B)/san/%.o,$(LIB_SRC)) \
            $(patsubst tests/%.cpp,$(B)/san/%.o,$(TEST_SRC))

TOOLS    := $(B)/render_fixed $(B)/compare_float
TESTBIN  := $(B)/reference_tests

SIZES    := 32 128
CAND     := candidates

.PHONY: all test render compare clean
.DELETE_ON_ERROR:

all: $(TOOLS) $(TESTBIN)

$(B)/obj/%.o: src/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(STD) $(WARN) $(OPT) $(INC) -c $< -o $@

$(B)/san/%.o: src/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(STD) $(WARN) $(OPT) $(SAN) $(INC) -c $< -o $@

$(B)/san/%.o: tests/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(STD) $(WARN) $(OPT) $(SAN) $(INC) -c $< -o $@

$(B)/%: tools/%.cpp $(LIB_OBJ) $(HDRS)
	$(CXX) $(STD) $(WARN) $(OPT) $(INC) $< $(LIB_OBJ) -o $@

$(TESTBIN): $(SAN_OBJ)
	$(CXX) $(SAN) $(SAN_OBJ) $(GTEST) -o $@

test: $(TESTBIN)
	./$(TESTBIN)

# Render, then check the in-tree SHA-256 against coreutils sha256sum (an
# independent implementation) before writing any candidate file.
render: $(TOOLS)
	@mkdir -p $(B)/out $(CAND)
	@set -e; for w in $(SIZES); do \
	  ./$(B)/render_fixed $$w $(B)/out/raymarch_$$w.bin $(B)/out/raymarch_$$w.sha256; \
	  ext=$$(sha256sum $(B)/out/raymarch_$$w.bin | cut -d' ' -f1); \
	  int=$$(cat $(B)/out/raymarch_$$w.sha256); \
	  if [ "$$ext" != "$$int" ]; then echo "render: SHA-256 MISMATCH for W=$$w: renderer $$int, sha256sum $$ext"; exit 1; fi; \
	  echo "render: W=$$w sha256sum cross-check OK"; \
	  cp $(B)/out/raymarch_$$w.sha256 $(CAND)/raymarch_$$w.sha256; \
	done
	@bash scripts/write_candidates_readme.sh "make -C model/reference render" > $(CAND)/README.md
	@echo "render: wrote $(CAND)/raymarch_32.sha256 $(CAND)/raymarch_128.sha256 $(CAND)/README.md"
	@$(MAKE) --no-print-directory compare

compare: $(B)/compare_float
	@for w in $(SIZES); do ./$(B)/compare_float $$w; done

clean:
	rm -rf $(B)
