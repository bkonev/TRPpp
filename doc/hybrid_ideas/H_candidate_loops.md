# H. Loops made of the candidates of one iteration

25 December 2026. Continues `F_literal_loops.md` and `G_clause_shortening.md`. Marks: **[proved]** short proof
given here; **[measured]**; **[open]**. Built in and on by default: `--candidate-loops`,
`--shorten-candidates` and `--partial-lists`.

## 1. In short

- Breadth-first search has found a loop when an iteration changes nothing. But often **some** of the candidate
  clauses of an early iteration are a loop already. The greatest such loop can be found with at most one call
  of a SAT solver for each candidate, plus two. [proved, measured]
- Candidates are often longer than they need be at the states that matter. A shorter list describes the same
  states, and the next iteration has less to do. [proved, measured]
- Even the candidates of an iteration that was stopped before its end often contain a loop. With them the hard
  formulas of the family `pps-arbiter-strict` take a tenth to a hundredth of the time. [proved, measured]
- All of this changes how a loop is found, not what is concluded. A proof has the same record for these loops as for
  literal loops: the clauses, and the condition (*) below as one SAT problem. [proved]
- A refutation uses few clauses of a loop: the loops found have up to 700 clauses, and the proofs we looked at
  use one to six of them, nearly always among the shortest. [measured] That is why a part of a loop is enough so
  often.

## 2. Setting

A is the database after augmentation, T(x, y) its clauses over a state x and the next one y, l the goal, and w
its waiting literal: by definition, w holds where l has been promised and has not come yet. A state is **relevant** if it has w and not l. A contains the clause that says that a state
with w has l or w at the next moment, so a successor of a relevant state has l or is relevant.

Let S be a finite set of clauses over one state. S is a **loop at the relevant states** if for every C in S

    not C(x), w(x), not l(x), T(x, y)  |=  not l(y) and (not C'(y) for some C' in S)                       (*)

**Lemma 1.** If S satisfies (*), then `not w or l or C` holds in every state of every model of A (with this
meaning of w), for each C in S.
[proved]

*Proof.* Take a state of a model that has w and not l and falsifies C. By (*) its successor has not l, so it is
relevant, and falsifies a clause of S. By induction l is false from then on. But a state with w promises l. QED

So any part of S may be concluded, and S may be made of any clauses, wherever they come from.

## 3. Loops made of candidates

The sets with (*) are closed under union, so among the clauses of a list there is a greatest one. It is found from
above: begin with the whole list, and ask the solver for a step x, y where x is relevant and falsifies a clause of
the set, and y has l or satisfies every clause of the set. If there is one, every clause that is false at x goes.
If there is none, the set is the greatest loop. [proved]

The search does this after every iteration whose list differs from the one before. If a clause of the greatest loop
is false at some relevant state that has a successor, its conclusion is new, and the search can end with it.

**Which loop.** With `--candidate-loops=first` it ends at once. The default goes on until the search has made 20,000
more resolvents, or as many again as it has made so far, and takes the last such loop if the search has not found
the greatest one by itself. Greater loops exclude more states and save later searches. [measured: section 8]

**Nothing is lost.** Each conclusion used excludes a state, so there are finitely many. If no candidate loop is
found, the search is what it was, and only it can say that there is no loop. [proved]

## 4. Shorter candidates

L_k is the list of iteration k, and Y_k the relevant states that falsify one of its clauses. The next list
describes the relevant states whose successors all have not l and are in Y_k.

**Rule.** After an iteration that began with L_k, a candidate C may be replaced by a part C' of it if

    not C'(x), w(x), not l(x), T(x, y)  |=  not l(y) and (not D(y) for some D in L_k)

The literals `not w` and `l` go without a question.

**Lemma 2.** The new list describes the same relevant states as the old one. [proved]

*Proof.* A relevant state that falsifies C falsifies C'. One that falsifies C' has, by the condition, only
successors with not l in Y_k, so it falsifies a clause of the old list. QED

So the sets Y_k are those of the search without the rule: they decrease and become stable, and an empty list still
means that there is no loop. Only the test for the end has to change. Two lists for the same states may now differ,
so the clauses can no longer be compared. Instead (*) is tested for the whole list, as in section 3: once
Y_(k+1) = Y_k it holds. If it holds but no relevant state with a successor falsifies a clause, there is no loop. If
a candidate becomes empty, every relevant state is in the loop, and the conclusion is `not w or l`. [proved]

## 5. Partial lists

A single iteration can need millions of resolvents. A search is therefore stopped at a limit (`--loop-limit`), and
what it has derived so far was lost. But Lemma 1 does not ask where the clauses of S come from, so the candidates of
an unfinished iteration are as good as any others.

**Rule** (`--partial-lists`). When an iteration is stopped, its candidates so far are the list P_0. For i = 0, 1, 2:
make the clauses of P_i shorter (section 4; the hypotheses are those of the iteration that gave them), and look for
the greatest loop among them (section 3). If there is one, the search ends with it. Otherwise, for i < 2, the
candidates of another iteration are P_(i+1). It starts from P_i, may make a quarter of the resolvents that the search
has made, and may be stopped as well.

**Sound**, since (*) is tested for each loop used. If the short iteration derives a contradiction, no state has a
successor in which the goal or every hypothesis holds. So none has a successor with the goal, and the loop is
`true`. [proved]

**Complete.** If nothing is found, the search counts as stopped, as before, and its next run begins with the
iteration that was stopped, not with P_i. If a loop is found, one of its conclusions is new, so this happens finitely
often. [proved]

Why it works: candidates are derived in the order of their size, and the clauses of the loops needed are short. In
`pps-arbiter-strict_4_unabb_a` an iteration of 14 million resolvents was stopped, and the loop taken from its
candidates had six clauses. [measured]

## 6. The program

`src/loop_search/candidateloops.h`, called by `loopsearch.h` after each iteration through the interface
`LoopFinder`. One solver has T for all goals. `literalreduction.h` leaves out literals, for this rule and for
`--shorten`. The last 2,048 steps given by the solver are kept as bits, and answer most of the questions without a
call.

**The effort** is measured as in `G_clause_shortening.md`, in units that do not depend on the machine.

- Loops: 3 million, plus 5 for each resolvent so far, plus 20 million for each loop found. Without the last part
  `sejk-f_11` was not solved in 10 s; with 100 for each resolvent `amba_cl/spec_cl_12` took three times as long.
- Shorter candidates: 3 million, plus 5,000 for each literal removed. An allowance for resolvents defeats itself
  here: where the rule works there are fewer of them. `genbuf_cl` needs some 4,000 units for each literal,
  `amba_cl` some 16,000, and there it brings nothing. [measured]

CaDiCaL begins each call with some simple assignments of all variables ("lucky" phases). For our small questions
this took most of the time, and its count of the effort does not include it. It is switched off.

## 7. Measurements

All 13,528 formulas of `F_literal_loops.md`, 10 s each, old and new program in the same run on the same machines.
No two answers contradict each other. [measured]

**Loops made of candidates**, together with the shorter step clauses of `G_clause_shortening.md`, section 6:

| Set | Formulas | Default: before | after | Resolution alone: before | after |
|---|---|---|---|---|---|
| ATVA 2011 | 7,446 | 7,419 | 7,420 | 7,334 | 7,339 |
| Newer families | 3,801 | 3,758 | 3,776 | 3,760 | 3,775 |
| Other public formulas | 2,281 | 2,277 | 2,278 | 2,277 | 2,278 |
| **All: solved** | 13,528 | 13,454 | 13,474 | 13,371 | 13,392 |
| resolvents, where both solve | | 76.5 million | 57.9 million | 266 million | 221 million |

`kv-psi_3` takes 0.04 s instead of more than 70 s, `kr-n_2` 1.4 s instead of 12 s, `sejk-f_9` 1.5 s instead of 14 s.

**Shorter candidates**, together with the changes to the index (`doc/data_structures.md`):

| Set | Formulas | Default: before | after | Resolution alone: before | after |
|---|---|---|---|---|---|
| ATVA 2011 | 7,446 | 7,419 | 7,425 | 7,336 | 7,350 |
| Newer families | 3,801 | 3,776 | 3,775 | 3,775 | 3,773 |
| Other public formulas | 2,281 | 2,278 | 2,278 | 2,278 | 2,278 |
| **All: solved** | 13,528 | 13,473 | 13,478 | 13,389 | 13,401 |
| time, where both solve | | 305 s | 277 s | 712 s | 640 s |

The gain is in `genbuf_c` and `genbuf_cl`: resolution alone solves 13 more of them, in 1 to 4 s each. There 98% of
the candidates get shorter, by four literals on average.

**Partial lists**, together with loop searches without waiting clauses (`I_limited_saturation.md`) and the faster
inner simplification (`doc/data_structures.md`):

| Set | Formulas | Default: before | after | Resolution alone: before | after |
|---|---|---|---|---|---|
| ATVA 2011 | 7,446 | 7,423 | 7,424 | 7,351 | 7,353 |
| Newer families | 3,801 | 3,778 | 3,789 | 3,776 | 3,788 |
| Other public formulas | 2,281 | 2,278 | 2,278 | 2,278 | 2,278 |
| **All: solved** | 13,528 | 13,479 | 13,491 | 13,405 | 13,419 |
| time, where both solve | | 236 s | 225 s | 676 s | 635 s |
| resolvents, where both solve | | 57.5 million | 46.1 million | 226.6 million | 205.3 million |

With the defaults no formula is lost, and with resolution alone one is, which had needed 9 of the 10 s. All
13,390 refutations and models that resolution alone gave in time were verified. On one machine:

| Formula, resolution alone | `--partial-lists=off` | on |
|---|---|---|
| `pps-arbiter-strict_3_unabb_a` | 22.1 s | 0.7 s |
| `pps-arbiter-strict_4_nou_a` | 14.7 s | 0.2 s |
| `pps-arbiter-strict_3_nou_b` | 6.2 s | 0.4 s |
| `sejk-f_14_simp_a` | 3.9 s | 1.3 s |

## 8. What was tried and left out

On the 386 formulas that resolution alone did not solve in 0.4 s, 10 s each, unless something else is said.
[measured]

- **Taking the first loop**: 243 solved, 246 with the wait of 20,000 resolvents, 247 with 5,000 or 100,000.
- **Clauses of all earlier loops as candidates**, before a search or when it is stopped at its limit. This finds
  some loops at once that otherwise need a million resolvents, but they are smaller, and the search needs more
  of them: 3 gained and 7 lost, or 3 and 6.
- **Shorter clauses within an iteration**, for the clauses with an empty next part: the whole gain on `genbuf_cl`
  comes from the finished lists.
- **Shorter step clauses within an iteration.** Two thirds of the clauses can be made shorter, and
  `pps-arbiter-strict_3` needs half the resolvents, but no less time.
- **Fewer conclusions.** Of a large loop only the shortest clauses are concluded. The proofs would allow it, but
  the search then needs more loops: `sejk-f_9` takes three times as long.
- **Shorter loop clauses**, as long as (*) holds for the loop: no gain.
- **Partial lists without the two short iterations**: 280 solved instead of 282, and with the defaults 348 instead of
  351; with five short iterations 278. (Without partial lists: 270 and 340.)
- **Looking for a partial loop within an iteration**, after 2,000 or 5,000 resolvents and then at growing distances:
  269 to 272 solved instead of 274, with five to eight formulas lost. The loops found so early are small, and more
  of them are needed. First looks after 20,000 or more: no gain on nine typical formulas.
- **Another order of selection in loop searches**, so that clauses with few literals of the next moment come first, or
  last: 280, 280 and 273 solved, against 280; with the defaults 347 and 348 against 351.
- **Starting from the candidates of the last search for the same goal**: they are lists of a clause set that had fewer
  clauses, so they are correct starting points, but 266 solved instead of 267.
- **Goals whose last search found no loop come last in a round.** `sejk-f_13` needs a third of the resolvents, but
  others need more: five won and four lost, and with the defaults one won and two lost.
- **Weaker conditions for the clauses of a loop found** (literals removed one by one as long as (*) holds for the
  loop): 2,231 literals removed in `pps-arbiter-strict_4_unabb_a`, and the search is as long as before.

What is still not solved in 300 s with the defaults: `pps-arbiter-strict_4`, `_5` and `_6_unabb_a`,
`amba_cl/spec_cl_16` and `O2formula1000`. The formulas `phltl` from `phltl_7_6` on are not solved in 10 s, and were not
tried for longer: they contain the pigeonhole principle, whose refutations by resolution are exponentially long.
[measured]
