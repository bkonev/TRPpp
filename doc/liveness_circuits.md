# Liveness circuits: a test on problems not used for tuning

26 December 2026. The first part is the test of the rules in documents H and I. The second, "The loop walk", is about a
rule for which some of the circuits were used for tuning, and the others for testing.

The rules of `hybrid_ideas/H_candidate_loops.md` and `hybrid_ideas/I_limited_saturation.md` were chosen by their effect
on the 13,528 formulas of `hybrid_ideas/F_literal_loops.md`. To see whether the gains hold elsewhere, both the program
before these rules and the current one were run on industrial and academic hardware designs that no part of TRP++ was
tuned on.

## The problems

The liveness tracks of the Hardware Model Checking Competitions: the 118 circuits of 2011 and 2012 (both years
used the same set) and the 264 of 2025, which come from the track of 2017. They include arbiters, counters, the
Towers of Hanoi, bakery and other mutual exclusion algorithms, and models of communication protocols. Each is an
and-inverter graph with latches, in the format AIGER 1.9, with one justice property: a set of signals that must all be
true infinitely often. The property fails if some infinite run from an initial state makes them so, while every
invariant constraint holds at every step and every fairness signal is true infinitely often.

`tools/aig2snf.py` writes such a circuit as SNF clauses:

| Circuit | Clauses |
|---|---|
| gate a = b and c | `always(or([not a, b]))`, `always(or([not a, c]))`, `always(or([a, not b, not c]))` |
| latch l with next value f | `always(or([not f, next(l)]))`, `always(or([f, next(not l)]))` |
| latch reset to 0 or 1 | `or([not l])` or `or([l])` |
| invariant constraint c | `always(or([c]))` |
| justice or fairness signal j | `always(or([sometime(j)]))` |

The clause set is satisfiable if and only if the property fails. Only the gates and latches that the constraints,
justice and fairness signals depend on are kept (the cone of influence); the others can always be given values,
so nothing changes. On 13 small circuits the answers were the same with and without this reduction. Of the 264
circuits of 2025, 72 give more than 50,000 clauses and were left out. The competitions published the answers that
their model checkers found, with up to an hour per circuit and machine: known answers below.

## Measurements

60 s per circuit, both programs in the same run on the same machines. "Before" is the program before the rules of
documents H and I (it already has `--shorten`), "after" the current one.

**2011 and 2012**, 118 circuits; 52 known to fail, 49 known to hold, 17 not solved by any model checker:

| | Default: before | after | Resolution alone: before | after |
|---|---|---|---|---|
| solved | 56 | 60 | 22 | 28 |
| gained, lost | | +5 -1 | | +6 -0 |
| time, where both solve | 199 s | 188 s | 115 s | 109 s |

No answer contradicts a known one.

**2025**, the 192 circuits with at most 50,000 clauses; 81 known to fail, 100 known to hold, 11 not solved by any
model checker:

| | Default: before | after | Resolution alone: before | after |
|---|---|---|---|---|
| solved | 81 | 88 | 30 | 38 |
| gained, lost | | +7 -0 | | +8 -0 |
| time, where both solve | 540 s | 521 s | 166 s | 97 s |

No answer contradicts a known one. This set shares most families with the one of 2011 and 2012, often in variants,
and the gains come from the same three: the arbiters `cusarb`, the protocols `lmcs06brp` and `lmcs06bc57`. Of the
large designs of the series `6s`, 15 are small enough; three are solved, with the defaults only, before as after.

**What is still hard.** Neither program solves 57 circuits of 2011 and 2012, of which the competition settled 40.
Some are out of reach of resolution as such. In `cucnt` a counter of n bits counts up and stays at its greatest value,
and the property says that it does not stay there. A refutation shows that the counter gets there, and resolution
does so one value at a time: some 60,000 resolvents for 10 bits, 400,000 for 12, no answer for 32. For others, such as
the arbiters `cutarb` and the queues `cuabq`, whose properties hold, loop searches find no loop in the time.

**Proofs.** Every answer of the current program, with the defaults and with resolution alone, came with a refutation or
a model, and `trp_check` verified all of them: 61 and 28 on the circuits of 2011 and 2012, 89 and 38 on those of 2025.

**LS4**, a prover of a different kind (Suda and Weidenbach), on the same clauses, 60 s each. No two answers contradict
each other.

| | 2011 and 2012 | 2025 |
|---|---|---|
| solved by LS4 | 51 | 76 |
| solved by TRP++, current, defaults | 60 | 88 |
| by both | 41 | 59 |
| by TRP++ only (defaults or resolution alone) | 19 | 29 |
| by LS4 only | 10 | 17 |

The circuits that only LS4 solves are protocol models (`lmcs06abp4`, `lmcs06bc57`, `lmcs06prodcell`), a queue and an
arbiter. Among them, properties that hold are as frequent as properties that fail.

## What this says

The rules of documents H and I help on these circuits too, and they lose nothing but one circuit, which the program
before them solved in 56 of its 60 s. The gains come from a few families, as they did on the formulas.

# The loop walk

Later on 26 December 2026. The loop walk (`hybrid_ideas/J_loop_walk.md`) was made for circuits whose properties hold. So
that a test remains, the families were divided before the work began:

- for tuning, the arbiters and queues `arbi`, `arbixs`, `cuabq`, `cufq`, `cusarb`, `cutarb` and `cutq` of both years: 80
  circuits;
- for testing, all other families: 230 circuits. The new program was run on them only when it was finished.

Defaults, 60 s per circuit. "Before" is the program before the loop walk, the current one of the first part. Both ran on
the same machines, under the same conditions.

| | Tuning (80): before | after | Testing (230): before | after |
|---|---|---|---|---|
| solved | 25 | 48 | 119 | 155 |
| gained, lost | | +23 -0 | | +36 -0 |
| property fails (satisfiable) | 15 | 18 | 84 | 99 |
| property holds (unsatisfiable) | 10 | 30 | 35 | 56 |
| time, where both solve | 215 s | 89 s | 747 s | 358 s |

No answer contradicts a known one, and `trp_check` verified a refutation or model for every answer. In an earlier run
the program before the loop walk solved 123 of the 230; the other four had taken it 31 to 50 s then.

By year, all families: 59 to 79 of the 118 circuits of 2011 and 2012, and 85 to 124 of the 192 of 2025. LS4 solved 51
and 76 of them (see above); 4 and 3 circuits, all protocol models, are solved by LS4 only.

Resolution alone (`--counting=off --no-lasso`) has no loop walk, and its search is as before.

**What is still open.** In the test set 75 circuits: 51 properties that hold, 13 that fail, 11 not settled by any model
checker. The largest groups are protocol models (`lmcs06...`, 28), large industrial designs (`6s...`, 12) and `cuom`
(9). `cucnt` needs one step per counter value for the rules used here, as described above.
