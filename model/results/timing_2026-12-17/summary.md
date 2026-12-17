# Timing sweep 2026-12-17 (RM_BENCH, --rm 128 --timing)

Model `iss-0.1.0`, git `e752e96206368587700e21a6415ba8331f61fd64`, dirty `no`, kernel sha256 `49f0b10c117225b87f6f422361ba858f6480bd7135a4d1bf54bdfc3c415122f2`.
Baseline: parameter-file defaults with SQRT_UNIT=iterative (main-session decision). Percentages are of core-cycles (NUM_CORES x cycles); stall categories per model/iss/TIMING.md T-7.4. Speedup = base cycles / run cycles.

Framebuffer sha256 over all runs: ['838cc3e783cf0d4be892e1491c5ed45be613615892a7c14c11e64a69c5d3402a'] (identical).

Baseline dynamic instructions: 459176 warp, 12072288 thread; thread instructions per pixel 736.8; warp instructions per warp 896.8; SIMD efficiency 0.8216.
Baseline memory port busy 5632 cycles (0.307% of cycles); load bursts 1536, store bursts 4096.

## Prediction runs (P-008..P-012)

| run | LANES | WPC | CORES | SQRT_UNIT | L_SQRT | cycles | speedup vs base | issue % | busy % | dep % | unit % | mem % | ctrl % | no-warp % | config hash |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| base | 8 | 4 | 1 | iterative | 24 | 1836804 | 1.000 | 25.0 | 75.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | c044ce7be533 |
| p008_lanes16 | 16 | 4 | 1 | iterative | 24 | 919017 | 1.999 | 50.0 | 50.0 | 0.1 | 0.0 | 0.0 | 0.0 | 0.0 | 91667d7169f5 |
| p008_lanes32 | 32 | 4 | 1 | iterative | 24 | 505736 | 3.632 | 90.8 | 0.0 | 8.2 | 0.8 | 0.0 | 0.2 | 0.0 | 04c662718397 |
| p009_warps2 | 8 | 2 | 1 | iterative | 24 | 1839123 | 0.999 | 25.0 | 74.9 | 0.1 | 0.0 | 0.0 | 0.0 | 0.0 | 7769d6cb374f |
| p009_warps8 | 8 | 8 | 1 | iterative | 24 | 1836759 | 1.000 | 25.0 | 75.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | ed819a516a73 |
| p010_cores2 | 8 | 4 | 2 | iterative | 24 | 919749 | 1.997 | 25.0 | 74.9 | 0.0 | 0.0 | 0.0 | 0.0 | 0.1 | a49e397814a2 |
| p010_cores4 | 8 | 4 | 4 | iterative | 24 | 461247 | 3.982 | 24.9 | 74.7 | 0.0 | 0.0 | 0.0 | 0.0 | 0.4 | 2c7082cc50ed |
| p011_pipelined | 8 | 4 | 1 | pipelined | 24 | 1837407 | 1.000 | 25.0 | 75.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 53c8146d4930 |

## Analysis run for P-012 (not a prediction)

| run | LANES | WPC | CORES | SQRT_UNIT | L_SQRT | cycles | speedup vs base | issue % | busy % | dep % | unit % | mem % | ctrl % | no-warp % | config hash |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| ana_p012_idealmem | 8 | 4 | 1 | iterative | 24 | 1836804 | 1.000 | 25.0 | 75.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 92a82a604f68 |

## Sensitivity runs (not predictions)

| run | LANES | WPC | CORES | SQRT_UNIT | L_SQRT | cycles | speedup vs base | issue % | busy % | dep % | unit % | mem % | ctrl % | no-warp % | config hash |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| sens_grid_l16_w4_c1 | 16 | 4 | 1 | iterative | 24 | 919017 | 1.999 | 50.0 | 50.0 | 0.1 | 0.0 | 0.0 | 0.0 | 0.0 | 91667d7169f5 |
| sens_grid_l16_w4_c2 | 16 | 4 | 2 | iterative | 24 | 459781 | 3.995 | 49.9 | 49.9 | 0.1 | 0.0 | 0.0 | 0.0 | 0.0 | 7541a0cadff8 |
| sens_grid_l16_w4_c4 | 16 | 4 | 4 | iterative | 24 | 230883 | 7.956 | 49.7 | 49.7 | 0.3 | 0.0 | 0.0 | 0.0 | 0.3 | 0a90b4f826cc |
| sens_grid_l16_w8_c1 | 16 | 8 | 1 | iterative | 24 | 918515 | 2.000 | 50.0 | 50.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 4c6eeef02a34 |
| sens_grid_l16_w8_c2 | 16 | 8 | 2 | iterative | 24 | 459501 | 3.997 | 50.0 | 50.0 | 0.1 | 0.0 | 0.0 | 0.0 | 0.0 | 7d388860e460 |
| sens_grid_l16_w8_c4 | 16 | 8 | 4 | iterative | 24 | 230029 | 7.985 | 49.9 | 49.9 | 0.1 | 0.0 | 0.0 | 0.0 | 0.1 | 63f36c13e87d |
| sens_grid_l8_w4_c1 | 8 | 4 | 1 | iterative | 24 | 1836804 | 1.000 | 25.0 | 75.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | c044ce7be533 |
| sens_grid_l8_w4_c2 | 8 | 4 | 2 | iterative | 24 | 919749 | 1.997 | 25.0 | 74.9 | 0.0 | 0.0 | 0.0 | 0.0 | 0.1 | a49e397814a2 |
| sens_grid_l8_w4_c4 | 8 | 4 | 4 | iterative | 24 | 461247 | 3.982 | 24.9 | 74.7 | 0.0 | 0.0 | 0.0 | 0.0 | 0.4 | 2c7082cc50ed |
| sens_grid_l8_w8_c1 | 8 | 8 | 1 | iterative | 24 | 1836759 | 1.000 | 25.0 | 75.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | ed819a516a73 |
| sens_grid_l8_w8_c2 | 8 | 8 | 2 | iterative | 24 | 918653 | 1.999 | 25.0 | 75.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | ffbbbefb16b0 |
| sens_grid_l8_w8_c4 | 8 | 8 | 4 | iterative | 24 | 461453 | 3.980 | 24.9 | 74.6 | 0.0 | 0.0 | 0.0 | 0.0 | 0.5 | 5366c9655833 |
| sens_l32_idealmem | 32 | 4 | 1 | iterative | 24 | 505736 | 3.632 | 90.8 | 0.0 | 8.2 | 0.8 | 0.0 | 0.2 | 0.0 | 8452e86a1fa4 |
| sens_l32_lsqrt48 | 32 | 4 | 1 | iterative | 48 | 892310 | 2.058 | 51.5 | 0.0 | 26.4 | 21.6 | 0.0 | 0.6 | 0.0 | 7487d32a8bdd |
| sens_l32_pipelined | 32 | 4 | 1 | pipelined | 24 | 508564 | 3.612 | 90.3 | 0.0 | 9.6 | 0.0 | 0.0 | 0.1 | 0.0 | b60afe288267 |
| sens_l32_w2 | 32 | 2 | 1 | iterative | 24 | 827052 | 2.221 | 55.5 | 0.0 | 43.4 | 0.2 | 0.0 | 0.9 | 0.0 | facaf2345cc4 |
| sens_l32_w8 | 32 | 8 | 1 | iterative | 24 | 477650 | 3.846 | 96.1 | 0.0 | 1.9 | 1.9 | 0.0 | 0.0 | 0.0 | a3be88aeca01 |
| sens_lsqrt12 | 8 | 4 | 1 | iterative | 12 | 1836741 | 1.000 | 25.0 | 75.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 9dfce79b0ccd |
| sens_lsqrt48 | 8 | 4 | 1 | iterative | 48 | 1836999 | 1.000 | 25.0 | 75.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | eead5a0fb7f9 |

## Instruction mix (baseline, warp instructions)

sub 118476, fxmul 83676, add 83443, max 71648, min 26868, blt 26152, fxsqrt 17912, addi 13081, slli 4096, lui 2560, lw 1536, srli 1536, andi 1024, sra 1024, and 1024, sreg 1024, sw 512, sll 512, slt 512, srl 512, ssy 512, fxrsqrt 512, join 512, exit 512
