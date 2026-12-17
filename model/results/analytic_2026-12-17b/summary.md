# Analytic model results (ADR 0002 step 1)

Non-normative. Definitions: `model/analytic/README.md`.

## Provenance

- model version: `analytic-0.2.0`
- config hash (sha256 of `analytic_model --print-config`): `868da27d425fce2ed7c049fb12d4490d6b75a857e6c4507f7d516365678785d3`
- git commit: `04eb785dcb5d30ab4177233c0340611a80b60b39`
- working tree dirty: yes

## Per-pixel outcome statistics

| size | pixels | HIT | MISS | EXHAUSTED | min iters | max iters | mean iters |
|---|---|---|---|---|---|---|---|
| RM_BENCH | 16384 | 8032 | 8010 | 342 | 4 | 64 | 14.17 |
| RM_DV | 1024 | 502 | 504 | 18 | 5 | 64 | 14.05 |

No FX-APP-3/5/6 event occurred for either size.

## Metrics

| size | group | mapping | Wt | K/R | N | c_setup | SIMD eff | utilization | loop slots | setup slots | refill events | total slots | speedup | vs | beats 8x4 tiles |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| RM_BENCH | baseline | row | 8 |  |  | 1 | 90.5% | 85.1% | 32075 | 2048 |  | 34123 |  |  |  |
| RM_BENCH | baseline | row | 16 |  |  | 1 | 80.3% | 76.0% | 18080 | 1024 |  | 19104 |  |  |  |
| RM_BENCH | baseline | row | 32 |  |  | 1 | 71.8% | 68.4% | 10100 | 512 |  | 10612 |  |  |  |
| RM_BENCH | tile | 32x1 | 32 |  |  | 1 | 71.8% | 68.4% | 10100 | 512 |  | 10612 | 1.000x | baseline_row_wt32 |  |
| RM_BENCH | tile | 16x2 | 32 |  |  | 1 | 76.9% | 73.0% | 9431 | 512 |  | 9943 | 1.067x | baseline_row_wt32 |  |
| RM_BENCH | tile | 8x4 | 32 |  |  | 1 | 81.0% | 76.6% | 8956 | 512 |  | 9468 | 1.121x | baseline_row_wt32 |  |
| RM_BENCH | persistent | row | 32 | 4 | 1 | 1 | 99.7% | 68.3% | 7281 | 3342 | 3342 | 10623 | 0.999x | baseline_row_wt32 | no |
| RM_BENCH | persistent | tile8x4 | 32 | 4 | 1 | 1 | 99.7% | 67.7% | 7279 | 3432 | 3432 | 10711 | 0.991x | baseline_row_wt32 | no |
| RM_BENCH | compaction | row | 32 | 4 |  | 1 | 86.3% | 85.0% | 8412 | 128 |  | 8540 | 1.244x | persistent_row |  |
| RM_BENCH | compaction | tile8x4 | 32 | 4 |  | 1 | 88.2% | 86.8% | 8228 | 128 |  | 8356 | 1.271x | persistent_row |  |
| RM_BENCH | persistent_batched | row | 32 | 4 | 4 | 1 | 97.7% | 78.6% | 7427 | 1805 | 1805 | 9232 | 1.149x | baseline_row_wt32 | yes |
| RM_BENCH | persistent_batched | tile8x4 | 32 | 4 | 4 | 1 | 97.8% | 76.4% | 7419 | 2081 | 2081 | 9500 | 1.117x | baseline_row_wt32 | no |
| RM_BENCH | persistent_batched | row | 32 | 4 | 8 | 1 | 93.7% | 80.6% | 7741 | 1260 | 1260 | 9001 | 1.179x | baseline_row_wt32 | yes |
| RM_BENCH | persistent_batched | tile8x4 | 32 | 4 | 8 | 1 | 94.6% | 80.4% | 7672 | 1348 | 1348 | 9020 | 1.176x | baseline_row_wt32 | yes |
| RM_BENCH | persistent_batched | row | 32 | 4 | 16 | 1 | 81.3% | 75.4% | 8921 | 708 | 708 | 9629 | 1.102x | baseline_row_wt32 | no |
| RM_BENCH | persistent_batched | tile8x4 | 32 | 4 | 16 | 1 | 83.9% | 77.4% | 8651 | 724 | 724 | 9375 | 1.132x | baseline_row_wt32 | yes |
| RM_BENCH | baseline | row | 8 |  |  | 2 | 90.5% | 80.2% | 32075 | 4096 |  | 36171 |  |  |  |
| RM_BENCH | baseline | row | 16 |  |  | 2 | 80.3% | 72.1% | 18080 | 2048 |  | 20128 |  |  |  |
| RM_BENCH | baseline | row | 32 |  |  | 2 | 71.8% | 65.2% | 10100 | 1024 |  | 11124 |  |  |  |
| RM_BENCH | tile | 32x1 | 32 |  |  | 2 | 71.8% | 65.2% | 10100 | 1024 |  | 11124 | 1.000x | baseline_row_wt32 |  |
| RM_BENCH | tile | 16x2 | 32 |  |  | 2 | 76.9% | 69.4% | 9431 | 1024 |  | 10455 | 1.064x | baseline_row_wt32 |  |
| RM_BENCH | tile | 8x4 | 32 |  |  | 2 | 81.0% | 72.7% | 8956 | 1024 |  | 9980 | 1.115x | baseline_row_wt32 |  |
| RM_BENCH | persistent | row | 32 | 4 | 1 | 2 | 99.7% | 52.0% | 7281 | 6684 | 3342 | 13965 | 0.797x | baseline_row_wt32 | no |
| RM_BENCH | persistent | tile8x4 | 32 | 4 | 1 | 2 | 99.7% | 51.3% | 7279 | 6864 | 3432 | 14143 | 0.787x | baseline_row_wt32 | no |
| RM_BENCH | compaction | row | 32 | 4 |  | 2 | 86.3% | 83.7% | 8412 | 256 |  | 8668 | 1.611x | persistent_row |  |
| RM_BENCH | compaction | tile8x4 | 32 | 4 |  | 2 | 88.2% | 85.5% | 8228 | 256 |  | 8484 | 1.646x | persistent_row |  |
| RM_BENCH | persistent_batched | row | 32 | 4 | 4 | 2 | 97.7% | 65.7% | 7427 | 3610 | 1805 | 11037 | 1.008x | baseline_row_wt32 | no |
| RM_BENCH | persistent_batched | tile8x4 | 32 | 4 | 4 | 2 | 97.8% | 62.7% | 7419 | 4162 | 2081 | 11581 | 0.961x | baseline_row_wt32 | no |
| RM_BENCH | persistent_batched | row | 32 | 4 | 8 | 2 | 93.7% | 70.7% | 7741 | 2520 | 1260 | 10261 | 1.084x | baseline_row_wt32 | no |
| RM_BENCH | persistent_batched | tile8x4 | 32 | 4 | 8 | 2 | 94.6% | 70.0% | 7672 | 2696 | 1348 | 10368 | 1.073x | baseline_row_wt32 | no |
| RM_BENCH | persistent_batched | row | 32 | 4 | 16 | 2 | 81.3% | 70.2% | 8921 | 1416 | 708 | 10337 | 1.076x | baseline_row_wt32 | no |
| RM_BENCH | persistent_batched | tile8x4 | 32 | 4 | 16 | 2 | 83.9% | 71.9% | 8651 | 1448 | 724 | 10099 | 1.101x | baseline_row_wt32 | no |
| RM_DV | baseline | row | 8 |  |  | 1 | 78.3% | 74.1% | 2297 | 128 |  | 2425 |  |  |  |
| RM_DV | baseline | row | 16 |  |  | 1 | 70.7% | 67.3% | 1271 | 64 |  | 1335 |  |  |  |
| RM_DV | baseline | row | 32 |  |  | 1 | 70.5% | 67.1% | 638 | 32 |  | 670 |  |  |  |
| RM_DV | tile | 32x1 | 32 |  |  | 1 | 70.5% | 67.1% | 638 | 32 |  | 670 | 1.000x | baseline_row_wt32 |  |
| RM_DV | tile | 16x2 | 32 |  |  | 1 | 63.6% | 60.8% | 707 | 32 |  | 739 | 0.907x | baseline_row_wt32 |  |
| RM_DV | tile | 8x4 | 32 |  |  | 1 | 63.6% | 60.8% | 707 | 32 |  | 739 | 0.907x | baseline_row_wt32 |  |
| RM_DV | persistent | row | 32 | 4 | 1 | 1 | 96.7% | 63.1% | 465 | 247 | 247 | 712 | 0.941x | baseline_row_wt32 | yes |
| RM_DV | persistent | tile8x4 | 32 | 4 | 1 | 1 | 95.0% | 61.3% | 473 | 260 | 260 | 733 | 0.914x | baseline_row_wt32 | yes |
| RM_DV | compaction | row | 32 | 4 |  | 1 | 86.8% | 85.5% | 518 | 8 |  | 526 | 1.354x | persistent_row |  |
| RM_DV | compaction | tile8x4 | 32 | 4 |  | 1 | 86.8% | 85.5% | 518 | 8 |  | 526 | 1.354x | persistent_row |  |
| RM_DV | persistent_batched | row | 32 | 4 | 4 | 1 | 94.2% | 74.5% | 477 | 126 | 126 | 603 | 1.111x | baseline_row_wt32 | yes |
| RM_DV | persistent_batched | tile8x4 | 32 | 4 | 4 | 1 | 93.1% | 73.2% | 483 | 131 | 131 | 614 | 1.091x | baseline_row_wt32 | yes |
| RM_DV | persistent_batched | row | 32 | 4 | 8 | 1 | 90.8% | 77.9% | 495 | 82 | 82 | 577 | 1.161x | baseline_row_wt32 | yes |
| RM_DV | persistent_batched | tile8x4 | 32 | 4 | 8 | 1 | 88.8% | 76.5% | 506 | 82 | 82 | 588 | 1.139x | baseline_row_wt32 | yes |
| RM_DV | persistent_batched | row | 32 | 4 | 16 | 1 | 75.7% | 69.9% | 594 | 49 | 49 | 643 | 1.042x | baseline_row_wt32 | yes |
| RM_DV | persistent_batched | tile8x4 | 32 | 4 | 16 | 1 | 76.5% | 70.5% | 588 | 50 | 50 | 638 | 1.050x | baseline_row_wt32 | yes |
| RM_DV | baseline | row | 8 |  |  | 2 | 78.3% | 70.4% | 2297 | 256 |  | 2553 |  |  |  |
| RM_DV | baseline | row | 16 |  |  | 2 | 70.7% | 64.3% | 1271 | 128 |  | 1399 |  |  |  |
| RM_DV | baseline | row | 32 |  |  | 2 | 70.5% | 64.0% | 638 | 64 |  | 702 |  |  |  |
| RM_DV | tile | 32x1 | 32 |  |  | 2 | 70.5% | 64.0% | 638 | 64 |  | 702 | 1.000x | baseline_row_wt32 |  |
| RM_DV | tile | 16x2 | 32 |  |  | 2 | 63.6% | 58.3% | 707 | 64 |  | 771 | 0.911x | baseline_row_wt32 |  |
| RM_DV | tile | 8x4 | 32 |  |  | 2 | 63.6% | 58.3% | 707 | 64 |  | 771 | 0.911x | baseline_row_wt32 |  |
| RM_DV | persistent | row | 32 | 4 | 1 | 2 | 96.7% | 46.9% | 465 | 494 | 247 | 959 | 0.732x | baseline_row_wt32 | no |
| RM_DV | persistent | tile8x4 | 32 | 4 | 1 | 2 | 95.0% | 45.3% | 473 | 520 | 260 | 993 | 0.707x | baseline_row_wt32 | no |
| RM_DV | compaction | row | 32 | 4 |  | 2 | 86.8% | 84.2% | 518 | 16 |  | 534 | 1.796x | persistent_row |  |
| RM_DV | compaction | tile8x4 | 32 | 4 |  | 2 | 86.8% | 84.2% | 518 | 16 |  | 534 | 1.796x | persistent_row |  |
| RM_DV | persistent_batched | row | 32 | 4 | 4 | 2 | 94.2% | 61.7% | 477 | 252 | 126 | 729 | 0.963x | baseline_row_wt32 | yes |
| RM_DV | persistent_batched | tile8x4 | 32 | 4 | 4 | 2 | 93.1% | 60.3% | 483 | 262 | 131 | 745 | 0.942x | baseline_row_wt32 | yes |
| RM_DV | persistent_batched | row | 32 | 4 | 8 | 2 | 90.8% | 68.2% | 495 | 164 | 82 | 659 | 1.065x | baseline_row_wt32 | yes |
| RM_DV | persistent_batched | tile8x4 | 32 | 4 | 8 | 2 | 88.8% | 67.1% | 506 | 164 | 82 | 670 | 1.048x | baseline_row_wt32 | yes |
| RM_DV | persistent_batched | row | 32 | 4 | 16 | 2 | 75.7% | 65.0% | 594 | 98 | 49 | 692 | 1.014x | baseline_row_wt32 | yes |
| RM_DV | persistent_batched | tile8x4 | 32 | 4 | 16 | 2 | 76.5% | 65.3% | 588 | 100 | 50 | 688 | 1.020x | baseline_row_wt32 | yes |
