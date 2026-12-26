# Proofs and models of TRP++: the format and what it means

`trp++ --proof=FILE` writes the reason for its answer to FILE: a refutation
for "Unsatisfiable", a model for "Satisfiable". `trp_check` checks the file
against the problem. This document defines the two formats and says why a
file that passes the check proves the answer. The checker is written from
this document and shares no code with the prover. How the prover makes the
files, and why the format is what it is, is in [proofs.md](proofs.md).

## 1. The problem

A problem in SNF is a set of clauses over propositions, read over infinite
sequences of states s_0, s_1, s_2, ... :

| kind | clause | meaning |
|---|---|---|
| I | `C` | C holds in s_0 |
| U | `C` | C holds in every state |
| S | `C` / `N` | for every i: C holds in s_i or N holds in s_(i+1) |
| E | `D` / `g` | for every i: D holds in s_i or the literal g holds in some s_j, j >= i |

C, N and D are sets of literals, read as disjunctions; the empty set is
false. The number of a literal is the number of its proposition, with a minus
sign if it is negated.

## 2. General syntax

A file is a sequence of lines, each ended by a newline, the last one too; a
line is a sequence of words separated by blanks, with none at its ends. Lines that are empty or start with the word `c` are comments, except
that inside a block (Section 4) `c` starts a conclusion; a comment is therefore
only allowed outside blocks. Numbers are decimal. `lits 0` stands for a
possibly empty list of literals ended by 0. Numbers and ids fit in 31 bits. The order of literals and
repetitions do not matter.

The first line is `trp-proof 1` or `trp-model 1`. Propositions are declared
before use:

    v <n> <name>          n = 1, 2, 3, ...; the name is the rest of the line

Names and numbers are unique, and the n-th `v` line declares the number n. A
`v` line may not stand in a block.

## 3. Proofs: facts

Every fact has an id, a positive number that no other fact of the file has.
A fact has one of the kinds I, U, S, E, and its clause is written

    I lits 0        U lits 0        S lits 0 lits 0        E lits 0 lit 0

The invariant of the format: the propositions introduced by `w`, `d` and `k` have
a fixed meaning, each defined from the propositions of the problem and those
introduced before it. So every model of the problem has exactly one expansion
with these meanings, and every fact outside blocks is true in it. If one of
them is the empty clause, the problem has no model.

### Input

    i <id> <clause>

The clause is a clause of the problem (the same kind, the same sets of
literals, by name). A declared proposition that is not introduced by `w`, `d` or `k`
is a proposition of the problem, whether or not it occurs there.

### Waiting literals

    w <w> <l>

introduces the proposition number w > 0 for the literal l. The proposition
must be new: no proposition of the problem has its name, and it does not occur
in l or in any earlier line other than its `v` line. Its meaning: w holds in
s_i exactly when l is false in s_i and true in some later state s_j, j > i.
This allows the facts

    a <id> U <D, l, w> 0 <e>      where e is the id of a fact E  D / l
    a <id> S <-w> 0 <l, w> 0
    a <id> E <-w> 0 l 0
    a <id> E 0 <-w> 0

and no others. (First: if D and l are false in s_i, then l holds later, so w
holds. Second: if w holds in s_i, then l holds in s_(i+1) or first later, and
then w holds in s_(i+1). Third: by definition. Fourth: when w holds, l holds
later, and then w is false.)

### Names for conjunctions

    d <p> lits 0

introduces the proposition number p > 0 for the literals l_1, ..., l_k (k >= 0,
a set, as always). The proposition must be new (as for `w`). Its meaning: p
holds in a state exactly when all of l_1, ..., l_k hold there. This allows the
facts

    a <id> U <-p, l_i> 0          for each i
    a <id> U <p, -l_1, ..., -l_k> 0

and no others.

### Counter

    k <R> <l_1> <w_1> <e_1> <d_1> ... <l_m> <w_m> <e_m> <d_m> 0 <q> <c_1> ... <c_R> 0

with R >= 1 and m >= 0, where w_j was introduced by `w` for l_j, and e_j, d_j,
q, c_i are new propositions, all different (new as for `w`). They count rounds:
with r_j for "not w_j or l_j", which holds infinitely often, d_j remembers that
r_j has held in the current round, q says that the round is complete, and c_i
that at least i rounds are over. The facts allowed are, for each j,

    U  -e_j d_j -w_j l_j        U  e_j -d_j       U  e_j w_j      U  e_j -l_j
    U  -q e_j                   I  -d_j
    S  -e_j q / d_j             S  -q / -d_j      S  e_j / -d_j

then

    U  q -e_1 ... -e_m

and, for each i, with c_(i-1) left out when i = 1,

    I  -c_i                     S  -c_i / c_i     S  -c_(i-1) -q / c_i
    S  c_i q / -c_i             S  c_i c_(i-1) / -c_i   (only for i > 1)

and finally

    E  (empty) / c_R

each written as `a <id> <clause>` (no reference at the end). The values are
defined state by state, so these facts hold; every r_j holds infinitely often,
so infinitely many rounds are completed and c_R becomes true and stays true.

### Propositional steps

    r <id> <clause> <hint> ... 0        a clause of kind I, U or S

A hint is the id of a fact, or minus the id of a fact of kind U. Read the
literals over two states x and y = the next one:

  - hint n, fact of kind I (only if the clause to be derived has kind I):
    its literals at x;
  - hint n, fact of kind U: its literals at x; hint -n: at y;
  - hint n, fact of kind S: the first set at x, the second at y.

The clause to be derived has its literals at x (kinds I and U), or the first
set at x and the second at y (kind S). The step is correct if unit propagation
refutes its negation with the hints in the order given: start with every
literal of the clause false (if the clause has complementary literals in the
same state, the step is correct at once). For each hint in turn, under the
current assignment, either

  - all literals are false: the clause is derived (later hints are ignored); or
  - all but one are false and that one has no value: make it true; or
  - otherwise the step is wrong.

If the hints end without a refutation, the step is wrong. A hint must name a
fact of kind I, U or S that may be used at this place: a fact of kind E, a fact
given up by `x`, a local fact of another block, or a number that is no fact
makes the step wrong, also among the hints that are ignored. (Every state has a
successor, so step clauses may be used for a clause of kind I or U too. A
clause of kind I is derived at x = s_0; the others hold for every x.)

### The end

    q <id>

names a fact of kind I, U or S outside blocks whose sets are all empty. It is
the last line, and it must be there. Nothing may follow it.

    x <id> ... 0         at least one id

outside a block, says that these facts are not used again; a checker may
forget them. Using one later is an error.

## 4. Proofs: blocks

The two temporal rules have a set of hypotheses that are available only for
part of the proof. A block starts with `l` or `n`, continues with its `h`
lines, then `r` lines, then `p` lines, then `c` lines, and ends with `e`.
Blocks are not nested. The facts of the `h` and `r` lines are local: their ids
may be used only in the block (and no other fact may ever have them). The
`r` lines in a block all have kind S. Facts from before the block can be used
as always.

### Loops

    l <e>                        e is the id of a fact  E  D / g
    h <id> lits 0                one line for each member C_1, ..., C_n (n >= 1)
    r <id> S ... 0
    p <h id> <r id>              one line for each member
    c <id> lits 0 <h id> 0       any number of conclusions
    e

Used as a hint, the line `h` with the member C_j stands for the clause

    S  (empty) / C_j, g

A line `p` names a clause S P / N with N empty and P a subset of the member.
It may be local or a fact from before the block.
A conclusion for the member C_j is a fact of kind U whose clause contains
D, g and C_j; if D is empty it only has to contain C_j. The conclusions are
facts for the rest of the proof.

Why this is correct. Let x be a state in which some member is false. Not all
the clauses C_j, g can be true in the next state y, since the steps would
make every member true in x. So g is false in y and some member is false in
y. By induction g is false in every state after x. If g is false in x too, then
the fact E gives D in x. If D is empty, the fact E for the state y is
violated, so there is no such x.

### Induction

    n
    h <id> lits 0                one line for each clause J_1, ..., J_n (n >= 1)
    r <id> S ... 0
    p <h id> <i id> <r id>       one line for each clause
    c <id> lits 0 <h id> 0       any number of conclusions
    e

Used as a hint, the line `h` with J_j stands for J_j at x (it may not be used
at y). In a line `p`, the second number names a fact of kind I or U from before
the block whose clause is a subset of J_j; the third names a clause S P / N
with P empty and N a subset of J_j (local, or a fact from before the block). A
conclusion for J_j is a fact of kind U whose clause contains J_j.

Why this is correct. The clauses J_j hold in s_0, and if they all hold in a
state they all hold in the next one.

## 5. Models

    trp-model 1
    v <n> <name>
    s lits 0                     one line for each state s_0, ..., s_(k-1), k >= 1
    b <j>                        0 <= j < k: after s_(k-1) comes s_j again

A state line lists, for every declared proposition, the literal that is true.
The `v` lines come before the states. A proposition of the problem that is not
declared is false in every state. The line `b` is the last one. The checker evaluates
every clause of the problem on the infinite sequence
s_0 ... s_(k-1) s_j ... s_(k-1) s_j ...

## 6. The checker

    trp_check PROBLEM FILE

PROBLEM is the SNF file (for a problem given as an LTL formula, the output of
`ltl2snf -r -s`, which is what trp++ works on). The first line of the output
is

    VERIFIED Unsatisfiable        exit status 0
    VERIFIED Satisfiable          exit status 0
    REJECTED: line <n>: <reason>  exit status 1

and exit status 2 is used for a wrong call or an unreadable file. A file that
stops early, or has anything the format does not allow, is rejected.

What is trusted: the checker, its reader of the problem, and for LTL input the
translation from LTL to SNF. Nothing in the prover is trusted: not the
search, not the indexes, not the SAT solver.
