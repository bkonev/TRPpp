# Code review of the uncommitted changes (frame-search, against 9510216)

Reviewed 21 December 2026: `tracked.diff` (25 files) and the four new files
`framesearch.h`, `lassosearch.h`, `inductionrule.h`, `waitingliteral.h`, as
frozen in `<work>/review/tree`.
Line numbers are those of that snapshot. Nothing in the repository was
changed except this file.

## 1. Verdict

- **No wrong answer found.** Not by reading, and not in 138,000 fuzz runs
  against the brute-force oracle or 537 benchmark runs against LS4
  (section 3). No crash, failed assertion, sanitizer report or hang in the
  prover itself.
- **Fit to commit after three things.** Regenerate `tests/snapshot.jsonl`
  (finding 1) and correct the help texts (finding 9). And decide about the
  lasso thread, which this change already turns on by default: it can kill
  a run that the prover alone finishes (finding 2), and it silently drops
  `-r`, the statistics and the profile (finding 3). Either fix both or make
  the thread opt-in until they are fixed.
- **Not yet fit for the three new defaults** (`-s RR`,
  `--induction-aug=pending`, `--relevant-loops=candidates`). Their code is
  sound as far as I can tell, but:
  - the option checks are written for options that are off by default
    (finding 4);
  - `-s RR` is 70 times slower on `tests/very_tough.in` (finding 5).

## 2. Findings

Roughly by severity; findings 2 and 3 matter most. "Confirmed" means
reproduced by running; "by reading" means not run.

| # | Severity | Finding | Where | Status |
|---|---|---|---|---|
| 1 | medium | The regression snapshot is stale: 33 of 47 tests mismatch | `tests/snapshot.jsonl`, `src/stl_tim/clauseset.cc:229-278` | confirmed |
| 2 | medium | The lasso thread's memory is not bounded; when it runs out, the whole process aborts and the prover's answer is lost | `src/loop_search/lassosearch.h:147-148, 163-167, 255-264` | confirmed |
| 3 | medium | When the lasso thread answers, `-r`, the statistics and `--profile` are silently dropped | `src/main.cc:219-241` | confirmed |
| 4 | medium (for the default change only) | Option checks sit inside `if (..._given)`; `--induction-aug` has no "off"; a build without CaDiCaL would refuse every run | `src/getopt/options.cc:163-190, 237-270` | by reading |
| 5 | medium (performance) | `-s RR`: 0.05 s becomes 3.5 s on `tests/very_tough.in` | `src/prover/search.h:580-584` | confirmed |
| 6 | low | Option errors exit with status 0 after 150 lines of help | `src/getopt/options.cc:363-367`, `src/main.cc:315-321` | confirmed |
| 7 | low | `--lasso-only` ignores `--time-limit` and the first Ctrl-C | `src/main.cc:193-211, 244-247` | confirmed |
| 8 | low | "no model up to length k" counts a length whose solver call was interrupted | `src/loop_search/lassosearch.h:346-347` | by reading |
| 9 | low | Help texts and comments that no longer match the code | the three `.ggo` files, `CMakeLists.txt:207-209`, `src/interrupthandler.h:44` | by reading |
| 10 | low | `--induction-budget` is exceeded up to twofold, and the rule's result depends on the clock | `src/temporal_resolution/inductionrule.h:1112, 1300, 1306` | by reading |
| 11 | low | Each induction rule object keeps a copy of the clause set for the whole run | `src/prover/search.h:140-145`, `inductionrule.h:203` | by reading |
| 12 | low | Frame search: one new solver variable per induction query, never reclaimed | `src/loop_search/framesearch.h:762` | by reading |
| 13 | low | `--frames-budget` below 10 is raised to 10 after the first run-out | `src/prover/search.h:445` | by reading |
| 14 | low | CMake accepts any `cadical.hpp`; the code needs the API of CaDiCaL 3 | `CMakeLists.txt:210-221` | by reading |
| 15 | low | A failed debug assertion exits with status 0, and the lasso thread can hide it | `src/main.cc:315-321`, `src/misc/assert.h` | by reading |
| 16 | low | An exception in the lasso thread, or a failed thread start, ends the program | `src/loop_search/lassosearch.h:163-167`, `src/main.cc:214-219` | partly confirmed (finding 2) |
| 17 | nit | `genoptions.ggo_profile` became executable (mode 100755) | the diff | confirmed |

### 1. The regression snapshot is stale

- **Trigger:** the comparison that `tests/compare.sh` makes, on the tree as
  it is. I ran it through `snapcmp.py` with 5 s per test, not through
  `compare.sh` itself.
- **Outcome:** 33 of the 47 tests that finish in 5 s differ from
  `tests/snapshot.jsonl` in the counts of resolvents and subsumptions. All
  answers agree. The binary built from commit 9510216 matches the snapshot on
  all 44 old tests.
- **Cause:** the given-clause shortcut in `Active::resolve`
  (`clauseset.cc:229-278`) makes fewer resolvents. Only the three new
  `regression_waiting_name` lines were generated with it.
- **Checked on the way:** the shortcut leaves the final clause set unchanged.
  With `-r`, the working tree and 9510216 print the same clauses in the same
  order on all 44 old tests.
- **Reproduce:**
  `python3 snapcmp.py bin/trp++` (script in section 6), or `tests/compare.sh`.
- **Fix:** regenerate the snapshot with `--no-lasso` once the defaults are
  decided. To stop this recurring, let `compare.sh` fail on answers and only
  report count differences.

### 2. The lasso thread can abort a run the prover would finish

- **Trigger:** an unsatisfiable problem that takes the prover a minute or
  more, with a memory limit, lasso on (the default in a CaDiCaL build).
- **Outcome:** `terminate called after throwing an instance of
  'std::bad_alloc'`, SIGABRT, no answer.
- **Measured on a Linux machine** with
  `schuppan/O2formula/O2formula200.snf`, options
  `-s RR --induction-aug=pending --relevant-loops=candidates --time-limit 500`:

  | `ulimit -v` | lasso | result | peak RSS |
  |---|---|---|---|
  | 700000 | off (`--no-lasso`) | Unsatisfiable, 95 s | 16 MB |
  | 700000 | on | Unsatisfiable, 87 s | 437 MB |
  | 300000 | off | Unsatisfiable, 115 s | 16 MB |
  | 300000 | on | **abort after 44 s, exit 134** | 281 MB |

- **Why:** `maxLiterals` (20 million, `lassosearch.h:148`) counts the
  literals of the encoding (`literalsPerState`), not the solver's memory.
  `--lasso-only` on `O2formula100.snf`, a 21 KB file, reached 697 MB after
  400 s and was still growing at about 2 MB/s; `O2formula1000.snf` reached
  1.17 GB in 400 s. Neither had reached the cap. The limit is on the
  whole process, so the allocation that fails may be in either thread; the
  lasso thread has no `try`/`catch` (`lassosearch.h:163-167`) and `main`
  does not catch `std::bad_alloc`.
- **Also:** the process uses two cores. A CPU-time limit (`RLIMIT_CPU`, as in
  the hard-set runs) is used up twice as fast.
- **Fix, in order of effect:**
  1. Stop the lasso search on the solver's real memory: poll the process's
     resident size (or CaDiCaL's own statistics) between lengths and in the
     terminator, with a limit that is a fraction of `RLIMIT_AS` when one is
     set.
  2. Catch `std::bad_alloc` in the thread and end the search quietly. This
     does not help when the prover's thread is the one that fails, so it
     does not replace 1.
  3. Give the search a time or conflict budget per length, so a long run
     does not pile up learned clauses.

### 3. A lasso answer drops `-r`, the statistics and the profile

- **Trigger:** a satisfiable input that the lasso thread answers first, with
  `-r` or `--profile`.
- **Outcome:** `trp++ --profile -r tests/anatoli.in` prints 4 lines;
  with `--no-lasso` it prints 102. The clause set asked for with `-r` (the
  saturation, which is the satisfiability proof) is not printed, nor are
  the statistics or any `Profile:` line except `lasso-length`. In six runs
  the lasso thread won every time.
- **Why:** the thread prints its own short report and calls `std::_Exit(0)`
  (`main.cc:227-240`).
- **Fix:** with `-r` (and probably `--profile`), do not start the lasso
  thread, or let it only record the model and leave the answer to the
  prover. At the least, document it in the help of `-r`. Benchmark drivers
  that read `Profile:` lines must pass `--no-lasso`; `selbench.py` does.

### 4. Option handling is written for "off by default"

By reading; nothing is wrong today. Each point becomes a defect on the day
the default changes.

- **`--relevant-loops`** (`options.cc:237-270`): the test "needs
  `--loop-conclusion=single` or `both`" is inside
  `if(args_info.relevant_loops_given)`. With `candidates` as the default,
  `--loop-conclusion=pair` or `dfk` alone would run the filter unchecked.
  With `dfk` the eventuality literal is `not w_l`, so
  `waitingLiteralOf` (`loopsearch.h:440`) would invent a fresh proposition
  `w_not_w_l` that occurs in no clause, and step 1 of the argument in
  `loopsearch.h` no longer holds. Fix: test the effective value, and for
  `pair` and `dfk` fall back to `off` when the user did not ask for the
  option, refuse when they did.
- **`--induction-aug`** (`options.cc:163-190`): there is no value to turn it
  off (`--induction-aug=off` is "Illegal value", confirmed). Lines 185-190
  call `reportFailure` whenever the option is set in a build without
  CaDiCaL, so with `pending` as the default such a build would refuse every
  input. Fix: add `off`; in a build without CaDiCaL make the default off and
  refuse only an explicit request.
- **`tests/compare.sh`** pins only `--no-lasso`. Pin all three options, so a
  default change does not turn the snapshot red again.
- **Silently ignored today:** `--frames-budget` and `--frames-max-k` without
  `--loop-search=frames`; `--induction-budget` without an induction option;
  every prover option together with `--lasso-only` (`--no-lasso`,
  `--time-limit`, `-r`, `--profile`); `--induction-aug pending` with a
  space is read as a second input file and gives the usage text with no
  message.

### 5. `-s RR` on `tests/very_tough.in`

- `--no-lasso`: 0.05 s. `--no-lasso -s RR`: 3.49 s.
- `--no-lasso --induction-aug=pending --relevant-loops=candidates`: 0.02 s;
  the same with `-s RR`: 1.30 s.
- The brief already notes this. It is the only suite problem affected, but
  it is a 65-fold loss from an option meant to become the default. I did not
  look for the cause.

### 6. Option errors exit with status 0

- **Trigger:** any refused option, for example a build without CaDiCaL and
  `--induction-aug=pending`, or
  `--relevant-loops=candidates --loop-conclusion=pair`.
- **Outcome:** 155 lines on standard output: the whole help first, the
  message last, exit status 0. A driver that reads the first line gets
  `Usage: trp++ [OPTION]... [FILE]...`.
- **Why:** `reportFailure` prints the help and throws
  (`options.cc:363-367`); `main` catches `Exceptions::Exception`, prints and
  falls through to `return 0` (`main.cc:315-321`). The mechanism is old, but
  every new "needs CaDiCaL" refusal relies on it.
- **Fix:** print the message alone to standard error and return 1 (or 2).

### 7. `--lasso-only` ignores the time limit and the first interrupt

- `trp++ --lasso-only 100000000 --time-limit 1 tests/loop_search5.in` was
  still running after 6 s. `alarm()` is set after the `--lasso-only` block
  (`main.cc:244-247`).
- One SIGINT prints "Processing will continue" and nothing follows, because
  the main thread waits in `join` and never polls; the second SIGINT exits
  with 130.
- **Fix:** set the alarm before the block and wait with a loop that calls
  `SignalHandling::processPending()` and stops the search.

### 8. The reported lasso bound can be one too high

`lassosearch.h:346-347` sets `myBound = k` right after `solver.solve()`,
also when the call was stopped (result 0). The line "Lasso search: no model
up to length k" then names a length that was not decided. Fix: set
`myBound` only after `result == 20`.

### 9. Texts that no longer match the code

- `--induction-aug`, value `pending`: the help says "and every literal".
  The code takes only the unit consequences of the initial clauses
  (`inductionrule.h:757-798`), as `results_induction_aug.md` says.
- `--induction-budget`: "With --induction". It also governs
  `--induction-aug` and `--induction-candidates`.
- `CMakeLists.txt:207-209`: "needed for --loop-search=frames". CaDiCaL is
  also needed for the lasso search and the induction rule.
- `interrupthandler.h:44`: "With --lasso"; the option is `--no-lasso`.
- `search.h:151-152`: "halved (down to 10)"; see finding 13.

### 10. The induction budget

- `apply` sets the candidate pass's deadline to a quarter of the budget
  (`inductionrule.h:1112`), but `reduce` may run to
  `max(budget, now + budget/10)` (line 1300) and the final check to
  `max(2*budget, now + budget)` (line 1306). With the default of 10 s the
  rule can take about 20 s.
- All limits are on the clock. On a loaded machine the candidate pass can
  stop where it finishes on a quiet one, so the same input can give
  different resolvent counts. With `pending` as the default this reaches
  the snapshot. Nothing wrong is concluded: a stopped pass concludes
  nothing.
- A Ctrl-C answered with "continue" also stops every later solver call of
  the rule, because the terminator reads the pending-signal flag
  (`inductionrule.h:195`) and the rule never polls.
- **Fix:** bound the pass by solver effort (conflicts or calls), not time;
  say "about twice" in the help or tighten the two later deadlines.

### 11 to 16, briefly

- **11.** `myInduction`, `myInductionCandidates` and `myInductionAug`
  (`search.h:140-145`) live as long as the prover "for the statistics", and
  each holds `myClauses`, a copy of every clause at the time of the call.
  Keep only the `InductionStatistics`. One measurement, not separated from
  the solver's own memory during the pass: on `Rformula1000.snf` the peak
  RSS is 28 MB without `--induction-aug=pending` and 42 MB with it.
- **12.** `FrameSearch::inductive` declares a selector variable per query
  (`framesearch.h:762`) and retires it with a unit clause. Variables are
  never reused, so a long frame search grows the solver's tables without
  bound. `Solver::constrain`, as the induction engine uses, needs none.
- **13.** `std::max(myFramesBudget / 2, 10ul)` (`search.h:445`) turns
  `--frames-budget=1` into 10 after the first run-out. The fuzz
  configuration "budget 1, max k 1" therefore forces the fallback only for
  the first goal. Use `std::max(budget / 2, std::min(budget, 10ul))`.
- **14.** The code uses `declare_more_variables`,
  `declare_one_more_variable`, `constrain`, `Solver::clause` and relies on
  `val(lit)` returning `lit` or `-lit` (`inductionrule.h:900`). Both
  machines have CaDiCaL 3.1. With an older one the build fails instead of
  falling back to "not found". Add a `check_cxx_source_compiles` test. Also,
  `inductionrule.h` numbers its own variables (`fresh()` at line 460,
  `vars` at 587 and 858); that is valid only while CaDiCaL's `factor`
  option stays off, which is its default.
- **15.** `Assert` throws; `main` prints the message and returns 0. With the
  lasso thread running, the unwinding joins it, and if it finds a model
  first it prints "Satisfiable" and exits with 0. Run debug-build fuzzing
  with `--no-lasso` (the existing scripts do), and return a non-zero status
  for `AssertionFailed`.
- **16.** `std::thread` can throw `std::system_error`; `main` has no handler
  for it. Catch it and continue without the lasso search.

## 3. What was run

**Builds.** Release and debug with Apple clang and with GCC 11.5 on Rocky 9.9
(Linux): no warnings. Without CaDiCaL (`-DTRP_WITH_CADICAL=OFF`) on both:
no warnings; the SAT options are refused with a message, `--no-lasso`,
`--relevant-loops` and `-s RR` work. Debug with AddressSanitizer and
UndefinedBehaviorSanitizer, and with ThreadSanitizer (laptop).

**Fuzzing against the oracle** (`fuzz_trp.py`, `fuzz_latch.py`, a Linux machine).
Every run agreed with the oracle; no timeout, crash or failed assertion.

| Job | Binary | Generator | Trials | Configurations | Disagreements |
|---|---|---|---|---|---|
| relp | release | plain, up to 5 atoms | 2,000 | 12 | 0 |
| dbgp | debug | plain, up to 5 | 1,500 | 12 | 0 |
| relp6 | release | plain, up to 6 | 2,500 | 12 | 0 |
| dbgl | debug | latches | 1,500 | 12 | 0 |
| rell | release | latches | 2,000 | 12 | 0 |
| dbg2 | debug | plain, up to 5 | 1,500 | 8 | 0 |
| names | debug | plain, up to 6, names `w_p`, `not_p`, `w_not_p`, `w_p_1` ... | 1,500 | 8 | 0 |

- The 12 configurations: base; lasso on alone; the three planned defaults
  (`-s RR --induction-aug=pending --relevant-loops=candidates`) with and
  without the lasso thread, with `--loop-conclusion=both`, with `--FSR`,
  with `--loop-search=frames`, with frames and budget 1, with `--induction
  --induction-candidates`; `candidates` and `pending` with DFS and with
  BFS; `lhs` with `--induction-aug` and RR.
- dbg2: RR and `pending` with `dfk` and with `pair`; RR alone; frames with
  budget 2; all induction options with `both` and `--FSR`; `count` with
  BFS; `--induction-budget=0`; `--pretest`.
- names: propositions named to clash with waiting-literal names, with
  base, lasso, the three defaults, `both`, frames, `lhs` with all induction
  options, `dfk`, `pair`.

**Benchmark sample against LS4** (179 formulas of `rep_sample.txt`, 5 s,
2 GB, a Linux machine): base, the three defaults without the lasso thread, and with
it: 537 runs.

| Arm | Solved | SAT | UNSAT |
|---|---|---|---|
| base (`--no-lasso`) | 88 | 68 | 20 |
| three defaults, `--no-lasso` | 108 | 75 | 33 |
| three defaults, lasso on | 152 | 119 | 33 |

- No answer differs from LS4 (341 answers compared) or between arms. No
  crash, nothing on standard error, every exit status 0 or 3.
- The three defaults gain 21 formulas and lose one,
  `rozier/pattern/Rformula/Rformula1000.snf`, to the 5 s limit on a loaded
  machine: alone it takes 2.5 s without and 2.7 s with them.
- The lasso thread answers 116 of the 179 and gains 44; none is lost at this
  limit.

**Regression suite** (laptop, 5 s per test): answers as in the snapshot for
the default, for the three planned defaults, with and without the lasso
thread, under AddressSanitizer and ThreadSanitizer. No sanitizer report from
TRP++ code. Two reports that are not defects of this code:

- AddressSanitizer reports a container overflow inside
  `CaDiCaL::Internal::transred`. It comes from mixing the instrumented
  `std::vector` code with the uninstrumented `libcadical.a`; with
  `ASAN_OPTIONS=detect_container_overflow=0` every run is clean.
- ThreadSanitizer reports a "thread leak" when the time limit ends the
  program while the lasso thread exists. That is the intended exit.

**Hand-made inputs:** empty clause set, empty universal clause,
complementary eventualities, an eventuality literal that is a universal
unit, an eventuality with its own literal in the clause, step clauses with
an empty left-hand side. Five prover configurations each give the correct
answer; `--lasso-only 5` gives Satisfiable on the satisfiable ones and
Unknown on the others.

## 4. What I checked and found in order

**The three planned defaults.**

- `-s RR`: a round still tries every eventuality on an unchanged clause set
  before the search answers Satisfiable; the position is taken modulo the
  number of eventualities, which is never zero inside the loop.
- `--relevant-loops=candidates`:
  - the filter runs after `rollback()` and reads only the main clause set;
  - a skipped search returns before the mode is changed, and the goal is
    cleared by a destructor on every path;
  - the index walk accepts only universal clauses and step clauses with an
    empty next part, never initial clauses (`subsumptionindex.cc:324-342`);
  - the query order matters only for completeness of the test, and the
    debug build asserts it;
  - the cached loop-search clause set is rebuilt on every version change of
    the main set.
- `--induction-aug=pending`:
  - every concluded clause passes `InductionRule::check`, which I read as a
    correct and independent test of initiation and consecution;
  - a stopped solver call is never read as "unsatisfiable" (`houdini`,
    `reduce`, `check`, the engine and the bounded search all treat 0
    separately);
  - a waiting literal that occurs in no clause is skipped before any array
    is indexed with it.
- `removeRelevantDead` (only with `lhs`) removes base clauses only, since
  every derived clause was tested when it was made; the debug rollback check
  and the fuzz runs agree.

**The lasso thread.**

- The encoding is right: loop start, back edge, and eventualities at every
  position including the repeated ones. Fuzzing with the lasso on agrees
  with the oracle in every run.
- The thread works on a plain-data copy and shares nothing with the prover.
- Exactly one of the three reporters (prover, lasso, time limit) can take
  `answered()`; the losers return or sleep. I found no way to print two
  answers or none, apart from finding 2.
- Signals may be delivered to the lasso thread; the handler only sets a flag
  and writes with `write`.

**SAT-based code.** Frame search retries an interrupted call after polling;
budget and depth run-outs set `complete` to false and lead to breadth-first
search. CaDiCaL 3.1's `reset_assumptions` also resets the constraint, as the
comment at `inductionrule.h:471` assumes.

**The given-clause shortcut.** Only a shortcut: the resolvent is built by
`resolveMaximals` and tested with `clauseSubsumes` before it is used;
output-identical on the suite (finding 1).

## 5. Tests worth adding

All are small and run in well under a second unless noted.

1. **Answers under the planned defaults.** The whole snapshot list with
   `--no-lasso -s RR --induction-aug=pending --relevant-loops=candidates`,
   answers only. `very_tough.in` takes 1.3 s.
2. **Each new mechanism fires**, checked on a counter with `--profile` or
   the statistics line:
   - `tests/regression_waiting_name_2.in`: `relevant-dropped 1`,
     `relevant-stopped-searches 1`, Satisfiable;
   - a new two-clause file
     `always(or([sometime(p)])), always(or([p]))`:
     `relevant-skipped-searches 1`, Satisfiable;
   - `tests/loop_search5.in`: `pending-or-done concluded 1`, Unsatisfiable;
   - `tests/loop_search2.in`: `literals concluded 2`, Unsatisfiable;
   - `schuppan/O2formula/O2formula4.snf` as a test file: loop clauses 3
     with `--induction-aug=pending`, 32 without.
3. **Lasso.** `--lasso-only 10` on a satisfiable file gives `Satisfiable`
   and on `tests/loop_search5.in` gives `Unknown`. The default run with
   `-q` on a satisfiable file prints exactly one line, repeated 20 times.
4. **Time limit with the lasso thread.** `--time-limit 1` on
   `tests/FO/5/ring5.in`: first line `Time limit reached`, exit status 3,
   with and without `--no-lasso`. Takes 1 s each.
5. **Refusals.** `--relevant-loops=candidates --loop-conclusion=pair`,
   `--loop-search=frames --loop-conclusion=dfk`, `--induction-aug=nonsense`:
   a message and, after finding 6, a non-zero status.
6. **Build without CaDiCaL** in the build check: it compiles, the default
   run works, `--induction` is refused.
7. **Frames fallback.** `--loop-search=frames --frames-budget=1
   --frames-max-k=1` on `tests/loop_search*.in`, answers only.
8. **Memory.** After finding 2 is fixed: the O2formula200 run above under
   `ulimit -v 300000` must answer Unsatisfiable (about 2 minutes; a Linux machine
   only).

## 6. Reproducing

Scripts are in
`<work>/review/work/`
(`snapcmp.py`, `rescmp.py`, `suite.py`, `optcheck.sh`, `fuzz_names.py`,
`repbench.py`, `edge/`); the builds are in
`<work>/review/code/keep/`
(`trp-release`, `trp-debug`, `trp-asan`, `trp-tsan`, `trp-nocad`,
`trp-head`). On a Linux machine everything is in `<bench>/rw/review_code/`
(`fz/*/f.out`, `lassomem.out`, `memlim*.out`, `rep_*.csv`).

| Finding | Command |
|---|---|
| 1 | `python3 snapcmp.py <tree>/bin/trp++` |
| 2 | on a Linux machine: `ulimit -v 300000; trp++ --time-limit 500 -s RR --induction-aug=pending --relevant-loops=candidates <bench>/bench/snf/schuppan/O2formula/O2formula200.snf` (and with `--no-lasso`) |
| 2 | `/usr/bin/time -v timeout 400 trp++ --lasso-only 100000000 <bench>/bench/snf/schuppan/O2formula/O2formula100.snf` |
| 3 | `trp++ --profile -r tests/anatoli.in \| wc -l` against the same with `--no-lasso` |
| 5 | `time trp++ --no-lasso -s RR tests/very_tough.in` |
| 6 | `trp++ --relevant-loops=candidates --loop-conclusion=pair tests/loop_search5.in; echo $?` |
| 7 | `trp++ --lasso-only 100000000 --time-limit 1 tests/loop_search5.in` |

## 7. Not checked

- The completeness and soundness proofs (another reviewer). I checked that
  the code matches the comments, not that the theorems hold.
- Findings 4 and 8 to 16 were not run.
- Long runs of `--loop-search=frames`, `--induction` (IC3) and
  `--relevant-loops=lhs` on benchmarks: read, and fuzzed on small inputs
  only.
- The full benchmark set and the 600 s runs. The sample run was 5 s on a
  machine that other jobs were also using.
- ThreadSanitizer on Linux, and signal delivery to the lasso thread under
  load.
- Order files, LTL input (`src/ltl` is out of scope), `--pretest` beyond one
  fuzz configuration.
- The cause of the `-s RR` slowdown.

## 8. Two notes on the runs

- The Linux machine was not mine alone: jobs of another session
  (`<bench>/rw/trp_klive`) started there at about 22:50, and my fuzz
  jobs with the lasso thread used two cores each. The times in findings 2
  and 5 and in the sample are therefore under load; the answers and memory
  figures do not depend on it. I stopped nothing but my own processes, and
  none of mine is left running.
- One of my own comparison loops on the laptop ran for about 40 minutes on
  one core before I noticed and stopped it. It used `alarm` to end each run,
  and TRP++ catches SIGALRM: without `--time-limit` it prints the statistics
  and carries on (`interrupthandler.h:197-206`, unchanged code). Its results
  are not used in this report; `rescmp.py` replaced it.
