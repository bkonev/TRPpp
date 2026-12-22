# The three options together: `-s RR --induction-aug=pending --relevant-loops=candidates`

21-22 December 2026, five Linux machines, `--no-lasso`, 2 GB, 6 runs per machine. The binary was built
before the fixes of `review_code.md`; those do not touch the search. Each formula was run with no
option, with all three, and with each one left out.

| Options | Full set (4,267), 10 s | CPU on the 3,239 all solve | Hard set (898), 60 s | CPU on the 96 all solve |
|---|---|---|---|---|
| none | 3,250 | 1,374 s | 103 | 2,897 s |
| all three | 3,380 | 953 s | 223 | 1,486 s |
| without RR | 3,324 | 1,202 s | 182 | 2,211 s |
| without induction | 3,323 | 900 s | 163 | 1,511 s |
| without relevance | 3,372 | 996 s | 220 | 1,544 s |

- No answer differs from LS4 (4,179 of the full set and 840 of the hard set have an LS4 answer) or
  between option sets. 90,000 fuzz runs (release and debug, with the lasso thread, with frames) agree
  with the oracle.
- All three against none: full set 133 gained, 3 lost; hard set 120 gained (56 lift, 51 rozier,
  12 O2formula, 1 genbuf), none lost.
- O2formula at 600 s: 31 of 38 solved, up to n = 300 (247 s); n >= 400 times out. The same without
  relevance.
- Costs: induction makes rozier/pattern about 1.7 times slower (10 s run); RR makes
  `tests/very_tough.in` much slower (0.05 s to 1.3 s with the other two options).
- Relevance adds little in solved formulas (net 8 and 3) but makes trp/N12y faster (median time ratio
  0.62).

Decision, 22 December 2026: all three are now the defaults (induction only in a build with CaDiCaL).
The old search is `--select-by=DFS --induction-aug=off --relevant-loops=off`.

The full defaults (with the lasso thread) against the old search with the lasso thread, on the 179
formulas of `rep_sample.txt`, 10 s: 153 solved against 140 (34 UNSAT against 21, 119 SAT each), 14
gained, 1 lost (rozier P0.5N3L70_2: 8.0 s before, now over 10 s), no answer differs from LS4. On the
139 both solve, wall time 8.9 s against 15.9 s.

## The other SAT-based options on top of these defaults

22 December 2026, eight Linux machines, 10 s, with the lasso thread, 3 runs per machine. "default" is the three
options above. No answer differs from LS4.

| Added to the default | Full set (4,267) | CPU on the 4,211 all solve | Gained | Lost |
|---|---|---|---|---|
| nothing | 4,214 | 248 s | | |
| `--induction-candidates` | 4,220 | 158 s | 6 lift | |
| `--induction` | 4,222 | 750 s | 6 lift, 2 rozier | |
| `--loop-search=frames` | 4,216 | 260 s | 4 lift | 2 O2formula |
| candidates and frames | 4,218 | 200 s | 6 lift, 1 rozier | 2 O2formula, 1 phltl |

Decision: `--induction-candidates` becomes a default too (in a build with CaDiCaL). It makes lift_l_13
and most of the lift_b_l family 7 to 80 times faster. `--induction` triples the CPU time for two more
formulas, and frames add nothing once the candidates are there, so both stay options.
