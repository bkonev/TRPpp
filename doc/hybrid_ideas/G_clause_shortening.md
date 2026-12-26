# G. Shorter clauses in place of derived ones

25 December 2026. Continues `F_literal_loops.md`. Marks: **[proved]** short proof given here; **[measured]**;
**[open]**. Built in and on by default: `--shorten` and `--shorten-steps`.

## 1. In short

- Resolution often derives a clause that is longer than it need be: with some literals left out it still
  follows from the clause set, but resolution finds that only much later, or not in time. A SAT solver finds it
  with a few cheap calls. The shorter clause then takes the place of the derived one. [proved, measured]
- It is a simplification, as forward subsumption resolution is, and changes neither the calculus nor the
  loop rule. Proofs (`--proof`) need nothing new. [proved]
- At first it pays only when a step clause is replaced by a **universal** clause or left alone: shorter step
  clauses make some loop searches several times harder. Once a saturation has become very large, they pay, too
  (section 6). [measured]

The solver call is the one with which SAT-based provers such as LS4 learn a clause from a state without a
successor. There it is made for the states that the search for a model runs into. An experiment that did the
same next to resolution (the idea D4 of `D_calculus_vs_solvers.md`) gained nothing: nearly all clauses learned
were known already. What helps is to ask the question about the clauses that resolution derives.

## 2. The rule

A is the main clause set, and T(x, y) are its clauses over a state x and the next one y: every universal clause
at x and at y, and every step clause `N or next(M)` with N at x and M at y.

**Shortening.** Let C be a clause that the saturation of A has selected, and D a set of current literals of
C such that D(x) follows from T(x, y). Put the universal clause D in the place of C.

If C is universal, D is a part of it. If C is a step clause `N or next(M)`, D is a part of N.

**Lemma 1 (sound).** D holds in every state of every model of A. [proved]

*Proof.* A state s_i of a model has a successor s_(i+1), and the two satisfy T. QED

**Lemma 2 (complete).** With shortening, a saturation still ends, and the answer "Satisfiable" is still
right. [proved, from `review_completeness.md`]

*Proof.* D subsumes C, so C is redundant once D is there. The completeness proof asks only that every conclusion
of an inference is subsumed by a clause of the final set, wherever that clause comes from (sections 3.1, 3.2 and
5 there, for forward subsumption resolution). No active clause subsumes D, since it would subsume C, which has
passed that test. So D enters the active set as a new clause; a clause that has left the set never comes back,
and there are finitely many clauses. QED

This is the difference to forward subsumption resolution (`--FSR`), which drops a literal if **one** active
clause allows it: here all clauses together may do so, also through the next state.

## 3. The program

`src/loop_search/shortening.h`; it is called by `ClauseSet::saturate` for the clause selected, after the test
whether an active clause subsumes it, and before it is used. Loop searches do not use it.

One solver has T for the clauses with which the saturation began, and for the shortened ones. C follows from
these, so it need not be added. For a step clause the first question is whether N alone holds; if not, C stays
as it is. Then the program tries to leave out one literal after the other, beginning with the greatest. When
the rest still holds, only the literals that the solver has used are kept.

Most of these questions have the answer no, and the solver gives a step x, y as the reason. The last 2,048 steps
are kept as bits. If one of them has x with only one literal of the clause true, this literal is needed, and
no call is made for it.

**The effort.** A call stops after 1,000 conflicts, and then the literal stays. The whole effort may be 3
million plus 20 for each resolvent so far, in units that do not depend on the machine (the memory accesses that
CaDiCaL counts, and for each call the size of the problem). Beyond this, clauses pass unchanged. In practice the
solver takes some hundredths of a second in a run of several seconds. On nine sample formulas, five times as much
for each resolvent changed nothing; without the 3 million at the start `kr-nlogn_1` is no longer solved in 9 s, and
with a quarter for each resolvent as well `sejk-f_12` takes ten times as long. [measured]

**Proofs.** A shortened clause is universal and follows from the clauses made before it, for every state with a
successor. That is what the log already records for literals that are false in every state. If a refutation
needs the clause, a second solver call finds the resolution steps when the proof is written.

## 4. Measurements

The program as built, on all 13,528 formulas (the three sets of `F_literal_loops.md`), 10 s each, with
`--shorten=off` and with `--shorten` in the same run on the same machines. Both give the same answer wherever
both give one. [measured]

| Set | Formulas | Default: off | on | Resolution alone: off | on |
|---|---|---|---|---|---|
| ATVA 2011: solved | 7,446 | 7,418 | 7,417 | 7,325 | 7,331 |
| time (10 s for unsolved ones) | | 358 s | 360 s | 1,622 s | 1,588 s |
| Newer families: solved | 3,801 | 3,736 | 3,758 | 3,737 | 3,760 |
| time | | 816 s | 574 s | 819 s | 561 s |
| Other public formulas: solved | 2,281 | 2,277 | 2,277 | 2,277 | 2,277 |
| time | | 91 s | 95 s | 83 s | 87 s |
| **All: solved** | 13,528 | 13,431 | 13,452 | 13,339 | 13,368 |

(Three of the other public formulas are refused by the parser.) On the formulas that both solve, the default
generates 40.8 million resolvents instead of 89.3 million and takes 208 s instead of 286 s; resolution alone
186 million instead of 271 million, and 525 s instead of 587 s.

**Gained and lost.** The default gains 22 formulas and loses one, resolution alone gains 35 and loses six.

| Family | Formulas | Default: off | on | Resolution alone: off | on |
|---|---|---|---|---|---|
| `pps-arbiter-strict` | 52 | 26 | 37 | 26 | 38 |
| `chomp-mealy` | 24 | 12 | 20 | 13 | 20 |
| `kr-nlogn` | 18 | 10 | 13 | 9 | 13 |
| `alaska/lift/lift_b*` | 136 | | | 116 | 124 |

Many of them are not near the limit: `pps-arbiter-strict_2` takes about 0.1 s, `chomp-mealy_1` 0.4 s, and both
were not solved in 10 s.

**With 30 s**, on the 196 formulas that one of the four did not solve in 10 s: the default solves 133 instead of
118 and loses none; `amba_cl/spec_cl_17`, its loss at 10 s, takes 10.4 s instead of 9.2 s. Resolution alone
solves 55 instead of 35, with 25 gained and five lost: three large `lift_b*` (20 to 29 s before), `sejk-f_10`
(29 s) and `P0.7N4L100_4.negated` (21 s). The six that it loses at 10 s are all solved with 30 s. Five of them
were near the limit, but `P0.95N5L100_8`, a random formula, takes 22 s instead of 5 s. The default solves it at
once, since the lasso search finds a model.

**What it costs.** The solver takes 0.03 s in a run of 0.9 s on `genbuf_cl/spec_cl_12`. That run is still a
quarter longer than without shortening, with 5% fewer resolvents: each of them takes more time there. On the sets
of easy formulas the time grows by at most a few seconds in all.

**Proofs.** Every formula again with `--proof`, in both configurations: `trp_check` accepts the proof or model of
26,761 of the 26,817 answers. The other 56 are models that were not written in time, 28 in each configuration, as
many as before. Writing takes longer than before, since each shortened clause that a proof needs has a solver of
its own with all earlier clauses: 99 s instead of 47 s for the 4,197 proofs by resolution alone, at most 3.4 s for
one. Search and writing together still take less, 239 s instead of 284 s. ("Before" is an earlier run of nearly
the same program without this rule.) The proofs are no longer than before.

## 5. What was tried and left out

All with a prototype, on the 386 formulas that resolution alone did not solve in 0.4 s, 10 s each, resolution
alone. Without shortening it solves 206 of them. [measured]

| Variant | Solved | Gained | Lost |
|---|---|---|---|
| Built in: step clauses only if they become universal | 235 | 31 | 2 |
| Also shorter step clauses | 229 | 31 | 8 |
| Built in, and the same in the loop searches | 243 | 44 | 7 |
| `--FSR` instead | 187 | 10 | 29 |
| `--FSR` and shorter step clauses | 218 | 31 | 19 |

**Shorter step clauses.** They halve the longest clauses, but the number of step clauses grows, and with them
the loop searches: `amba_cl/spec_cl_13` needs 6.8 million resolvents instead of 1.7 million, whatever the limit
of the loop searches. Which literal is left out first makes no difference to this. A few formulas do better with
them: `chomp-mealy_3` is solved in about a second, and not at all in 10 s without them. **[open]**: a cheap way
to tell the two cases apart. (Section 6 has one that works in part.)

**In the loop searches.** (Since then replaced by a better rule: `H_candidate_loops.md`, section 4.) Here the solver also has the current candidate for the loop, and a clause that follows
without it can go. That solves 26 of the 29 hardest `genbuf` formulas instead of 13, but it loses formulas in
other families at every limit on the effort that was tried (from 2 to 20 for each resolvent). The loops found
need a second solver call in a proof, as those of `--loop-search=frames` do. **[open]**: when to use it.

## 6. Shorter step clauses, but late

`--shorten-steps=N`, by default 200,000: once one saturation of the main clause set has made N resolvents, a step
clause that does not become universal is made shorter as well. It may lose literals from both parts.

**Lemma 3.** Lemmas 1 and 2 hold for a part `N' or next(M')` of the clause that follows from T(x, y). [proved]

*Proof.* Every two successive states of a model satisfy T, and the new clause subsumes the old one. QED

The reason for waiting: shorter step clauses make the loop searches harder, but a formula whose saturation does not
end has no loop searches. The effort for them is limited to 3 million plus 2 for each resolvent.

On the 386 formulas of section 5, resolution alone solves 231 instead of 226, and the default 316 instead of 310
(with a faster index, too); none is lost. The gain is in `chomp-mealy`: `chomp-mealy_3` takes 0.3 s and was not solved in 10 s. [measured]
All 13,528 formulas: see `H_candidate_loops.md`, section 7. With `--proof`, `trp_check` accepts all proofs, also those
with shorter step clauses from the start (`--shorten-steps=1`): 1,323 refutations use such clauses. [measured]
