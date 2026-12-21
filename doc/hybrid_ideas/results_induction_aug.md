# Results: the induction rule over the augmented vocabulary

Idea I1 of `B_sat_to_resolution.md` and C2 of `C_under_over.md`. Tested
21 December 2026 on five Linux machines.

## Summary

- **Soundness bug fixed (step 0).** Waiting literals were named `w_<p>` and
  `w_not_<p>` and looked up by name, so they could be the same proposition as
  an input proposition, or as each other. Two cases gave wrong
  "Unsatisfiable" answers; both are fixed and are regression tests now.
- **Built:** `--induction-aug` applies the induction rule after augmentation.
  Its new part is a cheap pass that decides candidate clauses by the Houdini
  scheme: the "pending or done" clauses `w_l or m`, and literals.
  A second option, `--induction-candidates`, runs the same cheap pass (literals
  only) before the first saturation. It was not in the task; the first results
  suggested it.
- **No wrong answers:** 24,000 fuzz trials (release and debug, 8 to 10
  configurations each) agree with the oracle; no disagreement with LS4 or
  between arms on any benchmark formula.
- **O2formula:** 29 of 38 solved at 600 s, against 18 for base and for
  `--induction`. Of the 22 hard instances (n from 7), 13 are solved (n up to
  100; 14 with `-s RR`, which adds n = 200), against 2. Every loop has one
  clause instead of 2^k.
- **Representative sample (179, 60 s):** base 107, `--induction` 120,
  `--induction-aug=pending` 124, no formula lost. Outside O2formula the gains
  are the ones `--induction` has (lift, rozier/formulas); they come from
  literal invariants, not from pending-or-done clauses.
- **Hard set** (a random 148 of the 898, 60 s of CPU): base 18,
  `--induction` 33, `--induction-aug=pending` 34, with `--induction-candidates`
  35.
- **Recommendation:** adopt the fix now, and turn `--induction-aug=pending` on
  by default after a run on the full set: it is what solves O2formula, it lost
  nothing, and it costs a median of 0.014 s. The cheap pass before saturation
  matches `--induction` on lift at a fortieth of the rule time, but IC3 solves
  three rozier formulas it does not. Details are at the end.

## Step 0: waiting literals could clash with other propositions

`TemporalRule::makeLiteral` built the name `w_<p>` (or `w_not_<p>` for the
literal `not p`) and asked the symbol table for the proposition of that name.
Two clashes follow.

| Input | Clash | Old answer | Correct |
|---|---|---|---|
| `tests/regression_waiting_name_1.in` | the input has a proposition `w_p` and an eventuality `sometime(p)` | Unsatisfiable | Satisfiable |
| `tests/regression_waiting_name_2.in` | eventualities `sometime(not p)` and `sometime(not_p)`: both waiting literals were `w_not_p` | Unsatisfiable | Satisfiable |
| `tests/regression_waiting_name_3.in` | the input has `w_p` and `w_p_1` | Unsatisfiable | Satisfiable |

The second clash was not known before. It needs no odd name in the input
beyond a proposition called `not_p`.

**Fix** (`src/temporal_resolution/temporalrule.h`, `src/stl_tim/symbol.h`):
the waiting literal is a new proposition. Its name is `w_<p>` or `w_not_<p>`
if no symbol has that name yet, and that name with a numeric suffix
otherwise; the choice is remembered per eventuality literal. All symbols of the
input exist before the first waiting literal is made, so no clash is possible,
in every mode (all loop conclusions, both loop searches, the lasso thread).
Names are unchanged for inputs without a clash.

- The default output is identical to the baseline binary
  (`<bench>/rw/trp_rr`) on 44 tests of the suite; it differs on the three
  new tests, as intended; three tests (Clare, frank20, ring5) ran out of
  time in both under the load of the machines.
- The three tests are in `tests/snapshot.jsonl` with their expected output and
  are described in `tests/README.md`.
- One consequence: a name in an order file counts as an input name. If someone
  placed a waiting literal in the ordering by writing `w_p` in an order file,
  that no longer works. I found no test or document that does this.
- Not part of this change: `tests/compare.sh` reports 12 mismatches against
  `tests/snapshot.jsonl` for the baseline binary too. The resolvent counts in
  the snapshot are older than the current working tree.

## What was built

All of it is in `src/temporal_resolution/inductionrule.h` and
`src/prover/search.h`, with the options in `src/getopt/`.

**`--induction-aug[=all|pending|units]`**, default off. After augmentation and
the second saturation, `search()` applies the induction rule to the clause set
as it is then, so the augmentation clauses `D or l or w_l` and
`not w_l or next(l or w_l)` are in its transition relation. The concluded
clauses are added as universal clauses and the set is saturated again, as the
existing rule does. It uses `--induction-budget`.

- `pending`: the candidate pass only (below).
- `units`: the literal targets of the existing rule (bounded search, then
  forward IC3), now over the augmented vocabulary.
- `all`: the candidate pass, then the literal targets, which may use what the
  pass proved; then the candidates that failed are tried once more relative to
  what IC3 proved.

**The candidate pass.** Candidates are

- *pending or done*: `w_l or m` for each eventuality literal `l` and each
  literal `m` that unit propagation over the universal clauses derives from
  `l`, including `l` itself;
- *literals*: the literals that unit propagation derives from the initial and
  universal clauses, and not from the universal clauses alone.

`InductionRule::houdini` then computes the largest inductive subset: it removes
every candidate false in some initial state, then, while a step leads from a
state satisfying all remaining candidates to a state falsifying one, removes
the candidates false in that state. Candidates implied by the universal clauses
alone are left out, and so are proved clauses that the others imply
(`InductionRule::reduce`).

**`--induction-candidates`**, default off: the same pass with the literal
candidates only, before the first saturation, where `--induction` runs. It is a
cheap form of `--induction` without IC3.

**Soundness.** The rule's side conditions are unchanged: the initial and
universal clauses imply I, and I with the universal and step clauses implies I
at the next moment. So I holds at every moment of every model of the current
clause set, whatever the waiting literals do, and adding `always I` removes no
model. The current set is the augmented one plus consequences of it. The
comments in `search.h` and `inductionrule.h` say this for each class.

**Certificate.** Every concluded clause, of either class, goes through
`InductionRule::check`, which tests initiation and consecution again with a
separate solver and records the premise clauses in the clause's information
`induction(<ids>)`. The premises now include augmentation clauses. The check
never rejected anything in any run.

**Two changes I made on the way, both about cost:**

- Taking every literal as a candidate cost a solver call for almost each one
  (10 s on `O2formula900.negated`). The literal candidates are now only the
  unit consequences of the initial clauses.
- The candidate pass is skipped when the clause set has more than 5 million
  literal occurrences. After the first saturation of
  `anzu/genbuf_c/spec_c_13.negated` it has 38 million, and loading them into
  the solvers took 5 to 10 s for one candidate. With the guard the rule takes
  0.17 s there (laptop). The benchmark runs below were made before this guard;
  the suite and fuzz runs of the final build are listed under Testing.

**Not built: re-application after rounds (part c).** The task made it
conditional on gains beyond O2formula from the new clause class. Outside
O2formula the pending-or-done clauses are concluded on few formulas and decide
no result (see below), so I left it out.

## Testing

Builds: release and debug on Linux, both with CaDiCaL.

**Regression suite** (answers against the snapshot, `suite_opts.py`): 47 of 48
answers agree for each of `--induction-aug`, `--induction-aug=pending`,
`--induction --induction-aug`, `--induction-aug --loop-search=frames` (release)
and `--induction-aug`, `--induction-candidates --induction-aug=pending`
(debug). The one difference is `ring5`, which times out under load in every
configuration including the default.

**Fuzzing** against the brute-force oracle (`fuzz_trp.py`), and with a variant
of the generator (`fuzz_latch.py` in my folder) that adds latches set by
eventuality literals and eventualities triggered initially, as in O2formula.
On the plain generator the rule concludes something on 8% of the instances and
a pending-or-done clause on 0.5%; with the variant on 39% and 4.5%.

| Build | Generator | Binary | Trials | Configurations | Disagreements |
|---|---|---|---|---|---|
| first (`--induction-aug`) | plain | release | 3,000 | 10 | 0 |
| first | plain | debug | 3,000 | 10 | 0 |
| first | latches | release | 3,000 | 8 | 0 |
| first | latches | debug | 3,000 | 8 | 0 |
| second (with `--induction-candidates`) | plain and latches | release | 3,000 | 8 | 0 |
| second | plain and latches | debug | 3,000 | 8 | 0 |
| third (IC3 engine made on demand) | latches | release and debug | 2,000 | 10 | 0 |
| final (with the size guard) | plain and latches | release | 2,000 | 10 | 0 |
| final | plain and latches | debug | 2,000 | 10 | 0 |

24,000 trials in all, each run with every configuration of its row; no
wrong answer, no crash, no failed assertion. The configurations cover base,
`--induction-aug` with each value, with and without `--induction` and
`--induction-candidates`, and `--induction-aug` with `--loop-search=frames`,
`--loop-conclusion=dfk`, `--loop-conclusion=pair`, `-s BFS` and `-s RR`.

## O2formula, 600 s

38 files, `--no-lasso`. Cells: CPU seconds / resolvents / loop clauses.
The machines were under heavy load from other runs (8 cores, load 9 to 15), so
times are higher than in the brief (base solves n = 8 in 116 s here).

| n | base | --induction | --induction-aug=pending | --induction-aug | pending + `-s RR` |
|---|---|---|---|---|---|
| 2 | 0.006 s / 89 / 4 | 0.007 s | 0.007 s / 38 / 1 | 0.007 s | 0.007 s |
| 3 | 0.008 s / 444 / 12 | 0.009 s | 0.007 s / 73 / 2 | 0.009 s | not run |
| 4 | 0.018 s / 2064 / 32 | 0.019 s | 0.008 s / 116 / 3 | 0.01 s | not run |
| 5 | 0.086 s / 9712 / 80 | 0.085 s | 0.009 s / 167 / 4 | 0.012 s | 0.008 s |
| 6 | 0.723 s / 47370 / 192 | 0.723 s | 0.009 s / 226 / 5 | 0.013 s | 0.009 s |
| 7 | 4.759 s / 242672 / 448 | 4.554 s | 0.008 s / 293 / 6 | 0.01 s | not run |
| 8 | 115.915 s / 1309688 / 1024 | 111.298 s | 0.012 s / 368 / 7 | 0.016 s | not run |
| 9 | timeout (9 rounds) | timeout | 0.014 s / 451 / 8 | 0.021 s | 0.012 s |
| 10 | timeout (9 rounds) | timeout | 0.015 s / 542 / 9 | 0.022 s | 0.013 s |
| 20 | timeout (8 rounds) | timeout | 0.047 s / 4704 / 19 | 0.06 s | not run |
| 30 | timeout (7 rounds) | timeout | 0.224 s / 19138 / 29 | 0.255 s | 0.136 s |
| 40 | timeout (7 rounds) | timeout | 1.182 s / 48718 / 39 | 1.257 s | 0.348 s |
| 50 | timeout (7 rounds) | timeout | 2.344 s / 98310 / 49 | 3.428 s | not run |
| 60 | timeout (7 rounds) | timeout | 7.584 s / 172780 / 59 | 8.452 s | 1.253 s |
| 70 | timeout (7 rounds) | timeout | 15.702 s / 276994 / 69 | 15.342 s | 2.203 s |
| 80 | timeout (6 rounds) | timeout | 27.972 s / 415818 / 79 | 28.324 s | 3.4 s |
| 90 | timeout (6 rounds) | timeout | 37.399 s / 424950 / 89 | 36.548 s | 4.618 s |
| 100 | timeout (6 rounds) | timeout | 45.317 s / 450952 / 99 | 43.565 s | not run |
| 200 | timeout (5 rounds) | timeout | timeout (175 rounds) | timeout | 129.241 s |
| 300 | timeout (5 rounds) | timeout | timeout (103 rounds) | timeout | timeout |
| 400 | timeout* | not run | not run | not run | not run |
| 500 | timeout (4 rounds) | not run | not run | not run | not run |
| 600 | timeout (4 rounds) | timeout | timeout (46 rounds) | timeout | not run |
| 700 | timeout (4 rounds) | timeout | timeout (32 rounds) | timeout | timeout |
| 800 | timeout (4 rounds) | timeout | timeout (25 rounds) | timeout | timeout |
| 900 | timeout (3 rounds) | timeout | timeout (21 rounds) | timeout | timeout |
| 1000 | timeout (4 rounds) | timeout | timeout (3 rounds) | timeout* | not run |

`*`: the run did not stop at the limit and was killed 60 s later. Base does
this too at n = 400 and 1000: one saturation step there takes longer than a
minute. n = 400 and 500 were not run with the options, because n = 300 already
times out.

- Solved: base 18 of 38, `--induction` 18 of 36 run, `--induction-aug=pending`
  and `--induction-aug` 29 of 36 run. The 11 satisfiable (negated) files are
  solved by all.
- Each loop has one clause (loop clauses = n − 1), against 2^k in base. The
  rule concludes n clauses `w_l or NVV3i`, one per eventuality, in at most
  0.10 s up to n = 100.
- What remains is polynomial but steep, about n^3.7. With the default
  eventuality order, n rounds make n²/2 loop searches; `-s RR` or `-s BFS`
  makes n and is 8 times faster at n = 80. Beyond that, each loop conclusion
  has n literals and its saturation dominates (131 of 153 s at n = 200 with
  `-s RR`). At n = 900 one round takes about 150 s with or without the rule.
  This is a cost of the prover on long clauses, not of the rule.
- On the satisfiable files `--induction-aug=pending` costs 0.4 s in total;
  the IC3 part costs 45 to 47 s in total, before or after augmentation, and
  proves nothing.

## Representative sample, 179 formulas, 60 s

`--no-lasso`, limit on the clock (as in the brief), five arms run one after
the other for each formula.

| Arm | Solved | SAT | UNSAT | Gained / lost against base |
|---|---|---|---|---|
| base | 107 | 85 | 22 | |
| `--induction` | 120 | 89 | 31 | +13 / 0 |
| `--induction-aug=pending` | 124 | 89 | 35 | +17 / 0 |
| `--induction-aug` (all) | 123 | 88 | 35 | +16 / 0 |
| `--induction --induction-aug=pending` | 124 | 88 | 36 | +18 / −1 |
| `--induction-candidates --induction-aug=pending` (run later, see below) | 123 | 88 | 35 | +17 / −1 |

- No wrong answers: no arm disagrees with LS4 (155 formulas have an LS4
  answer) or with another arm.
- Gains of `--induction-aug=pending`: lift 8, rozier/formulas 3, O2formula 5,
  genbuf 1. `--induction` has the same ones except O2formula, plus one more
  rozier formula.
- The one loss of the fifth arm is `anzu/genbuf_c/spec_c_13.negated`: 45 s in
  base, and the two rules together took 11 s more. The size guard described
  above removes 10 s of that.
- The last row was run about an hour later with the final build, on its own, when
  the machines were busier. It differs from `=pending` on three formulas that
  take 45 to 58 s: two genbuf formulas lost to the clock (one of them the
  formula just named, whose first saturation alone took 60 s this time), one
  amba formula gained. It also misses one rozier formula that `--induction`
  solves in 0.6 s (`P0.7N3L100_5.negated`).

**CPU on the 106 formulas all arms solve:**

| Arm | CPU s | Resolvents | Loop clauses | Rounds |
|---|---|---|---|---|
| base | 317.1 | 21,072,282 | 14,957 | 374 |
| `--induction` | 317.7 | 19,247,061 | 12,395 | 350 |
| `--induction-aug=pending` | 284.1 | 19,224,362 | 12,345 | 350 |
| `--induction-aug` | 344.3 | 19,223,414 | 12,325 | 350 |
| `--induction --induction-aug=pending` | 334.9 | 19,196,642 | 12,325 | 350 |
| `--induction-candidates --induction-aug=pending` | 282.2 | 19,197,711 | 12,345 | 350 |

**Median CPU ratio, arm / base, per family** (formulas both solve where one of
the two takes at least 0.1 s; number of formulas in brackets):

| Family | n | `--induction` | `=pending` | all | `--induction` + `=pending` |
|---|---|---|---|---|---|
| alaska/lift | 32 | 0.96 (12) | 0.95 (12) | 1.11 (12) | 1.01 (12) |
| anzu/amba | 18 | 1.00 (8) | 0.82 (7) | 0.88 (7) | 0.78 (7) |
| anzu/genbuf | 18 | 1.12 (8) | 1.21 (8) | 2.27 (9) | 1.33 (7) |
| forobots (FGn, unsatisfiable) | 3 | 0.57 | 0.57 | 0.61 | 0.59 |
| rozier/counter | 4 | 1.11 (3) | 1.04 (3) | 1.17 (3) | 1.16 (3) |
| rozier/formulas | 37 | 1.03 (15) | 1.02 (14) | 1.04 (16) | 1.06 (15) |
| rozier/pattern | 6 | 2.82 (6) | 1.22 (5) | 2.90 (6) | 3.07 (6) |
| schuppan/O2formula | 10 | 3.64 (3) | 1.02 (3) | 3.54 (3) | 3.59 (3) |
| schuppan/phltl | 17 | 1.19 (2) | 1.10 (2) | 1.23 (2) | 1.33 (2) |
| trp/N12y | 4 | 0.89 (3) | 0.81 (3) | 2.91 (4) | 0.89 (3) |
| all families | 179 | 1.04 (64) | 1.01 (61) | 1.14 (66) | 1.07 (62) |

The ratios above 2 are formulas that base solves in well under a second, where
IC3's bounded search costs a second or more. Families not listed have no
formula over 0.1 s.

**What the rule concluded, and what it cost** (`--induction-aug=pending`, 145
formulas reach it; the others end in the first saturation):

| Class | Candidates | Inductive | Concluded | Formulas |
|---|---|---|---|---|
| pending or done | 33,219 | 5,980 | 799 | 13 |
| literals | | | 124 | 62 |
| IC3 literal targets (`all` only) | | | 3 | 1 |

- Rule time: 26.0 s in total over 145 formulas, median 0.014 s; 9.3 s of it is
  the one genbuf formula above. `--induction` took 106 s in total (median
  0.036 s), and the IC3 part of `--induction-aug` 95 s.
- The 13 formulas with pending-or-done conclusions: O2formula 7, forobots 3,
  szymanski 1, rozier/pattern 1, rozier/formulas 1.
  - forobots (`FGn_mf`, `FGn_mh`, `FGn_ra`, unsatisfiable): one clause each,
    with no effect. These formulas get twice as fast (loop clauses 105 to 60,
    75 to 44, 55 to 29), but from the literal invariants: `--induction` alone
    gives the same numbers.
  - `rozier/formulas/n3/P0.5/L70/P0.5N3L70_2` (unsatisfiable): three clauses;
    loop clauses 158 to 98, resolvents −5%, but 8.0 s instead of 4.0 s: the
    loop searches got slower.
  - The other two are satisfiable and unaffected.
- After augmentation the IC3 literal targets added three clauses on one
  formula. A literal over the input propositions is reachable in the augmented
  system exactly when it is before (a waiting literal may always be true), so
  this part repeats `--induction`, later and at the same price.
- The literal candidates of the cheap pass find what `--induction` finds on
  the formulas gained, but after the first saturation: `lift_b_l_9` takes
  0.71 s and 39,104 resolvents with `=pending`, 0.08 s and 641 with
  `--induction`. This is why I added `--induction-candidates`.
- `--induction-candidates` on the sample: 135 clauses on 78 formulas in 2.8 s
  in total (median 0.001 s), against 152 clauses on 74 formulas in 106 s for
  `--induction`. On the 11 formulas that only the rules solve and all three
  variants solve, the CPU totals are 1.3 s for `--induction`, 4.2 s with
  `--induction-candidates` and 15.0 s for `=pending` alone: IC3's clauses are
  somewhat stronger there.

## Hard set

`hard_all.txt` has 898 formulas. With the machines as loaded as they were, the
whole set with four arms would have taken more than six hours, so I ran a
random part and stopped it after a little over an hour: 148 formulas have all four
arms. Here the limit is 60 s of CPU time (`RLIMIT_CPU`, with 180 s on the
clock), so that the load does not decide what is solved. Binary: the second
build.

| Arm | Solved of 148 | SAT | UNSAT | Gained / lost |
|---|---|---|---|---|
| base | 18 | 18 | 0 | |
| `--induction` | 33 | 27 | 6 | +15 / 0 |
| `--induction-aug=pending` | 34 | 24 | 10 | +16 / 0 |
| `--induction-candidates --induction-aug=pending` | 35 | 25 | 10 | +17 / 0 |

| Family | n | base | `--induction` | `=pending` | candidates + `=pending` |
|---|---|---|---|---|---|
| alaska/lift | 41 | 4 | 17 | 16 | 17 |
| anzu/amba | 8 | 0 | 0 | 0 | 0 |
| anzu/genbuf | 15 | 2 | 2 | 2 | 2 |
| rozier/formulas | 75 | 12 | 14 | 12 | 12 |
| schuppan/O2formula | 6 | 0 | 0 | 4 | 4 |
| schuppan/phltl | 3 | 0 | 0 | 0 | 0 |

- No wrong answers (135 of the 148 have an LS4 answer).
- lift: the cheap pass before saturation solves the same 17 as `--induction`.
  On the 30 formulas all three rule arms solve, the last arm and
  `--induction` generate exactly the same number of resolvents (39,626,201)
  in 486 s and 493 s; `=pending` alone needs 583 s.
- rozier/formulas: `--induction` solves two satisfiable formulas the cheap
  passes do not (`P0.95N1L70_1.negated` in 0.09 s, `P0.95N4L50_5.negated` in
  8 s). Its invariants there need IC3's auxiliary clauses; unit propagation
  from the initial clauses does not give the candidates.
- O2formula: the four solved are n = 8, 20, 70, 100; n = 200 and 800 time out.
- Pending-or-done clauses were concluded on the four O2formula files only
  (198 clauses). Literal candidates: 56 clauses on 15 formulas in 0.3 s in
  total before saturation; `--induction`: 78 clauses on 17 formulas in 2.2 s.
- CPU on the 18 formulas base solves too: base 498 s, `--induction` 491 s,
  `=pending` 479 s, last arm 485 s (median ratios 1.00, 0.98, 1.02).
- For comparison, the brief gives base 113 and `--induction` 152 of 898 with
  the limit on the clock (12.6% and 16.9%); here 12.2% and 22.3% with the
  limit on CPU time.

## Disagreements with the proposals

- Both reviews expected all 22 hard O2formula instances within 600 s once the
  "cubic bookkeeping" is looked at. I get 13 (14 with `-s RR`). The remaining
  cost is not bookkeeping in the rule's reach: it is the saturation of
  n-literal loop conclusions and the loop search itself at n of several
  hundred, where base does not finish a round in minutes either.
- Review C expected pending-or-done clauses to matter in acacia and anzu. On
  the sample they are concluded on no acacia or anzu formula.
- Review B's candidate classes C3 to C5 (waiting-relative clauses, binary
  clauses, sub-clauses of loop conclusions) were not built.

## Recommendation

1. **Take the naming fix** whatever else is decided. It is independent of the
   rule and removes two ways to a wrong answer.
2. **Turn `--induction-aug=pending` on by default**, after a run on the full
   benchmark set. It is the part that solves O2formula; it lost no formula in
   the sample or the hard part; its median cost is 0.014 s.
3. **Before the first saturation, the choice is open.**
   `--induction-candidates` solves the same lift formulas as `--induction` and
   costs 2.8 s instead of 106 s over the sample (0.4 s instead of 45 s on the
   satisfiable O2formula files), so it could be a default where `--induction`
   could not. But `--induction` solves three rozier formulas that it misses,
   and is faster on some lift formulas. Running the cheap pass first and IC3
   after it with a small budget should give both; I did not measure that
   combination.
4. **Drop the IC3 part after augmentation** (`units`, and so `all`): it repeats
   `--induction` and found three clauses on one formula.
5. **O2formula beyond n = 100** needs work elsewhere: the eventuality order
   (`-s RR` gives 8 times at n = 80) and the cost of saturating long loop
   conclusions.
6. **Re-application after rounds** is not worth building for the two classes
   here. It may be for candidates taken from loop conclusions (review B's C5),
   which I did not try.

## Limits of this test

- The machines were shared with other experiments (load 9 to 15 on 8 cores),
  so clock limits cut runs short and solved counts are lower than on a quiet
  machine. Arms of one formula ran back to back on the same machine, so the
  comparison between arms is fair; CPU times are less affected than counts.
- The hard set was run on a random part only, for the same reason.
- `--induction-candidates` was added late: it has the hard-set part, the
  sample (run later than the other arms) and fuzzing behind it, but no 600 s
  O2formula run of its own.
- The benchmark runs used the first and second builds. The final build differs
  from them in cost only (the IC3 engine is made on demand; the size guard);
  it has the suite, 4,000 fuzz trials and the last sample arm behind it.
- O2formula n = 400 and 500 were not run with the options.
- The benchmark SNF comes from the legacy clausifier. Review B notes that part
  of `--induction`'s gain is literal invariants for names that the current
  clausifier no longer introduces; the same holds for the literal candidates
  here. The pending-or-done result on O2formula does not depend on that.

## Files

In `<work>/indaug/`:

- `induction_aug.patch`: the change against the working tree, 14 files; apply
  with `patch -p1` in the repository root. It applies cleanly to the tree as it
  was at 19:57 on 21 December.
- `trp/`: the patched tree. It is a copy from 17:05; `src/ltl/reduce.cc` and
  `doc/ltl_input.md` have changed in the repository since, so use the patch,
  not the copy.
- `scripts/ibench.py` (benchmark driver), `scripts/ana.py` (analysis),
  `scripts/fuzz_latch.py`, `scripts/launch.sh`, `scripts/status.sh`.
- `res/`: the CSV files (`o2_*`, `o2rr_0`, `rep_*`, `repc_*`, `hard_*`) and the
  analyses (`rep_analysis.txt`, `hard_analysis.txt`, `o2_table.md`).

On a Linux machine: `<bench>/rw/trp_indaug` (first build, O2formula and sample
runs), `trp_indaug2` (with `--induction-candidates`; hard set), `trp_indaug4`
(final build: suite, fuzzing, sample with `--induction-candidates`).
