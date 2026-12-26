# J. A walk that looks for loops, next to counting

26 December 2026. Builds what Sections 6 and 8 of `E_counting_and_loops.md` proposed. Marks: **[proved]** short proof
given here; **[measured]**; **[open]**. Built in and on by default: `--loop-walk`, as part of `--counting=thread`.

## 1. In short

- The searches for loops so far start from the goal and work backwards over all states, whether they can be reached or
  not. The walk goes forwards from an initial state, from goal to goal. When the next goal cannot be reached any more,
  the reason is a loop, and one that matters: it contains a state that can be reached. [proved]
- Each loop, and each state without a successor, gives a universal clause by the ordinary rules. When no initial state
  is left, the clause set is refuted; when the walk comes back to an earlier state, it has a model. So the walk decides
  satisfiability on its own. [proved]
- The counting rule gets these clauses too, and then needs fewer rounds. The two take turns. [proved] But the walk alone
  solves nearly as much (Section 7). [measured]
- The search engine under both is new: it works on the state propositions only, and it keeps what it has learned from
  one number of rounds to the next. [measured]
- Proofs are proofs in the format as before. The only new kind of line gives a name to a conjunction of literals.

## 2. The rules

A is the clause set with a waiting literal w_l for each eventuality literal l, as augmentation defines it. T(x, y) are
its clauses over a state x and the next one y. A **goal** g is a literal that holds infinitely often in every model: l,
if `sometime l` holds unconditionally, and `not w_l` otherwise.

**Loops.** Let J be a finite set of clauses over one state with

    (1)  J(x), T(x, y)        |=  J(y)
    (2)  J(x), g(x), T(x, y)  |=  false.

Then conclude `always (not C_1 or ... or not C_k)` for J = {C_1, ..., C_k}. [sound: proved]

*Proof.* Every state of a model has a successor. If J holds in a state of a model, by (1) it holds from there on, and by
(2) g never does. But g holds infinitely often. QED

This is the temporal resolution rule for the eventuality `sometime g`: `J => next always not g`, with g false in the
present by (2). The conclusion is a disjunction of cubes. Each cube of several literals gets a name, p <-> cube, as in
the usual translation into clauses, and the conclusion is one universal clause over names and literals.

**States without a successor.** If a cube K(x) and T(x, y) are contradictory, `always not K` follows. This is step
resolution.

## 3. The walk

It keeps a path of states x_0, ..., x_n, where x_0 is an initial state. Let x be the last one.

1. If x has no successor, exclude it, with a cube K as small as the solver makes it.
2. Otherwise choose a goal g that has not been met in this round; a round ends when all goals have been met. Of several,
   take the one that has given most loops, where recent loops count more: a goal that cannot be reached is best found
   out first. Ask whether a state with g and a successor can be reached from x (IC3, `reachability.h`).
3. If so, add the states up to its successor to the path, and note all goals met on the way. If the new last state has
   been there before, and all goals have been met since then, stop: the path is a model.
4. If not, the clauses of IC3's last frame that matter are a set J with (1) and (2), and J holds in x. Exclude J.
5. After 1 and 4, cut the path before its first excluded state. When no state is left, take another initial state. When
   there is none, stop: the clause set is unsatisfiable. Otherwise go on from the new last state. What IC3 had learned
   there is kept with the state and used again.

**Correct and terminating.** [proved] There are finitely many valuations of the state propositions, those that a step or
an initial clause can speak about, and each exclusion removes at least one of them for good. Between two exclusions the
path only grows. A pair (last state, goals met in this round) comes back after finitely many steps. Between the two
occurrences a round must have been completed, as the set of goals met grows with every step inside a round. So all goals
have been met in between, and step 3 stops. In the model, every goal holds infinitely often: `not w_l` infinitely often
together with the clauses that define w_l gives `D or sometime l` at every state.

The model is checked against the input clauses before it is used, and so is every clause of step 1 and 4, by a separate
solver, before anything is concluded.

**Relation to other work.** The walk is not a new algorithm. For one goal it is rlive ([Xia, Cimatti, Griggio and Li,
CAV 2024](https://es-static.fbk.eu/people/griggio/papers/cav24.pdf)): the depth-first search from goal to goal, the
inductive invariant that is excluded when the goal cannot be reached (their "shoal", here a loop), and the test for
states without a successor are all there. Its authors describe rlive as a depth-first variant of k-liveness, the
counting rule here. [Sindoni, Griggio and Tonetta (FroCoS
2025)](https://es-static.fbk.eu/people/griggio/papers/frocos25.pdf) state rlive as a rule of temporal deduction that
generalises the one for k-liveness, and have its proofs checked in PVS, for one fairness condition. FAIR and k-FAIR also
use invariants to exclude states.

What is added here: several goals are kept apart, with a choice between them, and not merged into one; eventualities may
be conditional; an exclusion is a conclusion of the temporal resolution rule over the given clauses, so a refutation is
an ordinary one, with a proof that `trp_check` checks. We know of no earlier use in clausal temporal resolution, where
loops have been searched for backwards from the goal, but have not searched the literature systematically.

## 4. With the counting rule

A loop conclusion is a universal clause that every model satisfies. So the counting rule may use it, and the clauses
that IC3 has learned for the counter stay true, since there are only fewer states. By Theorem 2 of document E each round
of loops lowers the number of rounds that a path can complete. [proved]

Counter and walk get the same number of calls of the SAT solver in turn, 2,000 at first and half as many more each time.
The first to succeed answers.

## 5. The search engine

`reachability.h` is an IC3 engine for clause sets. The one it replaces here (in `inductionrule.h`, still used by
`--induction`) treats all propositions alike. The differences:

- **State propositions only.** A step clause restricts the next state only by its next part. So whether a state can be
  entered, and then left towards the target, depends only on the propositions in next parts and in initial clauses.
  Lemmas and states to be blocked mention no others. In a circuit these are the latches, a small part of all signals.
- **Definitions are evaluated.** A proposition with the universal clauses of g <-> (a_1 and ... and a_k) has the value
  that its parts give it. Such clauses are found once.
- **Predecessors without solver calls.** From a state that steps into a cube, the literals that matter are found by
  following the reasons backwards: for each clause that must hold one true literal is enough.
- **Frames are kept.** From R to R + 1 rounds, the counter gets one more latch, and all lemmas stay true. When the walk
  comes back to a state, its lemmas are still true as well, since clauses are only added.
- **Generalisation** looks at the states that stop it, and blocks them too if that is possible (Hassan, Bradley and
  Somenzi, 2013).
- CaDiCaL simplifies the clause set once, at the start, with the state propositions kept.

## 6. Proofs and models

`--proof` writes a proof or model for every answer of the walk, too, and `trp_check` checks it. For a loop that excludes
the cubes C_1, ..., C_k the proof has the two conditions of Section 2 as propositional steps and one conclusion of the
loop rule. The one new kind of line, `d p lits`, names a conjunction, so that the disjunction of cubes is a clause
([proof_format.md](../proof_format.md)). Only the loops that the final step needs are written. The proof ends with the
empty clause, either since no initial state is left, or by the counter with these loops as further premises.

A model of the walk is written like one of the lasso search. There is no walk with `--counting-certificate`, whose
format has no loops.

## 7. Measurements

All with the default options, that is, with resolution and the lasso search in the other threads. "Before" is the
program without anything of this document.

**The formulas** (the 13,528 of `F_literal_loops.md`, 10 s):

| | Before | Now |
|---|---|---|
| solved | 13,489 | 13,503 |
| gained, lost | | +14 -0 |
| time, where both solve | 608 s | 382 s |

The 14 are amba_cl 15 to 18 (satisfiable, each in less than half a second), eight of `pps-arbiter-strict`, phltl_7_6 and
sejk-f_14_simp_b. No answers differ. No formula got much slower, and 40 got much faster.

**Liveness circuits** (60 s, see [liveness_circuits.md](../liveness_circuits.md)). Arbiters and queues were used for
tuning. The other families were run only when the program was finished.

| | Tuning (80) | Testing (230) |
|---|---|---|
| before | 25 | 119 |
| new search engine, counting only (`--loop-walk=off`) | 36 | 132 |
| walk and counting (default) | 48 | 155 |
| walk without counting (`--loop-walk=only`) | 48 | 161 |

In each step from "before" to the default nothing was lost.

**QBF and modal logic** (the 793 problems of [qbf_modal_benchmarks.md](../qbf_modal_benchmarks.md), 20 s): the same 384
solved, in the same time. (This was measured before the last details of the walk were chosen. They do not matter here:
these problems have no eventualities, so there is nothing to walk to, and the thread ends at once.)

**Is counting still needed?** Yes, though for few problems. Without it the walk loses 4 of the 13,528 formulas in 10 s
(O2formula 300 and 400, phltl_6_5 and phltl_7_6), and gains none. With 60 s for the 35 formulas that take more than 2 s
or are not solved in 10 s, it solves 17, and walk and counting 21: O2formula 600 to 800 and phltl_7_6 are lost. Nine of
the 17 take more than twice as long, and none gets much faster. On the tuning circuits there is no difference.

On the testing circuits the walk alone gains `lmcs06prodcell` 2 to 4 of both years, probably since it has the thread to
itself. But these circuits must not decide it, or they are no longer a test. The walk alone would be the simpler
calculus, as it uses only the loop rule and step resolution. For now the default is both.

**Checks.** `trp_check` verified a proof or model for every answer on the circuits. Random small problems, with the
answers compared to those of resolution alone and every proof or model checked: 6,000 runs with the walk, alone, in turn
with counting, and with turns of a few solver calls so that they alternate often, 2,500 of them with the search as it is
now. No errors. The sanitizers for memory and for data races found nothing in this code.

## 8. What did not help

Tried on the tuning circuits, without a gain, and left out:

- larger loops, by leaving out cubes as long as (1) and (2) hold;
- weaker generalisation in IC3;
- looking for invariants of all states among the lemmas learned for one;
- after an exclusion, going back to the last state between two goals that is still there, not to the last goal: no
  change on most of the circuits, and slower on some small problems.

Three details of the walk were chosen on 12 tuning circuits and 6 formulas (walk without counting, 45 s):

- keeping what IC3 has learned for each state of the path: without it `cusarb32` is not solved;
- counting all goals met on the way: without it `cuabq8f` takes 14.7 s, not 11.8 s, and `cuabq8mf` 4.7 s, not 1.5 s;
- taking the goal with most loops first, not the goals in a fixed order: better on 7 problems, worse on 2 (`cuabq8f`,
  `cusarb32`), with the same total time. On small problems it saves up to two thirds of the loops.

## 9. Open

- The arbiters `cutarb16` and `cutarb32`, the queues `cufq1` and `cutq1`, and `arbi...p03`, all of the tuning set. On
  `cutarb16` most exclusions are states without a successor: 3,843 against 232 loops in 45 s. They are found one at a
  time.
- Problems without eventualities. The walk could take single steps there, as a search for a model that learns from dead
  ends.
- phltl from 8_7 on. These formulas encode the pigeonhole principle, which has no short resolution proofs.
