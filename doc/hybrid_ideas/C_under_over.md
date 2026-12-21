# C. Under- and over-approximations computed together

Review for direction C of the brief: compute both bounds at once and
work on the gap between them. I read the code and Section 6 of
`doc/pdr/TRP_PDR_hybrid_proofs.tex` ("the note"). The repository is untouched.
Two ideas were cheap enough to try on the laptop in a scratch copy; those
results are marked **measured**. Everything else is argued, not measured.

## 0. Short version

1. **Temporal resolution already computes one side of a two-sided problem.** The
   states of the database, `W_A`, shrink towards the set of states that have a
   fair infinite path (Section 1). Nothing in TRP++ stores the other side, the
   states already known to have one. A lasso is such knowledge, and it never
   expires (Lemma F below).
2. **Loop search works on far more than the gap.** Only states that wait for `l`
   and do not satisfy it matter (the note's relevance theorem), but the
   breadth-first search computes the whole region every time, including the
   part concluded in earlier rounds. **Measured** on O2formula7: 72% of all
   loop candidates are irrelevant, and 21 of 28 loop searches find a loop that
   gives nothing new. A 60-line filter makes those 21 searches stop after one
   iteration and halves loop-search time, with identical main saturation
   (idea C1).
3. **The induction rule runs before augmentation, so it cannot see the waiting
   literals.** Invariants that link `w_l` to the state ("still waiting, or the
   goal's effect is in place") are exactly what backward reasoning lacks.
   **Measured**: with the `n` two-literal invariants `w_i or NVV3i`, added by
   hand in an equivalent input form, every loop of O2formula is a single
   clause, and the family goes from exponential to polynomial: O2formula7
   242,672 resolvents to 348; `n = 200` in 9.6 s, where today `n = 8` takes
   35 s and TRP++ solves 2 of the 22 O2formula instances of the 600 s set
   (idea C2).
4. Breadth-first levels are exact frames. The two loop searches can share one
   structure, and each can be used where it is strong: resolution computes a
   whole level, SAT handles single states (idea C3).

Ranked shortlist (details and reasons in Section 7): **C2, C1, C6a, C4, C5
(diagnostic first)**.

## 1. The map: what bounds what, and what survives a change of the database

Notation is the note's: `W`, `T`, `Post`, `H = H_l(A)`, `Z_k` (breadth-first
iterates, `Z_0 = W`, `Z_{k+1} = f(Z_k)`), `B_k = W \ Z_k` (states with a path of
length 1..k to `l`), `Rel = Rel_l(A)` (states of `W` with `w_l` and not `l`),
certificates, frames with `Ex_i ⊆ Z_i`. "A grows to A'" means every clause of
`A` is subsumed in `A'` (so `W' ⊆ W`, `T' ⊆ T`), which holds along a run.

Two more sets, for the whole problem rather than one eventuality:

- `Live(A)`: the states of `W_A` from which some infinite path of `T_A` is
  *fair*, that is, satisfies `not w_l or l` infinitely often for every goal `l`.
  No initial condition.
- `Reach(A)`: the states reachable from `Init_A and V_A` by `T_A`.

The problem is satisfiable iff `Reach(A) ∩ Live(A)` is not empty, for any
database `A` of the run (after augmentation). At the end of a satisfiable run
`W_A = Live(A)`: the model-existence theorem builds a fair path from *every*
state of `W`. So the main loop is a computation of `Live` from above, and each
loop search removes `Rel_l ∩ H_l`, a set disjoint from `Live`.

**Lemma F (fair paths are never lost).** Let `A'` come from `A` by step
resolution, subsumption, FSR and single or pair loop conclusions. Then every
infinite fair path of `T_A` is a path of `T_A'`; hence `Live(A') = Live(A)`.
If `A'` also takes in clauses `I` of the induction rule, `Live(A') = Live(A) ∩ I`.

*Proof.* A resolvent is entailed over two slices; a universal resolvent with
empty next part holds at every state that has a successor, and every state of
an infinite path has one. For the single conclusion `not w or l or not a` of a
certificate `a`: suppose a state `u_i` of the path satisfies `w`, `not l` and
`a`. By fairness there is a first `j > i` with `not w or l` at `u_j`. Up to
`j - 1` the path has `w and not l`, so `aug S` on the last edge gives `l or w`
at `u_j`, hence `l`. So `u_i` has a positive path to `l` inside `(W, T)`,
contradicting `u_i ∈ a ∩ W ⊆ H`. The pair conclusions follow from the single
one (Lemma pair). For the induction rule, `I` is inductive for `T_A`, so a fair
path that starts in `I` stays in `I`, and one that starts outside is not in
`W_A'` at all. ∎

This is slightly stronger than the note's canonical-expansion invariant (it
covers every fair path, not only expansions of models, and needs no initial
state), and it is what makes a lower bound storable.

| Object | Kind of bound | Where it comes from | After the database grows |
|---|---|---|---|
| `V_A` (universal clauses) | upper bound on `Live`, and on `Reach` once induction clauses are in | saturation, loop conclusions, induction | valid for ever |
| Certificate cube, top frame | lower bound on `H_l` | BFS loop, frame fixpoint | valid for ever (`H(A) ∩ W' ⊆ H(A')`) |
| Frame cubes with (Inv) | lower bound on `Z_i` (so upper bound on `B_i`) | SAT cores; **also every BFS level** (C3) | valid for ever (Lemma frameops(3)), but a BFS level stops being *exact* |
| BFS iterate `Z_k` | upper bound on `H_l` | loop-mode saturation | **only for the database it was computed on**: `Z_k(A) ∩ W' ⊆ Z_k(A')`, the wrong direction |
| "x reaches l" (`myGood`) | lower bound on `B` | SAT path + lifting | only for that database; can be re-validated edge by edge (C3f) |
| "x is live" (new, C5) | lower bound on `Live` | fair cycle, then backward lifting | **valid for ever** (Lemma F) |
| Inductive clauses `I` | upper bound on `Reach` | induction rule | valid for ever |
| Path from an initial state | lower bound on `Reach` | BMC, IC3 counterexample | only for that database; one evaluation per new clause re-validates it |
| No lasso up to length `k` | fact about the input | lasso thread | valid for ever, but nothing uses it |
| "quiet for l" | `Rel ∩ H = ∅` | BFS or frame search | only for that database, unless `Rel_l ⊆` known-live states (then for ever) |

The row that is easy to get wrong: an old BFS iterate is *not* an
over-approximation of the new loop. A state that reached `l` through a state
removed since then may now be in `H`. Old iterates remain valid only in the
other direction, as frames.

The split of labour that follows from the table: `f(Z)` is a universal
pre-image ("all successors are in..."). Resolution eliminates the next-state
variables and computes it for all states at once; a SAT solver can only answer
it for one state at a time (a core), and is good at the existential side
(a successor, a path, a cycle). The ideas below let each side tighten the bound
it is good at and let the other side skip what is already decided.

## 2. Where an approximation is computed and thrown away

1. **BFS iterates.** `LoopList` (`loopsearch.h`) holds `L_k` only for one
   iteration and the object dies with the search. The levels `L_1..L_K` are
   valid frames for every later database (C3a), and the final loop is valid at
   *every* level of every later search.
2. **The irrelevant part of every loop.** The region `H_l(A)` minus the waiting
   states stays in `H_l` for ever, so each later search for `l` derives it
   again, concludes it again, and forward subsumption deletes the conclusions.
   Likewise a second eventuality clause with the same literal repeats the whole
   search in the same round. Measured share: Section 3, C1.
3. **"No loop" and "nothing new" leave nothing behind.** The next round starts
   from `L_0`, and nothing records why each waiting state was fine.
4. **Frame search, `myGood`.** Cleared at every call of `goal` (it has to be, for
   "reaches `l`"). The states that reach are enumerated again in every round;
   this is the one-by-one cost. `myGoalsBFS` then moves the goal to BFS for good,
   and neither search sees the other's results: BFS ignores the frames and the
   top-frame certificates, the frame search ignores BFS levels.
5. **Induction rule** (`inductionrule.h`). (a) It runs once, before the first
   saturation and *before augmentation*, so over `AP` only. (b) Targets are
   single literals that no bounded path makes true; nothing asks about cubes.
   (c) The IC3 frames of a target and all paths found (the bounded search and
   the counterexample paths) are dropped. (d) It is never applied again,
   although every loop conclusion shrinks `T` and can make new clauses
   inductive.
6. **Lasso thread** (`lassosearch.h`, started in `main.cc` from the input
   clauses). It never sees a derived clause, and its failures say nothing to
   the prover: not which eventualities stood in the way, not the states of
   near-models.
7. **The saturated set as an upper bound.** `W_A` is used only through loop
   search. The only exits are the empty clause and a quiet round; "an initial
   state reaches a known fair cycle" is not an exit.
8. **Left-hand-side check.** It uses `V_A` only through one-clause subsumption
   (`universalSubsumesStepNow`): a left-hand side that `V_A` contradicts by two
   clauses together is kept, and so is one that only waiting states could
   satisfy.
9. **The reachability diagnostic** classified each source (reachable, proved
   unreachable, unknown) and the result went into invariants only. The
   reachable sources, the ones a refutation actually needs, are not preferred
   by anything. (I did not see the diagnostic's numbers, only its conclusion
   in the brief.)

## 3. Ideas

Each idea: what; soundness, completeness, termination; proofs; gain; cost and
risk; test; effort.

### C1. Relevant loop search: BFS on the gap (**measured**, prototype exists)

**What.** Keep, at every iteration, only the part of the iterate that contains
a waiting state. Three levels, each including the previous one:

- **L1, candidate filter.** After each loop-mode saturation, drop every loop
  candidate `C` whose single conclusion `not w_l or l or C` is a tautology or is
  subsumed by a universal clause of the main clause set. If none is left,
  answer "no loop" at once. Hypotheses for the next iteration and the
  termination test use the filtered list.
- **L2, relevant left-hand-side check.** In `contradictsLeftHandSide`, probe the
  index with `now(c) ∪ {not w_l, l}` instead of `now(c)`, and drop the literals
  `not w_l` and `l` from left-hand sides (they are false at every waiting
  state). This prunes *inside* the saturation: any clause whose left-hand side
  contains an old loop clause `C` is deleted as soon as it appears, because
  `not w_l or l or C` is a universal clause of the database.
- **L3, semantic test.** With a one-slice SAT solver holding `V_A`: `C` is
  irrelevant iff `V_A and w_l and not l and not C` is unsatisfiable. Catches
  what needs two or more universal clauses (and all induction clauses).

**Why it is correct.** Let `Y_k = Rel ∩ Z_k`. For `u ∈ Rel`, `aug S` gives
`Post(u) ⊆ l ∪ Rel`, so `Y_{k+1} = Rel ∩ f(Y_k)`: the relevant part of the next
iterate depends only on the relevant part of this one. Let `Z'_k` be the
filtered iterates.

- Every derived candidate is sound for all states, so `Z'_{k+1} ⊆ f(Z'_k)`. A
  dropped cube contains no state of `Rel` (its single conclusion holds on `W`),
  and at a state of `Rel` the restricted clause set is unchanged by L2 (the
  deleted clauses are inactive there, the dropped literals false; this is the
  proof of Lemma lhs with `Rel` in place of `W`). So `Z'_k ∩ Rel = Y_k`.
- *Empty list:* `Y_{k+1} = ∅`, so `Rel ∩ H = ∅`, which is Sat-Loop for `l`
  (relevance theorem, part 1). "No loop" is the right answer for the SAT
  argument.
- *Syntactic stop:* `Z'_k ⊆ Z'_{k+1} ⊆ f(Z'_k)`, so `Z'_k` is a post-fixpoint,
  `Z'_{k+1} ⊆ H`, and every returned cube is a certificate in the note's
  sense. It covers `Rel ∩ H` because `Y` has reached its fixpoint.
- *Termination:* `Y_k` decreases strictly until it is stable, so at most
  `|Rel| + 1` iterations with the note's semantic test F1 restricted to `Rel`
  (stop when `Y_{k+1} = Y_k`).
- *Progress and the quiet round:* a returned candidate is not subsumed by an
  active clause, so its conclusion enters the active set. Hence with C1 a
  successful search always gives something new, and in a quiet round every
  search answered "no loop"; the SAT proof is then the relevance theorem
  directly.
- Valid within one search at a fixed database. Nothing is carried across
  rounds, so growth of the database needs no argument.
- Restriction: single conclusion (the default) or `both`. For `pair` alone the
  sources are different (Remark pairsources).

**Proofs.** The loop concluded is `a and w_l and not l` for the returned cubes
`a`: an ordinary Dixon loop (it is closed under successors by the relevance
theorem, part 3), with the ordinary conclusion. The SAT call of L3 only decides
what *not* to conclude, so it never appears in a refutation.

**Measured** (scratch copy; `TRP_RELEVANT=2` is L1, `=1` only counts):

| Problem | loop searches / with a loop | BFS iterations | loop clauses | loop-search resolvents | loop-search time |
|---|---|---|---|---|---|
| O2formula7, base | 28 / 28 | 56 | 448 | 104,006 | 0.95 s |
| O2formula7, L1 | 28 / 7 | 35 | 127 | 58,638 | 0.49 s |
| very_tough, DFS, base | 511 / 383 | 892 | 1,792 | 15,681 | 0.035 s |
| very_tough, DFS, L1 | 511 / 256 | 765 | 381 | 6,400 | 0.021 s |
| very_tough, RR, base | 73 / 65 | 129 | 7,177 | (1.34 M total) | 2.54 s |
| very_tough, RR, L1 | 73 / 44 | 108 | 3,094 | (1.07 M total) | 1.50 s |

On O2formula7, 642 of 896 candidates (72%) are irrelevant, and the main
saturation is unchanged to the resolvent (138,666 in both runs). On the 44
small problems of `tests/` that both arms solve in 3 s: same answers
everywhere, loop-search resolvents 72,774 to 59,197. These are small inputs;
the ATVA set was not available here.

**Gain expected.** Problems with many rounds and many eventualities, where most
searches repeat known loops: anzu (amba, genbuf), alaska/lift, acacia,
O2formula. L2 should give more than L1, because it also stops the derivations
that lead into old loops; L1 only saves the later iterations. Little on
problems with one eventuality and one round.

**Cost and risk.** L1 costs one index probe per candidate. L2 changes a hot
path (the index walk needs a merged literal sequence); `F` is shared by all
eventualities, so the test is applied to new clauses only (dead-for-`l` is
closed upwards, as in Lemma lhs). Risk: the returned cubes can differ
syntactically from today's, which changes the later search; no soundness risk.

**Test.** Apply
`<work>/c_uo/relevance_filter.patch`
(two files; environment variable, so one binary gives both arms). Run mode 1
first on the representative sample: it changes nothing and prints the share of
irrelevant candidates and of searches that would stop early, per family. Then
mode 0 against mode 2 on the hard set (898, 60 s, `--no-lasso`) and the full
set at 10 s: answers must agree; compare solved, `loop-search-seconds`,
`loop-iterations`. Then implement L2 and repeat. Go on if two families gain
20% or more in loop-search time with no family losing 10%.

**Effort.** L1 small (done as a prototype), L2 small to medium, L3 small once
a one-slice solver exists.

### C2. The induction rule over AP+: obligation invariants (**measured by hand**)

**What.** Four changes to the existing rule, in order of value:

- **(a) Apply it after augmentation**, so that `w_l`, `aug U` and `aug S` are
  in its transition relation. (It is enough to give its engine the
  augmentation clauses; the first saturation need not move.)
- **(b) Cube targets, not only literals.** `Engine::prove` already blocks cubes;
  only its entry takes a literal. Two sources of targets:
  - *fulfilment targets*: for each goal `l` and each literal `m` that unit
    propagation over `V` derives from `l` (and `l` itself), the cube
    `{not w_l, not m}`. If it is unreachable, `w_l or m` is an invariant:
    "the obligation is pending, or what the goal brings is in place";
  - *loop-derived targets*: when a loop list contains `R or x` and `R or y`,
    try the cube `{x, y}`. If it is unreachable, the invariant
    `not x or not y` resolves the two loop conclusions into `R`, and the next
    search finds the merged cube directly.
- **(c) A cheap variant without IC3** (Houdini): candidates are two-literal
  clauses with one `w_l`, filtered by the states of the bounded paths the rule
  already computes (a pair seen false together is no candidate); then drop
  candidates until the rest is inductive. One solver, a few passes.
- **(d) Apply it again** every few rounds, or on demand by (b): loop
  conclusions shrink `T`, so more becomes inductive. This is the classical
  forward/backward alternation, each bound computed relative to the other.

**Why loops shrink.** In O2formula the first loop says that the modes of all
other eventualities are on (`NVV6 and NVV9 and ...`). In the loop for the k-th
eventuality, "on" is weakened, for each of the `k-1` eventualities treated
before, to `NVV3i or w_i`: its mode is on, or it is still pending. As a Dixon
loop (a list of cubes) that is `2^(k-1)` clauses. Backward reasoning cannot know that
`not NVV3 and not w_1` never occurs, because that is a fact about the initial
state: `NVV1` holds at time 0, so `NVV2 or w_1` does, `NVV2` implies `NVV3`,
`NVV3` is kept, and `w_1` is kept until `NVV2`. The clause `w_1 or NVV3` is
1-inductive over AP+ and not even expressible before augmentation. Today's
`--induction` finds nothing here (0 candidates on O2formula7).

**Measured.** I added, for each eventuality `always(not NVV(3i-2) or sometime
NVV(3i-1))`, the clause `always(NVV3i or sometime NVV(3i-1))`. It is a
consequence of the input, and its augmentation clause is exactly the invariant
`NVV3i or w_i` (stock binary, `--no-lasso`; my generator reproduces the
benchmark: same 242,672 resolvents for `n = 7`):

| n | base: resolvents, loop clauses, time | with invariants: resolvents, loop clauses, time |
|---|---|---|
| 5 | 9,712 / 80 / 0.02 s | 196 / 4 / 0.00 s |
| 6 | 47,370 / 192 / 0.17 s | 267 / 5 / 0.00 s |
| 7 | 242,672 / 448 / 1.6 s | 348 / 6 / 0.00 s |
| 8 | not run here (35 s per the brief) | 439 / 7 / 0.00 s |
| 20 | not run here | 2,311 / 19 / 0.01 s |
| 50 | not run here | 13,291 / 49 / 0.12 s |
| 100 | not run here | 51,591 / 99 / 1.1 s |
| 200 | not run here | 203,191 / 199 / 9.6 s |

Base runs beyond `n = 7` were not made here; the brief reports 2 of the 22
O2formula instances solved at 600 s. With the invariants every loop has one
clause. The remaining growth is about cubic in `n` and is
bookkeeping (40,000 one-iteration searches in DFS order, 399 with RR; each
round re-copies the loop-search clause set). On `very_tough.in` the one
invariant `a1 or w_a1` halves the BFS/RR-order time (3.5 s to 1.8 s) and does
not remove the order effect.

**Soundness, completeness, termination.** Unchanged: it is the induction rule.
The clauses hold on every trace of the augmented clause set from an initial
state, whatever the waiting literals do, so in particular on the canonical
expansion of every model (the note's invariant) and they respect Lemma F. The
rule is applied a bounded number of times with a budget; Algorithm H's
termination argument is untouched (induction clauses are oracle clauses that
are entailed).

**Proofs.** As today: the concluded set with its premises is a certificate of
two propositional checks. The premises now include augmentation clauses and,
for (d), earlier loop conclusions, each of which has its own derivation.

**Gain expected.** O2formula (22 of the 88 hard instances, 2 solved today)
should become easy up to several hundred eventualities. Beyond that family, any problem where a loop
splits on "pending or done" for the other eventualities; I expect this in
acacia and anzu, where many eventualities interact, but cannot tell without
data. No help for phltl (the difficulty is propositional).

**Cost and risk.** Too many invariants bloat the database; (b) is
demand-driven and (c) should keep only clauses that subsume or resolve with
existing loop conclusions. Loop-derived targets cost an IC3 call each; cap by
budget and by the pattern test (hash each loop clause minus one literal).

**Test.**
1. Without touching TRP++: extend `scratchpad/reach/invgen.cc` so that it adds
   `D or l or u_l` and `not u_l or next(l or u_l)` for each eventuality, runs
   (c) and unit targets over the larger vocabulary, and prints every invariant
   `u_l or X` with a single positive `u_l` as the eventuality clause
   `always(X or sometime(l))` (sound, as in my hand test). Run stock TRP++ on
   the result: all 27 O2formula, then the hard set (898, 60 s), against base
   113 and the existing pre-pass 179. Record per instance the number of such
   invariants and `loop-clauses`.
2. Inside TRP++: (a) and fulfilment targets in `InductionRule`; same runs,
   against `--induction` (152).
3. Loop-derived targets and (d): only if step 1 shows that the invariants are
   used outside O2formula.

**Effort.** Step 1 small; (a)+(b) small to medium; (d) and loop-derived
targets medium.

### C3. One frame structure for both loop searches

**What.** Per goal `l`, keep one sequence of levels used by BFS and by the
frame search (Section 4 gives the whole structure).

- **(a) BFS levels are exact frames.** Put the cubes `not C`, `C ∈ L_j`, at
  level `j` for `j = 1..k`. (Inv) holds: a state of `not C` has all successors
  in `not l ∩ Z_{j-1}`, and `Z_{j-1}` is covered by the cubes of level `j-1`, so
  it is disjoint from `Al_{j-1}`. Then `Ex_j = Z_j` for `j ≤ k` (Lemma frames
  gives one inclusion, the cubes the other), that is `Al_j ∩ W = B_j`; with
  C1's filtered levels this holds on `Rel`, which is all the frame search
  uses. By Lemma frameops(3) the levels stay valid frames in later rounds.
- **(b) Sources only in the gap.** With levels `1..k` exact for the current
  database, a waiting state outside `Z_k` reaches `l` within `k` steps. The
  source query becomes `w and not l and (some cube of level k)`; all other
  waiting states are accounted for wholesale, which is what the one-by-one
  enumeration cannot do. Inside `Block`, a successor in `Al_j` for an exact
  level `j` reaches `l`; return at once, no descent.
- **(c) Conclude early.** After BFS iteration `k`, run the existing `push` from
  level `k`. The cubes that keep moving up form the largest subset of the
  level that is closed under successors; when a level empties, Lemma fixpoint
  makes them certificates. A loop is then concluded before BFS converges, and
  BFS need not iterate on the states that still shrink.
- **(d) Stop early.** `Rel ∩ Z_k ∖ (certified cubes) = ∅` ends the search with
  everything relevant decided (this is C1's test plus the certified part).
- **(e) Choose the engine by the size of the gap.** Sample `Rel ∩ Z_k` with
  blocking by lifted cubes, up to a cap. Few states left: hand them to `Block`.
  Many: run another BFS iteration. Also switch when an iteration's resolvents
  exceed a budget.
- **(f) Re-validate instead of emptying `myGood`.** Keep each lifted cube `g`
  with its target `t`. After `sync` reports new clauses: `t` must satisfy the
  new universal clauses, and for each new step clause either its next part is
  true at `t` or its now part contains a literal of `g`; `t` must still be an
  `l`-state or lie in an earlier cube that survived. Linear in
  (cubes × new clauses). Survivors are excluded from the source query in the
  next round.
- **(g) Old levels as seeds for BFS.** `Z_k(A) ∩ W' ⊆ Z_k(A')`, so an old
  candidate of level `k+1`, and an old loop clause at every level, is a valid
  terminal clause `(C, false)` in iteration `k` of a later search. It
  forward-subsumes every clause whose left-hand side contains `C`, cutting the
  derivation at that point. This is different from the reuse the owner
  measured (identical hypotheses): it needs no repetition, only monotonicity.
  For old loops C1-L2 gives the same effect for free; (g) adds the
  intermediate levels.

**Soundness, completeness, termination.** (a) is the computation above plus
Lemma frameops; from there Theorem framesearch and Theorem goal apply
unchanged, because they only need (Inv). (b) needs exactness, so it holds
within one round at a fixed database; after the database changes the levels
are still frames but the source restriction must be dropped or the levels
recomputed. (c) is Lemma fixpoint; progress needs a waiting state in a
concluded cube, which the source or a SAT check provides. (f) re-checks every
edge it relies on. (g): seeds are consequences of the current hypotheses, so
the saturated set describes the same `f(Z_k)`.

**Proofs.** Certificates with the single conclusion, as in Section 6 of the
note; each is checkable by the push queries or replayable in loop mode
(Remark coreinference).

**Gain expected.** (b) and (f) attack the stated weakness of the frame search
on unsatisfiable problems; (c) helps where BFS needs many iterations but part
of the loop is stable early (deep searches: rozier, lift). Unknown size.

**Cost and risk.** The largest change here: `LoopList` and `FrameSearch` must
share the levels, and cube lists of large loops in the solver are heavy
(thousands of clauses per level). (c) can cost quadratically many SAT calls on
big levels; cap it.

**Test.** Instrument before building: (1) per BFS search, the iteration at
which each final loop clause first appears, against the iteration of
convergence (potential of (c)); (2) the number of models of `Rel ∩ Z_k` for
`k = 1, 2, 3` up to a cap of 1,000 (potential of (b), (e)); (3) in the frame
search, how many sources per round were also sources in the previous round
(potential of (f)). Representative sample, 60 s. Build (a)+(b) only if (2)
shows small gaps on the families where frames lose today.

**Effort.** Instrumentation small; (a)+(b) medium; all of it large.

### C4. Reachable-first sources: classify the gap by both bounds on Reach

**What.** A refutation only needs loops that contain *reachable* waiting
states; by the brief, the reachability diagnostic showed that the frame
search also works on unreachable ones. The existing answer is to prove them
unreachable (invariants). The
missing half is to pick reachable ones first.

- Keep an incremental bounded unrolling from the initial states (the rule's
  `bmc`, over AP+). Source query: a state at depth `≤ d` with `w and not l`,
  inside the gap. A certificate for such a source cuts a reachable state, which
  is progress towards the empty clause.
- A gap state not found by the unrolling becomes a *target of the induction
  rule* with a small budget (C2b): proved unreachable, it leaves `W` by an
  invariant and no loop is needed for it.
- What is still undecided goes to the ordinary source query at the end of the
  round.
- A second supply of reachable sources: the lasso thread's near-models (drop
  one goal's closing clause; the pending state of that goal is a reachable
  waiting state, after checking it against `V_A`).

**Soundness, completeness, termination.** Only the order of sources changes,
plus applications of the induction rule; Theorem goal holds as it stands. The
quiet answer still requires that no source is left at all. (Model existence
needs Sat-Loop only on reachable states, but "reachable" is known only through
`I`, and `I` is in `V`; so the plain query over `W` is the right final test.)

**Proofs.** Unchanged: certificates and induction certificates.

**Gain expected.** The families where invariants helped: lift (29 unsolved
instances solved with invariants), rozier, the hard set in general (113 to
179). It should reduce the number of certificates needed per refutation.
**Cost and risk.** The unrolling grows with depth times database size; use
the input clauses plus the universal clauses of the database, and check each
source against `V_A`. Risk: reachable waiting states may be found only at
large depth.

**Test.** Extend the diagnostic (`reach.cc`): for each run, count certificates
concluded for reachable, unreachable and unknown sources, and whether the
refutation's final saturation used them (clause ancestry is not recorded, so
approximate: rerun with only the reachable ones' conclusions kept). Then the
prototype in `FrameSearch::goal`: `--loop-search=frames` with and without it,
hard set, 60 s; number of sources, certificates and solved.

**Effort.** Medium.

### C5. The live set: a lower bound that never expires

**What.** Store cubes `L` of states known to be in `Live`.

- *Seeds:* a fair cycle of the transition relation, found by a lasso query
  **without** initial clauses. By Lemma F the cycle may be searched in the
  small augmented input: it is a cycle of every later database. With induction
  clauses in the database, check one state of the cycle against them.
- *Growth:* if `t ∈ L` and `T_A(u, t)` for `u ∈ W_A`, then `u` is live. Lift
  `u` to a cube as `lift` does for `myGood`. The cube is valid for ever in the
  form "its states that are still in `W`".
- *Use 1, a permanent `Good`.* A waiting state in `L` reaches its goal in every
  database (the argument of Lemma F). Exclude `L` from every source query, for
  every goal; in `Block`, a successor in `L` ends the descent, and the stack
  is lifted into `L`, not into `myGood`.
- *Use 2, permanent discharge.* If `V_A and w_l and not l and not L` is
  unsatisfiable, the goal `l` is quiet now and in every later round. Never
  search it again.
- *Use 3, a second SAT exit.* If the induction rule's engine reaches a cube of
  `L` from the initial states, the problem is satisfiable (path, then the
  stored way to the cycle: a lasso, checkable). If it proves the cube
  unreachable, the invariant is an induction conclusion and removes that part
  of `L` from `W`. Loop first, stem by IC3: the lasso search split along the
  two bounds. It can find models with long stems that the monolithic lasso
  cannot.

**Soundness, completeness, termination.** Lemma F gives validity of `L`
across all rounds, including under induction clauses. Uses 1 and 2 are proofs
of `Rel ∩ H = ∅` for the states they skip, so the quiet answer keeps its
justification. Use 3 answers Satisfiable only with a model in hand.
Everything is budgeted; Algorithm H still decides.

**Proofs.** `L` never enters a refutation. It removes work; the only clauses
added are induction conclusions.

**Gain expected.** Satisfiable problems that the lasso thread misses (amba: 8
unsolved, LS4 solves all 8), and unsatisfiable ones with a large live but
unreachable region. Nothing when `Live` is empty, and nothing on rozier
counters (no short cycle).
**Cost and risk.** Large; the value depends on lifting giving wide cubes, which
is not known.

**Test.** Diagnostic first, with the dump format of `reach.cc`: for each source
that "reaches", ask a bounded query whether it reaches a fair cycle (length up
to 20), lift, and count the cubes needed to cover all reaching sources of a
run. If a few hundred cubes cover most of them, build uses 1 and 2. Families:
amba, genbuf, lift, acacia; 20 instances each.

**Effort.** Diagnostic small; uses 1 and 2 medium; use 3 large.

### C6. Which eventuality next

The owner's finding is that the order changes run time a lot in both
directions. Measured here: C1 does not remove it (very_tough with the filter:
0.03 s in DFS order, 2.5 s in RR order). Three ways in which approximations
help.

- **(a) Anytime, dovetailed loop search.** Within a round the database is
  fixed, and a BFS iteration starts from the same clause set every time
  (`startRecording`/`rollback`), so a search is resumable: its state is just
  `L_k`. Keep one suspended search per goal; always advance the one with the
  least resolvents spent so far, by one iteration; the first that returns a
  loop is concluded and the round ends. A search that answers "no loop" is
  done for the round. The round is quiet when all are done.
  *Correctness:* each search is the ordinary one, only interleaved; a quiet
  round ran every search to its end. *Guarantee:* per round, the cost is at
  most (number of goals) × (cost of the cheapest successful search, plus one
  iteration of overshoot each), where today it is whatever the fixed order
  meets first. Combined with C1 the unsuccessful ones cost one iteration.
  *Risk:* one iteration cannot be interrupted; a resolvent limit inside
  `saturate` with `rollback` would fix that. *Effort:* small to medium
  (`LoopList::step`, a scheduler in `search.h`).
- **(b) Hints from the lasso thread.** Put each goal's closing clause in the
  lasso encoding under its own assumption literal. When length `k` fails, the
  failed assumptions name the goals that prevented a model of that length.
  Search those first. A heuristic only; cost is a bit set shared between the
  threads. *Effort:* small.
- **(c) Searches that need not run.** `V and w_l and not l` unsatisfiable
  (a sound replacement for the disabled pretest); C1's first-iteration stop;
  permanent discharge (C5); re-validated witnesses covering `Rel` (C3f). Each
  is a proof that the goal is quiet, so skipping is safe for the SAT answer.

**Test for (a).** Take the instances where DFS, BFS and RR differ by a factor
of 5 or more in the existing 10 s and 60 s runs, plus the full set at 10 s
(baselines 3,288 / 3,342 / 3,356). Measure solved and, per instance, time
against the best of the three fixed orders. Success: within a factor of 2 of
the best order on the order-sensitive set and no fewer solved than RR overall.

### C7. Outside this direction: when a loop is a product

If invariants (C2) do not collapse a loop of the form "common part and
(x1 or y1) and (x2 or y2) ...", the list of cubes is still exponential. The
loop can be kept as an ordinary one-cube loop over a larger vocabulary: name
each factor, `p_i` equivalent to `x_i or y_i` (three universal clauses, the new
proposition smallest in the order so that it is never resolved upon first),
and conclude `not w or l or not common or not p_1 or ...`. Detecting the
pattern in a loop list is bounded variable addition. This is extension, sound
and conservative, with proofs in resolution plus definitions. It keeps the
database small, but BFS itself still enumerates the product unless step
clauses for the names are added too. I rank it below C2, which removes the
cause on O2formula.

## 4. One data structure for both bounds (question 3)

Yes. Per goal `l`, and globally:

```
goal l:
  levels F_1..F_m      cubes with (Inv): Ex_i ⊆ Z_i for every later database
  exact up to e @ v    levels 1..e are the BFS levels of database version v
  top frame U          certified cubes: U ∩ W ⊆ H_l for every later database
  good G @ v'          cubes that reach l, each with its witness edge (re-validated)
global:
  V                    the database: upper bound on Live (and Reach)
  L                    live cubes: lower bound on Live, for ever
gap(l) = Rel_l minus (U ∪ G ∪ L), and inside Z_e when e is current
```

| Operation | Engine | Side it tightens |
|---|---|---|
| BFS iteration | resolution | a whole level becomes exact; everything outside it joins "reaches" wholesale |
| `Block` with a core | SAT | one cube into a level (upper bound on `B_i`) |
| `Block` with a path | SAT | cubes into `G` (or into `L` if the path ends in `L`) |
| push, empty level | SAT | cubes into `U` |
| fair cycle | SAT | cubes into `L` |
| induction rule | SAT | clauses into `V` |
| loop conclusion + saturation | resolution | clauses into `V`; `U ∩ Rel` leaves `W` |

Exits: `gap(l) = ∅` means quiet for `l`; `U ∩ Rel ≠ ∅` means conclude;
an initial state reaching `L` means Satisfiable; `Init and V` inconsistent
means Unsatisfiable. Every SAT call and every saturation moves exactly one of
these bounds, and the table of Section 1 says which entries survive the next
round (levels, `U`, `L`, `V`) and which must be re-checked (`G`, exactness).

## 5. The task's question 2, item by item

| Suggested combination | Answer | Valid |
|---|---|---|
| Stop BFS once no relevant state is left in `H_i` minus the known loop | C1 (the known loop is non-waiting once concluded, so the test is `Rel ∩ Z_i = ∅`); with reachability through C2/C4 | within one search |
| Restrict the frame search to `H_i` | C3b: sources in `Rel ∩ Z_k`, `Block` stops at exact levels | within one round; as plain frames for ever |
| Conclude early from the under-approximation | C3c (push BFS cubes), top frame | certificates for ever |
| Decide that no further loop exists, skip the search | C6c; permanently by C5 use 2 | see C6c |
| Reachability bounds to discard candidates and BFS work | C2 (clauses, then the left-hand-side check does the pruning), C1-L3, C4 | invariants for ever |
| Lasso failures and saturation as one decision | Section 1 (`Reach ∩ Live`), C5 use 3, C6b | Lemma F |

One caution for all of these: an over-approximation of *Reach* is usable only
when it is inductive, that is, as clauses of `V`. The intermediate frames of
forward IC3 bound the states reachable in `j` steps and prune nothing.

## 6. What I ran

All in `<work>/c_uo/`:

- `trp/`: a copy of `src/` with the C1-L1 prototype
  (`relevance_filter.patch`, 60 lines in `loopsearch.h`, 6 in `stl_tim.h`);
  `TRP_RELEVANT=0|1|2`. `res.tsv`: the 46 files of `tests/`, both arms, 3 s.
- `gen.py N [inv]`: O2formula of size `N`, with or without the obligation
  invariants written as eventuality clauses; `mk.py` does the same to an
  existing file. `g*.snf`, `gi*.snf`, `O2inv*.snf`: the instances of the table
  in C2. `vt_inv.in`: very_tough with one invariant.

Limits: only O2formula and the small test inputs were at hand, each run a few
seconds. No run on the Linux machines, nothing on the ATVA families beyond O2formula.

## 7. Ranked shortlist

1. **C2, obligation invariants over AP+.** The largest measured effect by far
   (an exponential family becomes polynomial; it has 22 of the 88 hard
   instances, 20 of them unsolved), the rule and its proof format already
   exist, and step 1 of the test needs no change to TRP++. Open question: how
   far it reaches beyond O2formula.
2. **C1, relevant loop search.** Proved, small, prototype and first numbers
   exist (half the loop-search time on O2formula, 19% fewer loop-search
   resolvents on the small tests, identical answers). Mode 1 measures the
   potential on the whole benchmark set at no risk. L2 should add to it.
3. **C6a, dovetailed loop search** (with C6b as a cheap extra). Aims at the
   order effect the owner measured; correctness is immediate; C1 makes its
   overhead small.
4. **C4, reachable-first sources** (with C2's cube targets for the rest of
   the gap). The other half of the reachability finding, and the most direct
   way to make the frame search competitive on unsatisfiable problems. Start
   with the extended diagnostic.
5. **C5, the live set, diagnostic only for now.** The idea with the most
   reach (a bound that never expires, a second SAT exit) and the largest
   effort; one diagnostic run says whether lifting makes it practical. C3
   should wait for the instrumentation listed under it.
