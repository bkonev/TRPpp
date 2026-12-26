# I. Limited saturation after a loop

25 December 2026. Continues `H_candidate_loops.md`. Marks: **[proved]** short proof given here; **[measured]**;
**[open]**. Built in and on by default: `--saturation-limit`.

## 1. In short

- After a loop has been found, its conclusions are added and the clause set is saturated. Most of what that derives
  is needed neither for the next loop nor for the refutation. [measured]
- So the saturation is stopped after some resolvents, and the loop searches go on. It is finished only when they
  find nothing new. [sound, complete, terminating: proved]
- `sejk-f_12` and `sejk-f_13`, not solved in a minute before, take less than a second. [measured]

## 2. What is wasted

`sejk-f_10` needs 24 loops. In each saturation after a loop, 1,000 to 9,000 step clauses are selected and give
20,000 to 276,000 resolvents, of which 2 to 7% are not redundant. This is the elimination of the literals of the
next moment with the new conclusions, run to the end. With the limit the same number of loops is enough, or fewer.
[measured]

## 3. The strategy

Let n be 1,000 at first (`--saturation-limit`).

1. The saturations before the first loop search stop after 20n resolvents.
2. A saturation after a loop stops after n resolvents. The clauses not selected so far **wait**: they stay in the
   passive set, in the order of their size. Each stop makes n greater by a quarter.
3. The loop searches use the active clauses only.
4. When a round of loop searches gives nothing new and clauses are waiting, the saturation goes on without a limit.
   If it activates a clause, there is another round.

**Sound.** Every clause is derived by the same rules, and the clauses used by a loop search are consequences of
the problem. That a loop is a loop does not depend on saturation. [proved]

**Complete.** "Satisfiable" is the answer only after a round without a new clause and with nothing waiting. So the
clause set is saturated, and every goal was searched to the end with these same active clauses: a clause activated
in between would have meant another round, and searches from an earlier round count only if no clause has been
activated since. This is the situation of a search without limits at its end, and the completeness proof applies
(`review_completeness.md`, conditions E1 to E3). [proved]

**Terminating.** A saturation stops only after resolvents have been made, and only a clause that no active clause
subsumes makes any. So each stopped saturation, and each one that is finished later and leads to another round,
activates a clause that was not implied by a single active one. There are finitely many clauses, and none comes
back after it has been subsumed. [proved]

A loop search has no limit of its own once only one goal is left (`F_literal_loops.md`). While clauses are waiting
its limit is a million resolvents, so that the saturation is finished at some time. [proved]

**Proofs.** The SAT solvers of `--shorten` and `--candidate-loops` know the waiting clauses, too. So these are
recorded for the proof when the saturation stops, not only when they are selected. Otherwise nothing changes.

## 4. Measurements

All 13,528 formulas of `F_literal_loops.md`, 10 s each, old and new program in the same run on the same machines.
No two answers contradict each other, and every refutation and model was verified. [measured]

| Set | Formulas | Default: before | after | Resolution alone: before | after |
|---|---|---|---|---|---|
| ATVA 2011 | 7,446 | 7,424 | 7,424 | 7,351 | 7,351 |
| Newer families | 3,801 | 3,774 | 3,777 | 3,774 | 3,777 |
| Other public formulas | 2,281 | 2,278 | 2,278 | 2,278 | 2,278 |
| **All: solved** | 13,528 | 13,476 | 13,479 | 13,403 | 13,406 |
| time, where both solve | | 270 s | 240 s | 719 s | 657 s |
| resolvents, where both solve | | 59.9 million | 44.6 million | 224.0 million | 214.4 million |

In this run the loop searches after a stop still had the waiting clauses, too. The 386 formulas that resolution alone
did not solve in 0.4 s were then run in three ways, 10 s each: with all waiting clauses, 269 solved; without them,
272, none lost, and 6% fewer resolvents; with those that no active clause subsumes, 266. So they are left out.

**The limit.** On the same formulas resolution alone solved 261 without a limit, 265 with 1,000 or 5,000, and 270 with
2,000; of 127 hard ones in 60 s, 42 with 1,000 and 38 with 5,000. The differences between the limits are formulas
that need nearly all of the time.

## 5. What was tried and left out

On the same formulas, 10 s each. [measured]

- **A width instead of a number**: the saturation leaves clauses waiting that are longer than those of the last
  loop. At most three more solved, all just before the time limit; 41 instead of 42 in 60 s.
- **Conclusions of a loop first**, before all waiting clauses: 269 solved. In the same run the strategy above solved
  272, and the program without a limit 266. A later run, with the active clauses only, agrees: four won and three lost.
- **Conclusions first, and also** no limit for the first saturations: 268; a limit for the last one, too: 269; a
  limit of 5,000 that does not grow: 271.
