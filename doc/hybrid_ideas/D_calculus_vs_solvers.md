# D. The calculus of TRP++ against the fastest LTL solvers: what is still missing

Review of 21 December 2026, working tree of branch `frame-search`. Read first:
the brief, reviews A, B, C, the two result files, the proofs document and the
two literature reports. This file does not repeat their proposals; where one of
them is the right answer to a gap, it says so and adds only what the comparison
contributes.

Status marks used throughout:

- **[source]**: what a paper or a tool's source code says (link given). Paraphrased; no quotations.
- **[code]**: checked by me in the TRP++ working tree or in the LS4 source
  (`<work>/ls4src`, read only, not built).
- **[ran]**: a run of `bin/trp++ --no-lasso` of at most 2 s on a hand-made family
  (`<work>/check/`).
- **[proved]**, **[sketched]**, **[open]**: my own argument, in decreasing strength.
- **[conjecture]**: my expectation, untested.

Nothing in the repository was changed except this file.

## 1. Verdict

No large trick is missing. Read at the level of the calculus, every fast tool
is made of four ingredients, and TRP++ now has a counterpart of each: backward
regions from which a goal is unreachable, learnt from cores and kept in levels
(Aalta's core sequences, LS4's layers, IC3 frames: the frame search and
breadth-first loop search); exclusion of such a region for good (LS4's Leap,
rlive's shoals: the loop conclusion); forward reachability from the initial
states (IC3, LS4's initial labels: the induction rule); and a search for one
lasso (BMC, Aalta, BLACK, LS4's model repetition: the lasso thread, and R1 of
review A, which is rlive almost exactly). What separates TRP++ from all of them
is not a rule but a regime: **they never saturate**. They derive the dead-end
clauses and the regions that one candidate model runs into, and they answer
Satisfiable with a model, never with a proof that every waiting state can reach
its goal. That regime is expressible inside the oracle contract (Section 4,
D4), but LS4's own results bound its gain on the 88 open formulas at about 8.
Three smaller things are genuinely absent and are stated as rules below:
variable elimination on SNF input (measured on TRP++ by Suda, on by default in
LS4, so the LS4 comparison in the brief is confounded by it); a counting
conclusion, which is k-liveness run inside the induction engine; and a
stabilization literal, the stabilizing constraints of k-liveness and the arenas
of FAIR turned into an extension rule. I checked the last one by hand: it does
what the theory says (rounds drop from n+1 to 2) and gains no time on the toy
family, so it is a candidate, not a recommendation. For phltl only
the counting conclusion is a candidate, on thin evidence (Section 6, correction).

## 2. Which tools are fastest, and how good the evidence is

| Claim | Evidence | Strength |
|---|---|---|
| On the Schuppan-Darmawan set (7,446 formulas, 60 s), unsatisfiable formulas solved: nuXmv IC3 with k-liveness 620, Aalta v2 617, nuXmv incremental BMC 356, LS4 335, Aalta v1.2 309, TRP++ 307. Unsolved in total: Aalta v2 79, nuXmv IC3-klive 126, LS4 463, TRP++ 2,428. | [source] [Li, Zhu, Pu, Vardi 2015](https://arxiv.org/abs/1507.02519), Table 1 and Section 5 | One study, by Aalta's authors, eleven years old; TRP++ ran with `-sBFS -FSR` on SNF from LS4's translator. Today's TRP++ leaves far fewer open (brief: 88 of the hard formulas still open at 600 s), so the TRP++ column is obsolete. The order of the others has not been re-measured by anyone I could find. |
| Per family in the same table (unsolved; LS4 / TRP++ / BMC / IC3-klive / Aalta v2): lift 27 / 254 / 26 / **5** / 18; amba 92 / 102 / 7 / 8 / **4**; genbuf 30 / 120 / 11 / 13 / **4**; O2formula 35 / 41 / 28 / 7 / **0**; phltl 27 / 29 / 15 / **11** / 13; rozier/counter 62 / 44 / 64 / 65 / **40**; trp/N12x 52 / 735 / 58 / **0** / **0**. | same | same. Useful as a map of which algorithm wins where: forward IC3 with counting on lift, model search on amba and genbuf, formula structure on O2formula. |
| BLACK beats nuXmv's SBMC mode; against nuXmv k-liveness and Aalta it is better on satisfiable and worse on unsatisfiable formulas, which its authors put down to the cubic size of the termination encoding. | [source] [Geatti, Gigante, Montanari, Venturato, JAR 2024](https://doi.org/10.1007/s10817-023-09691-1), Section 6.1 (4,181 formulas, 5 min) | Recent, but the paper gives plots, not counts; I could not extract numbers. |
| LS4 solved 3,583 of 3,723 at 300 s against 2,582 for trp++; with variable and clause elimination 3,596 and 2,638. | [source] [Suda 2013](https://arxiv.org/abs/1306.5539) | Old; by LS4's author; trp++ of 2013. |
| Hardware liveness (223 HWMCC'15/'17 benchmarks, 1 h): rlive with dead-state pruning 159 solved (66 proved, 93 refuted); k-liveness with BMC 146; L2S 139; k-liveness 138; k-FAIR 124; FAIR 82 (IIMC) and 66 (nuXmv). rlive's lead is largest on refuted properties, i.e. where a lasso exists. | [source] [Xia, Cimatti, Griggio, Li, CAV 2024](https://es-static.fbk.eu/people/griggio/papers/cav24.pdf), Table 2 | Recent, one group, all algorithms on one code base (nuXmv), which is the fair way to compare algorithms. |
| HWMCC'25 brought back a bit-level liveness track: nuXmv 220 solved, super-prove 182; two entrants. | [source] [HWMCC'25](https://hwmcc.github.io/2025/) | Current, but says nothing about algorithms; rIC3 ([Su et al. 2025](https://arxiv.org/abs/2502.13605)), the safety winner, has no liveness engine in its paper. |

What follows from this for a temporal resolution prover:

- **LS4 is the closest relative, not the fastest tool.** On unsatisfiable
  formulas it was level with TRP++ in 2015 and far behind IC3 with k-liveness
  and Aalta v2.
- **On the unsatisfiable side the best algorithms are forward** (IC3 from the
  initial states, with counting) **or core-guided backward** (Aalta v2). TRP++
  has both directions since the induction rule.
- **On the satisfiable side every winner searches for one model.**
- I found **no new propositional LTL satisfiability solver from 2024 to 2026**.
  The new work is in liveness model checking: rlive, its infinite-state version
  ([CAV 2025](https://link.springer.com/10.1007/978-3-031-98668-0_11)) and its
  certification ([Sindoni, Griggio, Tonetta 2025](https://link.springer.com/10.1007/978-3-032-04167-8_21)).
  Absence of search results is weak evidence (Section 6).

## 3. The mapping

### 3.1 Tool by tool

Notation as in the proofs document: database A, states W, relation T, region
H_l (no path of positive length to l), relevant states Rel_l (w_l true, l false).

| Tool | What a state, clause or label denotes | What is learnt, and from which direction | Eventualities | Kept between iterations | Termination | Counterpart in TRP++ | Gap |
|---|---|---|---|---|---|---|---|
| **LS4** [code] [source: [Suda 2013](https://arxiv.org/abs/1306.5539), Section 3] | A model is cut into blocks, one per visit of the single goal. A layer k of a block holds clauses true in every state exactly k steps before that block's goal (label (\*,k)); clauses that used an initial clause belong to block 0 only (label (0,k)); clauses that used neither are universal (label (\*,\*)). | Forward explicit search: one SAT call per step under the previous state as assumptions. On a conflict the final conflict clause over those assumptions is learnt into the layer of the predecessor, tagged with the goal block it depends on. No literal dropping beyond the core, no pushing. | All eventualities are made unconditional with a tracking variable t (its two clauses are literally `aug U` and `aug S`) and merged into one goal `master` by a round flag s per eventuality; five clauses each (`core/Trp2Spec.cc`, lines 493-549). | Layers within a block. When a Leap strengthens the goal, the last block and every clause tagged with it are thrown away (`invalidateMarkersInLowBlocks`, `delete blocks.last()`). | Unsatisfiable: an empty clause whose label is universal, initial only, or a single distance to one block's goal; or two layers of block 0 with the same clause set. Satisfiable: a state equal to a state of a lower block. Leap: two layers of the last block with the same clause set; the clauses of one of them become goal clauses. | t = w_l. Layers = frame levels (but exact distance, not "within k"). Universal learnt clause = a universal clause step resolution would derive. Leap = the temporal resolution rule in its unconditional (`dfk`) form. Initial labels = initial clauses and the induction rule. Model repetition = lasso. | Derives dead-end clauses and layers lazily, for visited states only (D4). Default preprocessing by variable elimination (D1). No counterpart needed for the merged goal (3.3). |
| **Aalta v2** [source: [Li et al. 2015](https://arxiv.org/abs/1507.02519), Section 4 and Appendix C] | A state is a set of subformulas still to be satisfied; a SAT call on its next-normal form gives a successor. | Explicit depth-first search. Explored states are blocked. When an Until is postponed by every successor, a minimal core S1 explains why; the search asks for a successor avoiding S1, gets a core S2, and so on; when the conjunction stops shrinking, the Until is postponed for ever and the state is dead. | An obligation set, refilled when it becomes empty: the rounds of the model existence proof. | Blocked states; the core sequence for the current obligation. | Lasso when the obligation set empties twice at the same state; unsatisfiable when the initial state is dead. | The core sequence is Loop(x) of the frame search (cores at increasing levels until a fixpoint), and the merge of Williams and Konev 2013. The obligation set is the round structure of Theorem `model` and of R1. | Nothing in the calculus. Its strength on O2formula comes from formula structure that SNF hides (R5 of review A recovers it). No proofs. |
| **BLACK** [source: [Geatti et al. 2024](https://doi.org/10.1007/s10817-023-09691-1)] | A branch prefix of Reynolds' one-pass tableau, unrolled to depth k in one SAT formula. | Nothing temporal is learnt; CDCL clauses of the unrolling. | Requests carried along the branch; LOOP accepts a fulfilled repetition, PRUNE rejects a repetition that fulfilled nothing new. | The incremental solver. | Unsatisfiable when the unrolling with the PRUNE constraint is unsatisfiable at some k. | Lasso thread for LOOP. PRUNE has no counterpart. | Does not transfer (5.2). |
| **nuXmv, IC3 with k-liveness** [source: [Claessen and Sörensson 2012](https://cs.utexas.edu/~hunt/FMCAD/FMCAD12/013.pdf)] | IC3 frame i: a clause set true in all states reachable within i steps from the initial states, in the product with a counter of fairness events. | Forward: inductive clauses relative to frames, generalised by dropping literals. | One fairness signal; proves it can occur at most k times, for k = 0, 1, 2, ...; frames kept when k grows. Preprocessing finds stabilizing constraints. BMC in lockstep finds lassos. | Frames across k. | An inductive invariant for some k. | Forward IC3 = induction rule (targets: single literals and pending-or-done clauses). The bound k = the number of rounds (3.2). | The counter itself (D2). Stabilizing constraints (D3). |
| **FAIR** [source: as described in [k-FAIR, FMCAD 2018](https://www.cs.utexas.edu/users/hunt/FMCAD/FMCAD18/papers/paper45.pdf) and in the rlive paper] | A skeleton: one state per fairness condition; reachability queries between them. | Global reachability assertions and walls (inductive sets that a fair cycle cannot cross). | One skeleton state each. | Assertions and walls. | No skeleton left. | Reachability assertions = induction rule. Skeleton = boundary states of R1. | Walls (D3 is the form they take in SNF). |
| **rlive** [source: [Xia et al. 2024](https://es-static.fbk.eu/people/griggio/papers/cav24.pdf), Algorithm 2] | A stack of fair states, each reached from the successors of the one below. | When the top state cannot reach a fair state again, the invariant of the failed reachability query is a shoal: a set closed under successors that no counterexample can enter. Shoals are conjoined to the transition relation for good. Dead-state pruning adds states whose successors all lie in shoals, by one SAT call and a core each. | One fairness signal. | Shoals. The IC3 lemmas of a level could be reused; the authors report no clear gain from it. | Lasso when the top state is already on the stack; property proved when no fair state is reachable outside the shoals. | **This is R1 of review A.** Shoal = certificate, concluded as a loop conclusion. Dead-state pruning = the Dead rule, which saturation performs wholesale. Target restricted to fair states with a successor outside the shoals = what the saturation after a loop conclusion derives. | None in the calculus. It is the published evidence for R1 (5.1). |
| **Spot, pltl, Leviathan** | Automaton states; tableau nodes. | Nothing learnt. | Acceptance sets; tableau eventualities. | - | Emptiness; closed tableau. | None. | Do not transfer; only formula rewriting could, and that belongs to the clausifier (Section 6). |

### 3.2 Aspect by aspect

| Aspect | Fast tools | TRP++ today [code unless marked] | Missing? |
|---|---|---|---|
| Normal form | LS4: one unconditional goal. nuXmv: tableau variables plus one fairness signal. | SNF with conditional eventualities, one waiting literal per eventuality literal; `--loop-conclusion=dfk` gives unconditional goals `not w_l`. | No (3.3, point 1). |
| Preprocessing | LS4: bounded variable elimination and subsumption on the labelled clause set, default on (`opt_elimination`, `core/Main.cc:59`). Hardware tools: circuit simplification. | For LTL input only, and for names only: `top`, `alias`, `inline`, pure names (`src/ltl/reduce.cc`). SNF input, which is what every benchmark run uses, goes to the prover untouched (as far as I can see in `src/main.cc`, the reducer is reached only through the translation). | **Yes: D1.** |
| Safety part | Lazy: a dead-end clause is derived when a state without successor is met. | Eager: ordered resolution to saturation; then no state of W has a dead end (Lemma `restrict`). | **Regime, not rule: D4.** |
| Direction of liveness reasoning | Backward from the goal (LS4 layers, Aalta cores) or forward with a counter (k-liveness). | Backward (loop search, frames). Forward only for safety (induction rule). | Forward liveness: **D2.** |
| What a liveness conclusion is | LS4: goal clauses (prunes goal states). rlive: a constraint on all states. k-liveness: nothing until the final invariant. | A universal clause over all waiting states. | No. Stronger per application than Leap on non-goal states (3.3, point 4). |
| Generalisation | IC3: literal dropping by relative induction, pushing. LS4: core only. | Frame search: core, `generalize`, push to the highest level (`framesearch.h`, `block`). BFS: none needed, it computes H exactly; I3(b) of review B is the compression. | No. |
| Several eventualities | Merged into one signal (LS4, k-liveness, rlive), or one skeleton state each (FAIR), or an obligation set (Aalta). | One at a time, in DFS, BFS or round-robin order; the waiting literals carry the interaction. | No rule missing. Order heuristics: C6 of review C. Rounds of a counting kind: **D3.** |
| Reuse between searches | LS4 discards layers at every Leap. IC3 keeps frames across k. | Frames are kept across searches and rounds (Lemma `frameops`(3)); BFS levels are not (C3, R6). | No. TRP++ is ahead of LS4 here. |
| Ordering and selection | None (CDCL). LS4's markers are never resolved upon. | Atom order by symbol id; waiting literals are created last, so they are maximal (`symbol.h`, `waitingliteral.h`). | Not a rule; one observation in 5.3. |
| Redundancy | Subsumption inside frames; SAT entailment. | Forward and backward subsumption, optional FSR, the relevance filter. SAT-entailment (I3, report rank 7) was proposed here; for derived clauses it is now built in (`G_clause_shortening.md`). | No new criterion found. |
| Termination | Frame or layer equality; a model. | Saturation and a quiet round; a lasso from the helper. | No. |
| Proofs | LS4, Aalta, BLACK: none. nuXmv: an invariant of the product with the counter ([Griggio, Roveri, Tonetta 2021](https://iris.unitn.it/bitstream/11572/311268/1/Griggio2021_Article_CertifyingProofsForSAT-basedMo.pdf), not re-read). HWMCC'25 demands witnesses for lassos only. | Resolution steps plus loop conclusions with certificates plus induction certificates. | No. TRP++ is ahead of every LTL tool here. |

### 3.3 Where LS4's calculus differs from ours, point by point

All of this is [code] for LS4 (`core/Main.cc`, `core/Trp2Spec.cc`) and
[source] for the label semantics ([Suda 2013](https://arxiv.org/abs/1306.5539),
Definitions 3 to 5). I could not obtain the LPSup report itself (Section 6).

1. **One goal.** For each eventuality `D or sometime l` LS4 adds t with
   `D or l or t` and `not t or next(l or t)`, a flag s with
   `not s or not t or next(s)`, and for the new proposition `master` the clauses
   `not master or s` and `not s or next(not master)`; the only goal is `master`.
   So `master` can hold only one step after every flag is down, and a flag goes
   down only when its eventuality is not pending. *In our terms:* t is w_l;
   `master` is "a complete round", the object the proof of Theorem `model`
   builds. *Transfer:* no. A resolution-based loop search for `master` would
   work in the product with 2m monitor bits and to a depth that is the sum of
   the distances; the nesting of fixpoints is the same as with rounds. It suits
   a search that never enumerates the product, not a saturation.
2. **Labels are distances to the goal, with models normalised** so that the
   designated goal visits form an arithmetic progression K, K+L, K+2L, ... .
   A clause labelled (\*,k) holds at every time t with t + k = K + sL.
   *In our terms:* the models of layer k over-approximate the states with a path
   of length exactly k to a goal state; TRP++'s L_k has as models the states
   with a path of length 1..k. *Transfer:* no. The "within k" sets are monotone
   and converge; the exact sets only become periodic.
3. **Initial labels.** A clause that depends on an initial clause is valid for
   block 0 only. This is bounded forward reasoning from the initial states
   inside the calculus. *In our terms:* TRP++ uses initial clauses at time 0
   only, and gets forward facts from the induction rule. Review B found the
   cases where this matters (pending-or-done); nothing further.
4. **Leap strengthens the goal, the loop rule prunes states.** When two layers
   have the same clauses, the clauses of a layer at a multiple of the period
   become goal clauses: infinitely many goal visits may be assumed to satisfy
   them. For an unconditional goal our conclusion says that *no* state lies in
   H; Leap says that designated goal states lie in one residue class of exact
   distances. On goal states Leap can be stronger, on all other states ours is.
   Both need the same number of applications on chains (argued, not run, on
   the family of D3: a goal state that can be followed by j more goal visits
   survives j Leaps and j of our rounds). *Transfer:* no gain.
5. **Liveness conclusions never enter the universal clauses.** LS4's transition
   relation changes only by dead-end clauses; goal clauses live in the goal
   solver. TRP++ adds loop conclusions to the main set and saturates. This is
   the cost seen on O2formula at large n (results file: the saturation of
   n-literal conclusions dominates). *Transfer:* not as a rule. Delaying the
   saturation needs the next point.
6. **Dependency tags.** Every learnt clause carries the set of goal blocks and
   the initial marker it depends on; a clause with no tag is universal.
   TRP++'s loop-mode saturation has no such tag: a clause with empty next part
   is a loop candidate whether or not a hypothesis was used. *At a saturated
   database the tag would carry no information* (review B, Section 2: forward
   facts are void there), which is why TRP++ never needed it. It is needed
   exactly in the regime of D4.
7. **No saturation, no generalisation.** LS4 learns the final conflict of one
   SAT call and nothing else. That is weaker than the frame search (which
   generalises and pushes) and explains why LS4 is not strong on unsatisfiable
   formulas (Section 2).

## 4. The missing tricks, ranked

Ranking is by evidence first, then cost. None is measured on the ATVA set.

| # | Trick | From | Kind | Status | Expected reach |
|---|---|---|---|---|---|
| D1 | Variable and clause elimination on SNF input | LS4 / Suda | preprocessing rule, deletion criterion | sound and proof-preserving [proved]; measured on trp++ in 2013 [source] | initial saturation everywhere; LS4 comparison becomes fair |
| D2 | Counting conclusion | k-liveness | rule with a certificate, concludes the empty clause | sound [proved]; complete as a rule only in its round form [sketched]; gain [open] | unsatisfiable lift, perhaps phltl |
| D3 | Stabilization literal | k-liveness, FAIR | extension rule | sound, complete, terminating [proved, given Theorem `hybrid`]; mechanism [ran]; gain [open] | problems whose rounds count latch changes |
| D4 | Unsaturated rounds: dead-end clauses and certificates before the saturation ends | LS4, rlive | search strategy inside the oracle contract | sound [proved from existing lemmas]; stand-alone completeness [sketched] | at most what LS4 solves: amba_cl |

### D1. Variable and clause elimination on SNF input

This is rank 2 of the report *SAT solvers for temporal resolution*, so it is
not new. The comparison adds two facts that change its priority.

- [code] LS4 runs it by default (`-simp`, default true, `core/Main.cc:59`,
  `analyzeSpec`). Every LS4 number in the brief and in `lsall_all.csv` is LS4
  **with** elimination against TRP++ **without**.
- [code] TRP++ eliminates only names, and only when it translates an LTL
  formula itself (`src/ltl/reduce.cc`). The benchmark files are SNF from the
  legacy translator and reach the prover as they are.

**Rule (Elim).** Let p be a proposition that is not an eventuality literal's
proposition and that occurs in no clause both in the present and under `next`
(Suda's experimental side condition; his general condition, at most one
occurrence of p per clause, needs clauses that span three moments and leaves
SNF). Let N_p and N_notp be the clauses with p and with not p. Replace
N_p and N_notp by their non-tautological resolvents on p, taken without the
ordering restriction, if every resolvent is again a clause of SNF (an initial
clause against the present part of a step clause is not, for example) and the
number of clauses does not increase. Subsumed clauses are deleted as now.

**Soundness, completeness, termination.** [proved] The resolvents are
consequences, so a refutation of the reduced set is a refutation of the input:
the proof gets the elimination resolvents as ordinary resolution steps at its
top and is otherwise unchanged. The deletion of the parents is not an
equivalence, only equisatisfiable (Davis-Putnam), so: do it on the input,
before augmentation and before any rule that mentions p; the answer Satisfiable
by saturation stays correct; a model for the original clauses needs the usual
reconstruction of p, or simply give the lasso thread the unreduced clauses, as
`makeLassoProblem` is called before the prover anyway. The guard rail of the
proofs document (nothing but entailed clauses may touch waiting literals) is
respected because no waiting literal exists yet. Termination: each step removes
a proposition.

**Where.** Generalise `Reducer::eliminate` in `src/ltl/reduce.cc` from names to
every proposition that meets the side condition, and call it on the SNF path
in `src/main.cc` behind an option; unsat-core mapping (trp++uc style) must be
able to switch it off.

**Families and why.** [source] Suda: 39% of variables and 32% of clauses
removed on 3,723 problems, at most 0.3 s; trp++ 2,582 to 2,638 solved;
forobots total time 1,198.8 s to 194.2 s; the trp family slightly worse
(364 to 359). [conjecture] Most of that was translator names; with SNF from the
new clausifier less remains. The formulas that die in the initial saturation
(hard set: 130 lift, 68 genbuf, 17 amba by review B's count) are where a
smaller input matters.

**Cost.** Small to medium; the code exists for names.

**Cheapest refutation.** No prover run: a script over the benchmark SNF that
applies the side condition and the no-growth test and reports the share of
propositions eliminated per family, once on the legacy SNF and once on SNF from
`bin/ltl2snf`. If the second share is under about 5% outside names, drop it.
Independently: rerun LS4 with `-simp=false` on `unsolved88.txt` to see how much
of LS4's lead is preprocessing.

### D2. The counting conclusion (k-liveness as a rule)

**Source.** [Claessen and Sörensson 2012](https://cs.utexas.edu/~hunt/FMCAD/FMCAD12/013.pdf):
a fairness signal that must occur infinitely often is refuted by proving, with
an incremental safety checker, that it can occur at most k times.

**Statement.** Let A be the current database (after augmentation), e an
eventuality with goal l and waiting literal w, and r = `not w or l`. For k >= 0
let Count_k(A, r) be the transition system of A extended by latches
c_1, ..., c_{k+1}, all false initially, with c_i' = c_i or (c_{i-1} and r),
c_0 = true (r read in the current state).

> **(Count)** If there is a clause set I over AP+ and the latches with
> Init |= I, I and T_Count |= I', and I |= not c_{k+1}, conclude the empty clause.

Round form, for eventualities with goals l_1..l_m: replace r by "a round was
completed", with a token that moves from j to j+1 when r_j holds; same rule.
Clauses of I that mention no latch are conclusions of the existing induction
rule and may be exported as universal clauses.

**Soundness.** [proved] For a model sigma, the canonical expansion satisfies A
(Theorem `sound`), so it is a path of T_A from an initial state. In it r holds
infinitely often: if w(t) then l holds at some later time, and r holds there;
if not w(t), r holds at t. So some c_{k+1} becomes true on the corresponding
path of Count_k, against I. Hence no model. The argument never uses that A is
saturated, and it tolerates the canonical axioms c1 to c3 of review B in the
engine (they hold on the canonical expansion).

**Completeness, termination.** The rule is optional and only ever concludes the
empty clause from a sound premise, so the hybrid theorem is untouched; a budget
gives termination. As a refutation method of its own it is complete only in
the round form [sketched]: if the input is unsatisfiable, no path of T_A from
an initial state completes infinitely many rounds (such a path would be a
model, by the last paragraph of the proof of Theorem `model`, which needs no
saturation), and in a finite system that gives a bound k. With one eventuality
only it is incomplete.

**Proof trace.** One step: empty clause, by (Count), with k, the eventuality
(or the round order), I, and the ids of the initial, universal and step clauses
used. The checker builds the latches itself and makes three propositional
checks. This is the shape of nuXmv's liveness certificates; LRAT for the three
checks is optional, as for the induction rule.

**Relation to what is there.** k = 0 says r never holds, i.e. w and not l is an
invariant, which the present targets could find only if cubes were targets.
For larger k there is no counterpart: the backward equivalent of k is the
number of rounds, each with its saturation. It competes with I2 of review B
(prove loop cubes unreachable); I2 produces clauses, this produces only the
answer.

**Where.** `src/temporal_resolution/inductionrule.h`: the latches are local to
the engine's solver (as review B proposes for the canonical axioms), the target
is the cube {c_{k+1}}, frames are kept when k grows (a lemma for k is a lemma
for k+1, since the system only gains a latch). `src/prover/search.h`: apply
after augmentation, and again after non-quiet rounds, within
`--induction-budget`.

**Families and why.** Unsatisfiable lift: in the 2015 table IC3 with
k-liveness leaves 5 lift formulas open where LS4 leaves 27 and Aalta v2 18
[source]; in the hard set 12 unsatisfiable lift formulas are open at 60 s with
94% of the time in loop search (review B's data). phltl: IC3 with
k-liveness solves 7 unsatisfiable formulas, LS4 4, TRP++ 3 (Table 3 of the 2015
paper). On unsatisfiable lift the same table has 34 for IC3 with k-liveness, 30
for Aalta v2, 22 for LS4 and 2 for the TRP++ of that time.

**Cost and risk.** Medium (the engine exists). The risk is of a different kind:
this is k-liveness embedded as a rule. It keeps proofs and it is a rule in the
sense of the brief, as the induction rule is, but its conclusions do not feed
resolution. If that is over the line, drop it; the comparison still shows that
forward counting is the one direction TRP++ has no counterpart for.

**Cheapest refutation.** No code: run nuXmv's IC3 with k-liveness on the
unsatisfiable formulas TRP++ still fails on (the 12 lift formulas, phltl,
O2formula from n = 200) at the same limit. What it does not solve, this rule
will not solve. If it solves fewer than about ten, drop the rule.

### D3. The stabilization literal

**Source.** [Claessen and Sörensson 2012](https://cs.utexas.edu/~hunt/FMCAD/FMCAD12/013.pdf),
Section IV: a signal x with x implies next x changes at most once, so every
trace eventually keeps x fixed, and a liveness proof may assume that; when the
analysis helps, it is through a much smaller k [source]. They took the idea
from FAIR's arenas. k-FAIR uses it as preprocessing.

**Statement.** Call a literal x *monotone in A* if the step clause
`not x or next(x)` holds in A (it is in the saturated set, or
V_A(x) and T_A and x and not x' is unsatisfiable).

> **(Stab)** For a set M of literals monotone in A and a new proposition s, add
> the step clause `not s or next(s)`, for each x in M the step clause
> `not s or x or next(not x)`, and the eventuality clause `always(sometime(s))`.

**What it does.** In an s-state no literal of M changes any more. So the region
H_l is larger on s-states than on W (fewer transitions leave them), the loop
rule concludes more there, and the new eventuality forces every model into the
s-states eventually. TRP++ has no other way to state a fact that holds only
from some point on.

**Soundness.** [proved] Extend the canonical expansion of a model by
s(t) := every x in M has the same value at all t' >= t, and
w_s(t) := not s(t). Each x in M is monotone along the expansion, because the
expansion satisfies A; so it changes at most once, and s holds from some time
on. Then the three kinds of clause hold: s is kept; under s a false x stays
false; s holds infinitely often. w_s is the canonical waiting literal of s
(not s now, s later). Every other case of Theorem `sound` uses only that the
trace satisfies the database and that waiting literals are canonical, so the
invariant "the extended expansion satisfies every clause" is kept by all rules,
including loop conclusions for the goal s.

**Completeness and termination.** [proved, given Theorem `hybrid`] After the
application the run is a run on the input Phi' = Phi plus the Stab clauses over
one more proposition. Phi' is satisfiable iff Phi is (one direction is the
paragraph above, the other forgets s), every clause derived before the
application holds in all models of Phi', and the rule is applied a bounded
number of times. So the theorem for Phi' gives the answer for Phi; the archive
bound is the one for the larger vocabulary.

**What part of the source is already covered.** k-liveness also uses: if x
implies the property after stabilization, assume x stabilizes to false. In
TRP++ this needs nothing: if x is monotone and x implies not l, the x-states
are closed and contain no l-state, so they lie in H_l and the loop rule
excludes them [proved, one line]. The stabilization of x itself is the part
with no counterpart.

**Hand check [ran].** Family (generator
`<work>/check/gen_therm.py`):
latches x_1..x_n in thermometer code, each monotone; l forces the next latch to
rise (`not l or not x_{i-1} or x_i or next(x_i)`); `not l or not x_n`;
`always(sometime(l))`. Unsatisfiable, because l can hold at most n times.

| n | base: rounds, resolvents, time | Stab, s largest in the order | Stab, s smallest in the order |
|---|---|---|---|
| 6 | 7, 115, 0.001 s | 2 rounds, 366, 0.001 s | |
| 20 | 21, 661, 0.001 s | 2 rounds, 9,284, 0.009 s | 2 rounds, 3,022, 0.003 s |
| 60 | 61, 4,381, 0.022 s | 2 rounds, 227,004, 1.54 s | 2 rounds, 50,602, 0.036 s |
| 200 | 201, 42,601, 1.44 s | not run | 2 rounds, 1,493,932, 1.39 s |

So the mechanism is as predicted: n + 1 applications of the temporal rule
become 2. And the price is as bad as it could be: 35 times the resolvents and
no gain in time at n = 200, and a loss of a factor 70 at n = 60 if s sits where
new symbols sit by default, at the top of the order. The new eventuality must
also be tried first (in DFS order a later one is never reached while an earlier
one still gives something). This family has the cheapest possible rounds, so it
is the worst case for the trade; the gain can only come where one round costs a
large loop search or a large saturation.

**Proof trace.** One extension step, stab(M), whose premises are the |M| step
clauses (ids, or the unsatisfiable check for each); a checker verifies that s
is new and that the added clauses have the three shapes. Everything after it is
ordinary.

**Where.** A new `src/temporal_resolution/stabilizationrule.h`, applied in
`Prover::search` (`src/prover/search.h`) after the first saturation (line 222)
and before `TemporalRule::preprocess` (line 252), so that the new eventuality is augmented with the
others; M from a scan of the active step clauses whose present part is the
complement of one literal x and whose next part is x. The symbol s needs a low place in
the order (reserve it before the input is read, or compare by a rank in
`proposition.h`); the eventuality must be first in the list.

**Families.** [conjecture] SNF with many names of `always` subformulas under
eventualities: every such name is a latch. Not O2formula in its present state:
there each loop search still returns the long cube next to the short one
`s and not d_i`, so the n-literal conclusions that dominate at large n stay
(R5 of review A is the cure there). Unknown elsewhere.

**Extension [sketched].** A literal y with `not s or not y or next(y)` holding
in A (monotone after stabilization: k-liveness, Lemma 2) may be added to M
later. The semantic definition of s then changes to a later point; clauses
already derived stay valid because the soundness induction can be replayed with
the new definition, every base clause being valid for it.

**Cost.** Small (about 150 lines and the order question).

**Cheapest refutation.** No prover run: count, per benchmark file, the step
clauses of the form `not p or next(p)` and take the rounds from the existing
profile CSVs. If fewer than about twenty unsolved or slow formulas have two or
more latches and five or more rounds, drop it. Second step, still no change to
TRP++: a script that appends the Stab clauses to those files (s declared first
in an `order` line) and the stock binary.

### D4. Unsaturated rounds (the regime of LS4 and rlive, inside the contract)

**Source.** LS4 [code]: a conflict that involves neither the goal nor the
initial marker is learnt as a universal clause; nothing is ever saturated.
rlive [source]: dead-state pruning by a SAT call and a core; shoals from failed
reachability queries; both on a transition relation that is never closed under
consequences.

**Statement.** A strategy, not a rule: when `saturate` exceeds a budget, run
the goal-directed search (and the walk of R1) on the clauses present, active
and passive, and add to the passive set

- **Dead**: `not a` for a cube a with a(x) and T(x,y) unsatisfiable (kind (ii)
  of the oracle contract). Operationally: a core of a successor query that
  contains no frame assumption and no goal literal. As an inference it is a
  hyper-resolvent of the core's step clauses and universal clauses with empty
  next part, i.e. a clause the saturation would derive;
- **loop conclusions** of frame certificates (kind (iii)), as now.

**What I checked in the proofs.** Lemmas `single`, `frames`, `frameops`,
`fixpoint` and Theorem `framesearch` use only the semantics of W and T and that
the database entails the augmentation clauses; none uses saturation. A state
without successor is in H trivially, so certificates remain certificates.
Saturation is used in exactly two places: Theorem `relevance`(3) and Theorem
`model`, i.e. for the answer Satisfiable. The brute-force checker of the proofs
document already runs databases with dead ends.

**Soundness.** [proved] By the cases (ii) and (iii) of Theorem `sound`, for T
built from any clauses the canonical expansion satisfies.
**Completeness, termination.** With the baseline as it is, Theorem `hybrid`
applies: these are bounded oracle phases. Without the baseline [sketched]:
every conclusion is false at the state that produced it (a dead state, or a
relevant state in its certificate), so W shrinks strictly and there are at most
2^n conclusions; between two conclusions the walk either closes a lasso, which
is checked against the input, or gets stuck; the empty clause follows from
Init and V unsatisfiable by II, IU, UU steps. This is the argument of R1 plus
one case.

**Proof trace.** Dead: premises are the core clauses; certificate is one
propositional unsatisfiability (LRAT), or a replay as SS and US steps as in
Remark `coreinference` with no hypothesis. Loop conclusions: as now.

**Where.** `FrameSearch::block` (`src/loop_search/framesearch.h`, the branch
after `solve(assumptions) == 20`): split the failed assumptions into state
literals and frame or goal assumptions; if the second part is empty, export the
clause instead of adding a frame cube. `FrameSearch::sync` must also read the
passive set. `ClauseSet::saturate` (`src/stl_tim/stl_tim.cc`) needs a budgeted
return; `Prover::search` the schedule.

**A free by-product.** At a saturated database such a goal-independent core
cannot occur (Lemma `restrict`). A debug assertion in `block` to that effect
tests the saturation code on every frame-search run, at no cost, today.

**Families, and the bound on the gain.** LS4 is, to a first approximation, this
strategy without generalisation, so its results bound what to expect [data,
brief]: on the 88 open formulas it adds amba_cl (8 of 8) and nothing on
genbuf_cl (0 of 12), O2formula and phltl beyond what TRP++ with invariants has.
amba_cl is also the target of R1 on the saturated set, where 7 of 8 first
saturations end. So D4 pays only if R1 fails for lack of a saturated set.

**Cost.** Large. **Cheapest refutation.** The LS4 column of `lsall_all.csv`,
which exists: list the formulas LS4 solves and TRP++ with `--induction
--induction-aug=pending` and the lasso does not. If they are the 8 amba_cl
formulas and little else, build R1 first and leave D4.

## 5. Already covered, or does not transfer

### 5.1 Covered: the comparison only adds evidence

| Trick in a fast tool | Where it is in TRP++ or in reviews A to C | What the comparison adds |
|---|---|---|
| rlive: depth-first stack of fair states, shoals, lasso on repetition | R1 (review A), not built as far as the result files show | rlive is R1 with one eventuality. Its evidence [source]: best of all liveness algorithms, mostly through refuted properties (93 to 97 against 85 for k-liveness with BMC and 35 to 37 for FAIR). Two details worth taking: it closes only on states of the current stack, and it reports that reusing IC3 lemmas between levels gave no clear gain, which agrees with the brief's finding on reuse. |
| Aalta's core sequence; LTLf conflict sequences; IC3 frames | Frame search | Nothing. Aalta's sequence stops at the same fixpoint test. |
| LS4's tracking variable; DFK | `aug U`, `aug S`; `--loop-conclusion=dfk` | The clauses are identical [code]. |
| Leap; shoals as global constraints | Loop conclusion (single clause) | 3.3, point 4. |
| Dead-state pruning; LS4's universal learnt clauses | Step resolution to saturation; Dead in the contract | Only the laziness differs (D4). |
| Forward reachability; LS4's initial labels; FAIR's reachability assertions | Induction rule, `--induction-aug=pending`, I2 | Nothing. |
| Property-directed use of a monotone signal (k-liveness, Section IV.B) | The loop rule itself | D3, "already covered" paragraph. |
| Aalta solving every O2formula | R5 (merging stable goals), pending-or-done | Confirms that the family is easy with the formula's structure in view. |
| BMC, obligation acceleration, model repetition | Lasso thread | Nothing; helper. |
| Frames kept across searches | Lemma `frameops`(3) | LS4 does not do it [code]. |
| Clause exchange with CDCL | Review B, Section 3.1: void at saturation | LS4's tags (3.3, point 6) are the same statement from the other side. |

### 5.2 Does not transfer

| Trick | Why not |
|---|---|
| Liveness-to-safety by a state copy (L2S) | It doubles the vocabulary, with a comparison of every proposition with its copy. For ordered resolution that is a saturation over 2n atoms with n equivalences; nothing is learnt that the loop rule does not give. Even among SAT tools it is behind rlive and level with k-liveness [source]. |
| BLACK's PRUNE rule and termination encoding | It is a completeness threshold for an unrolling, cubic in k, and its own authors name it as the weakness on unsatisfiable formulas [source]. As a rule it would conclude the empty clause from an unrolled formula; review A, R7, rejected the simple-path form of it for the same reason. No resolution-level content. |
| One merged goal (LS4, k-liveness) | 3.3, point 1. The round form of D2 uses it, but only inside the SAT engine. |
| Exact-distance layers and layer equality as the loop test | 3.3, point 2. |
| Inductive generalisation of dead-end clauses | Dead states are a least fixpoint (no infinite path), so there is no relative induction to drop literals with; only a bounded unrolling proves a larger cube dead. For H, a greatest fixpoint, the frame search generalises already. |
| Aalta's states as formulas | SNF has no formula to be a state. The nearest notion, the set of step clauses active at a state, determines the successors, but gives only a tie-break for closing a walk. |
| Lifting by ternary simulation, generalisation with internal signals, lemma prediction, solver tuning (IC3 engineering, rIC3) | They live inside the SAT helper. Internal signals are I8 and C7 (named loops) in clause form. TRP++'s `lift` already does what a relational T allows: one fixed successor [code]. |
| Automata and tableau methods (Spot, pltl, Leviathan) | No clause-level content. |
| Anything for phltl | Most hard instances are open for LS4, Aalta v2 and IC3 alike, though IC3 with k-liveness solved 7 unsatisfiable ones against 4 for the other two [source]; D2 is the only candidate here. Otherwise review B, I9, stands. |

### 5.3 Two small observations, not proposals

- **Where an extension literal sits in the order matters a great deal.** In the
  check of D3 the same clauses cost 1.54 s with the new literal largest and
  0.036 s with it smallest [ran]. Waiting literals are created last and are
  therefore largest [code]. For them this is probably right: a single
  conclusion `not w_l or l or C` then has `not w_l` as leading literal and
  resolves only on it: with `aug U` and `aug S`, which gives the pair, and with
  derived clauses that have w_l positive (the pending-or-done invariants);
  with w_l smallest it would resolve on C against everything [my reading of
  the order, not run]. LS4's markers, which are never
  resolved upon, correspond to the smallest position. One run with an order
  file would settle it; I did not make it.
- **The LS4 comparison is confounded** by its default preprocessing (D1) and by
  its merged goal. Neither changes the conclusions of the brief, but "LS4
  solves it" does not mean "labelled superposition solves it".

## 6. What I could not verify

- **The LPSup paper.** The MPI report did not download (server timeout) and the
  MPG repository sits behind a bot check, which I did not try to pass. The
  label semantics come from [Suda 2013](https://arxiv.org/abs/1306.5539),
  Section 3, and the algorithm from the LS4 source. I have not read the exact
  side conditions of Leap in the calculus; 3.3, point 4, describes what the
  code does (`core/Main.cc`, lines 641-690).
- **Current rankings.** The only per-family table is from 2015. BLACK's
  evaluation gives plots. I found no 2024 to 2026 propositional LTL solver;
  that is a statement about four searches, not about the literature.
- **Which algorithm nuXmv ran at HWMCC'25**, and the content of "Certifying
  rlive" and of the nuXmv certificate paper (both cited from titles and
  abstracts only).
- **FAIR** is described from the k-FAIR and rlive papers, not from the FMCAD
  2011 paper.
- **The k-liveness section on stabilizing constraints** was read from a
  two-column text extraction; the lemma and the algorithm are clear, the
  numbers of its figures are not, so none is cited.
- **Correction (checked after the review).** Tables 2 and 3 in the appendix of
  Li et al. 2015 do separate satisfiable from unsatisfiable instances. Solved
  unsatisfiable formulas, LS4 / TRP++ / IC3-klive / Aalta v2: lift
  22 / 2 / 34 / 30; O2formula 9 / 3 / 20 / 27; phltl 4 / 3 / 7 / 4;
  trp/N12x and N12y together 6 / 0 / 242 / 241. So most of the overall lead of
  IC3-klive and Aalta v2 on unsatisfiable formulas comes from trp/N12. The LS4
  column of Table 3 adds up to 341, but its total row says 323.
- **Whether R1, R5, I2, I3 and the semantic test L3 have been built or
  measured.** There are result files only for relevant loops and for induction
  over the augmented vocabulary; I treated the rest as proposals.
- **D3 beyond the toy family, D2 at all, D1 on today's SNF.** The hand check of
  D3 is one family with the cheapest possible rounds.
- **Formula-level rewriting** (Spot merges `FG a and FG b`, which is R5 at the
  formula level, as far as I remember; not re-read). I did not check which
  rewrites `src/ltl/simplify.cc` has beyond negation normal form.
- **`framesearch.h` on an unsaturated set.** D4's reading of the proofs is
  mine; the code was read only around `block` and `lift`.
