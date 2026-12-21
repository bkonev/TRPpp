# A. Resolution-generated knowledge flowing into the SAT-based parts

Review and proposals for TRP++ (branch `frame-search`, working tree of 21 December 2026).
Direction: what the lasso search, the frame search and the induction rule could take from the
resolution side.

Status of the claims in this report:

- **Read**: taken from the code or from `doc/pdr/TRP_PDR_hybrid_proofs.tex`, with line numbers.
- **Data**: taken from result files of earlier runs in the scratchpad
  (`<work>/lb_all.csv`, 10 s with the lasso search;
  `<work>/u88_all.csv`, 600 s on the 88 formulas that
  time out at 10 s). The 10 s file predates the given-clause shortcut.
- **Measured here**: one small experiment on the laptop (Section 4.5), runs of at most 10 s.
- **Proposal**: everything else. Nothing was implemented, and nothing in the repository was changed
  except this file.

## 1. Short answers

1. The three SAT-based parts take very little from resolution. The lasso search takes nothing: it
   is built from the parsed input before the prover starts. The induction rule reads the input
   clauses once. Only the frame search reads the current clause set, and it ignores the initial
   clauses and everything breadth-first loop search computes.
2. The most valuable thing resolution has to give is not a set of clauses to add to a bounded
   unrolling. It is the **saturated clause set as a transition system without dead ends**
   (the restriction lemma), together with the loop rule. A forward walk in that system, which is
   the construction in the proof of the model existence theorem, either closes into a model or
   stops at a concrete state that waits for an eventuality it cannot reach. That state is a
   source for the loop rule which is reachable from the initial states by construction (R1).
3. The existing 600 s data on `amba_cl` supports this. There the first saturation ends with only
   6,600 to 14,800 clauses, no loop search finds a loop, every relevant state the frame search
   samples reaches its goal in one or two steps, and still the whole time limit goes into loop
   searches that find nothing.
4. Resolution cannot give the lasso search a useful upper bound on the model length. It can make
   the search shorter (clauses that hold at every bound, a jump over small bounds), and it can
   let the lasso thread answer Unsatisfiable in one special case (no path of length k from the
   initial states). A complete procedure comes from the walk, not from the bounded unrolling.
5. Two ideas outside the assigned direction came out of the reading and are included because the
   evidence for them is strong: breadth-first loop search restricted to relevant states with a
   SAT test for stopping early (R2), and a rule that merges eventualities with stable goals (R5),
   which solves hand-edited O2formula instances up to n = 1000 in under 7 s.

## 2. Review: what the SAT-based parts take from resolution today

### 2.1 Lasso search (`src/loop_search/lassosearch.h`)

**Takes.** `makeLassoProblem(clauseSet)` is called in `src/main.cc:213-214` on the clause set the
parser returned, before `prover.search` runs (`main.cc:247`). It copies initial, universal and
step clauses and the eventuality clauses into plain vectors (`lassosearch.h:61-127`), "so that
the search thread shares nothing with the prover" (`lassosearch.h:37-39`).

**Ignores.**

- Every derived clause. Nothing is passed after the start.
- The invariants of the induction rule: the rule runs inside `Prover::search`
  (`src/prover/search.h:174-189`), after the lasso thread has its copy.
- Augmentation: the waiting literals do not exist in the lasso problem, so a loop conclusion
  `not w_l or l or C` could not even be stated there.
- Loop conclusions and the levels of breadth-first loop search.
- Its own bounded refutations. Each bound k is solved under the assumption `act`
  (`lassosearch.h:326-345`), and `solver.clause(-act)` (`lassosearch.h:364`) then disables every
  clause learnt from the closing constraints of that bound. What the solver learnt about "no lasso
  of length k" is lost at k + 1.
- The case where the path part alone is unsatisfiable: the result 20 is never examined for
  whether `act` was needed (`lassosearch.h:346-364`).
- The bounds are tried as k = 1, 2, 3, ... (`lassosearch.h:257`), with no information from the
  prover about how long a model must be.

### 2.2 Frame search (`src/loop_search/framesearch.h`)

**Takes.** `sync` (`framesearch.h:334-408`), called before every goal call
(`search.h:333`), gives the solver every universal and step clause of the main clause set it has
not seen. So it takes derived clauses, loop conclusions and, with `--induction`, the invariants.

**Ignores.**

- Initial clauses: "initial clauses play no part in loop search" (`framesearch.h:369-374`).
  Sources are arbitrary models of `w and not l` (`framesearch.h:907-913`), reachable or not.
  This is the cause the brief gives for the frame search losing on unsatisfiable problems.
- The fact that the database is saturated. By the restriction lemma (proofs, Lemma `restrict`)
  every state of W_A has a successor, and the successor can be built without search (Section 4.1).
  The frame search asks the solver for every successor.
- The paths it finds. When a source reaches the goal, `block` has the whole path on its stack and
  only lifts it into cubes for the current call (`framesearch.h:684-694`); `myGood` is cleared at
  the start and end of every call (`framesearch.h:899`, `965`).
- Breadth-first loop search. After a budget runs out the goal goes to breadth-first search for
  good (`search.h:344-354`, `myGoalsBFS`), and what that search computes (the exact levels and
  the exact loop) never comes back to the frames.

### 2.3 Induction rule (`src/temporal_resolution/inductionrule.h`)

**Takes.** `read` (`inductionrule.h:200-234`) copies the initial, universal and step clauses of
the clause set it is given. `apply` is called once, before the first saturation
(`search.h:174-189`), so these are the input clauses.

**Ignores.**

- Every derived clause, and in particular every loop conclusion: the rule never runs again.
- Augmentation (it runs before `preprocess`, `search.h:207`) and the eventuality clauses. Its
  targets are single literals that no path of length up to 20 makes true
  (`inductionrule.h:624`, `659-664`). The condition of an eventuality clause, a cube, is never
  a target.
- The states its bounded search visits (`inductionrule.h:594-656`). The lasso thread builds the
  same unrolling of the same clauses at the same time.

### 2.4 Breadth-first loop search, seen from the SAT side

`LoopList::inferenceBFS` (`src/loop_search/loopsearch.h:161-265`) computes, at iteration k, a
clause list L_k that describes exactly the states with no path of length 1..k to the goal
(proofs, Theorem `bfs`). Each list replaces the previous one (`loopsearch.h:257-262`), and all
of them are dropped when the search ends without a loop. These lists are exact distances to the
goal, in clause form. No SAT-based part ever sees them.

## 3. What the existing data says

**Data, 10 s with the lasso search, 4,267 formulas (`lb_all.csv`).** 88 time out: lift 29,
amba 8, genbuf 12, rozier/formulas 3, O2formula 22, phltl 14. Of the satisfiable answers the
lasso search gives all but 134, and those 134 take the prover at most 0.64 s each
(rozier/counter 39, rozier/formulas 61, rozier/pattern 19, trp/N5x 9, others 6). The models
found are short: the median length is 1 in every family except amba (2); the longest are lift 36,
genbuf 18, amba 12.

**Data, 600 s on the 88 (`u88_all.csv`).**

| Family | What the prover does in 600 s |
|---|---|
| amba_cl (8, satisfiable according to the brief) | 7 of 8 finish the first saturation; the frame search reports 6,602 to 14,770 database clauses. Still in round 1 at the time limit. With breadth-first search: 1 to 12 loop searches, none finds a loop, and 591 to 599 s of the 600 are loop search, so one search takes from 50 s to the whole run. With frames: 300 to 680 sources per formula, every one reaches its goal, at least 96% at level 1 and the rest at level 2; no certificate. |
| genbuf_cl (12, status unknown) | 11 of 12 never finish the first saturation (4 to 9 million resolvents, 0.3 to 0.6 GB). `spec_cl_9` finishes it after about 400 s with 224,385 database clauses; its 300 sources all reach the goal, 40 at level 1 and 260 at level 2. |
| O2formula (22, unsatisfiable) | Saturation after each loop conclusion; see the brief. |
| lift (29), rozier (3) | Solved by the invariants of the induction rule (brief). |
| phltl (14) | No information beyond the brief. |

Two conclusions follow for this direction.

- On amba_cl the saturated set is small and, as far as the samples show, already has no loop
  that matters. TRP++ fails because showing "no loop" for every eventuality is expensive, in both
  loop searches. A model would end the run, and neither loop search builds one.
- On genbuf_cl anything that needs the saturated set comes too late. Only the lasso search, or a
  SAT-based part that works from an unsaturated set, can help there.

## 4. Ideas

Each idea gives: what it is; soundness and proofs; expected gain; cost and risk; test plan;
effort. Notation follows the proofs document: A is the database, W_A its states (models of the
universal clauses), T_A its two-slice relation, H_l(A) the states of W_A with no path of positive
length to an l-state, Rel_l(A) the relevant states (`w_l and not l` in W_A).

### R1. The model-building walk (walk-directed temporal resolution)

**What it is.** Run the construction from the proof of the model existence theorem
(proofs, Theorem `model`) as an algorithm, on every saturated database, before the loop searches
of the round.

```
Walk(A):                                   A saturated, goals l_1..l_m
  s := a state of Init_A and V_A           prefer every w_l false
  j := 1; remember s as a round boundary
  repeat
    take a T_A-successor t of s            prefer l_j true, then w_lj false
    if t satisfies w_lj and not l_j:       t is a relevant state for l_j
       ask Loop(t) of the frame search (or bounded reachability, see R6)
       if it returns a path t ... t' with l_j at t': append it, s := t'
       if it returns a certificate a:  return BLOCKED(l_j, t, a)
    else s := t
    j := j mod m + 1
    at j = 1 (a round boundary): if s was a boundary before, return LASSO
                                 (prefix up to the first occurrence, then the loop)
```

The main loop of `Prover::search` becomes: saturate; Walk; on LASSO check the model against the
input clauses and answer Satisfiable; on BLOCKED apply the loop rule for l_j (the single
conclusion of the certificate a, or a breadth-first loop search for l_j, whose loop contains t)
and saturate; repeat. The present rounds stay as the fallback when the walk runs out of budget.

What resolution contributes:

1. **No dead ends.** At a saturated database every state of W_A has a T_A-successor
   (Lemma `restrict`) and Init_A and V_A is satisfiable (Lemma `init`). The walk never backtracks
   for a safety reason. LS4 and Aalta learn these dead ends one conflict at a time; here
   saturation has removed them all.
2. **Free choice of successor.** A set saturated under ordered resolution allows a backtrack-free
   assignment in increasing atom order with any preferred polarity (the model generation theorem
   of Dechter and Rish for directional resolution; the ordering of TRP++ ignores signs, so
   saturation is symmetric in polarity). Proof: assign atoms in increasing order and keep the
   invariant that no clause over assigned atoms is false. If both values of p falsified clauses
   C or p and D or not p, with p maximal in both, the resolvent C or D would be false, would not
   be a tautology, and so would be subsumed by a clause of the set that is false over smaller
   atoms, which contradicts the invariant. By the restriction lemma this applies to the
   successors of any state. So a successor that prefers "goal true, waiting literals false" can be
   built in one pass over the clauses, and the preference is honoured in atom order. In practice
   CaDiCaL with phases on the two-slice solver the frame search already holds does the same job;
   the theorem says the query can never fail.
3. **The loop rule for the one place the walk gets stuck.** A blocked state is in
   Rel_l(A) and H_l(A), so its certificate gives a conclusion that is false at a state of W_A.

**Soundness and proofs.**

- Satisfiable: the lasso satisfies Init_A at 0, V_A at every state and every step of A on every
  edge, and each `not w_l or l` holds somewhere on the loop. This is exactly what the proof of
  Theorem `model` needs, so the projection is a model. The answer does not rest on that
  argument: the lasso is evaluated against the input clauses by an independent check, as the
  lasso thread's models should be.
- Unsatisfiable: only by deriving the empty clause, as now. The walk adds no new kind of
  conclusion. A BLOCKED result leads to an ordinary loop conclusion with its certificate
  (Lemma `single`, Theorem `framesearch`), so the proof format does not change.
- Progress: the conclusion is false at t in W_A, so the following saturation lets a new clause
  in (the Progress part of the proof of Theorem `goal`, unchanged).
- Termination and completeness: a walk on a saturated database ends, because each step returns
  or extends the path and a boundary state must repeat within |W_A| + 1 rounds. Every BLOCKED
  result makes archive progress, so there are at most |U_n| + 1 walks. Hence "saturate; walk;
  conclude" alone is a decision procedure. The quiet round, in which every relevant state of
  every eventuality has to be accounted for, is no longer needed for a Satisfiable answer.

**Gain.**

- amba_cl (8): the direct target. The database is small, no loop is found, and sampled relevant
  states reach their goals in one or two steps, so each phase of the walk should cost one or two
  small solver calls. The open question is how soon a boundary state repeats (see risk).
- Every satisfiable problem whose first saturation ends: the run stops at the first closed walk
  instead of after a full quiet round. The lasso thread solves most of these already (Section 3),
  so on the benchmark set this is mainly amba_cl, the slow lift, amba and genbuf cases (17
  formulas take the lasso more than 1 s), and genbuf `spec_cl_9`.
- Unsatisfiable problems: sources are taken from a forward walk from an initial state, so they
  are reachable in T_A. This is the frame search's known weakness (brief, extension 3) removed by
  construction, and it also gives a principled choice of the next eventuality: the one that
  blocks the current candidate model, for which the loop search is guaranteed to give something
  new. Compare `--select-by=RR`, which gained 68 formulas at 10 s by choosing better.
- rozier/counter and other answers from saturation: in the final database the walk cannot be
  blocked, so it yields a model that can be checked, where TRP++ now has only "saturated". For
  counter the model has 2^n states; the walk should be optional there and limited by a budget.
- Nothing for genbuf_cl (no saturated set), O2formula and phltl.

**Cost and risk.**

- Closing the loop. The bound |W_A| + 1 is useless in practice. Two measures: (a) make the walk
  deterministic (fixed preferences, default polarity false), so that the system returns to the
  same idle states; (b) after a complete round, ask for a path of length up to d from the current
  boundary state back to the first boundary state, with both ends fixed; the cycle then contains
  a full round and is a valid loop. If neither closes within the budget, nothing is lost.
- Deep goals. Loop(t) is cheap when the goal is one or two steps away and can be expensive
  otherwise; the walk needs the same budgets as the frame search, and falls back to breadth-first
  search for that eventuality (R6 gives the path afterwards).
- One certificate per saturation may be slower than a whole breadth-first loop per saturation on
  unsatisfiable problems. Hence the variant "BLOCKED selects the eventuality, breadth-first
  search finds its loop".
- It resembles the explicit search of LS4. The differences are the three contributions above,
  and that every conclusion is a TRP++ loop conclusion.

**Test plan.**

1. Prototype outside TRP++, like `reach.cc` and `invgen.cc`: a program `walk.cc` that reads the
   dump of the instrumented build (`framesearch_dbg.h` in the scratchpad `reach` folder: lines
   I, U, S and G) taken at the first goal call, that is, right after the first saturation. It
   holds the two-slice relation in CaDiCaL, walks as above with bounded reachability of depth
   up to 8 for each goal, tries both ways of closing, and checks the lasso against the original
   SNF file. About 300 lines.
2. Measure per formula: closed or not, time, length of prefix and loop, rounds until closure,
   solver calls, and the number of BLOCKED results with the depth at which they were declared.
3. Compare with default TRP++ (lasso on) and LS4 at 60 s and 600 s.
4. Families and sample: the 8 amba_cl and genbuf `spec_cl_9`; the 17 formulas on which the lasso
   needs more than 1 s; 30 satisfiable rozier/formulas and all 39 rozier/counter the prover
   answers (to see long models and the budget); as controls 20 unsatisfiable formulas each from
   trp/N12x, forobots and lift, where the walk must end BLOCKED, with a count of how often the
   blocked eventuality is one for which the present run finds a non-redundant loop. About 180
   formulas.
5. Only if the prototype closes walks on amba_cl: implement in `search.h` with the frame search
   object, and run the hard set (898) and the full set at 10 s for regressions.

**Effort.** Prototype small to medium; integration medium.

### R2. Breadth-first loop search on relevant states only, with a SAT test for stopping

This is not resolution-to-SAT, but it follows from the same data and the Relevance theorem and
is cheap. It is included for that reason.

**What it is.** Breadth-first loop search computes H_l(A) on all of W_A. By Theorem `relevance`
only relevant states matter, and the single conclusion `not w_l or l or C` says nothing about
other states. Two changes:

1. *Syntactic.* In the loop search for l, treat `w_l` and `not l` as true in the current state.
   A new clause whose current part contains `w_l` or `not l` is inactive on every relevant state
   and is deleted, exactly like a clause that fails the left-hand-side check; the literals
   `not w_l` and `l` are removed from current parts. The hook is where
   `contradictsLeftHandSide` is called (`src/stl_tim/stl_tim.cc:307`).
2. *Semantic.* After each iteration (`loopsearch.h:216`), drop every candidate C with
   `V_A and w_l and not l and not C` unsatisfiable: C is true on every relevant state. If no
   candidate is left, no relevant state is in the current level, and the search returns "no
   loop" at once. The solver of the frame search already holds V_A on its x variables; each test
   is one call with assumptions. The same test with no candidate, `V_A and w_l and not l`
   unsatisfiable, skips the whole search for an eventuality nobody waits for.

**Soundness.** Let Z_k be the levels of Theorem `bfs`. Claim: with both changes, the candidates
of iteration k are false at a relevant state u exactly if u is in Z_k. Induction on k. A deleted
clause has a current part that is true at u, so it restricts to nothing at u, and deletion is
closed under subsumption, so the proof of Lemma `lhs` applies with "relevant state" in place of
"state of W_A". The hypotheses `next(C or l)` are evaluated at successors t of u. By
`aug S`, t satisfies l or w_l; if l, the hypothesis holds whatever C is; otherwise t is relevant
and the induction hypothesis applies. At a fixpoint the relevant states that falsify a candidate
form a set R with Post(u) inside R and not l for every u in R, so R is inside H_l(A), and
`not C and w_l and not l` is a certificate for each remaining C. Its single conclusion is the
clause TRP++ adds today. The pair conclusion is sound as well: a state with `not D and not l` is
relevant by `aug U`. For a Satisfiable answer the argument of Remark `singlebfs` goes through with
Rel_l(A) in place of W_A and Theorem `relevance`(1). The proof of unsatisfiability is unchanged:
conclusions are loop conclusions with a certificate. The `dfk` conclusion is excluded.

**Gain.** Every breadth-first loop search, on satisfiable and unsatisfiable problems. On amba_cl
the frame search shows the relevant states reaching the goal in at most two steps, so the search
should stop after iteration 2, where it now runs to an empty list over all of W_A and takes
between 50 s and the whole run per search. The gain is zero if the first two iterations are already the expensive ones;
that is the first thing to measure. On unsatisfiable problems the gain is shorter candidates
(more subsumption) and fewer iterations.

**Cost and risk.** At most one solver call per candidate and iteration. The shared loop-search
clause set is not changed (only new clauses are filtered), so the reuse between eventualities
stays. Risk: little effect where no step clause is triggered by l and the levels of relevant and
other states coincide.

**Test plan.**

1. No code: run the measuring build (scratchpad `meas`, the MEASIT lines) on the 8 amba_cl and
   on 30 hard-set formulas for 120 s and read off the iterations per search and the time of each.
   If searches on amba_cl take more than three iterations, go on.
2. Prototype in `loopsearch.h` and `stl_tim.cc` (about 100 lines), behind an option.
3. Compare with the default on the hard set (898) at 60 s and the 88 at 600 s: solved, loop-search
   time, iterations per search, candidates dropped, searches skipped. Check answers on the full
   set at 10 s and on the random-formula harness used for the left-hand-side check.

**Effort.** Small.

### R3. A clause feed into the lasso search

**What it is.** A queue from the prover to the lasso thread. At safe points (after each
`saturate`, after each temporal resolution step) the prover copies selected clauses into plain
integer vectors, as `makeLassoProblem` does, and the lasso thread adds them at every state of its
unrolling before the next solve. The lasso problem is built with the waiting literals declared
from the start, so that augmentation clauses and loop conclusions can be stated.

Three small changes belong with it and can be tested separately.

- **R3a, the bounded Dead test.** After a result 20, if `act` is not among the failed
  assumptions (or a second solve without `act` is unsatisfiable), the clauses not guarded by
  `act` are unsatisfiable. All of them except the initial, universal and step clauses can be
  satisfied by setting the f variables true and lambda, inLoop, here and seen false. So there is
  no path of length k from an initial state in the over-approximation, and the problem is
  unsatisfiable. Three lines after `lassosearch.h:346`.
- **R3b, bounds that grow geometrically.** If a lasso of length k exists, one of every greater
  length exists: follow the loop one more state and move the back edge one state on; the loop
  holds the same states, so the eventuality constraints hold as before. So k may be raised in
  steps (for example by a factor of 1.5), and a bound may be given up after a conflict limit,
  without losing completeness. The search then avoids the bounds just below the shortest model,
  whose refutations are the expensive calls, and are thrown away anyway (Section 2.1).
- **R3c, a starting bound from the prover.** Once the first saturation has ended, the frame
  search knows how many steps relevant states need to reach each goal (its `final k`
  statistics). The sum over the goals is a natural first bound to jump to.

**Which clauses to send, and why.**

| Clause kind | Does the bounded search have it already? | Send? |
|---|---|---|
| Derived initial clauses | Yes: consequences of the clauses at state 0, learnt once and kept for all k | No |
| Universal clauses derived without steps | Learnt separately at each state; the derived clause holds at all states at once | Short ones (up to 3 or 4 literals) |
| Universal clauses derived through steps (the Conv rule) | Only by looking ahead; near the end of the unrolling only through the closing constraints, so relearnt and lost at every k | Yes; these remove dead ends. With a small saturated set (amba_cl: 6,600 to 14,800 clauses) send all universal clauses |
| Derived step clauses | Consequences of two adjacent states; learnable locally | No, or short ones only |
| Invariants of the induction rule | Implied at state i by i steps of propagation | Yes: few clauses, and they turn a multi-step argument into unit propagation |
| Loop conclusions `not w_l or l or C` | No. They state that l is unreachable from a region at any distance; with `aug U` they give `D or l or C`, which the bounded encoding implies only through the eventuality chain of one bound | Yes, always |
| Augmentation clauses | Needed to give w_l its meaning | Yes |

On satisfiable inputs where no loop is ever found (amba_cl) there are no loop conclusions to
send; the useful part is the dead-end knowledge of the saturated set. On inputs whose saturation
does not end (genbuf_cl) only short universal clauses and invariants arrive.

**Soundness and proofs.**

- Satisfiable answers cannot become wrong, whatever is added: a model of the larger formula is a
  model of the present encoding.
- No lasso is lost. By Theorem `sound` the canonical expansion of every model satisfies every
  clause of the database. The canonical expansion of an ultimately periodic model is ultimately
  periodic with the same prefix and loop, because w_l(t) depends only on the suffix from t. So
  the larger formula has a model at bound k whenever the present one has.
- R3a answers Unsatisfiable from clauses that all models satisfy. As a rule of TRP++ it is "no
  path of length k from the initial states": the conclusion is the empty clause, the premises are
  the clauses in the solver's final conflict, and the certificate is an LRAT proof of the
  unrolled formula from CaDiCaL (or the prover simply continues and derives the empty clause by
  saturation, with the lasso answer used only to stop early in runs that need no proof).

**Gain.**

- amba_cl, genbuf_cl and the slow lift models, if the lasso search fails there because of
  expensive refutations at small bounds (R3b, R3c) or because of dead ends (the feed). Which of
  the two it is, is not known: the bound reached at the time limit is not in the result files.
- R3a fires only on an unsaturated database, since a saturated one has no dead ends. Its use is
  between a loop conclusion and the end of the saturation that follows it, so it can save at most
  the last saturation of a refutation (on O2formula, where the set grows 2.5 times per round,
  that is more than half of the run), and it decides at once inputs with no path of length k,
  where the first saturation may be slow.
- No gain where the lasso already answers in milliseconds, which is most satisfiable formulas.

**Cost and risk.** Every clause sent is copied to every state, so the limit on the literals of
the encoding (`literalsPerState`, `lassosearch.h:210-226`) must count them. The prover's data
structures are global and not safe for threads; only copies made by the prover thread at safe
points may cross. A long solve delays the arrival of clauses; important ones (units, loop
conclusions) justify interrupting the solver through its terminator and solving again.

**Test plan.** All offline first, with `--lasso-only`.

1. From the 600 s logs, or a rerun with statistics, record the bound each of the 20 unsolved
   amba_cl and genbuf_cl formulas reached and the time per bound. This tells whether small-bound
   refutations are the problem.
2. R3b: an option for the growth factor and a conflict limit per bound. Compare factors 1 (now),
   1.5 and 2 on the 20 formulas, the 17 slow lasso formulas and 200 random satisfiable ones
   (time to model, length found).
3. Feed: dump the prover's clause set after 1, 5 and 20 s (the dump format of `reach.cc`), build
   SNF files "input plus selected clauses" for the selections of the table, and run
   `--lasso-only` on each for the remaining time. Measure the bound reached, time and conflicts
   per bound, and the answer. Families: amba_cl 8, genbuf_cl 12, lift (the 13 slow satisfiable
   and 10 unsatisfiable), rozier 3, O2formula 5, and 10 controls each from acacia, forobots and
   trp/N12x. About 90 formulas, 5 variants.
4. R3a: count, on all unsatisfiable formulas of the full set, how often it fires on the input
   alone and at which k; then on input plus invariants; then on the dumps of step 3.

**Effort.** R3a and R3b very small. The offline feed experiment small. The queue between the
threads medium.

### R4. The induction rule on the grown database, with targets from the eventualities

**What it is.** Three extensions of the rule, in increasing order of risk.

1. *Apply it again.* After augmentation and after each temporal resolution step that gave
   something new, apply the rule to the current initial, universal and step clauses with a small
   budget. Invariants found earlier stay inductive when the database grows (W_A and T_A only
   shrink), so the engine and its invariants can be kept; only the "reachable" verdicts must be
   checked again. Loop conclusions are universal clauses about the unbounded future; forward
   reachability under them is a different set from the one the rule sees at the start.
2. *Targets that are cubes.* For each eventuality clause `D or sometime l`, the target
   `not D and not l`. If no reachable state satisfies it, the rule concludes clauses that entail
   `D or l`, the eventuality clause is redundant, and no loop search is needed for it in any
   later round. The present targets, single literals, find this only when D is one literal that
   is never false.
3. *A tight waiting literal* (optional). Today only a lower bound on w_l is in the database, so
   in the over-approximation w_l can be true anywhere and no forward argument can use it. The
   following clauses are sound and make w_l a function of the past:
   `not w_l or not l` (universal); for an eventuality clause `D or sometime l` that is the only
   one with goal l, with D = d_1 or ... or d_m: the initial clauses `not w_l or not d_j` and the
   step clauses `w_l or next(not w_l or not d_j)`. They say that w_l holds only while a request
   is pending.

**Soundness and proofs.** Points 1 and 2 are the present rule on a larger premise set and with
other targets; the certificate is unchanged (the inductive clause set and the premise ids, which
now include derived clauses with their own derivations). For point 3 the invariant of Theorem
`sound` has to be stated for the *pending expansion* instead of the canonical one:
w_l(t) holds iff l is false at t and some eventuality clause with goal l had D false at some
t' <= t with l false on [t', t]. Every rule stays sound. The augmentation clauses hold by
definition. For a loop conclusion, a pending w_l(t) gives l at some later time because the model
satisfies the eventuality clause at t', which is all that the proof of Lemma `single` uses. The
new clauses hold by definition. Resolution and the induction rule are sound for any trace.
Completeness is not affected, since only sound clauses are added. With `not w_l or not l` the
single conclusion resolves to the shorter `not w_l or C`. This point changes the calculus and
needs its own check on random formulas.

**Gain.** Unknown; the first application moved the hard set from 113 to between 152 and 179
solved, and that is the only evidence that forward information matters. Likely families: lift
and rozier (where the first application works), amba and genbuf (eventualities whose condition
never arises would no longer need a "no loop" proof).

**Cost and risk.** The saturated set is much larger than the input, and the rule's solver is
loaded with it. Use the input, the loop conclusions and short derived universal clauses only.
The budget is paid in every round.

**Test plan.** As for the first invariant experiment, by appending to the input.

1. Dump the database at the end of rounds 1, 2 and 4 on the hard set formulas that time out at
   60 s with `--induction`. Run `invgen.cc` on the dump with literal targets and with the cube
   targets of point 2. Count the new clauses that the database does not already contain, and the
   eventualities discharged.
2. Where there are any, append them and rerun; compare solved and time with `--induction` alone.
3. Point 3 only if point 1 shows invariants that mention waiting literals would help.

**Effort.** Small for 1 and 2; medium for 3.

### R5. Merging eventualities with stable goals

Outside the assigned direction; its side conditions are the SAT-checked kind.

**What it is.** Call a literal p *stable* in A if A has (or entails) the step clause
`not p or next(p)`. Given eventuality clauses `D_i or sometime l_i` and stable p_i with
`not l_i or p_i` universal, for i = 1..n, add a new proposition q with the definition
q <-> (p_1 and ... and p_n) and the eventuality clause

    D_1 or ... or D_n or sometime q,

and try this eventuality first. This is the law that "eventually always" distributes over
conjunction; the translation into SNF hides it, because `sometime always p` becomes an
eventuality for a name of `always p`, and that name is exactly a stable literal.

**Soundness and proofs.** If all D_i are false at t, each l_i holds at some t_i >= t, p_i holds
from t_i on by stability, so all p_i hold at the latest of the t_i, and q with them. The
definition of q is an extension by a new symbol. The premises are n step clauses, n universal
clauses and n eventuality clauses, all checkable by inclusion, or by two propositional
unsatisfiability tests per i on the two-slice solver when stability and the implication are only
entailed. The conclusion is an eventuality clause, so the rest of the refutation is ordinary
temporal resolution. If the loop search for q finds nothing in the first round, the merged
clause can be deleted again: it is entailed, so completeness does not depend on it.

**Why it matters.** With n separate eventualities, the loop for one goal has to speak about which
of the others are still waiting, and the loops grow as 2^k (brief, O2formula). With the merged
eventuality the argument is made once.

**Measured here.** `<work>/A/gen_o2.py` writes
O2formula for any n (its output for n = 5 is identical to the benchmark file) and optionally
adds the merged clauses by hand. `bin/trp++ --no-lasso --time-limit=10`, on the laptop:

| n | 5 | 6 | 7 | 8 | 10 | 20 | 100 | 300 | 600 | 1000 |
|---|---|---|---|---|---|---|---|---|---|---|
| as in the benchmark | 0.02 s | 0.17 s | 1.5 s | (35 s, brief) | unsolved | unsolved | unsolved | unsolved | unsolved | unsolved |
| merged eventuality first | | | 0.001 s | 0.001 s | 0.001 s | 0.002 s | 0.04 s | 0.42 s | 2.0 s | 6.8 s |
| merged eventuality last | 0.02 s | 0.17 s | 1.5 s | > 10 s | > 10 s | > 10 s | | | | |

With the merged eventuality first, the run for n = 100 uses one application of the temporal
resolution rule and 3,878 resolvents. Placed last it changes nothing, because the default order
works through the original eventualities first. The first row from n = 8 on was not rerun here:
35 s for n = 8 is the brief's figure, and the brief counts 2 of the 22 O2formula instances
(n = 7 to 1000) as solved at 600 s, so "unsolved" means unsolved at 600 s. The runs for n = 600
and 1000 had a 20 s limit.

**Gain.** O2formula: all 22 instances that time out at 10 s, if the real files behave like the
generated ones.
Possibly phltl, if its eventualities have stable goals; no phltl file was available on the laptop
to check, and the pigeonhole core would remain hard for resolution. Elsewhere only where a
formula has several `sometime always` parts.

**Cost and risk.** One more eventuality, searched first. Which subsets to merge is a heuristic;
start with all eventualities that have a stable goal, and delete the merged clause if its search
finds no loop. The risk is that it helps one family only.

**Test plan.** Implement as a pass after the first saturation (stability and implication by
inclusion in the saturated set, then by SAT). Run on O2formula (38), phltl (18), O1formula (4),
rozier/pattern (121) and a sample of 200 rozier/formulas, at 60 s, against the default; report
how many formulas have at least two stable goals, solved, and time. Check answers against Spot
where it has one.

**Effort.** Small to medium.

### R6. Keeping the levels of breadth-first loop search

**What it is.** Store the lists L_1, L_2, ... of a loop search instead of overwriting them
(`loopsearch.h:257-262`). A state of W_A satisfies all clauses of L_k exactly if it has a path of
length 1..k to the goal, so the lists are an exact ranking function in clause form. Uses:

- *Path oracle for R1.* From a state of rank r, a successor that satisfies l or all of L_(r-1)
  exists; one small solver call per step, no search. This replaces Loop(t) for goals that are
  far away, and for the final database it gives models where they are long (rozier/counter).
- *Seeds for the frames.* The cubes `not C`, for C in L_k, may be added at level k of the frames
  for l: if all cubes of L_(k-1) are at level k - 1, the frame invariant (Inv) holds for them by
  Theorem `bfs`(1). A goal could then go from breadth-first search back to the frame search with
  exact lower levels.
- *A lower bound for the lasso search.* If every initial state has l pending and none satisfies
  all of L_m, no model has l within m steps, so no lasso of length up to m exists and the bounds
  up to m can be skipped.

**Soundness.** Each use follows from Theorem `bfs`(1); the lasso answer is checked in any case.
With R2 the lists are exact on relevant states only, which is where the walk needs them.

**Gain.** Mainly as support for R1 (deep goals, model output). The lower bound matters only when
models are long, where the lasso search does not win anyway.

**Cost and risk.** Memory for the lists when a search has very many iterations; keep them only on
request.

**Test plan.** Part of the R1 prototype: on rozier/counter, compare the walk with bounded
reachability against the walk with stored levels (time per step, longest model produced).

**Effort.** Small.

### R7. Considered and not recommended now

- **Completeness of the lasso search by a simple-path test.** A bounded search becomes complete
  when no initialised path of length k without repeated states exists. The states must then carry
  the fulfilment information of every eventuality, the encoding needs all-different constraints,
  and the bound it reaches is the recurrence diameter of the over-approximation, which stays
  large until the database is nearly refuted, at which point R3a fires as well. Its
  Unsatisfiable answers would have no resolution proof.
- **Lazy saturation.** The frame search needs T_A, not a saturated set, for the soundness of its
  certificates. One could add many loop conclusions and saturate once. But without saturation
  the states have dead ends, the frame search then needs the Dead rule and backtracking, and the
  result is an IC3-style liveness checker inside TRP++, which the brief rules out.
- **Loop cubes as sources or frame seeds.** Loop conclusions already in the clause set exclude
  their cubes from W_A for waiting states, so the frame search gets them through `sync`. Nothing
  more to import.
- **An upper bound on the lasso length from loops or levels.** The levels bound the distance to
  each goal, not the length of a model: closing the loop needs a repeated state, and the only
  bound on that is |W_A| times the number of goals.

## 5. Answers to the questions in order

**1. What do the SAT-based parts take, and what do they ignore?** Section 2.

**2. What could be imported?**

- *Derived universal, step and initial clauses.* Into the lasso search: universal clauses derived
  through steps, short universal clauses, invariants; not derived initial or step clauses (table
  in R3). Into the induction rule: the current clause set at each application (R4).
- *Loop conclusions.* Into the lasso search always, with the waiting literals (R3); into the
  induction rule as part of the grown database (R4). They are the only clauses the bounded
  search cannot derive at any bound. On satisfiable problems with no loop there are none.
- *Partial loop-search iterates.* As exact distances: path oracle, frame seeds, lower bound (R6).
  As a stopping criterion on relevant states (R2).
- *Eventuality-related clauses.* The conditions of eventuality clauses as targets of the
  induction rule (R4); merged eventualities (R5).
- *The saturated set as a whole.* As the transition system of the walk (R1). This is the import
  that prunes most on satisfiable inputs, because it removes every dead end at once; and it is
  the only one for which the existing data shows a family (amba_cl) where the saturated set is
  small and the run still fails.
- *Would slow propagation without pruning:* long resolvents, derived step clauses, derived
  initial clauses, and the whole saturated set when it is large (genbuf `spec_cl_9`: 224,385
  clauses per state of the unrolling).

**3. Can resolution make the lasso search complete or shorter?** Shorter: yes, by clauses that
hold at every bound (R3), by a first bound from the frame statistics (R3c), by a lower bound
from the levels (R6); the geometric schedule (R3b) needs no resolution but is what makes jumps
safe. Complete: not through a bound on the length (R7). The lasso thread can answer
Unsatisfiable in the bounded Dead case (R3a). A complete combination exists in a different
form: the walk of R1 searches for the lasso inside the saturated over-approximation, and every
failure of the walk is an application of the loop rule.

**4. Novel ideas.** R1 (the proof of model existence as the search strategy, and as the selector
of sources and eventualities), R2 (relevance in breadth-first loop search, with a SAT test for
stopping), R3a and R3b, the tight waiting literal of R4, R5 (merging stable goals), R6 (levels
as ranking functions).

## 6. A common benchmark selection

For all the tests above, one selection keeps results comparable.

- The 88 formulas of `unsolved88.txt`, which time out at 10 s (lift 29, amba_cl 8, genbuf_cl 12,
  rozier 3, O2formula 22, phltl 14), at 600 s. According to the brief TRP++ solves 11 of them at
  600 s and 36 with invariants.
- The hard set of 898 at 60 s, for anything that changes the prover's main loop (R1, R2, R4, R5).
- Controls at 10 s, 20 formulas each, half satisfiable and half unsatisfiable where the family
  has both: trp/N12x, trp/N12y, rozier/counter, rozier/pattern, acacia, forobots, anzu (the
  easy amba and genbuf), lift. These are solved in milliseconds now, so they show overhead.
- Always: answers compared with the Spot verdicts, and for models the independent check against
  the input clauses.

## 7. Ranked shortlist

1. **R1, the model-building walk.** The only idea that uses what resolution alone provides (a
   state graph without dead ends, and the loop rule as the response to a stuck walk), and the
   one the amba_cl data points at: small saturated sets, no loops, goals one or two steps away,
   600 s spent proving it. It gives checked models for Satisfiable answers and reachable sources
   for the loop rule, and it keeps every proof as it is. The offline prototype is small. The
   risk is closing the loop.
2. **R2, breadth-first loop search on relevant states with a SAT stopping test.** About 100 lines
   and one lemma, applies to every loop search, and attacks the same 590 s on amba_cl from the
   prover's side. Its first test needs no code (iterations per search from the measuring build),
   so it should be run first.
3. **R5, merging eventualities with stable goals.** Already measured by hand: O2formula up to
   n = 1000 in under 7 s, where the unchanged formula for n = 8 takes 35 s and larger ones are
   unsolved at 600 s. It targets 22 of the 88 formulas. It is narrow, and it is not a SAT
   technique; it is ranked here on evidence.
4. **R3, the feed into the lasso search, starting with R3a and R3b.** Two changes of a few lines
   (the bounded Dead test, geometric bounds) and one offline experiment that tells which clause
   kinds help. The only idea here that can reach genbuf_cl, where no saturated set exists.
5. **R4, points 1 and 2: the induction rule after loop conclusions and with eventuality
   conditions as targets.** Cheap to test with the existing `invgen.cc`; the gain is unknown, and
   the test tells quickly whether later databases have new invariants at all.
