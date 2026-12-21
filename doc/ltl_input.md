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
| `--ltl-syntax=trp\|standard` | the dialect of an LTL formula (below); trp by default |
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
  the SNF smaller.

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

## Two dialects

The same text can mean different things in different tools: `a U b & c` is
`(a U b) & c` in Spot, NuSMV and Aalta, while in the clausifier's syntax
`until` binds most loosely; `a | b -> c` is `(a | b) -> c` in Spot and
`a | (b -> c)` in the clausifier's syntax. And `F`, `X` or `true` are
operators in one syntax and ordinary propositions in the other. So the
translator reads a formula in one of two dialects, never guessing which:

- **trp** (the default), the clausifier's syntax: `always`, `sometime`,
  `next`, `until`, `unless`, `True`, `False` (and `alwaysp`, `sometimep`,
  which are refused). Its grammar is unchanged, so every formula written
  for the clausifier means what it meant before. The only extensions are
  symbols the clausifier rejected, accepted as synonyms: `!`, `&&`, `||`,
  `[]`, `<>`, `-->` and the others in the table below, and the comments of
  other tools.
- **standard**, Spot's syntax (which many other tools read and write),
  chosen with `--ltl-syntax=standard` (`--syntax=standard` for `ltl2snf`).

## Operators

| Meaning | trp | standard (also accepted) |
|---|---|---|
| true, false | `True`, `False`, `1`, `0` | `true`, `false`, `TRUE`, `FALSE`, `tt`, `ff`, `1`, `0` |
| not | `~`, `not`, `!` | `!`, `~`, `not`, `NOT` |
| and | `&`, `&&`, `/\` | `&`, `&&`, `/\`, `and`, `AND` |
| or | `\|`, `\|\|`, `\/` | `\|`, `\|\|`, `\/`, `or`, `OR` |
| implies | `->`, `=>`, `-->` | `->`, `=>`, `-->`, `implies` |
| equivalent | `<->`, `<=>`, `<-->` | `<->`, `<=>`, `<-->`, `iff`, `equiv`, `xnor` |
| exclusive or | `^` | `^`, `xor`, `XOR` |
| always | `always`, `[]` | `G`, `[]`, `globally` |
| sometime | `sometime`, `<>` | `F`, `<>`, `eventually`, `finally` |
| next | `next` | `X`, `X[!]` |
| until | `until` | `U` |
| unless (weak until) | `unless` | `W` |
| release | | `R`, `V` (`a R b` = `b W (a & b)`) |
| strong release | | `M` (`a M b` = `b U (a & b)`) |

Comments run from `;`, `#`, `//` or `--` to the end of the line, or between
`/*` and `*/`.

Propositions are words of letters, digits and `_` that start with a letter
or `_`. In the standard dialect, as in Spot, a word that starts with an
uppercase `F`, `G` or `X` stands for these operators applied to the rest
(`GFa` is `G F a`), and the single letters `U`, `W`, `R`, `M`, `V` are
operators; write a proposition with such a name in double quotes (`"Fa"`).
Names starting with `NVV` or `NV_V` are reserved for the propositions the
translation introduces.

## Precedence

Unary operators bind most tightly in both dialects. The binary ones, from
tightest to loosest:

- **trp**: `&`, `->`, `|`, `<->` (and `^`), `unless`, `until`, all
  left-associative (note that `->` binds more tightly than `|`);
- **standard** (Spot's): `U W R M`, `&`, `^`, `|`, then `->` and `<->`
  together; the temporal ones and `->`, `<->` are right-associative
  (`a -> b <-> c` is `a -> (b <-> c)`), `&`, `^`, `|` left-associative.

Other tools differ from Spot in places. NuSMV, for one, reads `a U b U c`
as `(a U b) U c`, puts `xor` on the level of `|` (`a | b xor c` is
`(a | b) xor c`) and makes `<->` bind more tightly than `->`; parenthesize
such formulas when they come from there.

## Not supported

First-order formulas (quantifiers, predicates with arguments), past-time
operators, PSL and bounded operators (`F[1:3]`), and files with more than
one formula.
