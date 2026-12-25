# B. SAT-generated knowledge flowing back into the resolution calculus

Direction B of the hybrid review: what the SAT-based parts of TRP++ learn, what
of it may enter the clause database as conclusions of sound rules, and which of
these flows are worth testing first.

Status of every claim below: **[proved]** = argued in this note from the lemmas
of `doc/pdr/TRP_PDR_hybrid_proofs.tex`; **[ran]** = a run of a few seconds on
this laptop with `bin/trp++ --no-lasso` (files in
`<work>/B/`); **[data]** = computed
from the existing result files in the scratchpad (`rhard_all.csv`,
`ihard_all.csv`, `hb/hb60_*.csv`, `lsall_all.csv`); **[proposal]** = untested.
Nothing in the repository was changed.

## 0. Main findings

1. **The exponential loops on O2formula come from one missing forward fact per
   eventuality, and adding it by hand makes the family polynomial. [ran]**
   Each conjunct `F G phi_i` gives an initial trigger, an eventuality literal
   `l_i` and a latch `d_i` (`l_i -> d_i`, `d_i -> X d_i`; with the current
   clausifier `d_i = l_i`). The clause `always(w_{l_i} or d_i)` ("the
   eventuality is pending or done") holds in every model, is 1-inductive from
   the initial states, and cannot be derived by step resolution, which never
   uses the initial clauses for anything but initial clauses. Without it, the
   loop of round k+1 is `rest and (d_1 or w_1) and ... and (d_k or w_k)`, which
   is 2^k cubes. With the n clauses appended to the input:

   | O2formula n | base: time, resolvents | with `w_l or d`: time, resolvents |
   |---|---|---|
   | 5 | 0.02 s, 9,712 | 0.00 s, 131 |
   | 6 | 0.17 s, 47,370 | 0.00 s, 176 |
   | 7 | 1.50 s, 242,672 | 0.00 s, 227 |
   | 8 | (35 s in the brief) | 0.00 s, 284 |
   | 20 | unsolved at 600 s | 0.01 s, 1,436 |
   | 100 | unsolved at 600 s | 0.65 s, 31,196 |
   | 200 | unsolved at 600 s | 6.1 s |

   (n = 400 did not finish in 20 s and n = 1000 not in 110 s: growth is about
   cubic, an engineering matter.) Today 2 of the 22 O2 formulas are solved, LS4
   solves 4. The present induction rule does not find these clauses (0.93 s vs
   0.95 s on n = 7): it runs before augmentation, so the waiting literals do
   not exist yet, and its targets are single literals.
2. **A principle that says which SAT facts can be new at all. [proved]** At a
   saturated database every clause that a SAT solver derives by looking
   *forward* in time (from the universal and step clauses of later frames) is
   already entailed by the universal clauses. Only derivations that look
   *backward* (use the initial clauses or predecessor frames) or use the
   eventualities can tell resolution something it does not have. So the
   channel that matters is induction from the initial states, in several
   forms; importing CaDiCaL's learnt clauses directly is close to worthless.
3. **The induction rule is run at the least informative moment.** It should run
   (a) again after augmentation, over the vocabulary with waiting literals,
   (b) after every non-quiet round, since loop conclusions create new
   invariants (on O2, `not d_2 or ... or not d_n` becomes an invariant only
   after the first loop conclusion), and (c) on targets supplied by the prover
   (the cubes of loop conclusions).
4. **Two cautions about the measured gain of the rule.** On SNF from the legacy
   translation it rediscovers a clausifier artefact (the name of a top-level
   `always` is always true) [ran, toy example]; the gain should be re-measured
   on SNF from the current clausifier. And 392 of 408 parsed rozier runs, and
   all O2 runs, concluded no clause at all [data].

5. **A soundness bug found on the way. [ran]** An input proposition named
   `w_p` is taken for the waiting literal of p; a three-clause satisfiable
   input is answered Unsatisfiable (section 4.1).

Ranked shortlist: section 7.

---

## 1. Review: what the SAT parts learn, and what reaches resolution

| Part | What it learns | What reaches the clause database today |
|---|---|---|
| Lasso search (`lassosearch.h`) | CaDiCaL's learnt clauses over the unrolling; for each bound k, "no lasso of length k" (under `act_k`); fixed literals per frame | Nothing. Only the answer Satisfiable. It is built from the *input* clauses in `main.cc`, before saturation and augmentation, and never sees a derived clause either |
| Frame search (`framesearch.h`) | Frame cubes per goal and level (states with no path of length 1..j to l); top-frame cubes (certificates, a ∩ W ⊆ H); lifted "good" cubes of states that reach l; quiet calls | The certificates of the sources examined, as single conclusions `not w or l or not a`. Finite-level cubes, good cubes and quiet results stay inside |
| Induction rule (`inductionrule.h`) | An inductive clause set I (lemmas above the fixpoint level); bounded paths from the initial states (`seen`); per-level lemmas (discarded after each target) | The clauses of I as universal clauses, once, before the first saturation |
| Reachability diagnostic (prototype) | Which relevant states are reachable | Nothing (it led to the rule) |

### 1.1 The induction rule, critically

**What it is.** Forward IC3 on (Init_A, V_A, T_A); targets are the literals no
bounded path (depth 20) makes true; all lemma cubes above the fixpoint level
are exported; a second solver re-checks initiation and consecution and names
the premises. Sound by LTL induction; in terms of the proofs document it is a
new case of Theorem "Canonical-expansion invariant": the canonical expansion
σ̂ of a model satisfies every clause of A, so σ̂(0) ⊨ Init_A ∧ V_A, every pair
(σ̂(t), σ̂(t+1)) satisfies T_A, hence σ̂ ⊨ always I. This argument does not care
whether I mentions waiting literals (see 4.1).

**When it helps [data].** Hard set, 60 s, `--no-lasso`, base → invariant
pre-pass:

| Family (hard set) | n | base | pre-pass | where base runs die (`hb60`, bfs) |
|---|---|---|---|---|
| alaska/lift | 206 | 14 | 68 (39 SAT, 29 UNSAT) | SAT: 130 unsolved, all in the *initial saturation* (0 rounds); UNSAT: loop search 94% |
| rozier/formulas | 529 | 75 | 86 | SAT: 457 unsolved, loop search 79%, 2 rounds |
| anzu/amba | 48 | 10 | 11 | SAT: initial saturation; unknown: first loop search |
| anzu/genbuf | 78 | 12 | 12 | initial saturation (0 rounds) |
| schuppan/O2formula | 22 | 1 | 1 | rounds 6, loop search 67% |
| schuppan/phltl | 15 | 1 | 1 | first loop search (5), initial saturation (7) |

It helps where the state encoding has many unreachable literal values: lift,
median 54 candidate literals of 246 propositions, 52 proved, 8 clauses
concluded. It does nothing where every literal is reachable: rozier/formulas
(median 0 candidates; 392 of 408 runs conclude nothing), O2 (0 candidates).

**When it costs [data].** Median 0.3–0.4 s, but up to the whole budget with
nothing concluded (genbuf: median 2.45 s, 9 of 17 parsed runs conclude nothing;
O2: 4 runs with unknown targets, up to 10 s; the final check may take as long
again). At 60 s this explains part of the 152 vs 179 gap to the pre-pass.

**Weaknesses.**

1. *Targets are single literals.* Mutual exclusions, equivalences and the
   pending-or-done clauses of section 0 are found only as by-products of a
   literal target. A cube target is a three-line change (`prove` starts from
   `Cube(1, l)`).
2. *It runs once, before augmentation and before saturation.* That is the right
   time to prune the initial saturation (where 130 SAT lift formulas die), and
   the wrong time for everything else: no waiting literals exist, no derived
   universal clause and no loop conclusion is available as strength.
3. *Frames are thrown away after each target.* Level-i lemmas say "not reached
   within i steps", which does not depend on the target, and they stay valid
   when the database grows (fewer behaviours). Keeping them makes later targets
   and later re-runs cheap.
4. *Everything proved is exported.* Lemmas generalized from full-state cubes
   (at most 64 drop attempts) can be very long; each is individually valid, so
   any subset may be exported. Export short clauses first and measure.
5. *Fixed budgets* (10 s, 1 s per target, "hopeless" after a quarter). The
   engine works on a plain-data snapshot, so it can run in a thread like the
   lasso and deliver between saturations (or between given-clause iterations:
   a delivery is only a push to the passive set).
6. *The bounded paths are discarded.* They are an under-approximation of the
   reachable states that the lasso thread recomputes on its own.
7. *Part of the gain may be a clausifier artefact.* [ran] For
   `always (next a | b) & always (...) & c & always sometime ~b`, the legacy
   translation gives `NVV1` initially with `NVV1 -> X NVV1` and `not NVV1` in
   every clause; the rule concludes exactly `always NVV1`. The current
   clausifier (`--improve=top`) emits no such name and the rule finds 0
   candidates. `bench/README.md` says the benchmark SNF is made by
   `translate.bin -r -s`. Re-measure base and rule on SNF from the current
   clausifier before crediting the rule with the lift result.

**Can it be re-run later with derived clauses as extra strength?** Yes, and it
should be. Monotonicity makes this cheap [proved]: if every clause of A is
subsumed in A′ (which holds along a run), then Init, V and T only get stronger,
so (i) every invariant stays inductive, (ii) every frame lemma stays a valid
over-approximation, (iii) only the reachability *witnesses* can die, which
turns "reachable" literals back into candidates. New invariants appear for two
reasons: saturation removes dead-end states, and loop conclusions remove
behaviours. The O2 chain is the example: after the first conclusion
`not w_1 or l_1 or not d_2 or ... or not d_n`, the clause
`not d_2 or ... or not d_n` is an invariant (with `w_1 or d_1` as its
supporting lemma), and it is not one before.

---

## 2. Which SAT-derived facts can be new? A principle

Let A be a saturated database without the empty clause.

**Lemma (forward-looking facts are void). [proved]** Let C be a clause over one
frame x that is entailed by V_A and T_A unrolled over frames x, x+1, ..., x+m
(no initial clauses, no earlier frames). Then V_A ⊨ C. Likewise a clause over
(x, y) entailed by such an unrolling is entailed by T_A(x, y), and a clause over
frame 0 entailed by Init_A plus a forward unrolling is entailed by
Init_A ∧ V_A.

*Proof.* Let u ⊨ V_A with u ⊭ C. By the restriction lemma (`lem:restrict`)
every state of W_A has a successor in W_A, so u starts a T_A-path of length m.
It satisfies the unrolling and falsifies C. The other two cases are the same,
starting from an edge, or from an initial state (`lem:init`). ∎

So after saturation a SAT solver can tell resolution something new only if its
derivation

- (a) **looks backward**: uses the initial clauses at an earlier frame, or
  frames before the clause's own ("has a predecessor"), or
- (b) uses the **eventualities**.

Class (a) is forward reachability: its sound clausal form is an inductive
invariant. Class (b) in sound clausal form is a loop conclusion. Everything
else SAT derives is at best a shorter way of writing what V_A already implies
(useful for redundancy, not for information). Before saturation finishes, the
lemma does not apply, and forward-looking facts ("dead" literals) can arrive
earlier than resolution finds them; this is the only place for them.

A view of the whole prover follows from this. Temporal resolution computes
greatest fixpoints backward (the states H_l that cannot reach l); induction
computes a least fixpoint forward (an over-approximation of the reachable
states). A model needs states that are both reachable and live. Each side
needs the other's result to stay small: loops computed without reachability
cover unreachable states (O2: 2^k cubes), and reachability computed without
loop conclusions misses the states that liveness has removed.

---

## 3. What else could flow back: a catalogue

For each source: the temporal formula it justifies, why, and the certificate.

### 3.1 CaDiCaL's learnt clauses in the lasso search

The encoding has these clause families: I (initial, frame 0), V_i, S_i (steps
i → i+1), E (the f-chains: `D(s_i) or f_{g,i}`, `f_{g,i} -> g(s_i) or f_{g,i+1}`),
Λ (loop selectors, `inLoop`, `seen`) and K_k (the clauses under `act_k`). A
learnt clause C is valid relative to its antecedents. With antecedent tracking
(CaDiCaL's proof tracer gives antecedent ids per derived clause; check the API
of the bundled version) each clause gets a tag: uses I?, uses Λ/K?, uses E?,
smallest and largest antecedent frame.

| Tag of C | Justified formula | New at saturation? |
|---|---|---|
| only V, S; variables in frame p; antecedent frames ≥ p | `always C` (shift invariance: every position of a trace has the later frames) | No (lemma of section 2) |
| only V, S; variables in frames p, p+1; antecedent frames ≥ p | the step clause `now(C) or next(C)` | No |
| only V, S; variables in frame p; smallest antecedent frame p − m | C holds at every time ≥ m ("every state with m predecessors"); for m = 1 this is the step clause `true => next C` | As a step clause it adds nothing to T_A semantically; with the base cases it is the invariant `always C`: a *candidate* for induction |
| uses I; variables in frame 0 | initial clause C | No |
| uses I; variables in frame p > 0 | "C at time p", not a clause of SNF | Candidate for induction |
| uses E but not Λ, K | valid after substituting `f := g or w_g` (the f-chain clauses become `aug U` and a consequence of `aug S`); a negative f gives two clauses | No (entailed by A) |
| uses Λ or K_k | holds only in lassos of length k | Never valid |

Conclusion: **no learnt clause is worth importing as such**. The useful
by-product is cheaper and needs no tracer: literals fixed at every frame and
short learnt clauses over one frame are *candidates* for the induction rule,
which then proves or rejects them (idea I6). The certificate is the induction
certificate; where the candidate came from does not matter.

### 3.2 Failed lasso bounds and unsatisfiable cores

"No model `u v^ω` with |u| + |v| ≤ k" has no clausal consequence. Two uses:

- *Cores for scheduling.* Put one assumption on each eventuality's fulfilment
  clause (a handful of assumptions, not one per clause). If the refutation at
  bound k does not use eventuality e, then the problem without e has no lasso
  of length k either, so e is not what blocks short models. Prefer loop
  searches for eventualities in recent cores (a replacement for DFS/BFS/RR
  order). Order only: the final quiet round still tries every eventuality.
- *Pure step refutation.* If the core contains neither K_k nor any eventuality,
  then Init ∧ T^k is unsatisfiable and the problem is unsatisfiable without
  temporal resolution. Certificate: a propositional refutation, which TRP++'s
  own step resolution can replay on the core.

### 3.3 Frame lemmas, certificates and good cubes

- A cube a at level j says: every W-state of a has no path of length 1..j to
  l. As a clause only its first step is expressible, `not a or next(not l)`,
  which is entailed by T_A. Nothing new.
- Top-frame cubes are certificates; they are exported when a source hits them.
- Good cubes are an *under*-approximation (states that reach l). They cannot be
  clauses. They can seed breadth-first loop search: starting from the
  hypotheses `next(not g or l)` for the good cubes g is correct, because each
  good cube was lifted with a successor in an earlier good cube or in l, so
  the start set Z_0 = W ∖ Good contains H and satisfies f(Z_0) ⊆ Z_0, and the
  iteration converges to H. Given the measurement in the brief (little to gain
  from reuse across loop searches), low priority.

So frames give the resolution side little beyond what is exported already.

### 3.4 k-induction

I is k-inductive if I holds at times 0..k−1 on every path from Init, and k
consecutive I-states on a path force I at the next. Then `always I` (strong
induction). Certificate: I, k, and two unsatisfiable unrollings (the simple-path
constraint may be added to the step case; it stays sound). Value for TRP++:
fewer, deeper clauses than IC3 (no auxiliary lemmas in the database), cheap for
k = 2, 3. The hypothesis "k predecessors satisfy I" is backward-looking, so it
is not void by section 2.

### 3.5 Invariants relative to a waiting literal

Wanted: clauses `not w_l or l or c` ("while waiting for l, c holds"). They have
the shape of loop conclusions and shrink the relevant states Rel_l, the region
both loop searches must cover. With only `aug U`/`aug S` in T_A they are rarely
inductive, because in an arbitrary A-trace w_l may become true spontaneously.
In the canonical expansion it cannot: w_l(t) ⟺ ¬l(t) ∧ (l at some t′ > t), so
σ̂ also satisfies

- (c1) `always(not w_l or not l)`
- (c2) `always(w_l or l or next(not l))`
- (c3) `always(w_l or l or next(not w_l))`

[proved: if ¬w_l(t) and ¬l(t) then l never holds after t, so ¬l(t+1) and
¬w_l(t+1).] With (c3) waiting can begin only at time 0 or right after an
l-state, and `not w_l or l or c` is inductive iff c holds at the initial
relevant states, at relevant successors of l-states, and is preserved along
relevant steps. So invariants of waiting states are ordinary invariants of the
system *with the canonical axioms* (idea I4). The axioms need not enter the
database: put them into the induction solver only; I then holds on σ̂, which is
all soundness needs. [ran] As database clauses they are sound but a mixed
blessing: on the 33 tests with eventualities that finish quickly all answers
stay the same, total time goes from 0.23 s to 0.97 s (three `ullrich` tests
get ten times slower, `very_tough` five times faster).

### 3.6 Invariants found later from the then-current clause set

Section 1.1: sound for every database of a run (σ̂ satisfies all of it),
monotone, and necessary for O2. The certificate names premises that may be
earlier conclusions (loop conclusions, earlier invariants); the proof is a DAG
as for any rule.

---

## 4. Interaction with the calculus

### 4.1 Soundness class

A clause may be added iff σ̂ satisfies it for every model σ. The contract
(`def:contract`) lists four kinds. Add:

- **(v) Induction.** A clause set I with Init_A ∧ V_A ⊨ I and I ∧ T_A ⊨ I′
  (or the k-inductive variant), optionally with the canonical axioms c1–c3
  added to the premises. Each clause of I is concluded as universal.

This *relaxes* a guard rail of the PDR plan ("never add clauses about
w-variables except through Native-Loop, Dead and resolution"). The relaxation
is safe because the argument is about σ̂ itself, not about projection
conservativity: the review's counterexample (adding the unit `w_l`) is not
inductive from Init_A. The soundness theorem needs one more case, and the
brute-force checker (`review_scripts/goal_directed/relev_bf.py`) should get it
before any implementation: compute I by explicit reachability over AP⁺ on small
random problems, add it, compare answers.

**A bug found on the way [ran].** `TemporalRule::makeLiteral` names the waiting
literal `w_<p>`, and propositions are identified by name, so an *input*
proposition called `w_p` is silently the waiting literal of p. My experiments
use this on purpose, but it gives wrong answers: the satisfiable input

```
and([or([not p]), always(or([not w_p])), always(or([sometime(p)]))]).
```

is answered **Unsatisfiable** (with and without the lasso); with `w_p` renamed
to `v_p` the answer is Satisfiable (`B/alias.snf`, `B/alias2.snf`). The waiting
literals need names that cannot occur in the input.

### 4.2 Completeness, termination, quiet rounds

- Imported clauses enter through the passive set and `saturate`, never the
  active set (`getForLoop` relies on the active set being saturated).
- Adding consequences cannot hurt the SAT case of `thm:hybrid`: model existence
  needs the final database saturated, the input and augmentation clauses
  entailed, and Sat-Loop; all are statements about the final database.
- Termination: the archive argument is unchanged while no new propositions are
  introduced; rule applications must be bounded (budgets).
- Quiet rounds: a rule application that makes a clause enter the active set
  makes the round non-quiet. An asynchronous engine may still be running when
  the prover answers Satisfiable after a quiet round; that is fine, a sound
  clause cannot contradict a model.
- Temporal vs propositional entailment (correction 3 of the review) concerns
  what may be *counted as done*, not what may be added. Invariants are added,
  never used to skip an inference.

### 4.3 Ordered resolution and subsumption

- An invariant is used only through its maximal literal. `K or not w` and
  `K or not d` with the invariant `w or d` give K only if the order lets those
  literals be resolved; ordered resolution is refutation-complete, not
  consequence-complete, so K need not appear. The remedy is to *simplify at
  import with SAT* (idea I3): shrink each new conclusion to a core against the
  solver's copy of V_A and the batch.
- Universal units and short invariants act through the left-hand-side check in
  loop search (a step whose current part contains a universal clause is dead).
  Longer invariants do not: loop antecedents are not simplified modulo V. That
  is another reason for I3.
- Long imported clauses load the subsumption index (66–80% of the time on
  O2formula8). Export short clauses first; cap the width.

### 4.4 Loop search

Loop search computes H_l(A) exactly for the current A (`thm:bfs`), so its
result changes with every import: W_A shrinks, T_A shrinks, H_l(A′) ⊇ H_l(A) ∩
W_A′. The region is larger relative to W, but its description is usually
smaller (O2: 2^k cubes become one). Not guaranteed: the clause form is produced
by resolution, and more universal clauses mean more resolvents in each
iteration. Frames stay valid under growth of the database
(`lem:frameops`(3)); only the good cubes must be emptied, as now.

---

## 5. Ideas

### I1. Induction over the augmented vocabulary, with clause candidates

**What.** Apply the induction rule again after augmentation (and after each
non-quiet round), with candidate *clauses*, decided by the Houdini scheme:
start from a candidate set, remove candidates falsified by an initial state,
then repeatedly ask for a step from a state satisfying all candidates to a
state falsifying one, and remove all candidates false in that state; stop at
unsatisfiable. The result is the unique largest inductive subset; the number
of solver calls is at most the number of candidates, usually far fewer.
Candidate classes:

- C1 unit literals (today's targets);
- C2 *pending or done*: `w_l or d` for each eventuality literal l and each
  latch d (a step clause `not d or next(d)`, or one SAT call) that unit
  propagation derives from l, including d = l;
- C3 *waiting-relative*: `not w_l or l or c` for literals c, with c1–c3 in the
  solver (section 3.5);
- C4 binary clauses over propositions that share a clause, filtered by the
  bounded paths the rule already computes;
- C5 sub-clauses of database clauses: a universal clause or loop conclusion
  with one literal, or the guard `not w_l or l`, removed.

IC3 stays for targets Houdini cannot settle (they need auxiliary lemmas).
A SAT-free special case can be a rule of its own (works without CaDiCaL):
from initial clauses that refute D_e, `l -> d` and `d -> next(d)`, conclude
`always(w_l or d)`.

**Soundness and certificate.** Kind (v) of 4.1. Certificate: the set I and the
premise ids, checked as `InductionRule::check` does now.

**Gain.** O2formula: section 0 [ran]; expected 22 of 22 within 600 s after the
cubic cost for large n is looked at (2 today, LS4 4). A temporal pigeonhole
family of my own (`F G` "pigeon i sits in some hole" plus exclusion; not the
benchmark's phltl) [ran]: n = 6, 7, 8: 0.14, 1.10, 9.84 s without and 0.01,
0.05, 0.27 s with the clauses (n = 9: 1.53 s); one exponential (the 2^k
waiting cases) goes, the pigeonhole one stays. Any formula with top-level
`F G` or `F` conjuncts has the pattern. Lift, amba, genbuf: unknown; C4 may
add mutual exclusions the literal targets miss.

**Cost and risk.** Houdini is cheap. Risk: clutter from C4 (cap the number
exported; prefer clauses mentioning waiting literals or latches). The
relaxation of the w guard rail needs the checker run of 4.1.

**Test plan.** (1) Offline, no change to TRP++: extend the prototype
`reach/invgen.cc` so that it adds the augmentation clauses to its own
transition system (using the names `w_<p>`), runs Houdini on C1–C4 and appends
the result to the SNF, as `invrun.py` does in mode `inv`. (2) Runs: all 22 O2
at 600 s; `rep_sample.txt` (179 formulas) at 60 s for regressions and cost;
the 898 hard formulas at 60 s; the 88 unsolved at 600 s. Compare base, the
present pre-pass, and the new one; report solved, time, resolvents, rounds,
largest loop, invariants per class, Houdini time. (3) Ablation by class.
(4) Then in the prover: second application after `preprocess` + `saturate`,
re-application at the top of the main loop with a budget of about 5–10% of the
elapsed time. **Effort:** small (offline), medium (in the prover with re-runs).

### I2. Reachability-strengthened temporal resolution

**What.** Let the prover supply the targets. After a loop search returns cubes
a_1..a_m for l and the conclusions `not w_l or l or not a_i` are added, ask the
forward engine whether a_i itself (without the guard), or a_i with literals
removed, is reachable from the initial states in the *new* database. If not,
conclude `not a_i′` together with the supporting lemmas. As a rule:

> from a loop conclusion `not w_l or l or not a` and an inductive set I of the
> database containing it with I ⊨ not a′, a′ ⊆ a: conclude `always(not a′)`.

It is how liveness conclusions turn into safety facts: temporal resolution
yields clauses guarded by `not w_l`; backward reasoning can discharge the guard
only where the eventuality is triggered (`aug U`), induction discharges it
globally. On O2 the first target is a = d_2 ∧ ... ∧ d_n; IC3 finds the
predecessor cube `not w_1 and not d_1`, blocks it (the lemma `w_1 or d_1`),
and `not a` is inductive relative to it: three obligations [worked by hand].
No pattern matching is needed, unlike C2.

**Soundness and certificate.** Kind (v), on a database that already contains
the conclusion (which is sound by `lem:single`). Certificate: I, premises
including the conclusion's id.

**Gain.** O2 (same effect as I1 without the candidate patterns); unsatisfiable
lift (12 unsolved in the hard set with 8 rounds, loop search 94%); every run
where loops grow from round to round because they repeat case distinctions
over unreachable combinations.

**Cost and risk.** One IC3 call per loop cube would be too many for loops with
thousands of cubes: take the few shortest cubes, or the cube of literals common
to all a_i, and a time cap per round. Keep frames between calls (1.1, point 3).

**Test plan.** In the prover, after `generateResolvents`: instrument first
(targets tried, proved, time), then enable. Families: O2, lift UNSAT, rozier
UNSAT, trp/N5, trp/N12, forobots, from `rep_sample.txt`; then the hard set.
Measure rounds, largest loop, clauses kept, time. Compare with I1 alone.
**Effort:** medium.

### I3. SAT-checked import of loop conclusions: novelty filter and compression

(Later: a form of (b) for every clause that the saturation of the main clause set selects, loop conclusions
included, is built in as `--shorten`; see `G_clause_shortening.md`.)

Keep an incremental solver with V_A (as `FrameSearch::sync` does). Pass every
conclusion of a temporal rule through it.

**(a) Novelty filter and semantic quietness.** Drop a conclusion C when
V_A ⊨ C (one call under the assumptions ¬C). A conclusion that is entailed but
not syntactically subsumed enters the active set today, counts as "something
new", and under DFS ends the round. Breadth-first loop search returns cubes
for all of H, and by the relevance theorem only cubes containing a relevant
state of W give a non-entailed conclusion. *Soundness of dropping:* the clause
is entailed. *Completeness:* the SAT case of `thm:hybrid` uses only that every
conclusion of the final round is entailed by A; "rejected as entailed by V_A"
has that property just as "rejected as subsumed" does. Consequence: every
non-quiet round removes a state from W_A, so there are at most 2^n rounds
(instead of |U_n| + 1), and a run can stop as soon as all conclusions of all
eventualities are entailed.

**(b) Compression.** For a loop with clauses L (H = W ∖ {u ⊨ ⋀L}) and a cube
a′: if V_A ∧ w_l ∧ ¬l ∧ a′ ∧ ⋀L is unsatisfiable, then every relevant state of
a′ in W is in H, and `not w_l or l or not a′` is a sound single conclusion
(the proof of `lem:single` uses only that σ̂(t) is relevant, in W and in a′).
Start from a′ = a_i and drop literals using the failed assumptions; skip the
a_j covered by an earlier result. The extreme case a′ = true gives
`not w_l or l`. With the invariant `w_1 or d_1` in V_A, the two O2 cubes
`rest ∧ d_1` and `rest ∧ w_1` compress to `rest`: this is how invariants reach
loop conclusions whatever the literal order (4.3).

**Certificate.** For (b): the loop (as now) plus the unsatisfiable core
(universal clause ids). For (a) nothing is added.

**Gain.** Unknown; measurable without changing behaviour. (a) aims at
satisfiable runs with many rounds (rozier/formulas: the solved ones take a
median of 9 rounds, 59 loop searches, 47 "successful") and at DFS restarts;
(b) at database growth (2.5x per round on O2) and subsumption time.

**Cost and risk.** One call per conclusion for (a), a few per kept cube for
(b); the calls are small. Risk for (a): an entailed clause might have been a
useful lemma for resolution; the measurement will show.

**Test plan.** Step 1, measurement only (a `--check-loops`-style flag): per
loop, number of conclusions, how many are entailed by V_A, how many rounds were
"new" only through entailed clauses, compressed sizes. On `rep_sample.txt` plus
the hard set. Step 2: enable (a), then (b); compare solved, rounds, clauses
kept, subsumption time; full set at 10 s for regressions (as for the RR
experiment). **Effort:** small for the measurement, small to medium to enable.

### I4. Canonical waiting axioms in the SAT solvers

**What.** Add c1–c3 (section 3.5) to the induction engine's transition
relation (and to any lasso or frame encoding that has waiting literals), not to
the database. Waiting literals then have exactly one value per trace, C3
candidates become provable, and reachability over AP⁺ is as tight as the
semantics allows.

**Soundness.** σ̂ satisfies c1–c3 by definition; every invariant of the
strengthened system holds on σ̂. Certificate: the induction certificate with
the axioms listed as premises (they are checkable by inspection).

**Gain.** Enables 3.5; unknown size. **Risk.** None for soundness; as database
clauses they slow some problems [ran], so keep them on the SAT side unless a
measurement says otherwise. **Test.** Inside the I1 prototype: invariants
proved with and without the axioms, per class and family; then the effect on
TRP++. Also one run with c1 alone as database clauses (it halves the states of
every waiting literal). **Effort:** small.

### I5. Induction-proved equivalences and probing, before the first saturation

For the runs that die in the initial saturation (hard set, `--no-lasso`: 130
lift, 32 + 36 genbuf, 17 amba).

**What.** (a) *Signal correspondence*: candidate equivalences p ↔ q and
p ↔ ¬q from the bounded paths, decided by Houdini (this is van Eijk's method
from sequential hardware verification); then replace q by p everywhere, keeping
the two definition clauses. (b) *Probing*: for each literal p, if
V(x) ∧ p(x) ∧ T(x, y) is unsatisfiable, conclude `always(not p)` (a Dead
conclusion, kind (ii)); iterate with the new units. Resolution finds these
units eventually; probing finds them in 2n small calls.

**Soundness and certificate.** (a) `always(p ↔ q)` by kind (v); C[q := p] is a
resolvent of C and a definition clause, so the substitution is a sequence of
ordinary inferences plus the deletion of clauses entailed by what replaces
them. Do it on the input, before augmentation, for original propositions only.
(b) Dead, one unsatisfiable call each.

**Gain.** Unknown. Ordered resolution pays for equivalent propositions with
duplicated clauses; the current clausifier already shares syntactically equal
subformulas, so only semantic equivalences remain. **Test.** Measure first:
equivalence classes and probing units per family on `rep_sample.txt` (a script
on top of `invgen.cc`); if lift/amba/genbuf lose fewer than about 5% of their
propositions, stop. Otherwise SNF-to-SNF, then base vs reduced on the families
above, with and without the lasso. **Effort:** small to measure, medium to
build.

### I6. The lasso thread as a source of candidates and of eventuality order

**What.** (a) Literals fixed at every frame and short learnt clauses over one
frame (CaDiCaL's learner callback, size ≤ 3), shifted to a frame-free clause,
go to I1 as candidates; the induction rule's own bounded search can then be
dropped. (b) Core-guided eventuality order (3.2). (c) In the other direction
the rule's reachable paths are a free start for the lasso (direction A).

**Soundness.** (a) Nothing is trusted: induction decides. (b) Order only.
**Gain.** Probably small for (a) beyond C1–C5; (b) unknown. **Test.** Log
candidates from the lasso on `rep_sample.txt`; count those proved by Houdini
and not already in C1–C5; drop (a) if near zero. For (b): full set at 10 s
against DFS, BFS and RR (3,288 / 3,342 / 3,356). **Effort:** small.

### I7. Speculative restriction: an under-approximation inside the prover

**What.** If Φ ∧ R is satisfiable, so is Φ, for any clause set R. Take for R
candidates that hold on all sampled reachable states but were not proved (IC3
"unknown", Houdini failures). Run the prover on Φ ∧ R under a budget with the
recording mechanism of the loop-search clause set (`startRecording`,
`rollback`): Satisfiable is final; Unsatisfiable means only that R was wrong,
and everything is rolled back (or, with one dependency bit per clause, the
clauses that do not depend on R are kept). This computes an under-approximation
(Φ ∧ R) and an over-approximation (Φ with proved invariants) in one prover.

**Soundness.** Models of Φ ∧ R are models of Φ. An Unsatisfiable answer is
never reported from the speculative phase.

**Gain.** Aimed at satisfiable formulas whose saturation is too large and whose
lassos are too long (amba, genbuf in the 88). Speculative in both senses: I
have no evidence yet. **Risk.** R too strong (no model left) wastes the budget;
with few samples, binary candidates are almost surely too strong, so start
with units only.

**Test plan.** Offline only at first: append the unproved unit candidates to
the SNF, run TRP++ (with and without the lasso) on the satisfiable hard
formulas of lift, amba, genbuf and rozier; count Satisfiable answers gained,
Unsatisfiable (failed speculation) and time. Stop if the gain is below about
ten formulas. **Effort:** small offline; medium to large in the prover.

### I8. Named loops: CNF certificates as ordinary loops

**What.** When the relevant part of a loop is a short CNF with exponentially
many cubes, name its clauses: for each clause c_j a new proposition k_j with
the definition clauses of k_j ↔ c_j, and the single conclusion
`not w_l or l or not k_1 or ... or not k_m`. The loop is then one cube over
the extended vocabulary, an ordinary TRP++ loop; the names should be smallest
in the order so that resolution does not unfold them.

**Soundness.** Definitional extension: extend σ̂ by k_j(t) := c_j(t); the cube
⋀k_j with the definitions in V is a certificate (its W-states satisfy the CNF,
which lies in H). **Risk.** Completeness and termination need care: names only
for clauses over AP⁺ (no names of names), one name per clause, so the universe
stays finite; behaviour under the order is untested. It would bring back the
separation family of the PDR review (m clauses against 2^m cubes) that the
frame-search redesign gave up. On O2, I1/I2 are the simpler cure. **Test.**
Brute-force check on small problems first; then the separation family and O2.
**Effort:** large. Keep as a research item.

### I9. phltl: a negative result, and what would be needed

I could not read a phltl file (the benchmarks are not on this laptop); the
following is inferred from the family's description (a temporal pigeonhole),
the run statistics and LS4's times. LS4 takes 0.005 s, 0.008 s, 0.15 s and
90 s on `phltl_3_2`, `4_3`, `5_4` and `6_5`, runs out of memory on `7_6` after
208 s and times out at 600 s from `8_7` on [data]; TRP++ dies in the first
loop search, or for the large ones in the initial saturation. This is the signature of the
pigeonhole principle, which has no short resolution refutation (Haken), hence
none by clause learning either. **No clause a CDCL solver learns can help**,
in either direction of exchange, beyond a constant factor. What can help:
(a) I1 removes the 2^k factor of the waiting cases if phltl has the `F G`
shape (my own family: about 35 times faster at n = 8); (b) goal-directed
search with CDCL instead of BFS saturation may reach a few more sizes;
(c) a propositional oracle stronger than resolution (pseudo-Boolean /
cardinality reasoning) answering the same queries, with a single entailed
clause over the latch literals flowing back. (c) is a different project; a
one-day diagnostic decides whether it is worth it: extract the propositional
core the first loop search fails on and give it to a pseudo-Boolean solver.
**Effort:** small for the diagnostic.

---

## 6. By family

| Family | What blocks TRP++ | SAT → resolution flow that addresses it |
|---|---|---|
| O2formula (22 unsolved) | 2^k cubes per loop from missing pending-or-done facts | I1 (shown by hand), I2, I3(b) |
| lift, unsatisfiable | loops over unreachable states | present rule solves the 29; I2 for the 12 still open at 60 s |
| lift / amba / genbuf, satisfiable | initial saturation never ends | I5, I1 (C4), I7; mostly a matter for the lasso and direction A |
| rozier/formulas, satisfiable | many rounds of loop search | I3(a) |
| phltl | pigeonhole core | I1 for one factor; otherwise I9 |

---

## 7. Ranked shortlist

1. **I1, induction over the augmented vocabulary with clause candidates.** The
   only idea here with direct evidence: by hand it turns O2formula from
   exponential to polynomial (n = 100 in 0.65 s; n = 10 is unsolved at 600 s
   today), which could move up to 20 of the 88 unsolved formulas (how many of
   the sizes 200 to 1000 depends on the cubic cost) and pass LS4 on that
   family. Testable offline in the existing `invgen` harness.
2. **I2, reachability-strengthened temporal resolution.** The same effect
   without patterns, targets chosen by the prover, and the answer to "re-run
   the rule later". Needs the engine inside the main loop, with frames kept.
3. **I3, SAT-checked import (novelty filter, compression).** Cheap, sound and
   complete by the existing theorems, gives the 2^n bound on rounds; step 1 is
   a pure measurement that tells whether entailed-but-unsubsumed conclusions
   are a real cost. It is also what makes invariants reach loop conclusions
   independently of the literal order.
4. **I4, canonical waiting axioms on the SAT side.** A few lines inside the I1
   prototype; it decides whether waiting-relative invariants exist in practice.
5. **I5, equivalences and probing before the first saturation**, measurement
   first. It is the one idea aimed at the largest group of open hard formulas
   (those that never leave the initial saturation).

Before any of these: re-measure the present rule on SNF from the current
clausifier (1.1, point 7), and add the induction case to the soundness theorem
and to the brute-force checker (4.1).

Not recommended now: importing learnt clauses directly (3.1), exporting frame
lemmas (3.3), named loops (I8) and the pseudo-Boolean oracle (I9) beyond its
diagnostic.

## Appendix: files of the quick runs

All in `<work>/B/`.

- `gen_o2.py n {no|inv}`: O2formula in the legacy SNF shape (checked equal to
  `o2/O2formula7.snf` for n = 7), optionally with `always(or([w_NVVk, NVVk+1]))`.
- `gen_ltl.py n` + `ltl2snf -r -s`: the same family through the current
  clausifier; the invariant is then `always(or([w_NVVk, NVVk]))`
  (`on7.snf` 0.95 s, `oni7.snf` 0.01 s, `oni30.snf` 0.05 s).
- `gen_ph.py n`: my temporal pigeonhole family (`ph*.snf`, `phi*.snf`).
- `canon.py`: the canonical axioms c1–c3 appended to the tests in `tests/`.
- `alias.snf`, `alias2.snf`: the name collision of 4.1.
- `run.sh seconds file [options]`: one run with a hard kill.
- `t1.ltl`, `t1leg.snf`, `t1new.snf`: the clausifier-artefact example of 1.1.
