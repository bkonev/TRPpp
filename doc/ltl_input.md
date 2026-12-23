# LTL input

TRP++ reads either a set of SNF clauses (its own syntax) or an LTL formula,
which it translates into SNF first. The translator is a C++ port of the
propositional part of the OCaml clausifier in `Clausifier/mine`. By default
it makes a smaller SNF than the clausifier (below); with `--ltl-legacy` it
produces, for every formula the clausifier accepts, the same SNF as the
clausifier, byte for byte (as `translate.bin -r -s`).

| Option | Input |
|---|---|
| `--auto` (default) | SNF if the file starts with `and(` or `order(`, LTL otherwise |
| `--snf` | SNF clauses |
| `--ltl` | an LTL formula |
| `--ltl-syntax=trp\|spot\|nusmv` | the syntax of an LTL formula (below); trp by default |
| `--ltl-legacy` | translate as the OCaml clausifier, without the improvements below |

The translator is also a program of its own, `bin/ltl2snf`, with the options
of the OCaml clausifier (`-r`, `-s`, `-sfast`, `-i`, `-o`), `--syntax`,
`--legacy`, and `--improve=LIST`, which turns on only the improvements in
the list (`share`, `until`, `cnf`, `top`, `alias`, `inline`, `order`; `all`
is the default, `none` is `--legacy`).

## A smaller SNF

The translation departs from the clausifier's in seven ways, each of which
keeps the SNF equisatisfiable with the formula. Three change how the
formula is translated:

- **share**: a renamed subformula is translated once (below).
- **until**: `f until g`, with `f` and `g` literals, takes one new
  proposition `p` and three clauses (`p -> f or g`, `p -> g or next p`,
  `p -> sometime g`) instead of two propositions and five clauses.
- **cnf**: a disjunction is multiplied out instead of renaming a disjunct
  when one side is a single clause anyway, so the renaming would not make
  the SNF smaller. And in a formula without temporal operators, which the
  clausifier never renames, the conjunctions in a disjunction that would
  give more than 64 clauses are renamed (`(a1 & b1) | ... | (an & bn)`
  gives 2^n clauses otherwise). This part needs `-r`, as trp++ uses.

Four act on the SNF afterwards, on the new propositions only (the SNF still
speaks of the propositions of the formula), in `src/ltl/reduce.cc`, whose
first comment says why each is sound:

- **top**: a new proposition `p` with the initial clause `p` and the clause
  `always(not p or next p)` names a top-level `always`; it is true at all
  times, so the clauses with `p` go, and `not p` leaves the others.
- **alias**: a new proposition `y` whose only definition is
  `always(not y or z)`, with `z` a literal, is replaced by `z`.
- **inline**: a new proposition is eliminated by resolution, its uses with
  its definitions, where the resolvents are clauses of SNF and are no more,
  and no longer, than the clauses they replace.
- **order**: in a clause, the present literals come first, then the next
  ones. TRP++ reads only this order, and the clausifier without `-s` can
  write `or([next(a), b])`, which TRP++ rejects.

### Sharing

Where the translation renames a subformula (gives it a new proposition `p`
and the definition `always(not p or f)`), the OCaml clausifier makes a new
name and translates the subformula again at each occurrence. Some formulas
repeat a subformula at every level of nesting: the negation normal form of
`not (f until g)` is `(not g) unless (not f and not g)`, so in
`not (p1 until (p2 until ... until pn))` each level doubles the work, and the
SNF has about 2^n clauses (the U2formula benchmarks of Rozier and Vardi:
40 MB for n = 18, beyond reach for n = 30).

With sharing, the name is recorded before the subformula is translated,
and every later occurrence, also one inside the rest of the formula, takes
it instead: each renamed subformula is translated once, and that SNF has
about 5n clauses. This is sound: in negation normal form every subformula
occurs positively, and a definition holds at all times, so the name can
stand for the subformula wherever it occurs. Where no subformula is
translated twice, the SNF is the same as without sharing.

### Results

On the ATVA'11 benchmarks (Schuppan and Darmawan; 7,446 formulas), with
trp++ on each SNF (60 s, 3.5 GB each), all translations give the same
answers. Solved, the clauses of all the SNFs, and the time trp++ takes on
the 7,343 formulas that every translation solves:

| Translation | Solved | Clauses | Time |
|---|---|---|---|
| `--legacy` | 7,343 | 5,499,891 | 447 s |
| `--improve=share,order` | 7,366 | 1,753,070 | 304 s |
| all (the default) | 7,390 | 1,160,549 | 202 s |

All improvements together solve every formula that sharing alone solves,
and 24 more (20 in the alaska family, 4 in anzu); the SNF has a third
fewer clauses (per formula, a median of 58% of the clauses), and trp++ is
2.3 times as fast on the median formula that takes it more than a second.
Leaving out one improvement loses formulas: inline 20, until 6, cnf 4,
top 1. On 2,000 random formulas all translations agree, and the
improvements take the SNF from 33,170 clauses to 19,956. The translation
itself takes about as long with the improvements as without (120 s and
119 s for the 7,446 formulas).

## Syntax of LTL formulas

The same text can mean different things in different tools: `a | b -> c`
is `a | (b -> c)` for the clausifier and `(a | b) -> c` for Spot, and
`a U b U c` is `a U (b U c)` for Spot and `(a U b) U c` for NuSMV. There is
no standard, so TRP++ reads a formula in the syntax of one tool, chosen by
`--ltl-syntax` (`--syntax` for `ltl2snf`) and never guessed:

| `--ltl-syntax=` | Syntax |
|---|---|
| `trp` (default) | the OCaml clausifier's, as for TRP++ so far |
| `spot` | Spot's (version 2.17), which most LTL tools read and write |
| `nusmv` | the LTL of NuSMV's `LTLSPEC` (version 2.7) |

In every syntax the input is one formula; spaces and line breaks do not
matter except to separate words. Only propositional LTL over the future is
read: first-order formulas, past-time operators, CTL and PSL are refused
with a message that says so.

### trp: the OCaml clausifier's syntax

A **proposition** is a word of letters, digits and `_` that starts with a
letter, such as `p`, `req_1` or `Grant2`. Words are case sensitive. The
words below are operators and cannot be propositions, and names starting
with `NVV` or `NV_V` are reserved for the propositions the translation
introduces.

| Meaning | Written |
|---|---|
| true, false | `True`, `False` |
| not | `~`, `not` |
| and | `&` |
| or | `\|` |
| implies | `->`, `=>` |
| equivalent | `<->`, `<=>` |
| always | `always` |
| sometime (eventually) | `sometime` |
| next | `next` |
| until (strong) | `until` |
| unless (weak until) | `unless` |

Parentheses group. The unary operators (`not`, `always`, `sometime`,
`next`) bind most tightly. The binary ones, from the tightest to the
loosest: `&`, `->`, `|`, `<->`, `unless`, `until`, each grouping to the
left. This differs from most other tools:

- `a | b -> c` is `a | (b -> c)`, as `->` binds more tightly than `|`;
- `a -> b -> c` is `(a -> b) -> c`;
- `a until b & c` is `a until (b & c)`, and `a until b until c` is
  `(a until b) until c`.

A **comment** runs from `;` to the end of the line.

**Exceptions**, where TRP++ differs from the clausifier:

- TRP++ also accepts the following, all of which the clausifier rejects,
  so no formula the clausifier reads changes its meaning:
  - the symbols of other tools as synonyms: `!` (not), `&&` and `/\` (and),
    `||` and `\/` (or), `-->` (implies), `<-->` (equivalent), `[]`
    (always), `<>` (sometime);
  - `^` (exclusive or), on the level of `<->`;
  - `1` and `0` for `True` and `False`;
  - propositions that start with `_`, such as `_p`, and any text in
    double quotes as a proposition, such as `"x y"` (renamed in the SNF,
    see below);
  - the words `skolem`, `hidden` and `constant`, reserved by the
    clausifier, as propositions;
  - comments from `#`, `//` or `--` to the end of the line, and between
    `/*` and `*/`.
- TRP++ refuses what the clausifier reads for first-order temporal logic:
  quantifiers (the clausifier's `!` and `?` with `[x]`), predicates with
  arguments such as `p(x)`, and the past-time operators `alwaysp` and
  `sometimep`.

### spot: Spot's syntax

A **proposition** is a word of letters, digits, `_` and `.` that does not
start with a digit, such as `p`, `req_1` or `bus.ready`, or any text in
double quotes, such as `"x y"`. Words are case sensitive.

| Meaning | Written |
|---|---|
| true, false | `true`, `True`, `TRUE`, `1`; `false`, `False`, `FALSE`, `0` |
| not | `!`, `~` |
| and | `&`, `&&`, `/\`, `*` |
| or | `\|`, `\|\|`, `\/`, `+` |
| exclusive or | `xor`, `^` |
| implies | `->`, `=>`, `-->` |
| equivalent | `<->`, `<=>`, `<-->` |
| always | `G`, `[]` |
| eventually | `F`, `<>` |
| next | `X`, `()`, `X[!]` |
| until | `U` |
| weak until | `W` |
| release | `R`, `V` (`a R b` is `b W (a & b)`) |
| strong release | `M` (`a M b` is `b U (a & b)`) |
| next n times | `X[n]` (`X[2] a` is `X X a`) |
| within steps n to m | `F[n:m]`, `G[n:m]`; `F[n:$]` and `F[n:]` have no end; `F[3:1]` is `F[1:3]` |

The upper-case letters `F`, `G`, `X`, `U`, `W`, `R`, `V`, `M` are operators,
other upper-case words are propositions. A word that starts with `F`, `G`
or `X` stands for these operators applied to the rest, one letter at a
time, as long as the letter is not followed by a digit: `GFa` is `G F a`,
`Xa.b` is `X a.b`, but `F1` and `G2` are propositions and `FG1` is `F G1`.
To use a proposition such as `Fa`, write it in quotes: `"Fa"`. Words such
as `and`, `or`, `not`, `tt` or `globally` are propositions, as in Spot.

The unary operators bind most tightly. The binary ones, from the tightest
to the loosest: `U W R M` (grouping to the right), `&`, `xor`, `|`, and
then `->` and `<->` together (grouping to the right). So `a U b & c` is
`(a U b) & c`, `a U b U c` is `a U (b U c)`, `a | b xor c` is
`a | (b xor c)`, and `a -> b <-> c` is `a -> (b <-> c)`.

**Exceptions**: Spot has no comments; TRP++ accepts the comments of the
trp syntax (`;`, `#`, `//`, `--` to the end of the line, `/* */`), which
Spot rejects. TRP++ refuses PSL and SERE (`{a;b}`, `[*]`, `|->` and the
like) and bounded until (`a U[1:2] b`).

### nusmv: NuSMV's LTL

A **proposition** is a word of letters, digits, `_`, `$`, `#` and `-` that
starts with a letter or `_`, such as `p`, `req-1` or `x$y`. Since `-`
belongs to a word, write a space before `->`: `a->b` is the word `a-`
followed by `>`, an error in NuSMV and in TRP++. Words are case sensitive,
and NuSMV's keywords (`next`, `case`, `MODULE`, `init` and the others)
cannot be propositions.

| Meaning | Written |
|---|---|
| true, false | `TRUE`, `FALSE` |
| not | `!` |
| and | `&` |
| or | `\|` |
| exclusive or | `xor` |
| equivalent | `<->`, `xnor` |
| implies | `->` |
| always | `G` |
| eventually | `F` |
| next | `X` |
| until | `U` |
| release | `V` (`a V b` is `!(!a U !b)`) |

The formula may start with `LTLSPEC`, as in a NuSMV model. The unary
operators bind most tightly. The binary ones, from the tightest to the
loosest: `U V`, `&`, then `|`, `xor` and `xnor` on one level, `<->`, all
grouping to the left, and last `->`, grouping to the right. So
`a U b U c` is `(a U b) U c`, `a | b xor c` is `(a | b) xor c`, and
`a <-> b -> c` is `(a <-> b) -> c`. A comment runs from `--` to the end of
the line, or from `/--` to `--/`.

**Exceptions**: TRP++ refuses NuSMV's past-time operators (`Y`, `Z`, `H`,
`O`, `S`, `T`), CTL (`A`, `E`, `AG`, `EX` and the others), bounded
operators (`G [1,3]`), and everything that is not about Boolean
propositions: comparisons (`x = 1`), arithmetic, `case`, `next(x)`,
numbers (in NuSMV `1` is not `TRUE`), module instances (`m.x`) and arrays
(`a[1]`).

### Names in the SNF

The SNF names a proposition by a word of letters, digits and `_` that
starts with a letter or `_`. A proposition whose name is not such a word,
such as `a.b` (Spot), `req-1` (NuSMV) or `"x y"`, gets one: each other
character becomes `_`, and if that name is taken, `_1`, `_2` and so on
follow (`a.b` becomes `a_b`, or `a_b_1` if the formula also has `a_b`).
trp++ and `ltl2snf` also rename a proposition named like a word of the SNF
syntax (`and`, `or`, `not`, `always`, `sometime`, `next`, `order`) by adding
`_`; only `ltl2snf --legacy` keeps the name, as the clausifier does.
Answers and proofs speak of the SNF names.

## SNF input

A set of SNF clauses, TRP++'s own input, is written as

```
and([
  or([p, not q]),
  always(or([not p, q])),
  always(or([not p, next(q), next(not r)])),
  always(or([not q, sometime(r)]))
]).
```

The clauses are separated by commas and the list ends with `]).`:

- an **initial** clause, true at the start: `or([l1, ..., ln])`;
- a **universal** clause, true at all times: `always(or([l1, ..., ln]))`;
- a **step** clause: `always(or([l1, ..., ln, next(m1), ..., next(mk)]))`,
  the present literals first, then at least one `next`;
- an **eventuality** clause:
  `always(or([l1, ..., ln, sometime(m)]))`, with one `sometime` last.

A literal is a proposition `p` or its negation `not p` (also `not(p)`). A
proposition is a word of letters, digits and `_` that starts with a letter
or `_`, other than `and`, `or`, `not`, `always`, `sometime`, `next` and
`order`. Comments run from `;`, `%` or `#` to the end of the line. The
file may start with `order(p, q, ...).`, an ordering of the propositions
from the least to the greatest (as does the file given by `-o`). Without
one, TRP++ chooses it (`--ordering`, see [ordering.md](ordering.md)).

TRP++ used to reject `_` in names and comments in SNF files; it accepts
both now, so the SNF it translates from a formula with `_` in its names
can be read back.
