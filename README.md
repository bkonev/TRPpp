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

## Build Prerequisites

Required tools:
- `cmake` (3.16+)
- `make`
- `bison` (2.3 or later; both the 2.3 shipped with macOS and 3.x work)
- `flex`
- `gengetopt`
- Boost (>= 1.75, headers required; only `boost::pool` is used). CMake will try
  config packages first and fall back to the built-in FindBoost module.
- C/C++ compiler (AppleClang, GCC, or Clang) supporting `-std=c++23` (GCC 11+)

On Rocky Linux / RHEL 9 (`gengetopt` is in EPEL):
```sh
sudo dnf install gcc-c++ cmake make bison flex gengetopt boost-devel
```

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
