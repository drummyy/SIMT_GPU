# Analytic model results (ADR 0002 step 1)

Non-normative. Definitions: `model/analytic/README.md`.

## Provenance

- model version: `analytic-0.1.0`
- config hash (sha256 of `analytic_model --print-config`): `554e21061c03416c2662f010dde09f36e94235674f232e3b50b327ff1ddbeddb`
- git commit: `fbc773afbd5905840d78bcf00600126354b80a74`
- working tree dirty: yes

## Per-pixel outcome statistics

| size | pixels | HIT | MISS | EXHAUSTED | min iters | max iters | mean iters |
|---|---|---|---|---|---|---|---|
| RM_BENCH | 16384 | 8032 | 8010 | 342 | 4 | 64 | 14.17 |
| RM_DV | 1024 | 502 | 504 | 18 | 5 | 64 | 14.05 |

No FX-APP-3/5/6 event occurred for either size.

## Metrics

| size | group | mapping | Wt | K/R | c_setup | SIMD eff | utilization | total slots | speedup | vs |
|---|---|---|---|---|---|---|---|---|---|---|
| RM_BENCH | baseline | row | 8 |  | 1 | 90.5% | 85.1% | 34123 |  |  |
| RM_BENCH | baseline | row | 16 |  | 1 | 80.3% | 76.0% | 19104 |  |  |
| RM_BENCH | baseline | row | 32 |  | 1 | 71.8% | 68.4% | 10612 |  |  |
| RM_BENCH | tile | 32x1 | 32 |  | 1 | 71.8% | 68.4% | 10612 | 1.000x | baseline_row_wt32 |
| RM_BENCH | tile | 16x2 | 32 |  | 1 | 76.9% | 73.0% | 9943 | 1.067x | baseline_row_wt32 |
| RM_BENCH | tile | 8x4 | 32 |  | 1 | 81.0% | 76.6% | 9468 | 1.121x | baseline_row_wt32 |
| RM_BENCH | persistent | row | 32 | 4 | 1 | 99.7% | 68.3% | 10623 | 0.999x | baseline_row_wt32 |
| RM_BENCH | persistent | tile8x4 | 32 | 4 | 1 | 99.7% | 67.7% | 10711 | 0.991x | baseline_row_wt32 |
| RM_BENCH | compaction | row | 32 | 4 | 1 | 86.3% | 85.0% | 8540 | 1.244x | persistent_row |
| RM_BENCH | compaction | tile8x4 | 32 | 4 | 1 | 88.2% | 86.8% | 8356 | 1.271x | persistent_row |
| RM_BENCH | baseline | row | 8 |  | 2 | 90.5% | 80.2% | 36171 |  |  |
| RM_BENCH | baseline | row | 16 |  | 2 | 80.3% | 72.1% | 20128 |  |  |
| RM_BENCH | baseline | row | 32 |  | 2 | 71.8% | 65.2% | 11124 |  |  |
| RM_BENCH | tile | 32x1 | 32 |  | 2 | 71.8% | 65.2% | 11124 | 1.000x | baseline_row_wt32 |
| RM_BENCH | tile | 16x2 | 32 |  | 2 | 76.9% | 69.4% | 10455 | 1.064x | baseline_row_wt32 |
| RM_BENCH | tile | 8x4 | 32 |  | 2 | 81.0% | 72.7% | 9980 | 1.115x | baseline_row_wt32 |
| RM_BENCH | persistent | row | 32 | 4 | 2 | 99.7% | 52.0% | 13965 | 0.797x | baseline_row_wt32 |
| RM_BENCH | persistent | tile8x4 | 32 | 4 | 2 | 99.7% | 51.3% | 14143 | 0.787x | baseline_row_wt32 |
| RM_BENCH | compaction | row | 32 | 4 | 2 | 86.3% | 83.7% | 8668 | 1.611x | persistent_row |
| RM_BENCH | compaction | tile8x4 | 32 | 4 | 2 | 88.2% | 85.5% | 8484 | 1.646x | persistent_row |
| RM_DV | baseline | row | 8 |  | 1 | 78.3% | 74.1% | 2425 |  |  |
| RM_DV | baseline | row | 16 |  | 1 | 70.7% | 67.3% | 1335 |  |  |
| RM_DV | baseline | row | 32 |  | 1 | 70.5% | 67.1% | 670 |  |  |
| RM_DV | tile | 32x1 | 32 |  | 1 | 70.5% | 67.1% | 670 | 1.000x | baseline_row_wt32 |
| RM_DV | tile | 16x2 | 32 |  | 1 | 63.6% | 60.8% | 739 | 0.907x | baseline_row_wt32 |
| RM_DV | tile | 8x4 | 32 |  | 1 | 63.6% | 60.8% | 739 | 0.907x | baseline_row_wt32 |
| RM_DV | persistent | row | 32 | 4 | 1 | 96.7% | 63.1% | 712 | 0.941x | baseline_row_wt32 |
| RM_DV | persistent | tile8x4 | 32 | 4 | 1 | 95.0% | 61.3% | 733 | 0.914x | baseline_row_wt32 |
| RM_DV | compaction | row | 32 | 4 | 1 | 86.8% | 85.5% | 526 | 1.354x | persistent_row |
| RM_DV | compaction | tile8x4 | 32 | 4 | 1 | 86.8% | 85.5% | 526 | 1.354x | persistent_row |
| RM_DV | baseline | row | 8 |  | 2 | 78.3% | 70.4% | 2553 |  |  |
| RM_DV | baseline | row | 16 |  | 2 | 70.7% | 64.3% | 1399 |  |  |
| RM_DV | baseline | row | 32 |  | 2 | 70.5% | 64.0% | 702 |  |  |
| RM_DV | tile | 32x1 | 32 |  | 2 | 70.5% | 64.0% | 702 | 1.000x | baseline_row_wt32 |
| RM_DV | tile | 16x2 | 32 |  | 2 | 63.6% | 58.3% | 771 | 0.911x | baseline_row_wt32 |
| RM_DV | tile | 8x4 | 32 |  | 2 | 63.6% | 58.3% | 771 | 0.911x | baseline_row_wt32 |
| RM_DV | persistent | row | 32 | 4 | 2 | 96.7% | 46.9% | 959 | 0.732x | baseline_row_wt32 |
| RM_DV | persistent | tile8x4 | 32 | 4 | 2 | 95.0% | 45.3% | 993 | 0.707x | baseline_row_wt32 |
| RM_DV | compaction | row | 32 | 4 | 2 | 86.8% | 84.2% | 534 | 1.796x | persistent_row |
| RM_DV | compaction | tile8x4 | 32 | 4 | 2 | 86.8% | 84.2% | 534 | 1.796x | persistent_row |
