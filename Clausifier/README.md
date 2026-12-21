# Clausifier: LTL to SNF translator

The clausifier translates a formula of propositional linear-time temporal
logic (LTL) into Separated Normal Form (SNF), the clause set read by TRP++.
It is written in OCaml and lives in [`mine/`](mine).

TRP++ now contains a C++ port of its propositional part (`src/ltl/`, also
the program `bin/ltl2snf`), which TRP++ uses for LTL input directly; see
[../doc/ltl_input.md](../doc/ltl_input.md). By default the port makes a
smaller SNF; with `--ltl-legacy` (`ltl2snf --legacy`) it produces the same
SNF as this clausifier for every formula the clausifier accepts, and this
clausifier is kept as the reference for testing it.

The code is shared with the clausifier for monodic first-order temporal
logic, so the parser and the translator also handle quantifiers, predicates
with arguments, Skolemisation and constant flooding. TRP++ uses only the
propositional part, and only that part is described here.

## Building

You need OCaml with `ocamlc`, `ocamlopt`, `ocamllex` and `ocamlyacc`.

```sh
cd Clausifier/mine
./buildb.sh      # native code: translate.bin (and a copy, fotranslate.bin)
./build.sh       # bytecode:    translate     (and a copy, fotranslate)
./buildbs.sh     # statically linked native code: translate.static.bin
./clean.sh       # remove intermediate files
```

On Rocky Linux / RHEL 9, OCaml is the package `ocaml` in the CRB repository;
`buildbs.sh` also needs `glibc-static`. macOS does not support static linking.

`buildAll.sh` runs `build.sh`, `buildb.sh` and `clean.sh`.

The `fotranslate*` copies switch on the first-order mode: it is selected when
the program's name starts with `fo`. For TRP++ use `translate.bin`.

## Usage

```sh
translate.bin -r -s -i formula.ltl -o formula.trp
trp++ formula.trp
```

| Option | Meaning |
|---|---|
| `-i FILE` | Read the formula from `FILE` (default: standard input). |
| `-o FILE` | Write the clauses to `FILE` (default: standard output). |
| `-r` | Convert to CNF by renaming (introducing new propositions) instead of expanding by distributivity. |
| `-s` | Simplify the formula before translating it. |
| `-sfast` | Like `-s`, but simplifies long conjunctions and disjunctions in one step. Faster on large formulas; the result is equivalent, but the clauses can differ from `-s`. |
| `-sref` | Like `-s`, but using the original, much slower implementation of the simplifier. For testing only: its output is identical to `-s`. |
| `-v` | Print the intermediate steps: the input, its negation normal form, every simplification pass and the resulting SNF. |
| `-al` | Also print an `order(...)` statement listing all atoms of the input (experimental). |

**Use `-r -s` in production.** Without `-r`, clauses are produced by
expanding conjunctions and disjunctions, and the output can grow
exponentially. Without a simplification option, `True` and `False` are
printed as if they were propositions.

`-s` and `-sref` always produce the same output, which keeps profiling runs
of TRP++ comparable. `-sfast` is for when translation time matters more.

## Input syntax

A file contains one formula. Text from `;` to the end of a line is a
comment.

| Syntax | Meaning |
|---|---|
| `p`, `req_1` | proposition: a letter followed by letters, digits or `_` |
| `True`, `False` | constants |
| `~f`, `not f` | negation |
| `f & g`, `f \| g` | conjunction, disjunction |
| `f -> g`, `f => g` | implication |
| `f <-> g`, `f <=> g` | equivalence |
| `next f` | `f` holds at the next moment |
| `always f` | `f` holds now and at every future moment |
| `sometime f` | `f` holds now or at some future moment |
| `f until g` | `g` holds eventually, and `f` holds until then |
| `f unless g` | weak until: `f` holds until `g`, or forever |
| `( f )` | grouping |

The unary operators (`~`, `next`, `always`, `sometime`) bind most tightly.
The binary operators follow, from tightest to loosest: `&`, `->`, `|`,
`<->`, `unless`, `until`. Note that `->` binds more tightly than `|`, so
`a | b -> c` reads as `a | (b -> c)`. All binary operators associate to
the left (`a -> b -> c` is `(a -> b) -> c`). Use parentheses when in doubt. The names `skolem`, `hidden` and `constant`,
and names starting with `NVV` or `NV_V`, are reserved.

## Output

The output is a conjunction of clauses in SNF:

```
$ echo 'always(p -> next q) & sometime(not q)' | ./translate.bin -r -s
and([
or([NVV1]),
always(or([not NVV2, not q])),
always(or([not p, next(q)])),
always(or([not NVV1, sometime(NVV2)]))]).
```

- `or([...])` is an initial clause: it holds at the first moment.
- `always(or([...]))` with only plain literals is a universal clause.
- `always(or([..., next(l1), next(l2)]))` is a step clause.
- `always(or([..., sometime(l)]))` is an eventuality clause.

Propositions `NVV1`, `NVV2`, ... are new names introduced by renaming.

## How it works

1. Parse the formula and put it in negation normal form.
2. With `-s`, `-sfast` or `-sref`, apply local rewriting rules until none
   applies. Examples: `always always f` becomes `always f`, and `p & ~p`
   becomes `False`. The rules also sort conjunctions and disjunctions.
3. Rename temporal subformulas with new propositions to obtain the
   "divided" form: initial, universal, step and eventuality parts.
4. Convert each part to clauses, by renaming with `-r` or by expansion
   otherwise.

The code is in `fofunctions.ml`: the simplifier (`simplify`), the
translation to divided form (`dsnf`) and the clause conversion
(`clausify`). `main.ml` handles the options and printing. The lexer and
parser are `folex.mll` and `foyacc.mly`, and `fotypes.mli` defines the
formula types.

## Tests

`mine/tests/dotests.sh` translates each `tests/*.tptp` file with
`../translate`. For larger benchmarks, the formulas of Schuppan and Darmawan
(ATVA 2011) are available in TRP++ syntax at
<http://www.schuppan.de/viktor/atva11/>.

## History and licence

The clausifier was developed by Boris Konev, in CVS from 2003 to 2013.
That history was imported into this repository; the CVS tag `propositional`
is the git tag `clausifier/propositional`.

The lexer is derived from the XML Light parser and is distributed, like the
rest of TRP++, under the GNU General Public License (see `COPYING` in the
repository root).
