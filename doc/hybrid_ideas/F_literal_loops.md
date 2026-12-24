# F. Literal loops, and a fair order of the loop searches

24 December 2026. Continues `E_counting_and_loops.md`. Marks: **[proved]** short proof given here;
**[measured]**; **[open]**. Both parts are built in and on by default: `--literal-loops` and `--loop-limit`.

## 1. In short

- Three quarters of the loops that refutations use are made of single literals: the loop is a disjunction p_1
  or ... or p_k. The greatest loop of this form can be found with at most 2n + 1 calls of a SAT solver for n
  propositions, where breadth-first search can need exponentially many clauses. [proved, measured]
- When breadth-first search takes exponential time, it is often for one goal, while another goal has an easy
  loop. Searches with a limit that grows only when no goal gives anything new avoid this, and cost at most a
  constant factor in resolvents. This needs no SAT solver. [proved, measured]
- Neither changes what is concluded: the conclusions are those of the loop rule, and the proofs (`--proof`)
  need nothing new.

## 2. Setting

A is the database after augmentation (its universal and step clauses), V its states, T its steps between
states of V. For the goal l with the waiting literal w, a set of states L is a **loop** if every successor of
a state of L is in L and has l false. From a loop the rule concludes, for every x in L, that w and not l do
not both hold: if they did, l would be false from then on, but must come. Loops are closed under union, so
there is a greatest one, and breadth-first search finds it.

## 3. Literal loops

A **literal loop** is a set P of literals such that the states with at least one literal of P are a loop:
every successor of a state with a literal of P has l false and has a literal of P.

**Lemma 1.** The union of two literal loops is a literal loop, so there is a greatest one, P*. [proved]

*Proof.* A state with a literal of the union has a literal of one of the two, and so do its successors, with l
false. QED

**Procedure.** Start with P = all literals. While there is a step x, y in T where x has a literal of P, and y
has l or no literal of P, remove from P every literal that is true in x.

**Theorem 1.** The procedure ends after at most 2n steps, with P = P*. [proved]

*Proof.* Every step removes a literal, since x has one, and there are 2n. When there is no such step, P is a
literal loop. P* is never touched: assume that P contains P* and that a literal p of P* is true in x. Then y
has l false and a literal of P*, so of P, and the step x, y is not one that the procedure uses. So P contains
P* at the end, and P* contains P since it is the greatest. QED

Each step is one satisfiable call: the clauses of A over x and y, the disjunction of P over x as a constraint,
and l(y), or not p(y) for all p in P, as assumptions. The program first removes all steps to l, then those to
a state without a literal of P. (The first kind cannot come back: P only shrinks.)

**Conclusions.** `not w or l or not p` for every p in P*. If P* contains some p and not p, every state is in
the loop and the conclusion is `not w or l`. The program asks the solver which of them are false in some state
(w true, l false, p true), and concludes only those: they are new, since a clause that follows from the
universal clauses holds in every state. If there are none, the search goes on with breadth-first search for
this goal.

**Soundness and completeness.** The rule is the loop rule for a loop found in another way, so it is sound.
Every conclusion excludes a state, so there are finitely many. The prover says "Satisfiable" only when
breadth-first search has found nothing new for any goal, so nothing is lost. [proved]

**What makes it fast.**

- The last 512 steps found are kept as bit vectors for all goals. A step stays usable until a new clause
  excludes it. Most literals are removed by a known step, without the solver.
- The solver prefers to make the literals of P true (`phase`), in both states: then a step removes many
  literals at once.
- The effort is limited (memory accesses counted by the solver, so it does not depend on the machine) to some
  hundredths of a second, and later to a share of what resolution has done. On inputs with thousands of goals
  without loops the search would otherwise take longer than the rest of the proof.

## 4. The order of the searches

A round of the prover tries the goals in turn until one gives a new clause. Without limits, one goal whose
breadth-first search is exponential stops everything, however easy the loops of the others are.

**The schedule** (`src/prover/schedule.h`). There are levels with the limits L, 4L, 16L, ... (in resolvents; L
= `--loop-limit`). Level k with the limit L_k has two parts. Let m be the number of goals that had not been
searched to the end when the first round after the last new clause began.

1. Every goal gets a search of at most L_k resolvents.
2. The goals in turn get searches of at most 3 m L_k resolvents in total; the first goal may use all of them.

A new clause ends the round as before. If there is none in both parts, the next level begins. A goal that has
been searched to the end is not searched again until there is a new clause, but m stays the same until then. A
goal that has been stopped at a limit is not searched again with the same one, even if there are new clauses
since. If only one goal is left, it has no limit.

**Theorem 2.** Take a clause set, and let c be the number of resolvents that searches without limits generate
in the same order until one gives something new (or all have ended). Let c' be the smallest number that a
search for any one goal needs to give something new. Up to the next new clause, a search that starts at the
first level generates at most max(mL, 28/9 c) + c resolvents, and also at most max(mL, 28/3 m c'). [proved]

Here every search that is stopped counts as many resolvents as its limit. It can generate more, since the
limit is looked at between inference steps: the resolvents of its last step come on top.

*Proof.* A search without a limit for one goal always generates the same number of resolvents, and one that is
stopped and goes on later generates no more than its limits allow. Level k generates at most 4 m L_k: m L_k in
the first part and 3 m L_k in the second. If 3 m L_k > c, no search of the second part is stopped before one
gives something new, or all have ended: each still has more than it needs. (Nor is one left out because it was
stopped before at the limit it has now or a larger one: then it needs at least as much as that limit.) So take
the first k with 3 m L_k > c. The second part of level k then generates at most c. If k = 0, the total is at most
mL + c. Otherwise 3 m L_(k-1) <= c, so m L_k <= 4/3 c. The levels before k generate at most 4 m L_k (1/4 + 1/16
+ ...) = 4/3 m L_k and the first part of level k at most m L_k, together at most 7/3 m L_k <= 28/9 c. If only
one goal is left earlier, its search without a limit takes the place of the second part of level k: it
generates at most c, and at most 28/9 c or mL have been generated before.

For the second bound take the first k with L_k > c': the first part of level k gives something new. The total
is at most mL if k = 0, and otherwise L_k <= 4c' and it is at most 7/3 m L_k <= 28/3 m c'. If only one goal is
left earlier, it is the one that needs c', and its search without a limit takes the place of the first part of
level k. QED

**Why m must not go down.** The first version of the program took for m the goals that were left at each
level, and an earlier version of this note claimed the bound for it. That is wrong. Let c = 4 L 4^h. Take one
goal that needs c resolvents, the first in the order, and 4^h others without a loop: 3 * 4^(h-i-1) that need
4^i L/2 resolvents each, for i = 0, ..., h-1, and one that needs 4^h L/2. At level i the goals of the first i
groups are done, 4^(h-i) + 1 are left, and the second part gets only 3 (4^h + 4^i) L < c resolvents. So the
first goal is stopped once at every level below h, after more than 3/4 c resolvents each time, and the cost
grows with the logarithm of the number of goals. ChatGPT found this in a review of the program. With L = 2
[measured]:

| Goals | Without limits (c) | m of each level | m of the first round (built in) |
|---|---|---|---|
| 5 | 32 | 73 | 73 |
| 17 | 128 | 408 | 272 |
| 65 | 512 | 2,096 | 1,064 |
| 257 | 2,048 | 10,240 | 4,232 |

`tests/options_check.sh` has the last line as a test.

**After a new clause** the level does not go down. A goal that was stopped before is not tried again with the
same limit, even though the new clause may have made it easy; the first part of the next level tries it. Let L'
be the limit of the present level and G the number of all goals. The bounds are then 37/9 c + 28/3 G L' and
28/3 m max(c', L'). [proved] For the first, no goal has been stopped at a limit above 3 G L', so for the first k
with 3 m L_k > c + 3 G L' no goal is left out or stopped in the second part, and the total is at most 7/3 m L_k
+ c with m L_k <= 4/3 (c + 3 G L'). For the second take the first k with L_k > max(c', L').

So the search is never much worse than the old order, and never much worse than starting with the easiest
goal. A search that was stopped goes on from its last complete iteration if the clause set is the same.

## 5. Measurements

Linux machines with 8 cores, 3 to 6 formulas at a time, 10 s per formula. "Before" is `--loop-limit=0
--literal-loops=off`. "Resolution alone" is `--no-lasso --counting=off`; the default has the lasso search and
the counting rule in threads of their own.

**Which loops are used.** In 1,169 refutations by breadth-first search alone (the slow unsatisfiable formulas
below and a random sample of the others), 4,027 loops were literal loops, 885 were a single conjunction of
literals, and 479 neither. 533 of the 853 refutations with a loop use only literal loops.

**Which part does what.** The 793 formulas that were slow before (0.14 s or more by resolution alone; the
median takes 1.5 s, a quarter is not solved):

| Resolution alone | Solved | Time (10 s for unsolved ones) |
|---|---|---|
| Before | 562 | 3,019 s |
| Both parts, second part of a level m L | 604 | 2,403 s |
| Both parts, second part of a level 3 m L, m of each level (four runs) | 605 to 607 | 2,379 to 2,388 s |
| The same, m of the first round (built in; two runs) | 606 and 607 | 2,377 and 2,380 s |

In an earlier run with a prototype, each part alone did most of this: 561 solved before, 595 with literal
loops only, 601 with the schedule only, 605 with both. They overlap because in the families where
breadth-first search was exponential (`gxf-and`, `fxg-or`, `rcf`) there was usually one hard goal among easy
ones.

**All problems**, each answer with a proof or a model that `trp_check` verified:

| Set | Formulas | Default: before | now | Resolution alone: before | now |
|---|---|---|---|---|---|
| ATVA 2011: solved | 7,446 | 7,418 | 7,417 | 7,320 | 7,322 |
| time | | 358 s | 358 s | 1,605 s | 1,647 s |
| Newer families: solved | 3,801 | 3,703 | 3,726 | 3,704 | 3,730 |
| time | | 1,167 s | 921 s | 1,176 s | 930 s |
| Other public formulas: solved | 2,278 | 2,263 | 2,277 | 2,254 | 2,277 |
| time | | 397 s | 84 s | 600 s | 101 s |

(10 s for a formula without an answer.) No answer differs. One formula is lost, by the default, near the time
limit. The checker verified all answers but the models of 28 formulas (30 by resolution alone) that were not
written in time, as before. Proofs get shorter: over the formulas of the newer families that both solve by
resolution alone, 0.35 million steps before and 0.26 million now.

These figures are from the version that took m of each level (section 4). With m of the first round, as built
in now, nothing changes, compared with that version on the same machines: the default solves 13,420 of the
13,525 formulas with both, in 1,365 s and 1,350 s; resolution alone 13,330 and 13,329, in 2,675 s and 2,680 s.
No answer differs. The three formulas that only the earlier version solved took it about 9 s; without the time
limit both generate the same number of resolvents on each.

**With 60 s**, on the 140 formulas that were hardest before: 49 solved before and 73 now by the default, 38
and 67 by resolution alone, none lost. All of `gxf-and`, `fxg-or` and `rcf` are now solved, most in well under
a second.

**What it costs.** Where all goals are equally hard, the lower levels are paid for nothing: the 24 `kv-psi`
formulas take 54 s instead of 47 s by resolution alone. On small random formulas (`rozier/pattern`), where
resolution takes some milliseconds, the solver adds about 0.01 s to each.

**The settings** matter little: first limits of 5,000 to 100,000 and factors of 2 to 8 between the levels were
within the noise of each other on 291 problems.

## 6. Tried and not adopted

- **Loops made of one conjunction of literals** (885 of the loops above), found with a second solver that
  proposes states and shrinks them. They help `kr-*`, `kv-psi` and `O2formula`, but on satisfiable formulas
  the search has no natural end. With a limit on its effort, small changes of the limit change the results
  much. With both parts above there was no gain: 606 solved instead of 605, in the same time.
- **Loops as sets of clauses, by counterexamples.** Start with all states as the region. While there is a step
  from the region to l or out of the region, generalise its first state to a cube and remove the cube from the
  region. The region that is left is the greatest loop, as a set of clauses. This is sound, and finds the same
  loops as breadth-first search. On 765 problems its variants solved 265 to 338, breadth-first search 652 and
  the frame search 637; on 225 that need many loops, 15 to 22, 116 and 103. No variant solved a problem that
  breadth-first search did not. The time goes into the cover of the states outside, above all on satisfiable
  formulas. There is a family where it finds a proof of linear size and breadth-first search does not, but
  only if a few conclusions are drawn at a time and the region is then computed again.

## 7. Files

`src/loop_search/literalloops.h` (literal loops), `src/loop_search/steprelation.h` (the solver, shared with
`--loop-search=frames`), `src/prover/schedule.h` (the levels), `src/loop_search/loopsearch.h` (stopping and
resuming a search), `src/prover/search.h` (the main loop). Tests: `tests/literal_loop.in`,
`tests/loop_limit.in`, `tests/options_check.sh`, `tests/proof_check.sh`.
