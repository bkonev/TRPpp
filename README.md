# TRP++

Temporal resolution prover implemented in C++.

TRP++ reads a formula of propositional linear-time temporal logic (LTL) or
a set of clauses in separated normal form (SNF), its own input format. A
formula is read in the syntax of the OCaml clausifier (the default), of
Spot, or of NuSMV; see [doc/ltl_input.md](doc/ltl_input.md):

```sh
trp++ formula.ltl                          # LTL or SNF, decided by the first word
trp++ --ltl formula.ltl
trp++ --ltl-syntax=spot spot.ltl           # G, F, X, U, W, R, M ...
trp++ --ltl-syntax=nusmv nusmv.ltl         # G, F, X, U, V, TRUE, FALSE ...
trp++ --snf clauses.trp
```

The translator into SNF is also a program of its own, `bin/ltl2snf`. It is a
C++ port of the OCaml clausifier in [`Clausifier/`](Clausifier/README.md).
By default it makes a smaller SNF than the clausifier; with `--ltl-legacy`
(`ltl2snf --legacy`) it produces, for every formula the clausifier accepts,
the same SNF, so the clausifier is kept as the reference.

## How it works

[doc/calculus/TRP_calculus.pdf](doc/calculus/TRP_calculus.pdf) describes the calculus and the
optimisations of version 3.2: the rules, why they are correct, what makes the
search faster, and where each idea comes from. It is the place to start. The
files in [`doc/hybrid_ideas/`](doc/hybrid_ideas) are working notes with the
details, the measurements and the experiments that failed.

## Search options

The defaults are the options that solved most formulas in our benchmarks:

| Option | Default | Effect |
|---|---|---|
| `--select-by` | `RR` | each round of loop searches starts after the eventuality that gave something new |
| `--relevant-loops` | `candidates` | drops loop candidates that cannot give a new clause |
| `--loop-limit` | `20000` | stops a breadth-first loop search after this many resolvents and turns to the next eventuality; the limit grows when no eventuality gives anything new, so no loop is missed; `0` for no limit |
| `--saturation-limit` | `1000` | after a loop, stops the saturation of the clause set after this many resolvents and goes on with the loop searches; it is finished when they find nothing new, so nothing is missed; `0` for no limit; see [doc/hybrid_ideas/I_limited_saturation.md](doc/hybrid_ideas/I_limited_saturation.md) |
| `--literal-loops` | `on` (SAT-based) | before a breadth-first search, looks for a loop made of single literals; see [doc/hybrid_ideas/F_literal_loops.md](doc/hybrid_ideas/F_literal_loops.md) for this, `--early-loops` and `--loop-limit` |
| `--early-loops` | `on` (SAT-based) | looks for these loops, and for literals that are false in every state, also before the first saturation; needs `--literal-loops` |
| `--candidate-loops` | `on` (SAT-based) | after every iteration of a breadth-first search, looks for a loop made of some of its candidates; `first` uses such a loop at once, `on` first goes on for a while to find a greater one; see [doc/hybrid_ideas/H_candidate_loops.md](doc/hybrid_ideas/H_candidate_loops.md) |
| `--shorten` | `on` (SAT-based) | replaces a derived clause by a universal clause with fewer of its literals, if there is one that holds as well; see [doc/hybrid_ideas/G_clause_shortening.md](doc/hybrid_ideas/G_clause_shortening.md) |
| `--shorten-steps` | `200000` (SAT-based) | once one saturation has made this many resolvents, `--shorten` looks for shorter step clauses, too; `0` for never |
| `--shorten-candidates` | `on` (SAT-based) | `--shorten` for the candidates of the breadth-first loop search, after every iteration; needs `--candidate-loops`; see [doc/hybrid_ideas/H_candidate_loops.md](doc/hybrid_ideas/H_candidate_loops.md) |
| `--partial-lists` | `on` (SAT-based) | when a breadth-first search is stopped at `--loop-limit`, looks for a loop among the candidates of the unfinished iteration; needs `--candidate-loops`; see [doc/hybrid_ideas/H_candidate_loops.md](doc/hybrid_ideas/H_candidate_loops.md) |
| `--induction-candidates` | `on` (SAT-based) | adds invariants of the initial states before the first saturation |
| `--induction-aug` | `pending` (SAT-based) | adds invariants before the first loop search |
| `--ordering` | `product` | numbers the propositions so that those that take part in few inferences are resolved upon first; see [doc/ordering.md](doc/ordering.md) |
| lasso search | on (SAT-based) | looks for a model with a SAT solver in a second thread; `--no-lasso` turns it off |
| `--counting` | `thread` (SAT-based) | tries to refute the input by counting, in a third thread; `off` turns it off |
| `--loop-walk` | `on` (SAT-based) | in the same thread, in turn with counting: walks from an initial state from eventuality to eventuality; where it cannot go on it has found a loop, and if it comes back to an earlier state, a model; see [doc/hybrid_ideas/J_loop_walk.md](doc/hybrid_ideas/J_loop_walk.md) |

The SAT-based ones need a build with [CaDiCaL](#cadical); without it they are
off. To search as TRP++ did before these options:

```sh
trp++ --no-lasso --counting=off --select-by=DFS --induction-candidates=off --induction-aug=off --relevant-loops=off --ordering=input --loop-limit=0 --saturation-limit=0 --literal-loops=off --candidate-loops=off --shorten=off clauses.trp
```

The threads run next to resolution, and the first answer wins. The counting rule
(k-liveness) shows that the eventualities can only be fulfilled a bounded number
of times. The loop walk finds loops that the counting rule can use, and can also
refute the input or find a model by itself. (`--counting=early` or `late` runs it before or during the search
instead.) If it is the one to answer, `--counting-certificate=FILE` writes a
certificate, which `tools/check_counting.py --input clauses.trp FILE` checks
independently against the input. There is no loop walk then. (As with `--proof`
below, the file is refused at the start if it cannot be written or is one of the
other files, an old one is removed, and the exit status is 4 if the certificate
is lost.) For answers by resolution only, use `--counting=off`.

### Proofs and models

`--proof=FILE` writes the reason for the answer: a refutation if the input is
unsatisfiable, a model if it is satisfiable. `trp_check`, a program of its own
that shares no code with the prover, checks it against the input:

```sh
trp++ --proof=clauses.proof clauses.trp
trp_check clauses.trp clauses.proof      # VERIFIED Unsatisfiable, or Satisfiable
```

For an LTL formula, give `trp_check` its clauses, the output of
`ltl2snf -r -s`. Without the option nothing is recorded; with it, the search is
hardly slower. If the answer is found but its proof cannot be written, `trp++`
says so and its exit status is 4. The format is described in
[doc/proof_format.md](doc/proof_format.md), how the proofs are made in
[doc/proofs.md](doc/proofs.md).

`trp++ --help` lists all options.

`tools/aig2snf.py circuit.aig clauses.trp` writes a hardware design in the
format AIGER 1.9 with a justice property as SNF clauses, satisfiable if and
only if the property fails; see
[doc/liveness_circuits.md](doc/liveness_circuits.md).
`tools/qbf2snf.py formula.qdimacs clauses.trp` writes a quantified Boolean
formula, satisfiable if and only if the formula is true, and
`tools/k2snf.py formula clauses.trp` a formula of the modal logic K,
satisfiable if and only if the formula is; see
[doc/qbf_modal_benchmarks.md](doc/qbf_modal_benchmarks.md).

## Build Prerequisites

Required tools:
- `cmake` (3.16+)
- `make`
- `bison` (2.3 or later; both the 2.3 shipped with macOS and 3.x work)
- `flex`
- `gengetopt`
- C/C++ compiler (AppleClang, GCC, or Clang) supporting `-std=c++23` (GCC 11+)

Recommended:
- [CaDiCaL](https://github.com/arminbiere/cadical) 3, a SAT solver. With it
  TRP++ uses the SAT-based search described above; without it, it solves far
  fewer hard formulas. See [CaDiCaL](#cadical).

On Rocky Linux / RHEL 9 (`gengetopt` is in EPEL):
```sh
sudo dnf install gcc-c++ cmake make bison flex gengetopt
```

### CaDiCaL

On macOS:
```sh
brew install cadical
```

The packages of Linux distributions are often too old (EPEL 9 has 2.1.3), so
there build it from source:
```sh
git clone https://github.com/arminbiere/cadical ~/cadical
cd ~/cadical && ./configure && make
```
and tell the build of TRP++ where it is:
```sh
make CMAKE_FLAGS="-DCADICAL_INCLUDE_DIR=$HOME/cadical/src -DCADICAL_LIBRARY=$HOME/cadical/build/libcadical.a"
```

CMake finds an installed CaDiCaL by itself and warns when there is none. To
build without it, use `make CMAKE_FLAGS=-DTRP_WITH_CADICAL=OFF`.

## Build

```sh
make            # or: make release
make debug
make profile
```

| Command | Program | Build |
|---|---|---|
| `make release` | `bin/trp++` | optimised; the one to use |
| `make debug` | `bin/debug/trp++` | with assertions, not optimised |
| `make profile` | `bin/profile/trp++` | optimised, with `gprof` instrumentation |

Intermediate files go to `build/release`, `build/debug` and `build/profile`;
`make clean` removes them. Compilation uses all processor cores; use
`make JOBS=4` to limit it.

The [`Makefile`](Makefile) only calls CMake, which can also be run directly:
```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
```

## Original versions

The folder [`original/`](original) holds the original packages, for historic
reference only:

- [`trp++2.2.zip`](original/trp++2.2.zip): the sources of TRP++ 2.2. They do not
  compile with modern compilers; use the current sources in this repository.
- [`translate.zip`](original/translate.zip): the original translator from LTL to
  SNF, in OCaml. [`Clausifier/`](Clausifier/README.md) is its current version.

Both can also be found at <https://cgi.csc.liv.ac.uk/~konev/software/trp++/>.
The files in them are unchanged, only packed as zip instead of `tar.bz2`.

## Notes

- Program name is read from `PROGNAME` and version from `VERSION`.
- The build generates parser and scanner sources from:
  - `src/builder/trp/parse.y` (bison)
  - `src/builder/trp/scan.fl` (flex)
- Command-line options are generated from:
  - `src/getopt/genoptions.ggo` (gengetopt)

## Optional Configuration

If you need an extra include directory (legacy build used `/users/loco/konev/include`), configure with:
```sh
make CMAKE_FLAGS=-DTRP_EXTRA_INCLUDE_DIR=/path/to/include
```

On macOS, you can optionally point CMake at a specific SDK:
```sh
make CMAKE_FLAGS=-DTRP_OSX_SYSROOT=/path/to/MacOSX.sdk
```

If you leave `TRP_OSX_SYSROOT` empty on macOS, CMake will auto-detect the SDK
via `xcrun` when available.
