# Review: are the answers still right when the new options are used together?

Independent review, 21 December 2026. Snapshot reviewed: the working tree as
frozen in `<work>/review/tree`
(file and line references below are to that tree). The reviewer wrote none of
the code or documents reviewed.

The combination in question:

```
trp++ -s RR --induction-aug=pending --relevant-loops=candidates
```

with the current defaults (single loop conclusion `not w_l or l or C`,
breadth-first loop search, ordered resolution, lasso thread), and the same with
`--loop-search=frames`, `--induction`, `--FSR` and `--relevant-loops=lhs`.

## 0. Verdict

| Question | Verdict | Where |
|---|---|---|
| 1. A "Satisfiable" answer is correct (a model exists) for the combination, with BFS loop search, with or without `--FSR`, `--induction`, `--induction-candidates`, `--relevant-loops=lhs`, `-s BFS` | **Proved**, relative to three stated assumptions about the clause indexes (I1 to I3) | 3 |
| 1. The same with `--loop-search=frames` | **Proved for the algorithm of the proofs document; the implementation was read and tested, its frame lemmas not re-proved** | 3.5 |
| 1. Termination: the main loop, and one breadth-first loop search with the syntactic stopping test, with or without the filter | **Proved** (same assumptions, and I4 for the loop search). The second is new: it was open in the proofs document (F1) | 3.7 |
| 2. An "Unsatisfiable" answer is correct: induction conclusions over `w_l`, fresh naming, filtered loops | **Proved** | 4 |
| 3. `--FSR` keeps soundness and completeness of the answers; it is not applied inside loop search; it could be | **Proved** (same assumptions) | 5 |
| 4. Every added clause can be justified to an independent checker | **Yes in principle for every extension; the data needed is not recorded today for loop conclusions and frame certificates** | 6 |
| A wrong answer | **None found**: 416,000 differential runs against a brute-force oracle, 48,690 "Satisfiable" end states checked against the hypotheses of the model-existence theorem, 32,254 loop certificates and 32,448 "no loop" answers checked semantically, 20,601 final clause sets checked for saturation, 40,440 loop-search iterations checked against the canonical form of Theorem 8, 81,200 runs on larger inputs compared with each other, 430 benchmark answers compared with LS4's | 7 |

Safe as defaults, as far as answers go: `-s RR` yes; `--induction-aug=pending`
yes; `--relevant-loops=candidates` yes. `--FSR`, `--induction`,
`--relevant-loops=lhs` are equally safe for answers. `--loop-search=frames`:
no objection from this review, but it rests on more code that I did not verify
line by line.

Things that are not wrong answers but should be known are collected in
section 8 (seven remarks; one is a path to an unjustified "Satisfiable" that
the theory says is unreachable, one is that the termination of loop search,
open until now, has a proof).

## 1. What I did

- Read: the brief, `results_induction_aug.md`, `results_relevant_loops.md`,
  `C_under_over.md` (section 1, C1, C2), `doc/pdr/TRP_PDR_hybrid_proofs.tex`
  (all), and the code: `src/prover/search.h`, `src/loop_search/loopsearch.h`,
  `framesearch.h`, `lassosearch.h` (the interface only), `src/temporal_resolution/*.h`,
  `src/stl_tim/{stl_tim,clauseset,infer,subsumptionindex,attribute}.*`,
  `src/adaptor/stl_tim_adaptor.h`, `src/getopt/options.cc`, `src/main.cc`.
- Re-derived the proofs the combination needs (sections 3 to 5), and added
  one that was missing (termination of loop search, section 3.7). Where a proof
  uses a lemma of the proofs document I say which, and I re-checked that lemma's
  proof (Lemmas given, restrict, looprestrict, lhs, init, Theorems bfs, model,
  relevance; I did not re-check the frame lemmas beyond reading them).
- Built the snapshot (release and debug, with CaDiCaL) on the laptop and on
  a Linux machine, and ran the tests of section 7 there, all with my own generator
  and my own oracle.

## 2. Setting

Notation of the proofs document. After augmentation the vocabulary is
`AP+ = AP ∪ {w_l}`. A *database* `A` is the active clause set at a moment when
the passive set is empty. `V_A` is the conjunction of its universal clauses (a
clause whose literals are all `step_now` is universal), `W_A` the set of
valuations of `AP+` satisfying `V_A`, `T_A(u,t)` holds if `u,t ∈ W_A` and every
step clause of `A` whose current part is false at `u` has its next part true at
`t`; `Post(u)` is the set of such `t`. For an eventuality literal `l` with
waiting literal `w`:

- `H_l(A)` = states of `W_A` with no path of positive length to an `l`-state;
- `f(Z) = {u ∈ W_A : Post(u) ⊆ Z ∩ ¬l}`; `H` is the greatest fixpoint of `f`,
  and `Z ⊆ f(Z)` implies `Z ⊆ H`;
- `Rel_l(A) = {u ∈ W_A : u ⊨ w ∧ ¬l}`, the relevant states;
- a *certificate* is a cube `a` with `a ∩ W_A ⊆ H_l(A)`; its single conclusion
  is the universal clause `¬w ∨ l ∨ ¬a`.

`a ⊑ b` is the subsumption relation of Definition subs (same kind and
inclusion, part by part for step clauses; a universal clause also subsumes an
initial clause that contains it, and a step clause one of whose two parts
contains it). `⊑* N` means "subsumed by a member of `N`".

The canonical expansion `σ̂` of a model `σ` of the input `Φ` sets
`w_l(t) ⟺ ¬l(t) ∧ (l holds at some t' > t)`.

**Assumptions about the implementation** (as in the proofs document; I read
the code for each, I did not prove them):

- **I1** `Active::resolve` performs every inference II, IU, UU, US, SS between
  the given clause and an active clause on complementary leading literals, or
  omits it only when its conclusion is subsumed by a conclusion it does make
  (the given-clause shortcut, section 3.2).
- **I2** every positive answer of a subsumption test is an instance of `⊑`.
- **I3** forward subsumption against the active set detects every case in
  which backward subsumption deletes.

A fourth assumption, I4, is needed for the termination of loop search only
and is stated in section 3.7.

## 3. Question 1: completeness

### 3.1 What must hold when the prover answers "Satisfiable"

`Prover::search` returns `false` in one place only (`search.h:590-595`): after
a round of the main loop in which `somethingNew` stayed false. (The pretest
cannot end the search: `pretestOk` is the constant `true`, `search.h:347`.)

**Theorem A (end state).** Let `A` be the active clause set at that moment.
If

- **E1** the passive set is empty, `⊥ ∉ A`, and `A` is saturated up to
  redundancy: every conclusion of an inference II, IU, UU, US, SS between
  clauses of `A` is a tautology or `⊑* A`;
- **E2** every input clause (initial, universal, step) and every augmentation
  clause `D_e ∨ l ∨ w_l`, `¬w_l ∨ next(l ∨ w_l)` is `⊑* A` or a tautology;
- **E3** for every eventuality literal `l`: `Rel_l(A) ∩ H_l(A) = ∅`,

then `Φ` has an ultimately periodic model.

*Proof.* (This is Theorem model of the proofs document with Sat-Loop replaced
by E3 through Theorem relevance(1); I give it in full because everything else
hangs on it.)

(a) *Every `u ∈ W_A` has a successor.* Let `A|u` be the clause set over a
next-state copy of `AP+` made of the universal clauses of `A` and the next
parts of the step clauses whose current part is false at `u`. An ordered
resolution inference between two members of `A|u` is the restriction of a UU,
US or SS inference of `A` (the leading literal of a step clause is a next
literal, and the order on next literals is the order on propositions). By E1
its conclusion `R` is a tautology or `e ⊑ R` for some `e ∈ A`. For UU, `R` and
`e` are universal and `e` is in `A|u`. For US and SS the current part of `R`
is the union of the current parts of its step premises, so it is false at
`u`. If `R` is a tautology the complementary pair is therefore in the next
part. If `e` is a step clause, its current part is inside that of `R`, so it
is active at `u`, and its next part subsumes that of `R`. If `e` is universal
and contained in the next part of `R`, it is in `A|u`. If `e` is universal and
contained in the current part of `R` (the only possibility when the next part
of `R` is empty), `e` is false at `u`, contradicting `u ∈ W_A`. So `A|u` is
saturated up to redundancy and does not contain `⊥` (a universal `⊥` is
excluded by E1 and a step clause has a non-empty next part); by the
completeness of ordered resolution it has a model, which is a successor of
`u`.

(b) *Some `s_0 ∈ W_A` satisfies the initial clauses of `A`:* the set of initial
and universal clauses of `A` over one copy is saturated under II, IU, UU by E1
(an initial conclusion can only be subsumed by an initial or a universal
clause), and has no `⊥`.

(c) *From a state with `w_l`, an `l`-state is reachable in at least one step.*
Let `u ∈ W_A`, `u ⊨ w_l`, and `t` a successor (a). If `t ⊨ l` we are done.
Otherwise the augmentation step clause holds on the edge by E2, so `t ⊨ w_l`;
then `t ∈ Rel_l(A)`, by E3 `t ∉ H_l(A)`, so `t` has a positive path to `l`.

(d) *From every state, a state with `¬w_l ∨ l` is reachable in at least one
step:* take a successor `t`; if `t ⊨ w_l ∧ ¬l`, apply (c) to `t`.

(e) Build a path from `s_0` by appending, for the eventuality literals in
turn, for ever, a positive path to a state with `¬w_l ∨ l` (with no
eventualities, use (a)). It satisfies the initial clauses of `A` at 0, `V_A`
everywhere, and every step clause of `A` on every edge; hence, by E2 and the
soundness of `⊑`, every input and augmentation clause. If an eventuality
clause `always(D_e ∨ sometime l)` failed at time `t`, then `D_e` is false at
`t` and `l` is false from `t` on; `D_e ∨ l ∨ w_l` gives `w_l` at `t`, and
`¬w_l ∨ next(l ∨ w_l)` keeps it; so `¬w_l ∨ l` fails from `t` on, against the
construction. `W_A` is finite, so the path can be made ultimately periodic.
Its projection to `AP` is a model of `Φ`. ∎

Nothing in the proof asks where the clauses of `A` come from. A clause that is
only true "in some model" cannot break it: more clauses only make E1 to E3
harder to reach, never the conclusion false. That is why the induction rule,
loop conclusions of smaller loops, and FSR cannot make a "Satisfiable" answer
wrong by adding clauses. They could only do so by making the code believe E1
or E3 when it does not hold; sections 3.2 to 3.5 show that it does hold.

### 3.2 E1 and E2 hold at the end, with FSR and the given-clause shortcut

**Lemma 1 (given-clause invariant).** Assume I1 to I3. Whenever `saturate`
returns without `⊥` in normal mode, the passive set is empty, the active set
`A` is saturated up to redundancy, and every clause that was ever pushed into
the clause set is `⊑* A` or a tautology.

*Proof.* As Lemma given of the proofs document; what has to be re-checked is
that the two newer mechanisms fit.

- *Removal.* A clause leaves active ∪ passive only (i) on selection, when an
  active clause subsumes it (`stl_tim.cc:269-282`); (ii) by backward
  subsumption by the given clause, which is pushed into the active set in the
  same step (`stl_tim.cc:296-309`); (iii) on generation, when another new
  clause, an active or a passive clause subsumes it (`stl_tim.cc:421-479`).
  A tautological input is never inserted (`stl_tim_adaptor.h:584-589`). In
  each case a `⊑`-subsumer is in active ∪ passive at that moment (I2); `⊑` is
  transitive; so by induction on time the subsumer chain ends in the current
  active ∪ passive. In (iii), "another new clause" is one still alive in the
  same batch (`stl_tim.cc:429-432`), so the chain is acyclic: of two equal
  resolvents the first is dropped and the second kept.
- *FSR* (`stl_tim.cc:601-680`, normal mode only): a new clause `R` is replaced
  by `R' ⊊ R` before it enters the passive set. `R' ⊑ R`: if both have a next
  part, by inclusion part by part; if FSR removed the whole next part, `R'` is
  a universal clause contained in the current part of `R`; initial and
  universal clauses keep their kind. So the conclusion `R` of the inference is
  `⊑*` the final set through `R'`, which is all the invariant asks. `R` itself
  is never stored anywhere (not in an index, not in the frame solver, not in a
  loop-search copy), so modifying it in place is harmless.
- *The shortcut* (`clauseset.cc:229-278`): for a given clause `c = C ∨ l` whose
  leading literal is initial or `step_next`, if some partner `¬l ∨ D` has `D`
  inside `C` (after the change of attributes) and the resolvent `C` subsumes
  `c`, only `C` is made. Every other resolvent of `c` is `C ∪ D'` with the
  literals of `C` unchanged (the attributes of the given clause's literals do
  not change when it is initial or a step clause), so `C ⊑` it: as an initial
  clause; as a step clause part by part; or, when the next part of `C` is
  empty, as a universal clause inside the current part. In loop mode the last
  case is excluded by `clauseSubsumes` and the shortcut is not taken. So an
  omitted conclusion is `⊑` one that is made (I1 in the form stated).
- *Saturation.* Take `a, b` in the final active set, `b` selected last. When
  `b` was selected `a` was active, so the inference was made or omitted as
  above; its conclusion was inserted, replaced by `R' ⊑ R`, or rejected as
  subsumed; by the first part it is `⊑*` the final active set, the final
  passive set being empty (`while (passive.size())`, `stl_tim.cc:245`). ∎

**Lemma 2 (a quiet round changes nothing, for every `-s`).** If a round ends
with `somethingNew == false`, the active set is literally the same during the
whole round, every eventuality clause was visited in it, and the loop-search
clause set used for each was built from that active set.

*Proof.* `somethingNew` becomes true whenever a `saturate` of the round returns
`second == true` (`search.h:569-573`). `saturate` sets `anythingNew` before any
change of the active set: a clause enters it only after `anythingNew = true`
(`stl_tim.cc:294`, then `309`), and a clause leaves it only in the backward
subsumption that follows that assignment (`298/306`). So in a quiet round no
`saturate` changed the active set; nothing else writes to it (`push_back` goes
to the passive set, `compound_container.h:250-254`; the frame search and the
induction rule read only).

The round's loop is `for k = 0 .. n-1` over `position = (first + k) mod n`
(`search.h:403-407`), a bijection on the eventuality clauses whatever
`myFirstEventuality` is. It is left early only by the `break` at
`search.h:585`, which is under `if (result.second)`. The only `continue`
(`search.h:433`) skips an eventuality whose literal the frame search already
handled in this round. So RR changes the order in which eventualities are
visited and nothing else; with `-s BFS` (no break) the argument is the same.

The loop-search clause set is rebuilt whenever the version of the main clause
set differs from the one it was built from (`search.h:159-168`), and every
change of the active set increments the version (`clauseset.cc:37, 89, 120`).
∎

So at the final return: E1 by Lemma 1 applied to the last `saturate` call (the
active set has not changed since), E2 by Lemma 1 (the input and the
augmentation clauses were pushed), and every loop search of the last round ran
on the final `A`. "Nothing new" is therefore still the right test with a
moving start position and with a clause set that changes inside non-final
rounds: only the final round is used, and nothing changes in it.

### 3.3 E3 for breadth-first loop search without the filter

Remark singlebfs of the proofs document: by Theorem bfs a search returns "no
loop" only if `H_l(A) = ∅`, and a returned list `L` has
`{u ∈ W_A : u ⊭ ⋀L} = H_l(A)`. In the quiet round the conclusions
`¬w ∨ l ∨ C`, `C ∈ L`, were pushed and are `⊑* A` (Lemma 1), so every relevant
state satisfies every `C`, hence is not in `H`. I have nothing to add.

### 3.4 E3 with `--relevant-loops=candidates` (and `lhs`)

For a list `L` of current-state clauses write `Z(L) = {u ∈ W_A : u ⊭ ⋀L}`. I
use one imported fact, Lemmas looprestrict and lhs of the proofs document, for
an **arbitrary** list `L` (their proofs do not use where `L` comes from):

> (LR) Let `N` be the result of the loop-mode saturation of the loop-search
> copy of `A` with the hypotheses `next(C ∨ l)`, `C ∈ L`. If the saturation
> derives `⊥`, then `f(Z(L)) = W_A`. Otherwise the clauses of `N` with empty
> next part (the candidates), as a list `M`, satisfy `Z(M) = f(Z(L))`.

The filtered search (`loopsearch.h:258-373, 375-419`) computes `L'_0 = {□}`
and, for `k ≥ 0`: `M'_{k+1}` = candidates of the saturation with hypotheses
from `L'_k`; `L'_{k+1}` = `M'_{k+1}` without the dropped candidates. A candidate
`C` is dropped only if it contains `w` or `¬l`, or if a universal clause of
`A` is contained in `C ∪ {¬w, l}` (`stl_tim.cc:122-211`; the index walk only
returns clauses whose leading literal is `universal` or `step_now`,
`subsumptionindex.cc:324-342`, so never an initial or a step clause). In both
cases `C` is true at every state of `Rel`.

**Lemma 3.** Let `Z_k = f^k(W_A)` be the iterates of the unfiltered search
(by (LR) they are its `Z(L_k)`; here they are only sets, no search needs to
compute them) and `Y_k = Rel ∩ Z_k`. Then for all `k`:

1. `Z(L'_{k+1}) ⊆ f(Z(L'_k))`;
2. `Rel ∩ Z(L'_k) = Y_k`;
3. `Rel ∩ H_l(A) ⊆ Y_k`.

*Proof.* (1) `Z(L'_{k+1}) ⊆ Z(M'_{k+1}) = f(Z(L'_k))` by (LR).
(2) First, for `u ∈ Rel`, `f` depends only on the relevant part of its
argument: the augmentation step clause is `⊑* A`, so every `t ∈ Post(u)`
satisfies `l ∨ w`; hence `Post(u) ⊆ Z ∩ ¬l` iff `Post(u) ⊆ ¬l` and
`Post(u) ⊆ Z ∩ Rel`. So `Rel ∩ f(Z) = Rel ∩ f(Z ∩ Rel)` for every `Z ⊆ W_A`.
Now induction on `k`. `k = 0`: both sides are `Rel`. Step: a dropped candidate
is true on `Rel`, so `Rel ∩ Z(L'_{k+1}) = Rel ∩ Z(M'_{k+1}) = Rel ∩ f(Z(L'_k))
= Rel ∩ f(Rel ∩ Z(L'_k)) = Rel ∩ f(Y_k) = Rel ∩ f(Z_k) = Y_{k+1}`.
(3) `H ⊆ W_A = Z_0`, and `H = f(H) ⊆ f(Z_k) = Z_{k+1}` by induction and
monotonicity of `f`. ∎

**Proposition 4 (the answers of the filtered search).**

- *"No loop"* (`L'_{k+1}` is empty, `loopsearch.h:338-343`; this includes the
  case where candidates existed and all were dropped): `Y_{k+1} = ∅`, so
  `Rel ∩ H = ∅` by Lemma 3(3). This is E3.
- *Search skipped* (`loopsearch.h:457-476`): a universal clause of `A` is
  contained in `{¬w, l}`, so `Rel = ∅`. E3 holds.
- *A list is returned* (`loopsearch.h:349-362`: every clause of `L'_k` is
  subsumed by or equal to a clause of `L'_{k+1}`; I checked the direction of
  the arguments in `Adaptor::subsumesOrEqual`, `stl_tim_adaptor.h:461-485`).
  Then `Z(L'_k) ⊆ Z(L'_{k+1}) ⊆ f(Z(L'_k)) ⊆ f(Z(L'_{k+1}))`, so
  `Z(L'_{k+1}) ⊆ H`: **every returned clause is a certificate, and the
  returned list is inductive by itself.** Also
  `Rel ∩ H ⊆ Y_{k+1} = Rel ∩ Z(L'_{k+1})`: the list covers every relevant
  state of `H`. In the quiet round its single conclusions are `⊑* A`, so no
  relevant state falsifies a clause of `L'_{k+1}`, so `Rel ∩ H = ∅`: E3.
- *`⊥` in the saturation* ("loop in true", `loopsearch.h:307-313`):
  `f(Z(L'_k)) = W_A`, so every successor of every state falsifies `l`, so
  `H = W_A` and `¬w ∨ l` is the conclusion of the certificate `true`. In the
  quiet round it is `⊑* A`, so `Rel = ∅`: E3. ∎

This answers the worry about a dropped candidate that a later iteration would
have needed as a hypothesis: it is needed only at states outside `Rel`, and
Lemma 3(2) shows that states outside `Rel` have no influence on the relevant
part of any later iterate. The reason is the augmentation step clause: a
relevant state has only relevant successors, or successors with `l`. The
returned loop can be smaller than Dixon's; it is exact on `Rel`, and the
single conclusion says nothing outside `Rel`.

For `--relevant-loops=lhs` the saturation also deletes new clauses whose
current part contains `w` or `¬l`, or is, together with `¬w, l`, a superset of
a universal clause of `A` (`stl_tim.cc:381-398, 486-511`), and takes active
step clauses with that property out (`relevantDeadClauses`,
`stl_tim.cc:213-232`). Such clauses are inactive at every relevant state and
the property is closed under adding literals to the current part, so the
proof of Lemma lhs goes through for every `u ∈ Rel` (not for other `u`).
Hence (LR) weakens to `Z(M) ⊆ f(Z(L))` with `Rel ∩ Z(M) = Rel ∩ f(Z(L))`,
which is all that the proofs of Lemma 3 and Proposition 4 use. One detail I
checked because a mistake there would be unsound: `myRelevantDead` is computed
in the middle of an iteration, from an active set that also holds clauses
derived from this iteration's hypotheses, and is used again after rollback.
It can only contain clauses of the base set: every clause derived in loop mode
with a non-empty current part has passed the test that defines the list
(`stl_tim.cc:381, 498-503`), and clauses with an empty current part are
excluded from it (`stl_tim.cc:225`).

### 3.5 E3 with `--loop-search=frames`

Theorem goal of the proofs document: a call of Goal that returns no
certificate with `complete` set has shown that every relevant state reaches
`l`, which is E3; otherwise certificates are concluded, or the eventuality
goes to breadth-first search (`search.h:447-457`), where section 3.4 applies
(`relevant-loops` acts on these fallback searches).

I read `framesearch.h` against Section 6 and found no deviation that
matters: the source query asks for a state with `w ∧ ¬l` outside the cubes
already handled in this call; a reaching source is excluded through its lifted
cube (`block` adds `lift(x, ·)` for the source itself); "good" cubes are
dropped at the end of each call, as they must be, since an edge can disappear
when the database grows; certificates and frames are kept, which Lemma
frameops(3) allows; a cube is added at level `j+1` only after the query
"no state of the cube in `W` has a successor with `l`, or in `Al_j` outside
the cube" (`inductive`), which is the invariant for it; a fixpoint is
declared when a level is empty, which gives `Ex_i = Ex_{i+1}` whatever the
pushing did; `sync` gives initial clauses to nobody
(`framesearch.h:369-373`). I did not re-prove Lemmas frames, frameops and
fixpoint, and reading 1,000 lines is not a proof of them. So for frames the
status is: the algorithm is proved in the proofs document, the implementation
was read and is tested (section 7).

### 3.6 The watch list, item by item

| Concern | Answer |
|---|---|
| Dropping candidates whose conclusion is a tautology or subsumed, when a later iteration needs them as hypotheses | Harmless: Lemma 3(2). They matter only outside `Rel`. |
| "Stops when none is left" | Correct: Proposition 4, first case. `Y_{k+1} = ∅ ⊇ Rel ∩ H`. |
| Can dropping candidates make a search run for ever? | No: Theorem 8. The iterates still decrease and the minimal candidates are canonical. |
| Skipped searches | Correct: `Rel = ∅`. |
| A smaller loop is returned | It is a certificate set, inductive by itself, and exact on `Rel` (Proposition 4). |
| "Nothing new" with a moving start (RR) and a clause set that changes within a round | Lemma 2: only the final round is used and nothing changes in it; every eventuality is visited in it. |
| Ordering restrictions and clauses added by induction | No interaction. Induction conclusions are ordinary universal clauses; E1 is the saturation of whatever is there, and the completeness of ordered resolution holds for every total order, including one in which the `w_l` are the newest propositions. |
| Deletion by subsumption | Lemma 1. |
| The given-clause shortcut | Lemma 1 (I1 in the weakened form). |
| Induction conclusions making a "Satisfiable" wrong | Impossible by the shape of Theorem A: extra clauses cannot hurt. |
| FSR | Lemma 1; section 5. |

### 3.7 Termination

**Main loop.** Every non-final round lets a clause enter the active set that
never entered before (under I3 a clause that was active once is rejected by
forward subsumption for ever: the implementation of F2 in the proofs
document). The universe of clauses over `AP+` is finite. So there are
finitely many rounds, for every `-s`; RR does not affect this. One loop-mode
saturation terminates for the same reason.

**One breadth-first loop search.** The proofs document leaves this open for
the syntactic stopping test (its point F1), and the comment in `loopsearch.h`
repeats that. I can close it, for the search with and without the filter. The
reason given there for doubt, "the candidates of a saturation are not
canonical", is true of the whole list but not of its minimal clauses.

Fix the database `A`, the literal `l`, and the loop-search copy `F` of `A`.
Call a set `N` of current-state literals *consistent* if it has no
complementary pair and *dead* if it contains a universal clause of `A`. For a
list `L` of current-state clauses and a consistent `N` let `S_N(L)` be the set
of propositional clauses over the next-state copy

- `D(y)` for every universal clause `D` of `A`,
- `next(c)(y)` for every step clause `c` of `A` whose current part is inside `N`,
- `(C ∨ l)(y)` for every `C ∈ L`,

and `U(L)` the family of consistent, not dead `N` with `S_N(L)` unsatisfiable.
`U(L)` is closed under supersets (among consistent, not dead sets), and it
depends on `L` only through `Z(L)`: `S_N(L)` is unsatisfiable iff every
`t ∈ W_A` with `t ⊨ l` or `t ∉ Z(L)` falsifies the next part of some step
clause with current part inside `N`. So `U(L) = U*(Z(L))`, and `U*` is
monotone: `Z ⊆ Z'` implies `U*(Z) ⊆ U*(Z')`.

**Lemma 6 (the candidates are complete for sets of literals, not only for
states).** Let the loop-mode saturation of `F` with the hypotheses of `L` end
without `⊥`, and let `M` be its clauses with an empty next part. Then for
every consistent, not dead `N`: `N ∈ U(L)` iff some `C ∈ M` has `C ⊆ N`.
(And `∅ ∈ U(L)` iff the saturation derives `⊥`.)

*Proof.* This is the proof of Lemma looprestrict with "the current part is
inside `N`" in place of "the current part is false at `u`". Let `N_s` be the
saturated set and `R_N(X) = {next(c)(y) : c ∈ X, now(c) ⊆ N}`.
"If": a candidate `C` was derived by loop-mode inferences, whose conclusions
have as current part the union of the current parts of the premises; so all
input clauses used have current parts inside `C ⊆ N`, their next parts are in
`S_N(L)`, and the derivation refutes them. `C` is consistent (tautologies are
not built) and not dead (the left-hand-side check deleted dead candidates,
and `N` is not dead anyway).
"Only if": every input clause `c` with `now(c) ⊆ N` is subsumed, part by part,
by a clause of `N_s`, whose current part is then inside `N` too; or it is
dead, which `N` excludes; or it is a step clause left out of `F` because a
universal `D` is inside its next part, and `(∅, D)` is in `F`. So `R_N(N_s)`
entails `S_N(L)` and is unsatisfiable. `R_N(N_s)` is saturated up to
redundancy under ordered resolution: for two of its clauses, coming from `a`
and `b` with current parts inside `N`, the conclusion `R` of the inference has
`now(R) = now(a) ∪ now(b) ⊆ N`; `N` is consistent, so if `R` is a tautology
the complementary pair is in its next part; if `R` was deleted as dead, `N`
would be dead; otherwise `R` is subsumed part by part by a clause of `N_s`
with current part inside `N` (for two clauses of `F`: by a clause of `A`, by
saturation of `A`, and then by its copy in `F` or the subsumer of that copy,
exactly as in Lemma looprestrict; a universal subsumer inside `now(R)` would
make `N` dead). By completeness of ordered resolution `R_N(N_s)` contains the
empty clause, that is, `N_s` has a clause with empty next part and current
part inside `N`: a candidate `C ⊆ N`, or `⊥` if `N = ∅` is enough. ∎

Let `D` be the family of sets the search drops: without the filter the dead
sets; with `candidates` or `lhs` the sets that contain `w` or `¬l`, or that
together with `¬w, l` contain a universal clause of `A`. In every case `D` is
closed under supersets and contains the dead sets, and the list `L⁺` that an
iteration hands on is `M` without its members in `D` (with `lhs` the
saturation has removed them already, and Lemma 6 holds for `N ∉ D` by the same
proof, since a clause with current part inside such an `N` is never touched by
the pruning).

**Corollary 7 (the minimal candidates are canonical).**
`min(L⁺) = min(U(L)) \ D`. In particular the minimal clauses of the list
after an iteration are a function of `A`, `l` and the *set* `Z(L)` alone.

*Proof.* Every kept candidate is in `U(L) \ D` (Lemma 6, "if"). For
`N ∈ U(L) \ D` some `C ∈ M` has `C ⊆ N` (Lemma 6), and `C ∉ D` because `D` is
closed under supersets; so `C` is kept. Hence the kept list and `U(L) \ D`
have the same minimal elements, and `min(U(L) \ D) = min(U(L)) \ D`, again
because `D` is closed under supersets. ∎

**Theorem 8 (loop search terminates).** Let `L⁺_0 = {□}, L⁺_1, ...` be the
lists of a breadth-first loop search, with or without `--relevant-loops`.

1. Every clause of `L⁺_{k+1}` contains a clause of `L⁺_k`; so
   `Z(L⁺_{k+1}) ⊆ Z(L⁺_k)`: the iterates decrease, also with the filter.
2. If `Z(L⁺_{k+1}) = Z(L⁺_k)`, the search stops at iteration `k+2` at the
   latest.

So a search makes at most `|W_A| + 2` iterations.

*Proof.* (1) Induction on `k`; for `k = 0`, `□` is contained in every clause.
If every clause of `L⁺_k` contains one of `L⁺_{k-1}`, then
`Z(L⁺_k) ⊆ Z(L⁺_{k-1})`, so `U(L⁺_k) ⊆ U(L⁺_{k-1})`. A clause `C ∈ L⁺_{k+1}`
is in `U(L⁺_k) \ D`, hence in `U(L⁺_{k-1}) \ D`, hence (Corollary 7 for the
iteration before) contains a clause of `L⁺_k`.
(2) Then `U(L⁺_{k+1}) = U(L⁺_k)`, so by Corollary 7
`min(L⁺_{k+2}) = min(L⁺_{k+1})`. Every clause of `L⁺_{k+1}` contains a minimal
one, which is in `L⁺_{k+2}`: this is the stopping test
(`loopsearch.h:349`; `clauseSubsumesOrEqual` on two clauses of current
literals is a merge of two sorted lists, `infer.cc:61-105`, and detects every
inclusion). `⊥` cannot appear at iteration `k+2` if it did not at `k+1`
(Lemma 6, last sentence); an empty list stops the search as well.
A decreasing chain of subsets of `W_A` has at most `|W_A|` strict steps. ∎

What this uses: I1 to I3 in loop mode, the saturation of `A`, that the
subsumption used in loop mode is inclusion part by part, and one more
assumption about the index, needed here only: **I4** the walk that looks for
a universal clause inside a set of literals (`SubsumptionIndex::forwardWalk`,
used by the left-hand-side check and by the filter) finds one whenever there
is one. (I1 to I3 ask the subsumption tests to be sound; Theorem 8 also needs
these two tests to be complete, so that "dropped" is a property of the set of
literals and not of the moment.) It does not need the semantic stopping test
F1 of the proofs document. Two by-products: the list a
search returns is determined, up to non-minimal clauses, by `A` and `l` (so
"the returned cubes can differ syntactically" is not a risk), and part (1)
answers for the filter the question whether dropping candidates can make the
iterates oscillate: it cannot.

I tested Corollary 7 and part (1) on the implementation, because they are new
and the theorem stands on them: section 7.4.

## 4. Question 2: soundness

**Theorem B.** In every run with any of the options above, every clause that
is ever pushed into the main clause set is satisfied, in the reading of its
kind, by the canonical expansion `σ̂` of every model `σ` of `Φ`. So an
"Unsatisfiable" answer is correct.

*Proof.* Induction over the pushes, as Theorem sound of the proofs document.
Input clauses and resolvents: as there. The new or changed cases:

1. *Augmentation* (`classicalrule.h:98-136`), one `w_l` per eventuality
   **literal**. `D_e ∨ l ∨ w_l` for each eventuality clause with literal `l`:
   if `D_e` and `l` are false at `t`, then `σ` gives a later `l`, so
   `w_l(t)` holds in `σ̂`. `¬w_l ∨ next(l ∨ w_l)`: if `w_l(t)`, some
   `t' > t` has `l`; if `t' = t+1` the next state has `l`, otherwise
   `w_l(t+1)`. Several eventuality clauses with the same literal share one
   `w_l` and the argument is per clause. For complementary literals `p` and
   `¬p` the two waiting literals are different propositions with independent
   definitions; nothing relates them.
2. *FSR:* the new clause is entailed by two clauses that `σ̂` satisfies
   (section 5).
3. *Single conclusion of a certificate `a` for `l` at the database `A`*
   (Lemma single): if `σ̂(t) ⊨ w ∧ ¬l ∧ a`, then `σ̂(t) ∈ a ∩ W_A ⊆ H_l(A)`
   because `σ̂` satisfies `A` (induction hypothesis), yet the definition of
   `w` gives a later `l` along `σ̂`, which is a path of `T_A`. Contradiction.
   The lists returned with `--relevant-loops` consist of certificates
   (Proposition 4), the frame search returns certificates (Theorem
   framesearch); "loop in true" is the certificate `true`.
4. *Induction conclusions* (`--induction`, `--induction-candidates`,
   `--induction-aug`). `InductionRule::apply` returns only clauses of a set
   `I` for which `check` (`inductionrule.h:576-656`) has shown, with a solver
   of its own that holds exactly the clauses read from the clause set
   (`read`, `269-305`): for each clause `c` of `I`,
   (i) `Init(x) ∧ U(x) ∧ T(x,y) ∧ U(y) ∧ ¬c(x)` is unsatisfiable and
   (ii) `I(x) ∧ U(x) ∧ T(x,y) ∧ U(y) ∧ ¬c(y)` is unsatisfiable,
   where `U` are the universal and `T` the step clauses of the current clause
   set, and `Init` its initial clauses. (If the check fails or runs out of
   time nothing is returned, `1307-1314`.) `σ̂` satisfies the current clause
   set (induction hypothesis) and every position of a trace has a successor,
   so (i) gives `I` at time 0 and (ii) carries it from `t` to `t+1`. This is
   true whatever the clauses of the clause set say about waiting literals:
   the rule does not interpret them. In particular a "pending or done" clause
   `w_l ∨ m` is concluded only if it passed (i) and (ii).
   `read` classifies a clause as initial if it has an initial literal, as a
   step clause if it has a `step_next` literal, otherwise as universal, which
   is the right reading in normal mode.

Deletions are irrelevant. ∎

**Fresh naming** (`waitingliteral.h:25-49`): for a literal `l` not seen before,
the name is `w_<p>` or `w_not_<p>`, with `_1, _2, ...` appended while
`GenericSymbol::isKnown` says that a symbol of that name exists; then a
proposition of that name is created and remembered under the key
(proposition id, sign). So the proposition is new at the time of its creation,
two different eventuality literals get different propositions (the second
finds the first one's name known), and the same literal always gets the same
one. The first call is in `augment`, after parsing and the first saturation;
no input symbol is created later (the lasso thread works on a plain copy made
before, `main.cc:214-215`, `lassosearch.h:37-60`). The three
`regression_waiting_name` inputs are answered correctly by all combinations I
ran, and 2,800 of my random inputs use clashing names (section 7).

**A clause true only in some models.** The clauses of the main clause set fall
in two classes: those entailed by the input together with the augmentation
clauses (resolvents, FSR results, induction conclusions), and loop
conclusions, which hold in canonical expansions but are **not** entailed by
the augmented clause set (the proofs document's remark with the example
`always(w_l)`). I looked for a place that needs the stronger property and
found none: the induction rule is applied before any loop conclusion exists
(`search.h:188-219, 271-328`), and would be sound afterwards too (its
conclusions would hold in every trace of the clause set, hence in `σ̂`);
frames and certificates kept across rounds only need that the database grows
(Lemma frameops(3)); the per-call "good" cubes are discarded; the loop-search
copy is rebuilt on every change; the lasso thread never sees derived clauses.
Anything added in future that *replaces* a clause by an equisatisfiable one
over `AP+`, or that treats `w_l` as a free auxiliary variable, would break
Theorem B; nothing in the snapshot does.

One imprecision, not an error: the comment at `inductionrule.h:69-76` states
initiation as "the initial and universal clauses imply every clause of I".
What `check` proves is (i) above, which also uses the step clauses and the
universal clauses at the next moment: an initial state without a successor is
ignored. That is sound (no trace starts there) and it is what a certificate
checker has to check.

## 5. Question 3: forward subsumption resolution

**What the code does.** In the normal-mode `saturate` only
(`stl_tim.cc:601`: `(!success) && f.useFSR && !f.loopSearch`), each new clause
`p` that survived the redundancy tests is processed literal by literal: the
literal `L` is complemented, and if an active clause `e` subsumes the result,
`L` is removed from `p` (`stl_tim.cc:606-679`). The clause then goes to the
passive set. **FSR is not applied inside loop search**, so hypotheses and
rollback never meet it.

**Lemma 5 (FSR is a sound simplification).** If `e ⊑ p[L := ¬L]`, then
`p \ {L}` holds in every trace over `AP+` in which `p` and `e` hold in the
readings of their kinds.

*Proof.* By the cases of `⊑`. If `¬L ∉ e` (as a literal of the matching part),
then `e ⊑ p \ {L}` and the claim is the soundness of `⊑`. Otherwise:
`p` initial and `e` initial or universal: resolution at time 0. `p` universal
and `e` universal: resolution at every time. `p = (N, Q)` a step clause and
`e = (N_e, Q_e)` a step clause with `N_e ⊆ N'`, `Q_e ⊆ Q'` (primes: after the
complementation): both are implications at the same time point with the same
next state, so resolving on `L`, a current or a next literal, gives a clause
contained in `(N, Q) \ {L}`. `e` universal inside the next part: resolution at
the next state. `e` universal inside the current part: resolution at the
current state. The index cannot return a universal clause that lies partly in
the current and partly in the next part (the two parts are walked separately,
`subsumptionindex.cc:283-297`), which would be the one unsound case. If the
next part becomes empty, the result `(N, ∅)` is the universal clause `N`:
sound because every position has a successor. ∎

**Theorem C.** With `--FSR`, Theorems A and B and the termination results of
section 3.7 hold as without it.

*Proof.* Theorem B: Lemma 5. Theorem A: its hypotheses are E1 to E3 for the
final `A`; E1 and E2 are Lemma 1, whose proof covers FSR (the conclusion `R`
of an inference is represented by `R' ⊑ R`); E3 is about loop searches on the
final `A`, which do not use FSR, and whose correctness (Lemma looprestrict)
needs of `A` only that it is saturated up to redundancy, wherever its clauses
came from. Termination: FSR only shortens a clause before it is stored, and
Theorem 8 is about loop mode, where there is no FSR. ∎

In the terms of saturation theory: FSR replaces a clause by a proper
subclause that is entailed by the clause set. The subclause is smaller in the
clause ordering and makes the original redundant; the redundancy notion used
throughout ("the conclusion is subsumed") is preserved; and the temporal part
of the completeness proof (restriction to a state, loop search, the model
construction) uses only that notion. There is no step in it that needs a
clause to have been derived by an *ordered* inference.

**If FSR were switched on inside loop search** (it is not): it would still be
correct. For a loop-mode clause `p = (N ∨ q, Q)` and `e = (N_e ∨ ¬q, Q_e)`
with `N_e ⊆ N`, `Q_e ⊆ Q`, the result `(N, Q)` is not a consequence in the
ordered calculus, but at every state `u` at which `N` is false either `q` is
false and `p` is active with next part `Q`, or `q` is true and `e` is active
with next part `Q_e ⊆ Q`; so the restriction of the clause set to `u` stays
equivalent to the restriction of the input, which is what the proof of Lemma
looprestrict uses; saturation up to redundancy is kept as in Lemma 1; and
everything derived in an iteration, FSR results included, is rolled back with
it. The hypotheses are ordinary clauses of that iteration, so FSR by a clause
that depends on a hypothesis gives a clause that depends on it too, as every
resolvent does. What FSR in loop mode would change is the syntactic form of
the candidates: Lemma 6 uses that the current part of a conclusion is the
union of the current parts of its premises, which FSR on a current literal
breaks, so the termination proof of section 3.7 would have to be redone for
it (the answers would stay right; only Theorem 8 is at stake). (FSR on a
current literal by a universal clause of the main set is not available in
loop mode, since universal clauses are rewritten to next clauses there; the
left-hand-side check plays that role.) This paragraph is a paper argument;
no code exists to test, and I see no reason to write that code.

## 6. Question 4: proofs of unsatisfiability

TRP++ has no proof output as such today: each clause carries an information
string (parents, or the name of the rule), which `-r` and the traces of the
debug build print. The table below says what a proof log would need. A
refutation is a sequence of clauses over `AP+`, each justified from earlier
ones, ending in the empty clause. The checker must accept one non-classical
principle: the `w_l` are **defined** symbols, `always(w_l ⟺ ¬l ∧ next
sometime l)`. Adding definitions is conservative, so a refutation of `Φ` plus
definitions refutes `Φ`. Under the definitions every clause kind is an
entailment that a checker can test locally. Deleted clauses may be used as
premises for ever (they stay true), so the checker never needs to know what
was deleted.

| Step | Justification | What must be recorded | Recorded today? |
|---|---|---|---|
| Input clause | given | | yes |
| `aug U`, `aug S` | follow from the eventuality clause and the definition of `w_l` | `l`, `w_l`, the eventuality clause | by name only (`"aug U"`, `"aug S"`); the pairing `l ↔ w_l` must be output, the more so now that the name can carry a suffix |
| Resolvent (II, IU, UU, US, SS), including those made by the given-clause shortcut | one resolution step with the time shift of its rule | the two parent ids | yes (`"id1.id2"`) |
| FSR | Lemma 5: resolvent of the clause before FSR and clause `k` | `k`; the removed literal is determined | yes (`"+FSR(k)"` appended; the clause keeps its id, so the info line is a two-step derivation, to be replayed in order) |
| Single conclusion `¬w_l ∨ l ∨ C` of a BFS loop | needs the definition of `w_l` and a certificate: the whole returned list `L`, and for each `C' ∈ L` the two-slice entailment "`V_A`, `¬C'` now, the step clauses ⊨ next (`¬l` and some clause of `L` false)" | `l`; **all** clauses of `L` (also those whose conclusion was subsumed on arrival); optionally, instead of a SAT check, the loop-mode resolution derivations of the last iteration (each `C' ∈ L` from the step clauses, the universal clauses at the next moment and the hypotheses `next(C'' ∨ l)` for `C''` in the list before) together with that list: the stopping test, "every clause of the list before contains a clause of `L`", is a check by inclusion and turns these derivations into the entailment | **no**: the clause carries `"tres 1"` only; the loop list and its derivations are discarded at rollback |
| The same with `--relevant-loops=candidates` or `lhs` | **the same certificate works**: the returned list is inductive by itself (Proposition 4), so dropped candidates and deleted clauses need not be recorded; skipped and stopped searches add no clause | as above | no |
| "Loop in true": `¬w_l ∨ l` | the entailment "`V_A` now, step clauses ⊨ next `¬l`" | `l` | no |
| Single conclusion of a frame certificate `a` | `a` alone is not inductive; the certificate is the set `R` of all cubes at the levels above the empty one together with the top frame at that moment (Lemma fixpoint): for each `b ∈ R`, "`V_A`, `b` now, steps ⊨ next (`¬l` and some cube of `R`)" | `l`, the set `R` | **no** (`"frame"`) |
| Induction conclusion (`--induction`, `--induction-candidates`, `--induction-aug`) | the two unsatisfiability checks (i), (ii) of section 4 for the whole set `I` of one application | the application it belongs to; all clauses of `I` of that application, including any that were subsumed on arrival; the premise ids | partly: `"induction(<premise ids>)"`, the same string on every clause of one application. Sufficient if all clauses of an application are output; the three applications give different strings only if their premises differ, so an application number should be added |
| RR, lasso, pretest | add no clauses | | |

For every extension the conclusion is justified by a propositional
two-slice entailment (or a resolution derivation), so **no step is
unjustifiable**. Two remarks:

- The single conclusion (and the pair, and `dfk`) cannot be justified from the
  augmented *clause set* alone: it is not entailed by it. The checker has to
  know the definition of `w_l`, or at least `always(w_l ⇒ next sometime l)`,
  from which, with the certificate, the conclusion follows: a state with `w_l`,
  `¬l` and `¬C` would never reach `l`.
- For the entailment checks the checker may use all clauses derived so far as
  `A`. That is sound (they hold in `σ̂`) and needs no bookkeeping of
  deletions; a certificate that was valid for the prover's `A` stays valid for
  a larger set.

If the checker is to be free of SAT calls, the loop-mode derivations have to
be logged (cheap: they exist, with parent ids, until rollback) and the frame
search and the induction rule would have to emit their solver's proofs
(CaDiCaL can); otherwise one SAT call per certificate clause is enough.

## 7. Tests

All on a Linux machine, in `<bench>/rw/review_theory/` (scripts `fz.py`,
`endcheck.py`, `satcheck.py`, `tracecheck.py`, `canon.py`, `monotone.py`,
`big.py`, `bench.py`; copies in
`<work>/review/theory_work/`), with
the snapshot built there (`trp/bin/trp++`, `trp/bin/debug/trp++`). All runs
with `--no-lasso` unless said otherwise, so that the lasso thread cannot hide
a wrong answer of the prover.

**Generator.** Not the project's `fuzz_trp.py`. Classes:

- `many`, `compl`, `latch`, `plain`: 2 to 5 (or 6) propositions, 1 to 5
  eventualities whose literals are drawn from 1 to 3 propositions with random
  signs, so that shared and complementary eventuality literals are the rule;
  left-hand sides that mention other eventualities' literals; latches;
  initially triggered eventualities.
- `names`: the same with proposition names from pools such as
  `p, w_p, w_not_p, not_p, w_p_1, w_not_not_p, w_w_p`.
- `chain`: O2formula-like, 5 to 9 propositions: 2 or 3 eventualities whose
  literals set latches, each latch switches on a constraint over one or two
  frozen propositions, plus noise. In this class a candidate is dropped in 65%
  of the runs, a search is ended early in 54%, a pending-or-done clause is
  concluded in 16%.
- `mix` with `FZ_MINROUNDS=3`: only inputs on which the default run needs at
  least three rounds (for RR).

**Oracle.** My own: emptiness of the generalised Büchi product of states and
pending sets, by strongly connected components. It agrees with the project's
`clause_ref.ground_truth` on 1,500 inputs of the project's generator.

### 7.1 Answers against the oracle

Each input is run with 16 option sets, with the release and the debug build:
default; the combination; the combination with `--FSR`, with
`--loop-search=frames`, with frames and `--frames-budget=1 --frames-max-k=1`
(forces the fallback), with `--induction`, with `--induction-candidates`, with
`--loop-conclusion=both`, with `--FSR --induction --loop-search=frames`; with
`--relevant-loops=lhs` in place of `candidates`, alone and with
`--FSR --induction`; with `-s BFS`, alone and with `--FSR`;
`--induction-aug=all`; `--FSR` alone; and the combination with the lasso
thread on.

| Class | Inputs | Satisfiable / unsatisfiable (oracle) | Runs | Wrong answers | Limit, crash or assertion |
|---|---|---|---|---|---|
| mix of `many`, `compl`, `latch`, `names`, `plain`; up to 5 propositions before latches | 2,200 | 969 / 1,231 | 70,400 | 0 | 0 |
| `many`, up to 6 | 1,600 | 560 / 1,040 | 51,200 | 0 | 0 |
| `compl` | 1,800 | 642 / 1,158 | 57,600 | 0 | 0 |
| `names` | 2,800 | 1,590 / 1,210 | 89,600 | 0 | 0 |
| `chain` | 4,000 | 2,452 / 1,548 | 128,000 | 0 | 0 |
| mix, at least 3 rounds, up to 6 | 600 | 533 / 67 | 19,200 | 0 | 0 |
| all | 13,000 | 6,746 / 6,254 | 416,000 | 0 | 0 |

(I stopped these jobs to free cores for the later tests; the counts are those
of the last progress record of each job, a multiple of 200 inputs.)

No wrong answer, no failed assertion of the debug build (which checks, among
others: rollback restores the loop-search clause set; no clause deleted by
backward subsumption enters the active set again; with `--relevant-loops` a
returned loop adds a clause; the relevance query is in index order), no run at
the 10 s limit.

### 7.2 End states against Theorem A

For every "Satisfiable" answer the final clause set (`-r`) is read back and
E1 to E3 are tested by enumeration of all valuations of `AP+`: the initial and
universal clauses are jointly satisfiable; every state of `W_A` has a
successor; every input and augmentation clause holds in `A`; and
`Rel_l(A) ∩ H_l(A) = ∅` for every eventuality literal. (For E1 only its two
consequences used in the proof are tested.) This tests the *reason* for the
answer, not only the answer. A check of the checker: deleting one random
clause from a final set is noticed in 62% of 273 trials.

12,000 inputs (classes `many`, `compl`, `latch`, `plain`, `chain`, with plain
names so that `w_l` can be told from its name), release build:

| Options | "Satisfiable": end states that pass | that fail | "Unsatisfiable", as the oracle | Wrong |
|---|---|---|---|---|
| default | 5,410 | 0 | 6,590 | 0 |
| the combination | 5,410 | 0 | 6,590 | 0 |
| the combination, `--FSR` | 5,410 | 0 | 6,590 | 0 |
| the combination, `--loop-search=frames` | 5,410 | 0 | 6,590 | 0 |
| the combination, `--induction` | 5,410 | 0 | 6,590 | 0 |
| `lhs` in place of `candidates` | 5,410 | 0 | 6,590 | 0 |
| `lhs`, `--FSR`, `--induction` | 5,410 | 0 | 6,590 | 0 |
| the combination with `-s BFS`, `--FSR` | 5,410 | 0 | 6,590 | 0 |
| `--FSR` alone | 5,410 | 0 | 6,590 | 0 |

48,690 end states, all with E2, E3 and the two consequences of E1.

**E1 itself.** In a separate run (`satcheck.py`; 6,000 inputs, all classes
including `names`; default, `--FSR`, the combination, the combination with
`--FSR`, with `--induction --loop-search=frames`, with `lhs` and `--FSR`, with
`-s BFS` and `--FSR`) the final clause set of every "Satisfiable" answer was
tested for saturation directly: for every two of its clauses with
complementary leading literals and compatible kinds, the conclusion of II,
IU, UU, US or SS is a tautology or subsumed, in the sense of Definition subs,
by a clause of the set. All 20,601 final sets (2,943 inputs, seven option
sets) are saturated. This is Lemma 1 observed, FSR and the shortcut included.
(Deleting one derived clause from a final set is noticed in 113 of 273
trials.)

### 7.3 Loop certificates against Proposition 4

From the trace of the debug build (`-t "tempres loopsearch"`), for every loop
returned and the clause set it was found on: every loop clause is a
certificate (its falsifying states are in `H`, computed by reachability);
for BFS loops, the list is inductive by itself and contains every relevant
state of `H`; with `--relevant-loops` or frames, some relevant state
falsifies a loop clause (so the conclusion is new). For every "no loop"
answer on a clause set the trace shows: `Rel ∩ H = ∅`. A check of the
checker: removing one literal from one loop clause is noticed in 29 of 30
trials, and without the filter 73 of 222 returned loops contain no relevant
state, as the filter's authors report.

6,000 inputs (the same classes), debug build:

| Options | BFS loops checked (of them "loop in true") | Frame certificate sets checked | "No loop" answers checked | Runs with a failed check |
|---|---|---|---|---|
| default | 6,414 (1,879) | | 8,621 | 0 |
| the combination | 4,302 (2,028) | | 3,906 | 0 |
| the combination, `--FSR` | 4,302 (2,046) | | 3,906 | 0 |
| the combination, `--loop-search=frames` | | 4,302 | 3,186 | 0 |
| the same with `--frames-budget=1 --frames-max-k=1` | 1,203 (136) | 3,130 | 3,552 | 0 |
| `lhs`, `--FSR`, `--induction` | 4,299 (2,055) | | 3,899 | 0 |
| the combination with `-s BFS` | 4,302 (2,028) | | 5,378 | 0 |

32,254 loops and certificate sets, 32,448 "no loop" answers. ("No loop"
answers given between the induction rule and the first dump of the clause
set are not checked here, because the trace does not show the clause set
they were given on; the end-state test covers the final round.)

### 7.4 Canonical candidates and decreasing iterates (Theorem 8)

From the same traces, for every iteration of every breadth-first loop search
on a clause set the trace shows: the minimal clauses of the candidate list
are compared with `min(U(L)) \ D` computed independently from the clause set
and the list before (all minimal sets of current-state literals that select
step clauses whose next parts, with the universal clauses and the hypotheses,
are unsatisfiable; by enumeration over the states of `W_A`). A check of the
checker: with the wrong `D` (the filter's, for a search without the filter)
197 iterations of 80 inputs disagree; with the right one, none.

5,000 inputs, debug build:

| Options | Searches | Iterations compared | Minimal candidates differ from `min(U(L)) \ D` |
|---|---|---|---|
| default | 12,206 | 19,268 | 0 |
| `--relevant-loops=candidates` | 11,186 | 14,263 | 0 |
| the combination | 3,451 | 3,500 | 0 |
| `lhs` in place of `candidates`, `--FSR` | 3,407 | 3,409 | 0 |

In two separate runs (1,800 inputs of class `chain`, 4,000 of the mix;
default, the combination, and the combination with `lhs`) the sets
`Z(L⁺_k)` were computed for every iteration of 25,679 searches: no search has
an iterate that is not inside the one before (Theorem 8(1)). In the second
run 3,490 searches reach two equal consecutive iterates; 3,221 of them stop
at once, 269 need one more iteration, none needs more (Theorem 8(2): the
extra iteration is real, and one is enough).

### 7.5 Benchmarks

The 179 formulas of `rep_sample.txt`, 20 s of CPU each, four arms: the
combination (release), the combination with `--FSR` (release), the
combination (debug build, for its assertions on problems of real size), the
default (release); answers compared with LS4's
(`scratchpad/lsall_all.csv`).

| Arm | Satisfiable | Unsatisfiable | At the limit | Answers compared with LS4 | Disagree |
|---|---|---|---|---|---|
| default, release | 83 | 21 | 75 | 103 | 0 |
| the combination, release | 87 | 34 | 58 | 117 | 0 |
| the combination with `--FSR`, release | 87 | 33 | 59 | 117 | 0 |
| the combination, debug build | 65 | 31 | 83 | 93 | 0 |

716 runs, 430 answers compared with LS4, no disagreement with LS4 or between
arms, no failed assertion, no crash. (The machine was shared, and the limit
is short: the counts say nothing about speed beyond "the combination solves
18 formulas the default does not and loses one, `rozier/.../P0.5N3L70_2`".)

The regression suite (`suite_opts.py`, answers against `tests/snapshot.jsonl`):
with the combination 47 of 48 answers as in the snapshot, the 48th
(`FO/5/ring5`) beyond the suite's time limit; run on its own it answers
Unsatisfiable after 159 s (68 s in the snapshot for the default; loaded
machine). With the combination and `--FSR`: 48 of 48.

### 7.6 Larger random inputs, without an oracle

5,800 inputs too large for the brute-force oracle (`big.py`: chains with 4 to
7 eventualities over 11 to 18 propositions, and the other classes with 8 to
12 propositions), each with seven option sets (default; the combination; with
`--FSR`; with `--loop-search=frames`; `lhs` with `--FSR --induction`; the
combination with `-s BFS`; `--FSR` alone) and both builds: 81,200 runs, every
one answered within 20 s, 2,396 inputs satisfiable and 3,404 unsatisfiable by
all fourteen runs alike. No input on which two runs differ, no failed
assertion.

### 7.7 Inputs by hand

`tests/regression_waiting_name_{1,2,3}.in`,
`tests/regression_wrong_sat_{1,2}.in` and
`doc/pdr/counterexamples/{pretest_unsound,wrong_sat_1,wrong_sat_2}.in` give the
expected answer with the debug build under: default; the combination; the
combination with `--FSR --induction --loop-search=frames`;
`-s RR --induction-aug=pending --relevant-loops=lhs --FSR`.

No counterexample input exists to include: I found none.

## 8. Remarks (none is a wrong answer)

1. **An unreachable path to an unjustified "Satisfiable".** `search.h:562-568`:
   if the frame search returns certificates and the saturation that follows
   reports nothing new, the code prints a warning and goes on; if nothing else
   is new in the round, the answer is "Satisfiable" although Goal did not
   return quiet for that literal. By Theorem goal (progress) this cannot
   happen: the source of a certificate falsifies its single conclusion. But
   the proof of that depends on the frame solver and the main clause set
   agreeing, and the code's reaction to a disagreement should not be an
   answer. Make it an error, or fall back to breadth-first search for that
   literal in that round. The corresponding case for the filtered BFS search
   is an assertion (`search.h:558-561`) and, unlike this one, harmless in a
   release build: Proposition 4 gives E3 without the progress claim.
2. **Termination of loop search is not open any more** (Theorem 8). The
   comment `loopsearch.h:134-136` and the row "Termination of a single loop
   search" of the proofs document can be replaced by it; the semantic test F1
   is not needed for termination (it would save the one extra iteration that
   the syntactic test needs after the iterates are stable).
3. **The proofs document does not cover the filtered search.** Theorem bfs(3)
   ("a returned list describes exactly `H`") is false for it; what holds is
   Proposition 4. Corollary bfscert survives (Entry, Avoid, Close hold for a
   post-fixpoint). The comment at the top of `loopsearch.h` has the right
   argument; I suggest moving Lemma 3, Proposition 4 and Lemma 6 to Theorem 8
   into the document.
4. **Initiation in the induction rule** is checked for initial states that
   have a successor (section 4). Sound; the comment and any certificate format
   should say so.
5. **The induction rule's result depends on the clock** (`budget / 4` for the
   candidate pass, deadlines for the check, `inductionrule.h:1112, 1300-1306`):
   on a loaded machine a run can conclude fewer clauses than another run on
   the same input. Answers are unaffected (Theorems A and B hold for whatever
   is concluded), but counts and times of two runs can differ, which matters
   for the regression snapshot and for benchmarking once
   `--induction-aug=pending` is a default.
6. **Proof output** (section 6): loop conclusions and frame certificates carry
   no certificate today, and the name of `w_l` is no longer a function of `l`.
   If refutations are to stay checkable this has to be added before these
   options become defaults that every refutation goes through.
7. `results_relevant_loops.md`, section 3, point 5 ("a quiet round is then
   one in which every search said no loop") is right for the filter and is
   what the debug assertion checks; it is not needed for correctness, which is
   worth saying because the assertion is absent from release builds.

## 9. What I could not check

- I1 to I4 are read, not proved: `ResolutionIndex` retrieval, the trie walks
  of `SubsumptionIndex` and the attribute tables. The tests of section 7
  exercise them on small inputs and on 179 benchmark formulas, with the debug
  build's assertions; their consequence E1 was observed directly on 20,601
  final clause sets (section 7.2), and the consequences of I4 on 40,440
  loop-search iterations (section 7.4).
- `--loop-search=frames`: the frame lemmas of the proofs document were read,
  not re-proved; the implementation was read once.
- The lasso search (its encoding and its "Satisfiable" answers), the LTL
  front end and the parser were outside this review.
- Behaviour at time and memory limits (the induction budget running out in
  the middle of a pass, the frame budget on large problems) was exercised only
  as far as the 20 s benchmark runs do.
- The inputs checked against the oracle or by enumeration have at most 9
  propositions and 5 eventualities; the brute-force checks cannot go further.
  Larger inputs (section 7.6) and the benchmarks are only compared between
  option sets and with LS4.
