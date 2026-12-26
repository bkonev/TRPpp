# E. Counting (k-liveness) and loop search as one method

21 December 2026. Continues D2 of `D_calculus_vs_solvers.md`. Marks: **[proved]** short proof given
here; **[checked]** tested as described; **[measured]**; **[open]**.
Sections 1 to 9 were written before anything was implemented; their measurements use a patched scratch
copy on a Linux machine. Section 10 describes the rule as built, Section 11 its effect on the current defaults.

## 1. In short

- Counting and loop search compute the same object from opposite ends. A k-liveness certificate, cut
  by the value of the counter, *is* a list of loops: a bound "fewer than R rounds" gives a temporal
  resolution refutation with R loops for one derived eventuality. [proved, checked]
- Conversely, each full pass of the loop rule over all eventualities lowers the bound that counting
  has to prove by at least one. [proved, checked]
- So the two can run at the same time on one database. Loops shrink the state space from the
  hopeless end, counting closes in on it from the initial states, and explicit paths, the
  under-approximation, give models or show where the next loop is needed.

## 2. Setting

A is the database after augmentation, V its states, T its steps, Init its initial states. For each
eventuality literal l_j with waiting literal w_j let `r_j = not w_j or l_j`. Every model makes each
r_j true infinitely often, and a path of T from Init that does so gives a model.

A **round** is completed when every r_j has held since the last completed round. Flags d_j remember
the r_j already seen:

    e_j <-> d_j or r_j        q <-> e_1 and ... and e_m
    d_j false initially       next d_j <-> e_j and not q

These are definitions of new symbols. **Round rule**: from the m eventualities conclude
`always(sometime(q))`. Sound: if every r_j holds infinitely often, every round is completed. [proved]

## 3. A counting certificate is a list of loops

Let latches c_1..c_R count rounds. A certificate for "fewer than R rounds" is a clause set I that
holds initially, is preserved by every step, and excludes `c_R` in every state with a successor. Let
I_j be I with c_1..c_j true and the other latches false. Then

1. Init implies I_0;
2. for j < R: I_j, not q and a step imply I_j at the next moment;
3. for j < R: I_j, q and a step imply I_{j+1} at the next moment;
4. no state of I_R has a successor.

**Theorem 1.** From 1 to 4 there is a temporal resolution refutation with R loops for q:
`A_j = I_j and not q`, for j = R-1, ..., 0. [proved]

*Proof.* By 4 step resolution excludes I_R. Now let j < R and suppose I_{j+1} is already excluded. By 3 a
state of I_j with q has no successor left, so step resolution excludes it. By 2 every successor of A_j is in I_j, and since
I_j with q is excluded, it is in A_j. So A_j implies next(not q and A_j): a loop for q. Its
conclusion excludes A_j, hence all of I_j. After j = 0, I_0 is excluded, and 1 gives the empty
clause. QED

**Checked on real certificates.** Conditions 1 to 3 were tested by a separate script with its own
encoding (`layers.py`), on O2formula 10, 100, 300 and 500, phltl_6_5, phltl_7_6, lift_b_l 4, 10, 17
and 18, lift_l_5 and rozier P0.7N1L90_8. All hold. O2formula500 needs **one** loop.

*Correction, 23 December 2026.* The first version took I_R = false, that is, it asked that I excludes
c_R in every state. The rule only checks it in states with a successor, which is enough for models but
not for that version of condition 3. Example: s initially, g always, next(not s), s or next(s), and
sometime(g). The only step leads from s to a state without successor. `I = not c_1 or not s` is a
certificate with R = 1, but the step from s completes a round, so 3 with I_1 = false fails.
Condition 4 repairs this, still with R loops. `check_counting.py --layers` had the same gap and now
checks 1 to 4. (It would have refused such a certificate, but the rule as built does not write one: its
search looks for an invariant that excludes c_R everywhere. On the example it needs R = 2.)

One point about condition 1: it needs the step clauses too, because an initial state without successor
does not count. The induction rule's check works like this, and a proof checker must include the step
clauses too.

**What the proof looks like.** A_j is a CNF; as a disjunction of cubes it can be exponential. Two
ways to write the step:
- a certificate step: the clauses of I and the 2R + 1 propositional checks, with optional LRAT, as
  for the induction rule;
- ordinary loops with one name per clause of I_j (I8 of review B).

The first should be the default. The second shows that nothing outside the calculus is used.

**The derived goal matters.** For the original eventualities a layer must also be split by the flags
already set, which can give 2^m loops. Counting the eventualities in a fixed order avoids this: one
latch per eventuality and round, so mR loops for the original goals. That version was slower.

## 4. Loops lower the bound

**Theorem 2.** Let A be saturated, so that every state has a successor. Suppose the paths of A from Init complete at most K rounds. After i passes, each of
which applies the loop rule exactly (whole region H) for every eventuality in any order and
saturates, the paths of the new database complete at most K - i rounds. [proved]

(The proviso was added on 23 December 2026. Without it the claim holds only if a round may also be
completed in a state without successor. Counting such rounds or not, as Section 3 does, makes no
difference once A is saturated.)

*Proof.* A state that survives the treatment of l_j has a non-empty path, in the state set before that
step, to a state with r_j. Chain these paths backwards through one pass: from a surviving state there
is a path that visits every r_j, so it completes a round whatever the flags were. Hence any path of
the database after i passes can be extended, in the original one, by i more rounds. QED

**Checked** by brute force on 396,057 random systems (2 to 9 states, 1 to 3 goals; `brute.py`), with
no violation. My first version of the claim, for single visits in a fixed order, was refuted by the
same test: there the bound is K - mi + (m - 1).

If the loop search is not exact (frame certificates, budgets), the bound still never rises, but the
"at least one" is lost.

## 5. The sandwich

| Quantity | Over-approximation | Under-approximation | They meet when |
|---|---|---|---|
| states that can take part in a model | V minus the loops concluded so far | states on a verified lasso | a lasso is found, or Init is excluded |
| states reachable after j rounds | layer j of the counting frames | states on explicit paths | layer R is empty |
| rounds possible from Init | proved bound | longest path found | the bound is proved, or a round boundary repeats |

Every item stays valid when another one improves:
- a loop conclusion only removes states and steps, so counting lemmas stay inductive;
- an invariant without counter literals is a universal clause for resolution (as in `--induction`);
- a path stays usable until a loop conclusion excludes one of its states, and then it shows exactly
  which part to recompute.

## 6. The combined procedure

    A := saturated or partly saturated database;  R := 1;  path := an initial state
    repeat
      COUNT  can R rounds be completed from Init in A?      (IC3 on c_R, frames kept)
             no  -> UNSATISFIABLE; certificate, or R more loops by Theorem 1
             yes -> a path with R rounds
      CLOSE  a round boundary repeats on the path, or a bounded query closes it with a full round
             -> SATISFIABLE; check the lasso against the input clauses
      WALK   from the end x of the path, can the next r_j be reached?     (frame search from x)
             yes -> extend the path; R := R + 1
             no  -> a closed set without r_j that contains x
                    -> loop conclusion for l_j; A shrinks; cut the path; same R

**Dichotomy.** Each WALK step either lengthens the under-approximation or shrinks the
over-approximation. The source x is reachable in A, so the loop search works on a state that matters.
This removes the main weakness of the frame search, which has to account for every relevant state,
reachable or not.

**Correctness.** [proved for exact answers of the three queries]
- Unsatisfiable: by loop conclusions and Theorem 1.
- Satisfiable: on the lasso every r_j holds in the cycle. If an eventuality is triggered at t, then
  l_j holds at t or w_j does; w_j stays true until l_j, and `not w_j or l_j` holds later, so l_j is
  reached.
- Termination: every loop conclusion excludes a state, and a path whose round boundaries are all
  different has at most as many rounds as there are states.

The walk part was also run in `brute.py`, with exact reachability: the answer was right on every system.
No saturation is needed for termination, so this also covers formulas whose first saturation never
ends.

**In parallel.** Resolution (saturation, breadth-first loops), COUNT, and WALK with CLOSE each get a
thread and their own solver, and exchange universal clauses only at safe points. Each clause carries
its origin (resolution, loop with certificate, induction), so the refutation can be rebuilt from
whichever thread ends first. Only the lasso and the empty clause are answers.

**What is known already.** WALK is R1 of review A and close to rlive; COUNT is k-liveness. What the
combination adds here is Theorem 1 as the proof translation, Theorem 2, and one shared database. (Added on 26
December 2026, after a search of the literature:) the idea behind Theorem 1 is known. Griggio, Roveri and Tonetta
([2021](https://iris.unitn.it/bitstream/11572/311268/1/Griggio2021_Article_CertifyingProofsForSAT-basedMo.pdf), and
FMCAD 2018) split a certificate for k-liveness into one formula for each value of the counter, and Sindoni, Griggio
and Tonetta ([FroCoS 2025](https://es-static.fbk.eu/people/griggio/papers/frocos25.pdf)) read these in reverse order
as the shoals of rlive, which are loops. Theorem 1 states this for the rule of temporal resolution. We know of no
earlier statement of Theorem 2, but the search was not systematic. See
[TRP_calculus.pdf](../calculus/TRP_calculus.pdf) for the sources of all rules.

## 7. Measurements

88 hard formulas, 60 s per attempt, R = 1, 2, 4, 8, on shared machines; earlier runs had 600 s.
"Flags" is the counter of Section 2, "order" the one with a fixed order.

| family | formulas | proved (either counter) | flags | order | earlier, 600 s: TRP++ / with invariants / LS4 |
|---|---|---|---|---|---|
| O2formula | 22 | 18 (n up to 600) | 18 | 11 | 2 / 2 / 4 (13 with `--induction-aug=pending`) |
| lift | 29 | 19 | 19 | 14 | 6 / 29 / 29 |
| rozier/formulas | 3 | 3 | 2 | 3 | 3 / 3 / 3 |
| phltl | 14 | 2 | 2 | 2 | 1 / 1 / 1 |
| amba, genbuf (satisfiable or unknown) | 20 | 0 | 0 | 0 | LS4 finds models for the 8 amba |

All 42 proofs passed the induction rule's own certificate check; no run crashed. The smallest R that
worked: 1 for 22 formulas, 2 for 18, larger for 2.

- New here: **phltl_7_6** (R = 2, 54 s), which neither TRP++ (with or without invariants) nor LS4
  solves in 600 s, and O2formula up to n = 600.
- Lift is not a gain: `--induction` solves all 29, several of them in hundredths of a second.
- Controls: no false proof on 240 satisfiable formulas. On 88 other unsatisfiable formulas, at 5 s,
  53 of 88 proved; trp/N12 is the weak family (1 of 24).
- The bound is small: 40 of the 42 proofs need R = 1 or 2.
- **The rewriting alone is not enough.** With the counter as ordinary SNF clauses TRP++ finds the
  invariant and then saturates over the counter symbols until the time limit (4 of 4 tries). The rule
  must keep the counter inside the engine and conclude the empty clause itself.

## 8. What to build, and what would refute it

*Since then:* 1 is built (Sections 10 to 13), and 2 to 4 on 26 December 2026, see `J_loop_walk.md`. The test of 2 was passed: the walk
finds models of amba_cl 15 to 18 in less than a second.

1. **Counting rule.** Counter inside the engine of `inductionrule.h`, frames kept from R to R + 1,
   conclusion with a layered certificate, plus an independent checker (`layers.py` is a start). This
   part has evidence.
2. **Walk with frame-search loops**, on a shared database, first as a prototype. Target: amba_cl and
   other satisfiable problems. *Refuted if* it closes none of the 8 amba_cl formulas that LS4 solves.
3. **Exchange.** *Refuted if*, on formulas where COUNT stops at the limit, adding the loop
   conclusions found by then neither lowers the R that succeeds nor cuts its time by a third. For
   phltl the breadth-first search cannot supply them (no loop is finished on phltl_7_6 in 600 s), so
   this depends on step 2.
4. **A stronger engine.** Ours has no lifting of predecessor states and restarts its frames for each
   target. trp/N12, which nuXmv solved completely in 2015, is the test for whether that is the limit.

## 9. Other screening results

- **LS4 without its preprocessing** (126 hard formulas, 30 s): loses amba_cl 15 and 16, gains
  phltl_6_5. Its lead is mostly not preprocessing, against the suspicion in D1.
- **Variable elimination (D1)**, share of propositions a no-growth elimination would remove
  (660 files): 30 to 70% in most families, but mostly translator names. Other propositions: 0 to 5%
  in lift, amba, genbuf, forobots, rozier/formulas, phltl, N5x and N12x; 17 to 22% in szymanski,
  rozier/pattern, O2formula, N5y and N12y. Low priority by D's own 5% criterion for the hard families.
- **Latches (D3)**: common enough not to rule it out (30 of 53 lift, 27 of 40 genbuf, 25 of 40 amba
  files have two or more). Not yet matched against slow formulas.

## 10. The counting rule in TRP++

Built apart from the main line and merged on 22 December 2026. The new code is in `src/temporal_resolution/countingrule.h` and
`tools/check_counting.py`. The other changes are small: options, one call in `Prover::search`, and
one `friend` line in `inductionrule.h`.

**Options.**
- `--counting[=thread|early|late|both|off]`. `thread` is on by default since 22 December 2026 in a
  build with CaDiCaL (Section 13). The results of this section are for `both`:
  - `thread` does what `early` does, but next to the search, in a thread of its own (Section 12).
  - `early` applies the rule before the first saturation, with waiting literals of its own:
    `D or l or w_l` and `not w_l or next(l or w_l)` for each eventuality clause.
  - `late` applies it after augmentation and its saturation (after `--induction-aug` if that is
    given), with augmentation's waiting literals.
  - `both` runs `late` only if `early` fails.
- `--counting-budget` (seconds per application, default 10; no limit for `thread` unless given). The
  final check may take as long again.
- `--counting-max-rounds` (default 8; since 26 December 2026 1000). The bounds tried are R = 1, 2, 4, ... up to this (since
  26 December 2026 R = 1, 2, 3, ..., as nothing learned for R is lost for R + 1).
- `--counting-certificate=FILE`: write the certificate of a successful application.

**What the rule does.**
- It takes the goals r_j = `not w_j or l_j` and adds the flags, the round signal q and R latches as
  clauses inside the IC3 engine of the induction rule. These symbols never enter the clause set.
- Before IC3, it runs the induction rule's cheap pass over the database with the counter. Houdini
  keeps the largest inductive subset of the literal candidates, and those clauses go to IC3 as
  invariants. They become part of the certificate, so the final check covers them. The prototype
  had this pass because it went through the induction rule's own application. Without it, IC3 did
  not get past one round on lift in 60 s (about a million solver calls). With it, lift_b_l_10 is
  proved in 0.07 s, with 72 Houdini invariants.
- If IC3 proves c_R unreachable, the induction rule's check runs again on the database with the
  counter. It checks initiation and consecution and names the premises.
- A separate solver call checks exclusion: no state with a successor satisfies the invariant and
  c_R. This call names its own premises. Like initiation, it only concerns states with a successor.
  When the clause set leaves no state with a successor, the invariant is empty and exclusion alone
  refutes it. Fuzzing found this case.
- Then the empty clause is pushed with the information
  `counting(rounds R, eventualities m, certificate k clauses; premises ids)`, and saturation ends
  the search.

**Why `early` exists.** In the first benchmark round, with only `late`, the rule proved none of the
lift formulas and only 1 of 14 phltl, although the prototype had proved 19 and 2. On these formulas
the first saturation does not finish, so `late` is never reached. The prototype had applied the
counter to the input.

**Why it is sound here.** After augmentation the waiting literals are those of augmentation, which
is the same for every `--loop-conclusion`; before it they are the rule's own, with the same
definitions. In the canonical expansion of a model, w_j holds only while l_j is still
to come, so r_j holds infinitely often. The expansion satisfies the database, so with the counter it
is a path from an initial state that completes infinitely many rounds and makes c_R true. The
invariant forbids this.

**The certificate** lists, one item per line: the bound, the goals (l_j, w_j), for `early` the
eventuality clauses that define the waiting literals, the premise clauses with their ids, the counter
clauses, the invariant and the target latch.

`tools/check_counting.py [--layers] FILE` checks it with its own encoding and an external solver:
- the counter is exactly the definition for these goals and R, including, for `early`, the
  waiting literals' definitions from the eventuality clauses (the checker rebuilds it rather than
  trusting the file);
- the counter symbols are new;
- initiation, consecution and exclusion hold;
- with `--layers`, the conditions of Theorem 1 hold, i.e. the R loops of the translation.

The checker does not check that the premises follow from the input, since they come from TRP++'s
resolution steps, nor that each goal belongs to an eventuality. This is the same position as the
induction rule's certificates.

**Checks so far.**
- Laptop build (clang) and Linux build (GCC 11.5), with no warnings.
- The checker accepts the certificates written on small suite problems, with the layer conditions.
- It rejects certificates with a wrong bound, a dropped premise, a weakened counter clause, or an
  invariant cut down to `not c_R`.
- A certificate reduced greedily to a minimal one (7 of 21 clauses) passes, and loses as soon as
  any of the 7 is removed.

**Results on a Linux machine (22 December 2026).** Three rounds: (1) `late` only; (2) `early`, `late`
and `both`, with the exclusion fix; (3) as (2), with the Houdini pass. The numbers below are round 3.
Options: `--no-lasso --profile --counting` (that is, `both`), with every written certificate checked
by `check_counting.py --layers`.

- Default options (`tests/compare.sh`, without `--counting`): 0 mismatches, 0 different answers.
- Suite with `--counting`: the same answers as without it. The rule proved 17 problems (bounds 1 to
  8), and all 17 certificates pass.
- Fuzzing (random small SNF, `early`, `late` and `both` mixed, 2 x 1500 s): 39,100 problems, 0
  different answers, 13,692 proofs by the rule, all 13,692 certificates pass.
- The 88 hard formulas (60 s per application, 180 s limit):

  | family | prototype (60 s) | round 1 | round 2 | round 3 |
  |---|---|---|---|---|
  | O2formula (22) | 18 | 20 | 22 | 22 |
  | lift (29) | 19 | 0 | 1 | **29** |
  | rozier (3) | 3 | 1 | 3 | 3 |
  | phltl (14) | 2 | 1 | 2 | 2 |
  | amba (8), genbuf (12) | 0 | 0 | 0 | 0 |
  | total | 42 | 22 | 28 | **56** |

  Round 3 proves everything the prototype proved, plus lift_l_9 to lift_l_18 and O2formula700 to
  1000. All 56 are proved by `early`. Lift takes at most 0.3 s with 2 rounds, O2formula at most
  60 s with 1 round, and phltl_6_5 and phltl_7_6 about 1 s and 21 s. All 56 certificates pass,
  including the layer conditions, so each one is also a list of loops (Theorem 1). There are no
  wrong answers.
- Unsatisfiable controls (88; 10 s per application, 40 s limit): all answers correct, and 64 are
  proved by the rule. O1formula and N12y are never proved by it.
- Satisfiable controls (240; 5 s per application, 20 s limit): no false proofs. The cost is
  real, though. With the rule, 187 are solved against 188 without it (lift_5 is lost). On the 187
  solved by both, the total time goes from 115 s to 934 s, and 849 s of that is the rule. On a
  satisfiable input the rule cannot succeed, and it uses its budget up to twice (`early`, then
  `late`).

**What this means.**
- As a rule that keeps proofs, counting works: 56 of the 88 formulas that TRP++ did not solve
  before, each with a checked certificate that is also a temporal resolution refutation.
- It costs too much to be on by default in its present form. The obvious fix is the one in
  section 6: run counting beside saturation, in its own thread like the lasso search, rather than
  in front of it. Then a satisfiable input loses one core, not the budget.
- amba and genbuf remain out of reach for counting, and for everything else tried here.


## 11. With the defaults of 22 December 2026

Section 10 compares with the defaults of 21 December. This is the rule merged with the new defaults
(RR, `--relevant-loops=candidates`, `--induction-candidates`, `--induction-aug=pending`, and the lasso
thread, which also ran in these measurements). Five Linux machines, 3 runs per machine.

| | Defaults | With `--counting=early` |
|---|---|---|
| The 88 hard formulas, 60 s (budget 10 s) | 45 | 52 |
| Full set, 4,267 formulas, 10 s (budget 2 s) | 4,220 | 4,223 |
| Wall time on the 3,879 satisfiable ones both solve | 98 s | 146 s |
| Wall time on the 341 unsatisfiable ones both solve | 45 s | 364 s |

- Gained in the 88: O2formula 200 to 600, phltl_6_5 and rozier P0.7N3L100_5.negated; none lost. The
  29 lift formulas are now solved without counting, by the induction candidates.
- With the lasso thread the cost on satisfiable formulas is much smaller than in Section 10. Most of
  the cost is now on unsatisfiable formulas that resolution solves quickly, which a counting thread
  next to resolution would avoid too.
- No wrong answer. Fuzzing: 2,485 problems, no answer changed, and all 1,128 unsatisfiable ones gave a
  certificate that `check_counting.py --layers` accepts.

## 12. Counting in a thread of its own

`--counting=thread` (also `--counting` without a value) is `early` next to the search instead of
before it. The first of resolution, the lasso search and counting to finish answers.

**How it works.**
- `CountingThread` (in `countingrule.h`) copies the clause set, the eventualities and the names of the
  propositions before the thread starts. (For the results below, after `--induction-candidates` had
  added its invariants; before it since Section 13.) The thread reads nothing of the prover. The input is unsatisfiable if the copy is, whatever the search
  has done meanwhile, so it needs no synchronisation.
- It has no time limit unless `--counting-budget` is given. It gives up after `--counting-max-rounds`,
  or when the process uses 1 GB (or half of `ulimit -v`), as the lasso search does.
- It claims the answer before it writes the certificate, so that the file is never cut off. There is a
  certificate only if counting is the one to answer.
- It is off with `-r`, which has to print the saturated clause set.

**Results** (Linux machines, defaults of 22 December with and without the thread, lasso thread on, 2 formulas
at a time on 8 cores, 2 GB). No answer differs from LS4's.

| | Defaults | With `early` | With `thread` |
|---|---|---|---|
| The 88 hard formulas, 60 s: unsatisfiable solved | 45 | 51 | 55 |
| (satisfiable solved) | 2 | 2 | 2 |
| Wall time on the 45 both solve | 127 s | 16 s | 7 s |

| Full set, 4,267 formulas, 10 s | Defaults | With `thread` |
|---|---|---|
| Solved | 4,221 | 4,227 |
| Wall time on the 3,879 satisfiable ones | 69 s | 75 s |
| Wall time on the 341 unsatisfiable ones both solve | 37 s | 26 s |
| CPU time, all formulas | 1,084 s | 1,455 s |

| Full set, all threads on one core, 10 s | Defaults | With `thread` |
|---|---|---|
| Solved | 4,220 | 4,224 |
| Wall time on the 3,878 satisfiable ones both solve | 143 s | 195 s |
| Wall time on the 341 unsatisfiable ones both solve | 65 s | 55 s |

- Gained in the 88: O2formula 200 to 900, phltl_7_6 and rozier P0.7N4L100_9; none lost.
- Lost in the full set: rozier P0.95N1L90_6, which takes about 9.7 s of the 10 s without the thread. (On
  an idle machine: 8.1 s without, 8.3 to 8.5 s with it.) On one core: lift_b_f_l_17 (7.3 s without).
- The full set was run twice with the two arms in opposite orders, since the second run of a formula
  finds the file cached. The table has the run with the thread first, which is the less favourable.
- What the thread costs is CPU time, mostly on formulas that nothing solves within the limit.
- The 88 and the first run of the full set are from the build before the correction below.

**Stopping CaDiCaL.** CaDiCaL 3 returns -1, not 0, when it is stopped in the "lucky" phases at the
start of a call. The IC3 engine took this for "unsatisfiable", and the final check for "failed". With
the thread, which is stopped whenever resolution answers first, this showed as a false warning that the
final check had failed. The induction rule could meet it too, when its budget ran out. No answer
was ever at risk, since nothing is concluded without the final check, but a run of the rule could be
lost. All calls now go through `solveWith` in `inductionrule.h`.

**Checks.** ThreadSanitizer (macOS; CaDiCaL itself was not instrumented) finds no data race. Fuzzing with
the correction: 13,653 problems, each with three option sets; no answer differs, and all 2,773
certificates are accepted by `check_counting.py --layers`.

## 13. On by default, and certificates that rest on the input

**The gap.** The rule used to copy the clause set after the induction rule had added its invariants, so
a certificate could have premises that are not clauses of the input: 4 of 36 for lift_b_l_10, 2 of 29
for lift_l_9, 1 of 88 for phltl_6_5. They are consequences of the input, but the certificate did not show
why. Now `thread` and `early` copy the input before any other rule adds to it. Houdini finds the
invariants that counting needs again, and they are then part of the certificate's own invariant.
`late` works on the augmented clause set, so its certificates still rest on derived clauses.

**The check.** `check_counting.py --input FILE` also tests that every premise and every eventuality
clause is a clause of the problem. A certificate that passes refutes the input on its own, and with
`--layers` it is a temporal resolution refutation with R loops. For an LTL formula, FILE is the output of
`ltl2snf`, so the translation itself is not covered. `tests/counting_invariant.in` is a small problem
where the earlier version fails this check.

**Results** (Linux machines, as in Section 12; the thread first, on files not yet cached). No answer differs from
LS4's.

| Full set, 4,267 formulas, 10 s | `--counting=off` | Default |
|---|---|---|
| Solved | 4,221 | 4,226 |
| Wall time on the 3,879 satisfiable ones | 73 s | 81 s |
| Wall time on the 341 unsatisfiable ones both solve | 36 s | 25 s |
| CPU time, all formulas | 1,086 s | 1,457 s |

- The previous version, run at the same time, solves the same 4,226 formulas.
- The 88 hard formulas, 60 s: 55 unsatisfiable ones solved, against 56 by the previous version. The
  difference is O2formula1000, close to the limit with two formulas running at a time; alone, both
  versions take 39.6 s.
- Fuzzing: 2,240 problems with four option sets each. No answer differs, and all 2,036 certificates pass
  with `--layers --input`.

**What is still missing for proofs.** Whichever thread finishes first answers, so the same formula may
be refuted by counting once and by resolution the next time (`--counting=off` gives resolution only).
Resolution does not write a complete proof yet: parents of clauses are deleted, and a loop conclusion
does not record its loop.

## 14. Files

Scripts and results: `<bench>/rw/trp_klive` on a Linux machine (`kl.py` rewriting, `run.py` driver,
`layers.py` certificate check, `u88_*.csv`, `cu.csv`, `cs.csv`, `ls4.csv`, `static.csv`).
