# Data structures of the prover: review and measurements

December 2026. A review of every class of the resolution prover (`src/stl_tim`, `src/misc`, `src/trim`,
`src/adaptor`, `src/builder`), led by profiles, with an experiment for each choice that matters. Only what
pays was kept. Every step but one (see "Found on the way") was accepted only if, on all problems of the set, the answers **and all search
counters** (rounds, loop searches and iterations, resolvents, forward, backward and inner subsumptions) were
the same as before: the program makes the same inferences in the same order, only faster.

**Result.** Without the lasso search and the counting rule, the 131 problems of the set take 73 s instead of
575 s (7.8 times less), 472 instead of 1,856 thousand million instructions, a twentieth of the cache misses,
and 199 MB instead of 840 MB at the peak (each program run three times; the sums of the time differ by less
than 1%). Of 113 harder problems the old program solves 3 within 60 s and the new one 27; none is lost.

With the default options, where the lasso search in its own thread answers most of these problems at once, a
typical problem gains little (geometric mean of the time 0.96). The slow ones gain: 26.4 s became 3.2 s, and
one that was not solved in 60 s takes 6.7 s. Here both threads shared one core.

## How it was measured

- 131 problems from alaska/lift (21) and szymanski (3), anzu/amba (14) and genbuf (18), rozier/formulas (39)
  and pattern (25), schuppan/O2formula (9) and phltl (2); 11 are unsatisfiable. They were chosen so that the
  old program needed 0.2 to 50 s for each.
- `--no-lasso --counting=off`, one thread, so that the counters can be compared. Four runs at a time on
  machines with four cores, GCC 11.5, x86-64.
- Instructions (user mode), processor time, last-level cache misses and peak resident memory.
  Two runs of the same program differ by up to 3% in the sum of the instructions (all of it in
  rozier/pattern, where the induction rule stops by the clock) and 5% in time. Differences smaller than that
  are called "no gain" below, unless every family of problems shows them.

## The profile before

| Family | Where the time went |
|---|---|
| anzu, rozier/formulas, O2formula | subsumption index 60-85%: backward walk 20-54%, stepping through `std::map` nodes 3-30%, forward tests at the leaves 10-35%, forward walk 3-34% |
| alaska/lift | the same, and up to 33% removing clauses from the resolution index and putting them back |
| rozier/pattern (Rformula) | 35% reading all active clauses after each loop search iteration, to find those with an empty next part |
| rozier/pattern (C1formula) | CaDiCaL, for the induction rule |
| all | 5-10% malloc and free; resolution itself 1-5% |

A backward query visited 1,000 to 4,000 nodes of the index, nearly all of them cache misses; a forward query
looked at 60 to 600 clauses, each behind three pointers. Making a clause took three blocks of memory
(the clause, its literals, the count of its `shared_ptr`), and nearly nine out of ten resolvents were thrown
away at once.

## What was changed, step by step

Sums over the 131 problems. Each line is measured against the one above it.

| Step | Instructions (10^9) | Time (s) | Cache misses (10^6) | Peak memory (MB) |
|---|---|---|---|---|
| before | 1857 | 572 | 6810 | 840 |
| where a clause comes from: three numbers, not a string | 1704 | 553 | 6817 | 840 |
| a literal in 32 bits, attributes without pointers | 1833 | 524 | 5514 | 576 |
| a clause in one block, with its own reference count | 1839 | 458 | 3966 | 558 |
| subsumption index: arrays and signatures | 918 | 142 | 538 | 397 |
| resolution index: array of arrays of plain pointers | 858 | 136 | 527 | 397 |
| loop candidates from the recorded changes | 850 | 134 | 491 | 397 |
| clauses only for the resolvents that are kept | 761 | 121 | 491 | 397 |
| subsumption index: next parts and types in the summaries | 681 | 106 | 407 | 434 |
| subsumption index: no nodes for the unshared end of a path | 649 | 98 | 335 | 189 |
| positions and gaps in the resolution index | 625 | 93 | 311 | 189 |
| resolution: attributes by table, no clearing of the buffer | 611 | 92 | 314 | 189 |
| plain `-O3`; no Boost | 642 | 92 | 307 | 189 |
| subsumption index: children of the root 64 at a time | 606 | 86 | 310 | 189 |
| subsumption index: no chains of nodes | 478 | 75 | 348 | 199 |
| hash map for names, no second copy of the input, no sorting of sorted literals | 472 | 73 | 350 | 199 |

Four typical problems, before and after: calls of malloc 5.0 -> 0.7 million (amba spec6), 41.8 -> 1.8
(genbuf spec13, negated), 13.7 -> 0.5 (lift_f_l_5, negated), 12.0 -> 2.5 (P0.95N1L90_6). What is left of the
memory is mostly the clauses themselves: 73% of the peak on a large problem (genbuf spec_c_12, negated).

**The subsumption index** (`SubsumptionIndex`) is what matters. It is still a trie by literals from the
greatest to the least, and the clauses are found in the same order. New are:
- *Signatures.* 64 bits for a set of literals, one bit for each literal modulo 64. If A is included in B, so
  is its signature. Each child carries the signature of the paths below it, of the next parts below it, and
  the set of clause types there; backward subsumption skips it without touching it if one of these rules it
  out. Next parts matter most in loop search: many step clauses share a left-hand side, and half to four
  fifths of the nodes that were visited lay below the point where the whole query had already matched.
- *Paths without chains.* A node stands for all literals that every path through it has next. Clauses of
  genbuf have 180 literals and differ in the last ones.
- *The root* has a place for each literal and a bit matrix that finds the children to visit 64 at a time;
  more than half of all children looked at were children of the root.

**Later changes to the index** (25 December 2026). The inferences are the same.
- *No index for the passive clauses.* A new clause is tested against the active clauses only; the test against
  the passive ones, and the removal of passive clauses, saved less than the second index cost.
- *Literals common to all paths.* Each child also has the signature of the literals that every path below it has,
  in all and in the next part, and a forward walk skips it if the query lacks one. Rejected before (see below),
  but step clauses with long next parts are now frequent.
- *A second trie for next parts.* A node with more than 32 step clauses below it has a trie of their next parts.
  `lift_9.negated` takes 7.5 s instead of 28.6 s; most formulas gain 5 to 20%. On the 386 formulas of
  `hybrid_ideas/G_clause_shortening.md`, resolution alone solves 257 instead of 253 in 10 s and needs 369 s instead
  of 425 s where both answer. Limits of 4, 8 and 16 clauses are slower than 32.

**Inner simplification** (25 December 2026; `InnerSubsumption` in `infer.h`). A selected clause c can have thousands
of resolvents, and those subsumed by another one are deleted before anything else is done. Comparing them pair by
pair took half to four fifths of the time on the largest problems (lift, amba, genbuf). Two observations help:
- *Few resolvents can subsume another one.* Let c' and c'' be the resolvents of c with the active clauses d' and
  d''. If c' subsumes c'', each literal of d', except the one resolved upon, is in c or in d''. If none were in c, d'
  would subsume d'', and one of two active clauses is never subsumed by the other. So d' shares a literal with c:
  only resolvents in which two equal literals have become one need to be tried. One exception follows from
  backward subsumption, which leaves some step clauses alone when a clause with fewer parts (current, next)
  subsumes them; such pairs are still compared.
- *A trie for the rest.* If more than 256 resolvents remain as candidates, they are put in a trie that begins with the
  rarest literal of each.

The inferences are the same. In 25 s, `amba_cl/spec_cl_8` makes 13.3 million resolvents instead of 2.4 million, and
`genbuf_cl/spec_cl_16.negated` 12.3 million instead of 2.0 million.

## Verdicts

| Class or member | Before | Verdict |
|---|---|---|
| `Attribute`, `AttributeTransformer` | comparisons by calls through static pointers | changed: an enum and constant tables; switching the mode switches one pointer |
| `Literal` | proposition, sign, attribute (12 bytes) | changed: one 32-bit word. Comparing two literals in clause order, or in index order, is one comparison of integers. 2^28 propositions |
| `LiteralRange` | - | new: the literals of a clause or of a resolvent that is not a clause yet; all tests work on it |
| `Clause` | `std::vector`, `boost::pool`, a string | changed: one block, header and literals. Numbers have 64 bits: a run of some hours makes more than 2^32 clauses |
| `PClause` | `std::shared_ptr` | changed: counts in the clause, without atomic instructions. No clause is shared by threads: the lasso search and the counting rule copy the clauses as integers before they start |
| `Provenance` | string built for each clause | changed: a rule and two numbers; the text is made when it is printed |
| `Resolvents` | `std::list` of clauses | new: one array of literals, used again for each given clause |
| `infer.cc` | the subset test three times, resolution through temporary lists | changed: one test, one merge |
| `SubsumptionIndex` | trie of `std::map` and `std::list` | changed, see above |
| `ResolutionIndex` | `std::map` of vectors, search from the end | changed: array by literal; the position of a clause is kept in the subsumption index; a removed clause leaves a gap until the iteration is undone |
| `Active` (undo log) | log of changes, `rollback` | kept; the log now also gives the next loop candidate |
| `Passive` | `std::set` and an index | kept at first: at most 3% of the time on any problem, and the order of selection is easy to see. The index was removed later |
| `ClauseSet::saturate` | DISCOUNT loop | kept as it was; the inner simplification works on ranges, and later got an index of its own (see above) |
| `GenericSymbol` | two `std::map` | changed: `std::unordered_map` and an array |
| `Statistics`, `TemporalStatistics` | 32-bit counters | changed to `unsigned long`: they overflowed in long runs. Unused operators removed |
| `compound_container`, `compound_iterator` | general | kept, reduced to what is used |
| `Adaptor`, `TRIM` | wrappers | kept: they cost nothing. The filtering and transforming iterators are gone |
| `Builder`, `TRPParser` | kept the parsed clause set for the whole run | changed: hand it over and go |
| `misc`: `Timer`, `MemoryGuard`, `Tracer`, exceptions | | kept |

**Do we need an allocator?** No. A pool saves 0.6% of the instructions (Boost, with 3% more memory) or 1% (a
free list by size, written for the purpose), and nothing that can be measured in time. The calls that cost
time are gone. Boost was used for nothing else, so it is no longer needed to build the program.

## Tried and rejected

| Idea | Result |
|---|---|
| Exact signatures for the rest of a path only | instructions -1%, no gain in time |
| Correcting the signatures after each removal | +5% instructions: more work than it saves |
| Signature of the literals common to all paths, to prune forward walks | genbuf -4 to -6%, others +1%; no gain in sum, and one more field in each child |
| Vector instructions for the inner simplification | +2%: the lists are too short |
| Next-part signatures in an array of their own, read with vector instructions | no gain (+0.4%), 5% more memory |
| Subset test inline in the header | no gain |
| Link-time optimisation | -3% instructions, about -2% time; not worth the longer and more fragile build |
| `-O2` | +2% instructions, same time as `-O3` |
| `-funroll-loops -ffast-math -fomit-frame-pointer` (the old flags) | 5% fewer instructions, same time; removed, since `-ffast-math` changes the floating-point mode of the whole program, CaDiCaL included |

Not tried, because the profile no longer asks for it: another structure for the passive clauses.

## Removed

`src/stl_tim/alternatives`, `src/stl_tim/tags`, `src/temporal_resolution/DFKrule.h`,
`src/adaptor/adaptor_concept.h`, `src/misc/debug.*`, `src/misc/i2s.*`, `src/misc/iterators.h`,
`src/tools/realpath.c` and its target, `src/Makefile.inc.intel`, `src/trim/README`, `clause.cc`; the
functions `rangeSubsumes` and `Passive::backwardSubsumption`, unused types, operators and constructors, and
commented-out code in the files reviewed.

Left in place, although doubtful: `TODO` and `src/stl_tim/README` (both describe an old state of the code);
the macro `COLLECT_STAT`, which is always on; the option `--pretest`, which has hardly any effect.

## What takes the time now

Profiles of 12 problems, taken before the last two changes to the subsumption index (the root, and paths
without chains), which made the walks cheaper still; they were not repeated afterwards.

| Part | Share of the time |
|---|---|
| forward walk in the subsumption index | 10-59% |
| backward subsumption | 3-50% (most on genbuf, O2formula and phltl) |
| inner simplification in `ClauseSet::saturate` | 6-18% |
| resolution itself | 2-24% |
| forward tests at the leaves | 2-13% |
| malloc and free | 2-8% |

C1formula is the exception: most of its time is spent in CaDiCaL. No single place stands out for all
families any more, so further gains must come from making fewer inferences.

## Found on the way

`Literal::operator<` ignores the sign, on purpose. The eventuality literals were sorted with it and then
passed to `std::unique`, which removes only neighbours; from `a, not a, a` it removed nothing. So some
eventuality literals were treated twice: on 12 of the 178 problems looked at, all from rozier/formulas (for
instance 21 literals where 14 are distinct). The answers were not affected, since the extra clauses only
repeat others. They are now sorted by proposition and sign (`Literal::byKey`). This is the one change that
makes other inferences, so it was measured on the full set of 4267 problems, 10 s each: the same time (1075 s
and 1080 s on the 3671 problems that both solve without the lasso search and the counting rule), three more
solved, none lost.

## Checks

- Counters and answers: the final program and the old one were compared on the set three times, with no
  difference; also with `--FSR`, with `--relevant-loops=lhs`, and with
  `--select-by=DFS --relevant-loops=off --induction-aug=off` (60 s limit). There, too, the counters agree on
  every problem that both solve (126, 131 and 122), with 4 to 6 times fewer instructions, and the new
  program solves 5, 0 and 3 more.
- No answer contradicts the known ones, on the set or on the 113 harder problems.
- Clean builds with GCC 11.5 of the release, debug and profile configurations and without CaDiCaL: no
  warnings. The release configuration also builds without warnings with clang.
- `tests/options_check.sh` and `tests/ltl_check.sh` pass for release, profile and the build without CaDiCaL.
- The debug build, with its assertions, ran the small problems in `tests` with five sets of options, and gave
  the answers of the old program. This was done before the last change (no sorting of sorted literals) and
  not repeated after it.
- Memory: of the 113 harder problems, 6 of genbuf ran out of the 3 GB allowed for each run after 13 to 18 s
  and ended with an uncaught `std::bad_alloc`. The old program did not get that far: it reached the limit of
  60 s first. A faster search fills the memory sooner. The program now says "Out of memory" and ends with
  status 1.
- The full benchmark set and random problems, with a proof or model of every answer checked by a program of
  its own: see [proofs.md](proofs.md). Not checked: runs of hours.
