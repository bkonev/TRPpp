# The ordering of the propositions

December 2026. TRP++ resolves on the greatest literal of a clause, and any ordering of the propositions is
complete. Until now it was the order in which they occur in the input, the first being the least, unless the
input starts with `order(p, q, ...).` or a file with one is given (`-o`). These two still come first;
otherwise `--ordering` decides:

| `--ordering=` | The greatest proposition, resolved upon first |
|---|---|
| `product` (default) | whose removal would add the fewest clauses: `p*n - p - n`, with `p` positive and `n` negative occurrences in the input; of equals, the one with the smaller degree |
| `degree` | with the smallest degree, the number of other propositions it shares a clause with; of equals, by the product |
| `input` | the last in the input |

What is equal in both stays in the order of the input. The degree leaves out clauses with 60 literals or
more. The new names `w_l` of the eventualities come later, so they are greater than all of these.

**Why.** With ordered resolution a set of clauses is saturated much as in the procedure of Davis and Putnam:
proposition by proposition, from the greatest. A proposition with many occurrences of both signs, taken
first, multiplies the clauses for all the others. SAT solvers choose by the same counts in bounded variable
elimination (N. Een and A. Biere, *Effective preprocessing in SAT through variable and clause elimination*,
SAT 2005).

**Proofs.** The ordering only decides which inferences are made. Proofs (`--proof`) and certificates are
written and checked as before.

## Measurements

Limit 10 s. Solved, with the problems gained (+) and lost (-) against `input`, and the time on the problems
that both solve, `input` second:

| Problems | Options | `input` | `product` | `degree` |
|---|---|---|---|---|
| 11,247 | default | 11,104 | 11,121 (+17 -0), 179/275 s | 11,130 (+30 -4), 179/258 s |
| 11,247 | resolution alone | 10,978 | 11,028 (+67 -17), 453/687 s | 11,048 (+104 -34), 468/667 s |
| 2,278 | default | 2,252 | 2,264 (+12 -0), 186/250 s | 2,264 (+12 -0), 200/250 s |
| 2,278 | resolution alone | 2,237 | 2,256 (+20 -1), 251/338 s | 2,254 (+18 -1), 276/338 s |

Resolution alone is `--no-lasso --counting=off`. The 11,247 problems are the 7,446 of the ATVA 2011 set of
Schuppan and Darmawan and 3,801 made from parameterised families. The 2,278 were not looked at until the
candidates had been fixed: specifications with conflicting goals from SpecBCFuzz, the robot arm of SAGE-Lab,
and random conjunctions over finite traces from the benchmarks of BLACK, translated to infinite ones. The
orderings never disagree; the answers are the known ones, and those of Spot for SpecBCFuzz. The default was
also run on all of them with `--proof`, and every proof and model written passed `trp_check`.

`product` is the default because it loses nothing with the default options. `degree` solves more, mostly
`genbuf` and `chomp-mealy`, but no longer solves two `lift_l` problems that take 0.02 s with the others: try
it when the default fails. No ordering is best everywhere: `--ordering=input` is still the better one on
some `lift` problems for resolution alone.

**Tried and not kept** (the same 11,247 problems, default options, against `input`):

| Ordering | Gained and lost |
|---|---|
| the fewer occurrences, the greater | +18 -3 |
| `product` and `degree` with equals in the order of the input | +18 -4 and +30 -4 |
| greedy elimination, as for tree decompositions: always the proposition with the fewest neighbours, which then become neighbours of each other; of equals, the first in the input | +27 -14 |
| the same, but the last of equals | +26 -6 |

How equals are ordered matters: reversing them among the propositions with the same number of occurrences
took 32 of 138 hard problems away from resolution alone.
