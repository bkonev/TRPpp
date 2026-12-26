# QBF and modal logic K as temporal problems: a second test set

26 December 2026. Like [liveness_circuits.md](liveness_circuits.md), this is a test on problems that no part of
TRP++ was tuned on. It compares the program before the rules of `hybrid_ideas/H_candidate_loops.md` and
`hybrid_ideas/I_limited_saturation.md` with the current one. The problems come from two fields that have standard
hard benchmarks: quantified Boolean formulas (QBF) and the modal logic K. Both decision problems are
PSPACE-complete, like satisfiability in LTL, so each has a polynomial translation into SNF clauses. No collection of
LTL formulas made in this way was found, so the translations below were written for this test.

## The translations

Both are standard reductions, written for TRP++. They make problems without eventualities, so they test step
resolution and saturation, not the loop search.

**QBF**, `tools/qbf2snf.py` (prenex CNF in the format QDIMACS). A run of the SNF problem goes through all values
of the universal variables, as a binary counter whose lowest bit is the innermost universal variable. Every
existential variable keeps its value unless a universal variable quantified before it changes. In each run of
2^k steps every value of the k universal variables occurs once, and the values of an existential variable form a
Skolem function. The clauses of the formula hold in every state.

| QBF | Clauses |
|---|---|
| clause C | `always(C)` |
| the counter starts at 0 | `or([not u])` for every universal u |
| u(i) flips iff u(i+1), ..., u(k) are all true | carry c(i) = u(i+1) and c(i+1) (universal clauses), `always(or([not u, not c, next(not u)]))` and three more |
| existential y after u(m) | `always(or([c(m), not y, next(y)]))`, `always(or([c(m), y, next(not y)]))` |
| existential y before u(1), or free | y never changes |

The clause set is satisfiable if and only if the QBF is true.

**Modal logic K**, `tools/k2snf.py` (several agents allowed). A run carries out Ladner's depth-first search for a
tree model. The formula is put in negation normal form. For every level d (the number of modal operators above an
occurrence) and every subformula that occurs at level d there is a label, and every atom has a proposition per level.
A state holds the worlds on the path from the root to the current world, one per level, and the progress of each:

| Search | Clauses |
|---|---|
| labels of a world | universal: a label of a conjunction implies its conjuncts, one of a disjunction some disjunct |
| the current world is at level >= e | a(e), with a(e+1) -> a(e) |
| the world at level d has dealt with its i-th diamond | r(d,i), with r(d,i+1) -> r(d,i) |
| initial state | the formula's label at level 0, the root is current, nothing dealt with |
| next diamond `<a>G` of the current world, its label true | step: a child at level d+1 is current, with G and every H of a box `[a]H` whose label is true |
| next diamond, its label false | step: it is marked as dealt with |
| all diamonds dealt with | step: the parent is current again; at the root the search stays finished |
| worlds on the path | their labels keep their values |

Every step is forced except the choice of the labels of a new child. So the clause set is satisfiable if and only if
the search succeeds, that is if and only if the formula is satisfiable.

**Checks of the translations.** On random small inputs the answers of TRP++ on the translations were compared with
those of an independent procedure on the original problems. There were 450 QBFs, 142 true and 308 false, against
evaluation by brute force. There were 200 formulas of K with two agents, 91 satisfiable and 109 not, against a plain
tableau that has its own negation normal form. The two disagreed on none.

## The problems

| Set | Problems | Known answers |
|---|---|---|
| LWB, logic K: 9 classes, each with 21 provable and 21 unprovable formulas of growing size | 356 | all: 176 satisfiable, 180 not |
| TANCS 1999, logic K: random modal CNF, the same with Halpern's coding of atoms, random QBFs translated into K by Ladner's method, the same with Halpern's coding; 48 each | 192 | 85 satisfiable, from the tableau |
| Random QBFs, model B of Gent and Walsh: prefix forall-exists, repeated 1 to 3 times, with V variables per block; 16 sizes, 10 each, half true by calibration | 160 | all: 74 true, 86 false |
| Larger random QBFs: 2 or 3 alternations, 16 and 15 universal variables | 20 | all: 11 true, 9 false |
| QBFLIB: Letz's trees (14), Rintanen's planning problems (43), Ling's FPGA problems (8) | 65 | 8: 3 true, 5 false |

The LWB formulas are those of the concept satisfiability tests of the DL'98 comparison, where all are negated: a
provable formula gives an unsatisfiable problem. 22 LWB formulas and 2 QBFLIB problems give more than 50,000
clauses and were left out. The truth values of the QBFs come from a small QDPLL procedure (`tools/qbfgen.py
solve`), checked against brute force on 800 small QBFs. A plain tableau (Ladner's procedure) settled 85 TANCS
formulas, all satisfiable; on others it ran out of memory. No answer of any program below contradicts a known one.

`tools/qbfgen.py make D V M 10 SEED` makes the random QBFs again: the sizes (D, V, M) were (1, 2, 16), (1, 4, 19),
(1, 6, 29), (1, 8, 34), (1, 10, 40), (1, 12, 48), (1, 14, 56), (1, 16, 64), (2, 2, 18), (2, 3, 23), (2, 4, 28),
(2, 5, 33), (2, 6, 38), (3, 2, 24), (3, 3, 30) and (3, 4, 36) with seeds 101 to 116 in this order, and (2, 8, 48)
and (3, 5, 41) with seeds 117 and 118.

## Measurements

60 s per problem, both programs in the same run on the same machines. "Before" is the program before the rules of
documents H and I, "after" the current one.

| Set | Problems | Default: before | after | Resolution alone: before | after |
|---|---|---|---|---|---|
| LWB | 356 | 144 | 146 | 97 | 98 |
| TANCS 1999 | 192 | 78 | 79 | 14 | 15 |
| Random QBFs | 160 | 152 | 154 | 150 | 151 |
| Larger random QBFs | 20 | 1 | 1 | 1 | 1 |
| QBFLIB | 65 | 35 | 36 | 20 | 23 |
| **All** | 793 | 410 | 416 | 282 | 288 |
| gained, lost | | | +9 -3 | | +10 -4 |
| time, where both solve | | 1,619 s | 1,285 s | 1,059 s | 893 s |

The losses: the LWB formula `k_ph_p_04` (10 s before), the planning problem `BLOCKS4iii.6` (12 s before) and two
random QBFs with two alternations (34 and 44 s before). They come from a different order of the saturation, not
from one rule: without the saturation limit (`--saturation-limit=0`) the current program solves `k_ph_p_04` in
23 s, and without shortening of step clauses (`--shorten-steps=0`) `BLOCKS4iii.6` in 34 s. The saturation limit is
there for loop searches, and these problems have no eventualities; whether to leave it out for such problems should
be decided on the formulas of the tuning set, not on these.

**What is hard.** By class, the current program with the defaults solves all 42 `k_poly`, 26 of 38 `k_lin`, 22
`k_d4`, 21 `k_grz`, 16 of 36 `k_ph`, 8 `k_dum`, 7 `k_path`, 4 of 30 `k_branch` and no `k_t4p`; of TANCS, 44 of
48 random modal CNFs, 17 with Halpern's coding, 18 translated QBFs and none of these with Halpern's coding. Most of
this is the translation. Worlds that a tableau treats one by one follow each other in a run, so a clause about a
state must also say what holds in the worlds on the path to it: on `k_dum_p_01`, 358 clauses, the program makes 11
million resolvents in 10 s without an answer, where the tableau answers at once. Resolution alone solves far fewer satisfiable
formulas than the defaults (`k_grz`: none, against all 21 unprovable ones), because the defaults find these models
by the lasso search, and without it the clause set must be saturated.

On the QBFs, the counter is no obstacle as such: the random formulas with one alternation are solved up to 16
universal variables, a run of 65,536 steps, so resolution does not go through the values one by one, as it does in
the counters of the liveness circuits. With two or three alternations and 15 or 16 universal variables, one of 20
is solved.

**Proofs.** Every answer of the current program, with the defaults and with resolution alone, came with a refutation
or a model, and `trp_check` verified all of them, 649 in all, except for 50 models and 2 refutations that were not
written in the time or the memory. One of the two refutations exposed a fault: when the memory ran out while it was
written, the SAT solver was left in a state in which closing its trace is a fatal error, and the program stopped
with "invalid API usage". It now reports "NO PROOF WRITTEN: not enough memory" instead.

**LS4** on the same clauses, 60 s each. No two answers contradict each other.

| | LWB | TANCS | Random QBFs | Larger | QBFLIB |
|---|---|---|---|---|---|
| solved by LS4 | 163 | 103 | 117 | 2 | 27 |
| solved by TRP++, current, defaults | 146 | 79 | 154 | 1 | 36 |
| by both | 127 | 66 | 113 | 1 | 22 |
| by TRP++ only (defaults or resolution alone) | 19 | 13 | 41 | 0 | 14 |
| by LS4 only | 36 | 37 | 4 | 1 | 5 |

## What this says

The rules of documents H and I gain a little here as well: 6 more problems with each option set, out of 793, and a
fifth less time on the problems that both programs solve. They lose a few problems by a changed order of the
saturation. These problems have no eventualities, so the new loop rules play no part; the gains come from the
shortening and the faster simplification. The modal problems favour LS4 and the QBFs TRP++, which says as much
about the translations as about the provers. The sets are kept for testing only.
