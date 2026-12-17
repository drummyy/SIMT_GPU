/*
 * On-target fixed-point self-test: runs every fixed_point.md worked example
 * (test/fx_examples.h, the same table as the host test) with the rv32i / rv32im
 * code generation. Exit: pass (tohost = 1) or fail code = 1-based index of the
 * first mismatching example.
 */
#include "fx_examples.h"

int main(void) { return (int)fx_run_examples(); }
