# Analytic model build (ADR 0002 step 1). Not yet wired into the top-level
# Makefile's `model-test` target.
#   make            build the model and the tests
#   make test       build and run the GoogleTest suite
#   make run        build and run the model (writes model/results/analytic_<date>/)
#   make run SUFFIX=b   same, into model/results/analytic_<date>b/
#   make format     clang-format the sources (LLVM style; no repo .clang-format yet)
CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror
BUILD    := build
LIB_SRC  := raymarch_count.cpp efficiency.cpp
LIB_OBJ  := $(LIB_SRC:%.cpp=$(BUILD)/%.o)
TEST_SRC := $(wildcard tests/*.cpp)
TEST_OBJ := $(TEST_SRC:tests/%.cpp=$(BUILD)/tests/%.o)
HDRS     := $(wildcard *.hpp)

.PHONY: all test run format clean
all: $(BUILD)/analytic_model $(BUILD)/analytic_tests

$(BUILD)/%.o: %.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Tests use __int128 for the FX-SQRT-4 inequality checks (a GCC/Clang
# extension), so -Wpedantic is relaxed for test sources only.
$(BUILD)/tests/%.o: tests/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -Wno-pedantic -I. -c $< -o $@

$(BUILD)/analytic_model: $(BUILD)/main.o $(LIB_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD)/analytic_tests: $(TEST_OBJ) $(LIB_OBJ)
	$(CXX) $(CXXFLAGS) $^ -lgtest -lgtest_main -pthread -o $@

test: $(BUILD)/analytic_tests
	./$(BUILD)/analytic_tests

run: $(BUILD)/analytic_model
	bash ./run.sh $(SUFFIX)

format:
	clang-format --style=LLVM -i *.cpp *.hpp tests/*.cpp

clean:
	rm -rf $(BUILD)
