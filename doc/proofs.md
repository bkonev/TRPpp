# How TRP++ makes proofs and models

    trp++ --proof=FILE problem.snf        writes FILE after the answer
    trp_check problem.snf FILE            checks it: VERIFIED ... or REJECTED ...

By default no proof is made and nothing is recorded for one. The format, and
why a file that passes the check proves the answer, is in
[proof_format.md](proof_format.md). This document is about the prover's side:
what was considered, what is recorded, and what it costs.

For a problem given as an LTL formula the proof is about its SNF, which
`ltl2snf -r -s` prints:

    trp++ --proof=FILE formula.ltl
    ltl2snf -r -s -i formula.ltl -o formula.snf && trp_check formula.snf FILE

## 1. The options

**Trace every clause, as first-order provers do.** Vampire and E keep, with
every clause, the rule and the parents, and print the ancestors of the empty
clause. The recording is cheap, since the parents are known when a clause is
made. But some of the steps of TRP++ have no two parents: a loop conclusion
rests on a saturation of its own, and the clauses of the SAT-based rules
(induction, counting, the loop walk, the frame search, literal loops, loops
made of candidates, literals that are false in every state, shortened clauses) come
from solver calls.

**Leave a trail, as SAT solvers do.** DRAT files list the clauses learned and
leave it to the checker to find out why each follows. Writing is cheap, but
the checker must search, and so needs indexes or watched literals; it often
takes longer than the solver, and it becomes a second prover, which is what a
checker should not be. LRAT adds the antecedents ("hints") of each clause, and
its checkers need nothing but an array of clauses; formally verified ones
exist.

**Give the side conditions as SAT problems.** The conditions of a loop ("each
C_j implies next (not g and some C_i)") are propositional, so the proof could
consist of the loops, with a SAT problem for each. It is short, but then the
checker needs a SAT solver, or a DRAT checker, for each problem.

**What was chosen** takes one part from each. The prover records a trail, no
more than it knows anyway. When the answer is "Unsatisfiable", the part that
the empty clause needs is found backwards, and made into a complete proof with
hints; SAT-based side conditions are solved again at this moment, by a solver
that writes its own reasons (CaDiCaL's LIDRUP trace), and these become
ordinary steps. So

- the search pays only for the trail, and the work of making a proof is done
  once, for the clauses that matter;
- the file has one propositional rule, unit propagation with hints over a state
  and the next one, and two temporal ones, for loops and for induction. The
  waiting literals and the counter are definitions;
- the checker never searches: every line of a proof names what it uses. It
  has no index and no SAT solver, and it is one file,
  [trp_check.cc](../src/tools/trp_check.cc), about 1500 lines with comments.

## 2. What is recorded

Without `--proof`, a clause has the rule and the ids of its parents in 24
bytes, which it needs for `--show-result` too (this replaced a text for every
clause). Nothing else is done: `Proofs::Log::current` is 0.

With `--proof`, [log.h](../src/proof/log.h):

- every clause that is activated is kept (not those generated and thrown away,
  or subsumed before their turn: they can have no descendants);
- for a loop, the last iteration of the search only, and of that only what the
  loop needs, with 12 bytes for a step. Earlier iterations and searches that
  find no loop leave nothing;
- for the SAT-based rules, the invariant, loop, literal or shorter clause found,
  not how.

[writer.cc](../src/proof/writer.cc) makes the proof. Every step is checked, by
the checker's rule, before it is written, and every model is evaluated on the
input. So an error in the prover is normally found when the proof is made, and
is reported by the prover; the checker is there because one should not have to
believe this.

## 3. Models

"Satisfiable" comes from the lasso search or the loop walk, which have a model, or from
saturation, which has not: a saturated clause set only says that there is one.
[model.cc](../src/proof/model.cc) then builds it.

Would the lasso search be quicker on a saturated set? As it is, no: it asks one
question for the whole lasso, which gets longer until there is one, and the
saturated set is much larger than the input. But saturation gives something
better than more clauses. In a saturated set without the empty clause

- every state that satisfies the universal clauses has a successor, and
- from every state, every eventuality that is waited for can be reached.

So a model can be built from the front, a short way at a time, and a state
once chosen never has to be given up: ask for a way from the last state to the
next eventuality, keep it, and go on from there. The loop is closed when, with
all eventualities fulfilled in between, a state comes back that agrees with an
earlier one on the propositions that matter for its successors (those in the
left-hand sides of the step clauses of the input, and the waiting literals).
Whenever the path has doubled, there is also a question for a way back to an
earlier state. The clauses of the saturated set are used only where a way that
was found violates one: most are never needed.

The lasso search, which is still running then, goes on at the same time, and
the first model is written.

Measured on the 3279 problems of the benchmark set that saturation alone finds
satisfiable in 10 s: 3261 models were built within the limit. For the 3253 that
the lasso search on the input finds in 10 s as well, building took 68 s in all
(after 1170 s of saturation) and the lasso search 116 s. For most problems both
take a few hundredths of a second, and the lasso search has the shorter models:
there is no gain where models are short. Where they are long, building is
quicker: for a binary counter of 8 bits, whose model has 2055 states, 0.6 s
against 5.7 s, and from 9 bits on only building finds the model in time.

## 4. When no proof can be written

An answer must not come without its proof quietly:

- a file that cannot be written is refused before the search starts, and an
  old file of the same name is removed then, so it cannot be taken for the
  proof of a run that was stopped;
- a folder is refused in the same way, and so is the input file, the order file
  (`-o`) or the file for `--counting-certificate`, under whatever name: nothing
  is removed or overwritten then. All this holds for the file of
  `--counting-certificate` too;
- the file has its name only when it is complete. Until then it is a new file
  `FILE.part-<process id>`, which is left behind only if the run is killed while
  it writes;
- if a proof or model cannot be made, the answer is still printed, with
  `NO PROOF WRITTEN: <reason>` or `NO MODEL WRITTEN: <reason>` on the standard
  error, and the exit status is 4, also with `--quiet`.

The prover's own check covers the inferences and the models, not the form of the
file. The one defect that random testing found was of this kind (a waiting
literal used one line before its definition); `trp_check` rejected the file.

On the benchmarks this happened in two ways. If saturation ends shortly before
the time limit, there may be no time left for the model, which takes a few
seconds and as much memory again where the saturated set is very large (two
problems of genbuf, by resolution alone). And a model may be exponentially long:
the binary counters of the Rozier and Vardi set have models with about n 2^n
states. Up to 12 bits (49163 states) this takes seconds; for 20 bits a model
would have 20 million states, though saturation gives the answer at once. A
build without CaDiCaL writes proofs, but no models.

## 5. What it costs

All 4267 problems of the benchmark set, 10 s for each, seven runs at a time on
machines with four cores (the default options start three threads):

| | resolution alone | default options |
|---|---|---|
| answers, no `--proof` | 3617 | 4226 |
| answers with `--proof`, the file verified | 3606 | 4206 |
| answers, no time left for the model | 18 | 20 |
| rejected files | 0 | 0 |
| search time without / with `--proof` (same problems) | 1141 s / 1125 s | 152 s / 143 s |
| writing all refutations | 2 s | 4 s |
| checking all files | 31 s | 108 s |

(The files not written are the models of Section 4.) So recording costs less
than two runs of the same program differ. Memory is what grows: by 46% on the
problems that need more than 1 s of resolution, since activated clauses are kept
when they are subsumed. (Checking is mostly the start
of the checker 4000 times; the longest check took 0.3 s.)

A refutation has 170 steps in the median. The largest had 22398 steps (7.5 MB)
in this set, and 84798 on the harder ones; it was found in 46 s, written in
1.5 s and checked in 1.1 s.

## 6. Tests

`tests/proof_check.sh` asks for a proof or model of every answer on the small
tests, with 17 sets of options, and has it checked. `tests/test_trp_check.py`
tests the checker: with correct and with altered proofs, and by evaluating every
fact that it accepts in random models.
