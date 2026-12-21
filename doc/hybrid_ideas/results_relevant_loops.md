# Relevant loop search (C1 / R2): implementation and results

Implements and tests idea C1 of `C_under_over.md` (levels L1 and L2) and the
syntactic half of R2 of `A_resolution_to_sat.md`: breadth-first loop search
for the eventuality literal l restricted to the relevant states (w_l true,
l false).

## 1. Result in short

- **L1 (the candidate filter) works and is safe to adopt.** No wrong answer
  on 4,267 benchmarks or in 93,500 fuzz runs of the delivered code. It removes about three quarters
  of the loop searches that return a loop and of the loop clauses. Formula by
  formula, the rest of the proof search is unchanged: same rounds, same
  resolvents outside loop search. So it can only save time, and it does:
  
  | | without | with L1 |
  |---|---|---|
  | full set, 10 s: solved of 4,267 | 3,191 | 3,202 |
  | full set: CPU on the 3,180 formulas all arms solve | 1,110 s | 1,011 s (-9%) |
  | random half of the hard set, 60 s: solved of 450 | 47 | 53 |
  | O2formula8 | 137 s | 93 s |
  | loop searches that return a loop (full set) | 32,278 | 7,605 |
- **L2 (the relevant left-hand-side check) is correct but adds little.** As
  delivered it makes 5% fewer loop-search resolvents than L1; the median run
  time is the same and the total is 3% lower, which is inside the noise. Two
  parts of the proposal had to be changed to get that far (section 6).
- **The gain is where the reviewers measured it and not where they hoped.**
  trp, O2formula, forobots, rozier and alaska gain. anzu (amba, genbuf) and
  phltl have no irrelevant candidate at all, so nothing changes there.
- **Go criterion of C1** (two families gain 20% of loop-search time, none
  loses 10%): met for trp (loop-search time -35%, median of
  190 formulas) and for the unsatisfiable O2formula instances (-45% on
  O2formula5 to 8). It is not met if O2formula is taken as a whole family by
  its median (-13 to -15%), because half of that family is the negated,
  trivially satisfiable formulas, where nothing can change. forobots gains
  13%, rozier 7 to 13%, alaska 1 to 12%. No family loses: anzu and phltl do
  identical work and their times differ from 1 only by noise.

Times were measured on machines that other benchmarks were using (load 6 to
10 on 8 cores), so single times vary by 5 to 15%. Counts of searches, clauses
and resolvents do not depend on the load; where the two disagree, trust the
counts.

## 2. What was built

A new option, default off:

```
--relevant-loops=off | count | candidates | lhs
```

| value | effect |
|---|---|
| `candidates` (L1) | After each iteration of the loop search for l, a candidate `C` is dropped if `not w_l or l or C` is a tautology or is subsumed by a universal clause of the main clause set. If none is left, the search answers "no loop". The hypotheses of the next iteration and the stopping test use what is left. Before the first iteration: if `not w_l or l` itself is subsumed, there is no relevant state and the search is not run. |
| `lhs` (L2) | Also, inside the loop-mode saturation, a new clause is deleted if its left-hand side is false at every relevant state by the same test (one walk of the subsumption index over the current part with `not w_l` and `l` added; it contains the existing left-hand-side check). When a search has deleted a quarter as many clauses in this way as there are active clauses, the step clauses of the main clause set that fail the test are taken out of that search as well. |
| `count` | Changes nothing. Counts, for `--profile`, the candidates that `candidates` would drop at that point and the searches in which an iteration has no relevant candidate. |

With `--loop-conclusion=pair` or `dfk` the option is refused with a message
(see section 3). With `--loop-search=frames` it applies to the breadth-first
searches that the frame search falls back to.

`--profile` prints seven more lines when the option is on
(`relevant-candidates`, `relevant-dropped`, `relevant-empty-iterations`,
`relevant-stopped-searches`, `relevant-skipped-searches`,
`relevant-left-out-clauses`, `relevant-deleted-clauses`). Without the option
the output is unchanged.

Files changed (patch against the working tree: section 9):

| file | change |
|---|---|
| `src/loop_search/loopsearch.h` | the filter, the test for "no relevant state", the correctness argument as a comment |
| `src/stl_tim/stl_tim.h`, `stl_tim.cc` | `ClauseSet::setRelevantGoal`, `holdsOnRelevantStates`, the pruning in the loop-mode `saturate` |
| `src/stl_tim/subsumptionindex.h`, `.cc`, `clauseset.h`, `.cc` | the index walk for a literal set that is not a clause part; `Active::remove` (recorded, for rollback) |
| `src/getopt/genoptions.ggo_*`, `options.h`, `options.cc` | the option |
| `src/prover/profile.h` | the counters |
| `src/temporal_resolution/waitingliteral.h` (new), `temporalrule.h` | the name of `w_l` in one place, because loop search now needs it |
| `src/prover/search.h` | **one debug assertion** (6 lines, after the saturation that follows a loop). This is the only place where I touched a file the induction-rule work also edits; `inductionrule.h` is untouched. |

Debug assertions:

- the query for the index walk is in index order;
- with `lhs`, no candidate that reaches the end of an iteration is irrelevant
  (the saturation must have deleted it);
- with `candidates` or `lhs`, a search that returns a loop adds a clause to the
  main clause set (`search.h`). This is C1's claim "a successful search always
  gives something new", checked on every fuzz and suite run of the debug build.

## 3. Soundness: the argument, and what I checked in C1's proof

The full argument is the comment at the top of `loopsearch.h`. In the notation
of `doc/pdr/TRP_PDR_hybrid_proofs.tex`: `Z_k` are the levels of Theorem "Loop
search", `H` their limit, `Rel` the relevant states, `Y_k = Rel ∩ Z_k`.

1. The augmentation clause `not w or next(l or w)` is in the clause set, so a
   successor of a relevant state satisfies l or is relevant. Hence
   `Y_{k+1} = Rel ∩ f(Y_k)`: the relevant part of a level depends only on the
   relevant part of the level before.
2. A dropped candidate, a deleted clause and a left-out step clause all have a
   current part that is true at every relevant state. The proofs of the
   restriction lemma and of Lemma `lhs` work one state at a time, so they go
   through for every relevant state. The relevant part of the filtered levels
   is therefore exactly `Y_k`.
3. "No loop" (nothing left): `Y_{k+1}` is empty and contains `Rel ∩ H`. That is
   the premise of the Relevance theorem, part 1, which is all the Satisfiable
   answer needs.
4. A returned list: every clause derived is still a consequence of the clauses
   and hypotheses that are left, so the filtered levels satisfy
   `Z'_{k+1} ⊆ f(Z'_k)`, and the stopping test gives `Z'_{k+1} ⊆ H`. The list is
   an ordinary Dixon loop, only smaller, and every conclusion is sound.
5. Every returned clause has passed the test, so its single conclusion is new.
   A quiet round is then one in which every search said "no loop".

I checked C1's proof sketch against Section 6 of the document and agree with
it, with these remarks:

- **Termination.** C1 states "at most |Rel|+1 iterations with the semantic test
  F1". F1 is not in the code, with or without the option. The option does not
  change that, but it does not improve it either: whether the syntactic
  stopping test fires once the levels are stable stays unproved. No
  non-terminating search showed up (fuzz runs have a 10 s limit; none was hit).
- **The pair conclusion.** C1 excludes it because "the sources are different".
  For the code as delivered the returned list is a Dixon loop (point 4), so the
  pair would be sound, and I believe completeness also holds by the Relevance
  theorem, part 3. But the filter tests against the single conclusion, which is
  not in the clause set with `pair`, so it would rarely fire, and point 5 fails.
  It is refused, not handled. `dfk` is refused because its eventuality literal
  is `not w_l` itself.
- **Removing `not w_l` and `l` from left-hand sides** (part of C1's L2) is
  correct, but then a returned clause is a loop only together with
  `w_l and not l`. It is not in the delivered code, for the reason in section 6.

## 4. Correctness tests

| test | result |
|---|---|
| Regression suite (48 tests with an answer, including the three new `regression_waiting_name` tests), answers only, `candidates` and `lhs` | Release build: 48 of 48 as in the snapshot, both values. Debug build: 47 of 48, both values; the 48th, `FO/5/ring5`, exceeds the suite's time limit in the debug build. |
| `FO/5/ring5` on its own, release build | Unsatisfiable with `candidates` (81 s) and with `lhs` (104 s) |
| Fuzzing against the brute-force oracle, delivered code | 5,500 formulas (3,000 with the release build, 2,500 with the debug build; up to 5 and up to 6 propositions), 17 configurations each: 93,500 runs, **0 wrong answers**, 0 assertion failures, 0 timeouts |
| Fuzzing, the earlier variants of section 6 and the code before it was moved onto the induction-aug tree | 39,000 formulas, 596,000 runs, 0 wrong answers |
| Debug build on a quarter of the representative sample (45 formulas, 20 s, `candidates` and `lhs`) | 90 runs, no assertion failure (33 Satisfiable, 14 Unsatisfiable, 43 at the limit) |
| Agreement with LS4 | 9,506 answers on the full set, 424 on the representative sample, 154 on the hard-set half, 54 on O2formula: **no disagreement**, and no disagreement between arms |

The 17 fuzz configurations: off; `count`; `candidates` and `lhs`, each alone,
with `--loop-conclusion=both`, with `-s BFS`, with `--loop-search=frames`, and
with `--loop-search=frames --frames-budget=1 --frames-max-k=1` (which forces
the fallback to breadth-first search), and with `--induction-aug`; `lhs` with
`-s RR`, with `--FSR`, and with `-s BFS --loop-conclusion=both`.

Do the random formulas reach the new code? On 400 of them: `candidates` drops
a candidate in 87, ends a search early in 54 and skips a search with no
relevant state in 45; `lhs` deletes a clause because of `not w_l` or `l` in
102 and takes step clauses out in 28.

One defect found and fixed on the way: the filter and the search for dead
step clauses are loops of index walks that did not poll the time limit. On
O2formula500 a run with `candidates` overran a 600 s limit by 42 s, and
O2formula70 with `lhs` by more than 60 s (the one "error" in 5.3: the driver
killed it). Both loops now poll; the two runs stop at 600.1 s.

## 5. Measurements

All runs: `--no-lasso --profile`, 2 GB, the arms of one formula one after the
other on the same core. "cand" is `--relevant-loops=candidates`, "lhs" is
`--relevant-loops=lhs`. Loop-search CPU is the CPU time of a run times the
share of the loop-search phase in its wall time (the profile's phase times are
wall time, which is useless on a loaded machine).

**Which code was measured.** `candidates` is the same code in every run.
`lhs` changed twice during the work (section 6): in 5.2 to 5.5 it is variant 5
of that section, which is slower than the delivered one on trp; the delivered
`lhs` is measured in 5.6 and 5.7. All runs but the tests of section 4 were made
before the patch was moved onto the induction-aug tree; the move changed
nothing in loop search.

### 5.1 How many candidates are irrelevant (count mode)

Count mode, all 179 formulas whatever the answer (a timed-out run counts what it did):

| family | formulas | candidates | irrelevant | share | loop searches | would stop early | share | median share of irrelevant candidates per formula | median share of early stops per formula |
|---|---|---|---|---|---|---|---|---|---|
| O1formula | 4 | 1 | 0 | 0% | 1 | 0 | 0% | 0% (1) | 0% (1) |
| O2formula | 10 | 3196 | 2366 | 74% | 2831 | 92 | 3% | 67% (7) | 58% (10) |
| acacia | 6 | 130 | 31 | 24% | 49 | 15 | 31% | 23% (4) | 0% (6) |
| alaska | 34 | 96713 | 17151 | 18% | 984 | 646 | 66% | 13% (26) | 52% (26) |
| anzu | 36 | 13677 | 0 | 0% | 131 | 0 | 0% | 0% (18) | 0% (25) |
| forobots | 10 | 3477 | 773 | 22% | 112 | 45 | 40% | 0% (10) | 0% (10) |
| phltl | 17 | 127563 | 0 | 0% | 36 | 0 | 0% | 0% (10) | 0% (11) |
| rozier | 48 | 149232 | 62694 | 42% | 8517 | 749 | 9% | 22% (35) | 12% (42) |
| trp | 14 | 2733 | 1770 | 65% | 298 | 83 | 28% | 50% (11) | 27% (14) |
| all | 179 | 396722 | 84785 | 21% | 12959 | 1630 | 13% | 3% (122) | 0% (145) |


"Would stop early" counts the searches in which some iteration has no relevant
candidate (L1 would answer "no loop" there), plus those with no relevant state
at all (none occurred). It is taken on the unfiltered search, so it is an
estimate: with the filter the later iterations see fewer hypotheses.

- **anzu and phltl: nothing.** Not one irrelevant candidate in 53 formulas.
  Both reviewers expected a gain on anzu (amba, genbuf). The syntactic test
  cannot give it: see section 7.
- **O2formula, trp: half to three quarters** of the candidates are irrelevant.
- **alaska: few irrelevant candidates (18%) but two thirds of the searches
  would stop early**: there the filter mostly ends searches that rediscover a
  known loop.

### 5.2 Representative sample (179 formulas), 60 s

179 formulas, every arm run on each. Answers that differ from LS4 or between arms: **0** (424 answers compared with LS4). Errors (crash, memory): 0.

| arm | solved | SAT | UNSAT | gained / lost against off |
|---|---|---|---|---|
| off | 107 | 85 | 22 |  |
| count | 107 | 85 | 22 | +0 / -0 |
| cand | 107 | 85 | 22 | +0 / -0 |
| lhs | 107 | 85 | 22 | +0 / -0 |

Sums over the 107 formulas that every arm solves:

| | off | count | cand | lhs | count / off | cand / off | lhs / off |
|---|---|---|---|---|---|---|---|
| CPU s | 365 | 360 | 334 | 354 | 0.985 | 0.915 | 0.970 |
| loop-search CPU s | 283 | 283 | 251 | 261 | 1.003 | 0.889 | 0.924 |
| loop searches | 12094 | 12094 | 12094 | 12094 | 1.000 | 1.000 | 1.000 |
| loop searches that return a loop | 1308 | 1308 | 290 | 290 | 1.000 | 0.222 | 0.222 |
| loop iterations | 16188 | 16188 | 15170 | 15170 | 1.000 | 0.937 | 0.937 |
| loop clauses | 14957 | 14957 | 3647 | 3647 | 1.000 | 0.244 | 0.244 |
| loop-search resolvents | 18645602 | 18645602 | 16840381 | 16266057 | 1.000 | 0.903 | 0.872 |
| other resolvents | 2596350 | 2596350 | 2596350 | 2596350 | 1.000 | 1.000 | 1.000 |
| rounds | 375 | 375 | 375 | 375 | 1.000 | 1.000 | 1.000 |

Per family, over the formulas that every arm solves. Median of the per-formula ratio to off; CPU over formulas with at least 0.1 s without the option, loop-search CPU over those with at least 0.05 s (n in brackets). The last columns are ratios of sums and do not depend on the load of the machine.

| family | solved by all | CPU cand | CPU lhs | loop-search CPU cand | loop-search CPU lhs | loop-search resolvents cand | loop-search resolvents lhs | loop iterations cand |
|---|---|---|---|---|---|---|---|---|
| O1formula | 4 | - | - | - | - | 1.00 | 1.00 | 1.00 |
| O2formula | 4 | 1.13 (3) | 0.99 (3) | 1.17 (3) | 0.99 (3) | 0.84 | 0.83 | 1.00 |
| acacia | 6 | - | - | - | - | 0.97 | 0.97 | 0.84 |
| alaska | 17 | 0.89 (12) | 0.92 (12) | 0.88 (12) | 0.93 (12) | 0.88 | 0.85 | 0.78 |
| anzu | 17 | 1.05 (13) | 1.02 (13) | 1.02 (10) | 1.02 (10) | 1.00 | 1.00 | 1.00 |
| forobots | 10 | 0.83 (3) | 0.90 (3) | 0.87 (3) | 0.95 (3) | 0.83 | 0.83 | 0.93 |
| phltl | 3 | 1.03 (2) | 1.04 (2) | 0.82 (2) | 0.88 (2) | 1.00 | 1.00 | 1.00 |
| rozier | 32 | 0.97 (21) | 0.99 (21) | 0.94 (25) | 0.99 (25) | 0.90 | 0.86 | 0.96 |
| trp | 14 | 0.78 (4) | 0.89 (4) | 0.66 (3) | 0.85 (3) | 0.64 | 0.64 | 0.82 |
| all | 107 | 0.97 (58) | 0.98 (58) | 0.95 (58) | 0.97 (58) | 0.90 | 0.87 | 0.94 |

Nothing is gained or lost in solved formulas at 60 s. The `count` arm does the
work of `off` plus the tests: its ratios (0.92 to 1.03 by family) show the
noise. O2formula's time ratios here are three trivial negated formulas.


### 5.3 All 38 O2formula, 600 s

Solved: 18 in every arm (the 11 negated formulas, which are satisfiable and
take at most 3 s, and O2formula2 to 8). O2formula9 and larger time out in all
arms. One `lhs` run was killed by the driver (see section 4). Each cell is
off / cand / lhs.

| formula | answer | CPU s off / cand / lhs | loop-search CPU s | searches with a loop | iterations | loop clauses | loop-search resolvents |
|---|---|---|---|---|---|---|---|
| O2formula2 | UNSAT | 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 | 3 / 2 / 2 of 3 | 6 / 5 / 5 | 4 / 3 / 3 | 28 / 25 / 25 |
| O2formula3 | UNSAT | 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 | 6 / 3 / 3 of 6 | 12 / 9 / 9 | 12 / 7 / 7 | 182 / 144 / 143 |
| O2formula4 | UNSAT | 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 | 10 / 4 / 4 of 10 | 20 / 14 / 14 | 32 / 15 / 15 | 917 / 643 / 629 |
| O2formula5 | UNSAT | 0.1 / 0.1 / 0.1 | 0.1 / 0.0 / 0.0 | 15 / 5 / 5 of 15 | 30 / 20 / 20 | 80 / 31 / 31 | 4376 / 2787 / 2640 |
| O2formula6 | UNSAT | 0.7 / 0.6 / 0.6 | 0.4 / 0.2 / 0.3 | 21 / 6 / 6 of 21 | 42 / 27 / 27 | 192 / 63 / 63 | 20925 / 12410 / 11106 |
| O2formula7 | UNSAT | 8.5 / 6.3 / 6.6 | 4.5 / 2.4 / 3.0 | 28 / 7 / 7 of 28 | 56 / 35 / 35 | 448 / 127 / 127 | 104006 / 58638 / 48077 |
| O2formula8 | UNSAT | 137.5 / 92.6 / 93.8 | 76.7 / 42.3 / 41.7 | 36 / 8 / 8 of 36 | 72 / 44 / 44 | 1024 / 255 / 255 | 549345 / 299033 / 218111 |
| O2formula9 | TIMEOUT | 428.7 / 448.8 / 537.0 | 346.3 / 354.9 / 448.1 | 39 / 8 / 8 of 40 | 79 / 54 / 54 | 1408 / 255 / 255 | 1187589 / 919844 / 323197 |
| O2formula10 | TIMEOUT | 469.6 / 434.2 / 493.3 | 357.0 / 305.3 / 358.4 | 37 / 8 / 8 of 38 | 76 / 53 / 50 | 1152 / 255 / 255 | 835021 / 926404 / 270983 |
| O2formula20 | TIMEOUT | 541.9 / 597.7 / 598.0 | 442.8 / 418.6 / 466.3 | 31 / 8 / 8 of 32 | 64 / 44 / 44 | 640 / 255 / 255 | 353366 / 377710 / 296788 |
| O2formula30 | TIMEOUT | 426.1 / 453.7 / 531.2 | 370.8 / 196.1 / 268.8 | 28 / 7 / 7 of 28 | 56 / 35 / 35 | 448 / 127 / 127 | 246487 / 108889 / 98328 |
| O2formula40 | TIMEOUT | 440.7 / 469.2 / 503.3 | 379.2 / 351.3 / 425.5 | 26 / 7 / 6 of 27 | 53 / 35 / 35 | 352 / 127 / 63 | 204487 / 130749 / 42104 |
| O2formula50 | TIMEOUT | 492.8 / 594.6 / 598.0 | 385.4 / 469.6 / 542.1 | 23 / 7 / 7 of 24 | 48 / 35 / 35 | 256 / 127 / 127 | 158763 / 152609 / 142048 |
| O2formula60 | TIMEOUT | 548.6 / 535.5 / 517.8 | 397.0 / 382.0 / 365.4 | 22 / 6 / 6 of 23 | 46 / 35 / 31 | 224 / 63 / 63 | 153603 / 67225 / 52078 |
| O2formula70 | ERR9/TIMEOUT | 495.7 / 567.8 / 564.1 | 329.8 / 301.3 / 0.0 | 21 / 6 / 0 of 21 | 42 / 34 / 0 | 192 / 63 / 0 | 137518 / 74505 / 0 |
| O2formula80 | TIMEOUT | 544.7 / 552.6 / 507.3 | 405.1 / 203.9 / 283.9 | 21 / 6 / 6 of 21 | 42 / 27 / 27 | 192 / 63 / 63 | 155738 / 66267 / 64963 |
| O2formula90 | TIMEOUT | 556.0 / 502.0 / 454.7 | 508.3 / 255.2 / 362.6 | 21 / 6 / 6 of 21 | 42 / 27 / 27 | 192 / 63 / 63 | 173958 / 73547 / 72243 |
| O2formula100 | TIMEOUT | 560.9 / 493.9 / 488.1 | 502.0 / 350.5 / 421.8 | 20 / 6 / 5 of 21 | 42 / 27 / 27 | 160 / 63 / 31 | 139762 / 80827 / 27107 |
| O2formula200 | TIMEOUT | 477.4 / 482.1 / 400.4 | 392.0 / 261.2 / 303.7 | 15 / 5 / 5 of 15 | 30 / 20 / 20 | 80 / 31 / 31 | 106939 / 49970 / 49823 |
| O2formula300 | TIMEOUT | 456.6 / 428.6 / 482.1 | 307.7 / 267.2 / 334.5 | 10 / 4 / 4 of 11 | 22 / 20 / 17 | 32 / 15 / 15 | 44722 / 24790 / 24396 |
| O2formula400 | TIMEOUT | 475.6 / 594.2 / 607.2 | 300.6 / 309.2 / 410.7 | 10 / 4 / 4 of 10 | 20 / 20 / 17 | 32 / 15 / 15 | 59522 / 32790 / 32396 |
| O2formula500 | TIMEOUT | 591.2 / 638.0 / 621.5 | 413.7 / 276.1 / 381.1 | 10 / 4 / 4 of 10 | 20 / 14 / 18 | 32 / 15 / 15 | 74322 / 40320 / 40499 |
| O2formula600 | TIMEOUT | 539.8 / 501.1 / 457.9 | 409.2 / 378.5 / 328.9 | 8 / 3 / 3 of 9 | 18 / 14 / 14 | 20 / 7 / 7 | 45706 / 15748 / 15734 |
| O2formula700 | TIMEOUT | 467.5 / 455.4 / 457.2 | 285.3 / 267.0 / 247.6 | 6 / 3 / 3 of 7 | 14 / 14 / 10 | 12 / 7 / 7 | 28059 / 18348 / 18262 |
| O2formula800 | TIMEOUT | 453.4 / 405.5 / 425.8 | 242.2 / 161.8 / 216.7 | 6 / 3 / 3 of 6 | 12 / 9 / 9 | 12 / 7 / 7 | 32059 / 20863 / 20862 |
| O2formula900 | TIMEOUT | 453.3 / 462.0 / 432.9 | 290.3 / 219.9 / 271.7 | 6 / 3 / 3 of 6 | 12 / 9 / 9 | 12 / 7 / 7 | 36059 / 23463 / 23462 |
| O2formula1000 | TIMEOUT | 588.1 / 597.6 / 598.1 | 375.2 / 297.6 / 376.7 | 6 / 3 / 3 of 6 | 12 / 14 / 14 | 12 / 7 / 7 | 40059 / 26148 / 26134 |
| O2formula80.negated | SAT | 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 | 0 / 0 / 0 of 80 | 80 / 80 / 80 | 0 / 0 / 0 | 12 / 12 / 12 |
| O2formula100.negated | SAT | 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 | 0 / 0 / 0 of 100 | 100 / 100 / 100 | 0 / 0 / 0 | 12 / 12 / 12 |
| O2formula200.negated | SAT | 0.1 / 0.1 / 0.1 | 0.0 / 0.0 / 0.0 | 0 / 0 / 0 of 200 | 200 / 200 / 200 | 0 / 0 / 0 | 18 / 18 / 18 |
| O2formula300.negated | SAT | 0.2 / 0.1 / 0.2 | 0.2 / 0.1 / 0.2 | 0 / 0 / 0 of 300 | 300 / 300 / 300 | 0 / 0 / 0 | 18 / 18 / 18 |
| O2formula400.negated | SAT | 0.4 / 0.4 / 0.5 | 0.4 / 0.4 / 0.4 | 0 / 0 / 0 of 400 | 400 / 400 / 400 | 0 / 0 / 0 | 18 / 18 / 18 |
| O2formula500.negated | SAT | 0.6 / 0.8 / 0.3 | 0.5 / 0.6 / 0.2 | 0 / 0 / 0 of 500 | 500 / 500 / 500 | 0 / 0 / 0 | 18 / 18 / 18 |
| O2formula600.negated | SAT | 0.4 / 0.4 / 0.5 | 0.2 / 0.3 / 0.4 | 0 / 0 / 0 of 600 | 600 / 600 / 600 | 0 / 0 / 0 | 18 / 18 / 18 |
| O2formula700.negated | SAT | 1.3 / 1.4 / 1.3 | 1.3 / 1.1 / 1.2 | 0 / 0 / 0 of 700 | 700 / 700 / 700 | 0 / 0 / 0 | 18 / 18 / 18 |
| O2formula800.negated | SAT | 1.8 / 1.6 / 1.7 | 1.6 / 1.5 / 1.5 | 0 / 0 / 0 of 800 | 800 / 800 / 800 | 0 / 0 / 0 | 18 / 18 / 18 |
| O2formula900.negated | SAT | 2.2 / 2.3 / 2.2 | 1.7 / 2.0 / 1.9 | 0 / 0 / 0 of 900 | 900 / 900 / 900 | 0 / 0 / 0 | 18 / 18 / 18 |
| O2formula1000.negated | SAT | 2.8 / 2.7 / 2.6 | 2.4 / 2.5 / 2.1 | 0 / 0 / 0 of 1000 | 1000 / 1000 / 1000 | 0 / 0 / 0 | 18 / 18 / 18 |

On the seven unsatisfiable formulas that are solved: CPU 147 s without the
option, 100 s with `candidates`, 101 s with `lhs`; loop-search CPU 82 s, 45 s,
45 s; loop-search resolvents 679,965, 373,866 and 280,917. The other
resolvents are 932,322 in all three arms.

In the runs that time out the numbers are what was done in 600 s of wall
time on a loaded machine, so they are not comparable between arms, except
that the pattern is the same: 6 to 8 searches return a loop where 20 to 39
did.


### 5.4 The full set (4,267 formulas), 10 s

4267 formulas, every arm run on each. Answers that differ from LS4 or between arms: **0** (9506 answers compared with LS4). Errors (crash, memory): 0.

| arm | solved | SAT | UNSAT | gained / lost against off |
|---|---|---|---|---|
| off | 3191 | 2893 | 298 |  |
| cand | 3202 | 2903 | 299 | +21 / -10 |
| lhs | 3203 | 2905 | 298 | +20 / -8 |

Sums over the 3180 formulas that every arm solves:

| | off | cand | lhs | cand / off | lhs / off |
|---|---|---|---|---|---|
| CPU s | 1110 | 1011 | 1037 | 0.911 | 0.935 |
| loop-search CPU s | 959 | 859 | 886 | 0.895 | 0.924 |
| loop searches | 135945 | 135945 | 135945 | 1.000 | 1.000 |
| loop searches that return a loop | 32278 | 7605 | 7605 | 0.236 | 0.236 |
| loop iterations | 216379 | 191717 | 191717 | 0.886 | 0.886 |
| loop clauses | 240031 | 62776 | 62776 | 0.262 | 0.262 |
| loop-search resolvents | 91212749 | 83628852 | 78944372 | 0.917 | 0.865 |
| other resolvents | 17585821 | 17585821 | 17585821 | 1.000 | 1.000 |
| rounds | 10487 | 10487 | 10487 | 1.000 | 1.000 |

Per family, over the formulas that every arm solves. Median of the per-formula ratio to off; CPU over formulas with at least 0.1 s without the option, loop-search CPU over those with at least 0.05 s (n in brackets). The last columns are ratios of sums and do not depend on the load of the machine.

| family | solved by all | CPU cand | CPU lhs | loop-search CPU cand | loop-search CPU lhs | loop-search resolvents cand | loop-search resolvents lhs | loop iterations cand |
|---|---|---|---|---|---|---|---|---|
| O1formula | 4 | - | - | - | - | 1.00 | 1.00 | 1.00 |
| O2formula | 16 | 0.90 (9) | 0.92 (9) | 0.85 (10) | 0.89 (10) | 0.61 | 0.55 | 0.99 |
| acacia | 27 | - | - | 0.82 (1) | 0.79 (1) | 0.93 | 0.93 | 0.87 |
| alaska | 59 | 0.98 (34) | 1.01 (34) | 0.99 (35) | 0.98 (35) | 0.96 | 0.95 | 0.77 |
| anzu | 73 | 0.99 (43) | 1.00 (43) | 1.02 (22) | 1.01 (22) | 1.00 | 1.00 | 1.00 |
| forobots | 60 | 0.87 (8) | 0.94 (8) | 0.87 (9) | 0.91 (9) | 0.87 | 0.86 | 0.91 |
| phltl | 4 | 1.29 (2) | 1.21 (2) | 0.96 (2) | 1.26 (2) | 1.00 | 1.00 | 1.00 |
| rozier | 2046 | 0.94 (694) | 0.96 (694) | 0.94 (844) | 0.96 (844) | 0.92 | 0.87 | 0.90 |
| trp | 891 | 0.75 (216) | 0.88 (216) | 0.65 (190) | 0.83 (190) | 0.64 | 0.64 | 0.82 |
| all | 3180 | 0.91 (1006) | 0.94 (1006) | 0.90 (1113) | 0.92 (1113) | 0.92 | 0.87 | 0.89 |

Gained and lost at 10 s are formulas near the limit: 19 gained and 9 lost are
rozier formulas that take 2 to 9 s. The work removed is real (resolvents); the
net +11 is its effect at this limit on loaded machines.


### 5.5 A random half of the hard set, 60 s

450 formulas, every arm run on each. Answers that differ from LS4 or between arms: **0** (154 answers compared with LS4). Errors (crash, memory): 2.

| arm | solved | SAT | UNSAT | gained / lost against off |
|---|---|---|---|---|
| off | 47 | 46 | 1 |  |
| cand | 53 | 52 | 1 | +8 / -2 |
| lhs | 54 | 53 | 1 | +7 / -0 |

Sums over the 45 formulas that every arm solves:

| | off | cand | lhs | cand / off | lhs / off |
|---|---|---|---|---|---|
| CPU s | 1369 | 1202 | 1248 | 0.878 | 0.911 |
| loop-search CPU s | 1233 | 1072 | 1121 | 0.870 | 0.909 |
| loop searches | 3916 | 3916 | 3916 | 1.000 | 1.000 |
| loop searches that return a loop | 3006 | 354 | 354 | 0.118 | 0.118 |
| loop iterations | 12856 | 10204 | 10204 | 0.794 | 0.794 |
| loop clauses | 91099 | 11675 | 11675 | 0.128 | 0.128 |
| loop-search resolvents | 76789775 | 66618988 | 63073126 | 0.868 | 0.821 |
| other resolvents | 8605760 | 8605760 | 8605760 | 1.000 | 1.000 |
| rounds | 398 | 398 | 398 | 1.000 | 1.000 |

Per family, over the formulas that every arm solves. Median of the per-formula ratio to off; CPU over formulas with at least 0.1 s without the option, loop-search CPU over those with at least 0.05 s (n in brackets). The last columns are ratios of sums and do not depend on the load of the machine.

| family | solved by all | CPU cand | CPU lhs | loop-search CPU cand | loop-search CPU lhs | loop-search resolvents cand | loop-search resolvents lhs | loop iterations cand |
|---|---|---|---|---|---|---|---|---|
| O2formula | 0 | - | - | - | - | - | - | - |
| alaska | 6 | 1.00 (6) | 0.97 (6) | 0.99 (6) | 0.95 (6) | 0.91 | 0.91 | 0.87 |
| anzu | 7 | 0.92 (7) | 0.99 (7) | 0.92 (7) | 1.05 (7) | 1.00 | 1.00 | 1.00 |
| phltl | 0 | - | - | - | - | - | - | - |
| rozier | 32 | 0.89 (32) | 0.98 (32) | 0.87 (32) | 0.96 (32) | 0.86 | 0.80 | 0.78 |
| all | 45 | 0.92 (45) | 0.98 (45) | 0.92 (45) | 0.98 (45) | 0.87 | 0.82 | 0.79 |

This is three of six random shares of `hard_all.txt` (450 of 898 formulas); the
other shares were stopped to finish in time. The two errors are runs that hit
the 2 GB memory limit, one without the option and one with `candidates`. The
formulas gained are rozier (6), one lift and one anzu; the anzu one does
identical work in all arms and is a timing accident.


### 5.6 Repeated runs, and the delivered `lhs` against `candidates`

46 formulas that every arm solves in 0.3 to 50 s (38 from the representative
sample, 6 trp, O2formula6 and 7). Each arm three times in turn in one job; the
median of the three is used. "lhs, first variant" looks for dead step clauses
at the first deletion (the variant measured in 5.2 to 5.5); "lhs" is the
delivered code.

| family | formulas | CPU s off | cand | lhs, first variant | lhs | cand / off | lhs / off | lhs / cand | median lhs / cand | loop-search resolvents cand / off | lhs / off | spread of off |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| O2formula | 4 | 9.1 | 6.9 | 7.9 | 7.4 | 0.760 | 0.813 | 1.069 | 1.059 | 0.569 | 0.474 | 15% |
| alaska | 8 | 51.6 | 48.1 | 52.6 | 50.2 | 0.932 | 0.972 | 1.042 | 1.012 | 0.879 | 0.866 | 7% |
| anzu | 9 | 100.0 | 99.2 | 97.6 | 96.4 | 0.992 | 0.964 | 0.972 | 1.005 | 1.000 | 1.000 | 4% |
| phltl | 1 | 8.3 | 11.1 | 10.0 | 4.8 | 1.333 | 0.583 | 0.437 | 0.437 | 1.000 | 1.000 | 14% |
| rozier | 18 | 141.7 | 117.3 | 119.3 | 118.8 | 0.828 | 0.838 | 1.012 | 1.002 | 0.898 | 0.867 | 8% |
| trp | 6 | 2.1 | 1.6 | 1.8 | 1.6 | 0.763 | 0.768 | 1.007 | 0.982 | 0.605 | 0.605 | 11% |
| all | 46 | 312.8 | 284.2 | 289.2 | 279.2 | 0.909 | 0.893 | 0.982 | 1.007 | 0.900 | 0.874 | 8% |


- `candidates`: 9% less CPU over the 46; rozier 17%, trp and O2formula 24%.
- `lhs` takes the same time as `candidates` (median ratio 1.01), with 3% fewer
  loop-search resolvents.
- phltl is one formula with identical work in all arms; its times show how
  large the noise can be (the machine emptied during that run).
- The last column is (max - min) / median of the three runs without the
  option, median over the formulas: the noise of a single time.

### 5.7 The delivered `lhs` against `candidates` on half of the full set, 10 s

2,133 formulas, both arms from the same build, one after the other.

| | candidates | lhs | lhs / candidates |
|---|---|---|---|
| solved | 1,619 | 1,618 | 3 gained, 4 lost |
| CPU s on the 1,615 both solve | 659 | 637 | 0.966 |
| median of the per-formula CPU ratio (499 formulas of at least 0.1 s) | | | 1.000 |
| loop-search resolvents | 62,342,531 | 59,352,206 | 0.952 |
| loop iterations, loop clauses, other resolvents | | | identical |

By family, the median CPU ratio is between 0.99 (trp, forobots) and 1.02
(alaska, O2formula). The 3% in the total comes from rozier (ratio of sums
0.956). On O2formula `lhs` makes 16% fewer loop-search resolvents than
`candidates` and takes 3% longer.

## 6. What had to change in L2, and why it still does not pay

C1 specified L2 as: probe the index with `now(c) ∪ {not w_l, l}`, remove the
literals `not w_l` and `l` from left-hand sides, and apply the test to new
clauses only, because the loop-search clause set is shared by all
eventualities. I built that first and measured four variants.

| variant | finding |
|---|---|
| 1. As specified, literals removed before the redundancy tests | On `rozier/.../P0.5N2L90_8` the loop search makes 2,210,027 resolvents against 1,472,160 with L1 alone (+50%). A clause without `not w_l` is no longer subsumed by the clauses of the main clause set that have it, such as the augmentation clause. |
| 2. Literals removed after the tests | 1,583,611: still 8% more than L1. The resolvents of a shortened clause never had the literal, so they escape the same subsumptions one step later. |
| 3. No literal removal | With the search of variant 5: 1,542,339 with removal, 1,448,560 without (2% fewer than L1). Removal applied to 96 to 1,226 literals per formula on the rozier formulas I looked at and to none in O2formula, so there was little to gain from it. **Removed from the code.** |
| 4. Step clauses that are dead for l looked for at the start of every search | Needed because "new clauses only" leaves these clauses in the set: each of their resolvents is made, tested and deleted. Taking them out cut O2formula8's loop-search resolvents from 299,033 (L1) to 217,864. But one test per active clause per search doubled the run time where there are hundreds of eventualities and nothing to delete (O2formula800.negated: 3.1 s against 1.6 s; Rformula900: 11.4 s against 5.7 s). |
| 5. Looked for at the first deletion in a search | Fixed those. This is the "lhs" of sections 5.2 to 5.5. On trp it still spent a third of the loop-search time looking (loop-search CPU 0.83 of off against 0.65 for L1, same resolvents). |
| 6. Looked for after a quarter as many deletions as there are active clauses (delivered) | The same median time as L1 in every family, trp included (sections 5.6, 5.7), and 5% fewer loop-search resolvents than L1. |

So L2's extra pruning is real but small (5% of loop-search resolvents on the
full set, 16% on O2formula), and the test that finds it costs about what it
saves: the walk is longer than the left-hand-side check's, and it runs on
every new clause of every loop search.

## 7. Disagreements with the two reviews

1. **Where the gain is.** C1 expected it on "anzu (amba, genbuf), alaska/lift,
   acacia, O2formula"; R2 expected amba_cl searches to stop after two
   iterations. anzu has no irrelevant candidate (5.1). R2's expectation rests
   on its *semantic* test (C1's L3): a candidate true on every relevant state
   because of several universal clauses together, which one subsumption test
   cannot see. That test was not part of this task and is not built. The count
   mode cannot say whether it would help; that needs the SAT call.
2. **"L2 should give more than L1"** (C1). In resolvents, 5%. In time,
   nothing that can be told from noise (sections 5.7, 6).
3. **Literal removal and "new clauses only"** in L2: both changed (section 6).
4. **C1's own numbers are confirmed.** O2formula7: 28 searches, 7 with a loop,
   35 iterations, 127 loop clauses, 58,638 loop-search resolvents with L1,
   exactly as in C1's table; `tests/very_tough.in` likewise. C1's observation
   that the main saturation is "unchanged to the resolvent" holds on every
   benchmark that all arms solve (3,175 formulas of the full set, 107 of the sample, 18 O2formula: same rounds and same number of resolvents outside loop search, formula by formula).
5. **R2's first change** (treat `w_l` and `not l` as true in the current state)
   is L2. Its soundness paragraph is right; its expected gain "on every
   breadth-first loop search" is not what the data show.

## 8. Recommendation

1. **Take L1** (`--relevant-loops=candidates`) and, after a run on quiet
   machines, make it the default. It is small (the filter is 40 lines), it
   never changed the main proof search, it gained on five families and lost on
   none beyond noise, and it makes C1's progress claim true: a loop search
   that returns a loop always adds a clause.
2. **L2 is optional.** It is correct and no slower, but it is 150 lines in
   the hot path of the loop-mode saturation for a gain I cannot separate from
   noise. I would keep it behind the option and not make it the default. If
   it is to be made worth its place, the missing piece is a cheap way to find the step clauses that are dead for one eventuality, for
   example an occurrence list per proposition built with the loop-search
   clause set, instead of a walk per clause.
3. **Next for anzu: the semantic test (L3).** L1's filter is the place to call
   it: one SAT call per surviving candidate, `V_A and w_l and not l and not C`.
   The frame search's solver already holds `V_A`. Measure first, with the
   count mode extended by that call, how many anzu candidates it would drop.
4. Time the default change on machines without other jobs: on these the
   noise of a single time (5 to 15%) is as large as the gain on rozier and
   alaska.

## 9. Files

All under `<work>/relv/`:

| what | where |
|---|---|
| **The patch, against the current working tree** (with the induction-aug patch in it); `git apply --check -p1` passes there | `relevant_loops.patch` |
| The patched tree, and the copy of the working tree the patch is against | `cur_trp/`, `cur_orig/` |
| The same change against the working tree as it was when the work started | `relevant_loops_vs_start.patch`, `trp/`, `orig/` |
| The tree of the variant measured as "lhs" in sections 5.2 to 5.5 | `trp_v6/` |
| Scripts: benchmark driver, fuzz runner, fuzz coverage, analysis, tables, repeated timing | `scripts/` |
| Results: sections 5.1 to 5.5 and half of 5.6; the rest of 5.6 and 5.7; tests of the delivered code | `csv/final/`; `csv/final7/`; `csv/final8/`, `csv/final9/` |
| The tables of this file as generated | `tables/` |
| Results of the earlier variants (partial runs) | `csv/v1/`, `csv/v3/`, `csv/variants.out` |
| Fuzz summaries | `fuzz/` |

On a Linux machine: the delivered build is `<bench>/rw/trp_relevant9/` (release and
debug), the build the benchmarks used is `trp_relevant6/` (and `trp_relevant7/`
for 5.6 and 5.7), the results are in `<bench>/rw/relv/`.

**Merging with the induction-aug patch.** One conflict, in
`src/temporal_resolution/temporalrule.h`: that patch changed
`TemporalRule::makeLiteral` so that the name of `w_l` avoids names the input
uses and is remembered in a table. Loop search needs the same literal, so in
the delivered patch that function body, unchanged, lives in the new
`waitingliteral.h` as `waitingLiteralOf`, and `makeLiteral` calls it. The three
`regression_waiting_name` tests pass with every value of the option. The other
shared files (`options.*`, the `.ggo` files, `search.h`) merged without
conflict.

One thing to know: at 19:55 the benchmark drivers of the hard-set run on
three of the Linux machines disappeared together, without an error message; the other
session's jobs on those machines ended at the same moment. I did not stop
them. The driver resumes where it stopped, so I restarted them and nothing was
lost but the runs in flight.
