# Test Comparison

This folder contains a baseline snapshot and a script to re-run tests and compare results.

## Baseline Snapshot

The baseline snapshot is stored at:

- `tests/snapshot.jsonl`

It contains one JSON record per `.in` test with stdout, stderr, exit code, and timeout info.

## Run Comparison

From the repository root:

```sh
./tests/compare.sh
```

This will:

- Re-run all tests with the same per-test timeouts used in the baseline, with
  `--no-lasso` (so that the prover alone answers and the output is repeatable)
  and with the search options pinned to their plainest values
- Write a new snapshot to `tests/snapshot-YYYYMMDD-HHMMSS.jsonl`
- Compare running times (Elapsed time lines)
- Report mismatches excluding the `Elapsed time` line
- Exit with status 1 if an answer differs. Mismatches in the counts alone do
  not fail; if they are intended, replace the baseline by the new snapshot

`JOBS=6 ./tests/compare.sh` runs six tests at a time (the times are then not
comparable). `ring5.in` takes over a minute, and two tests run into their
limit of 300 s.

## Notes

- If the binary is missing, build it first:

```sh
make
```

## Regression inputs

`regression_waiting_name_{1,2,3}.in` are satisfiable and were answered
Unsatisfiable while the waiting literal of `p` was simply the symbol `w_p`
(and that of `not p` the symbol `w_not_p`): an input proposition `w_p`, or
the two eventuality literals `not p` and `not_p`, then shared one
proposition. Their expected output is in the snapshot.

## Options

`options_check.sh` checks what the snapshot does not cover, in a minute or two:
the answers with the newer search options, that each of them has an effect,
refused options, the time limit, and what the lasso search prints. The checks
that need CaDiCaL are skipped in a build without it.

```sh
./tests/options_check.sh             # or: options_check.sh <binary>
```

## LTL input

`tests/ltl/` holds small LTL formulas in the three input syntaxes (see
`doc/ltl_input.md`): files named `spot_*` and `nusmv_*` are read with
`--ltl-syntax=spot` and `--ltl-syntax=nusmv`, the others in the default
syntax. A line of each file gives the expected answer (`expect: Error` for
an input that must be refused).

```sh
./tests/ltl_check.sh                 # any trp++ options can follow
```
