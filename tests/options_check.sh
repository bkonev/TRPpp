#!/usr/bin/env bash
# Checks of the options that the snapshot (compare.sh) does not cover.
#   options_check.sh [binary]
cd "$(dirname "${BASH_SOURCE[0]}")/.." || exit 1
BIN="${1:-bin/trp++}"
[[ -x "$BIN" ]] || { echo "ERROR: no binary at $BIN" >&2; exit 1; }
failed=0 passed=0
check() {   # name, expected, actual
    if [[ "$2" == "$3" ]]; then passed=$((passed + 1))
    else failed=$((failed + 1)); echo "FAILED $1: expected '$2', got '$3'"; fi
}
first() { "$BIN" "$@" 2>/dev/null | head -n 1; }
# the number after a name in the output, e.g. "relevant-dropped"
count() { local name=$1; shift; "$BIN" "$@" 2>/dev/null | sed -n "s/.*$name \([0-9][0-9]*\).*/\1/p" | head -n 1; }
positive() { [[ "${1:-0}" -gt 0 ]] && echo yes || echo no; }
status() { "$BIN" "$@" >/dev/null 2>&1; echo $?; }
# the output without the run times, of a run whose counts are always the
# same: one in which no other thread can answer first
plain() { "$BIN" --no-lasso --counting=off "$@" 2>&1 | grep -vi 'elapsed' | sed 's/time [0-9.]*s//g'; }

cadical=yes
"$BIN" --lasso-only=1 tests/anatoli.in >/dev/null 2>&1 || cadical=no

# refused: a short message on stderr, no answer on stdout, status 1
for bad in "--relevant-loops=candidates --loop-conclusion=pair" \
           "--loop-search=frames --loop-conclusion=dfk" \
           "--literal-loops=nonsense" "--literal-loops --loop-conclusion=pair" \
           "--early-loops=nonsense" "--early-loops --literal-loops=off" "--candidate-loops=nonsense" "--candidate-loops --loop-conclusion=pair" \
           "--shorten=nonsense" "--shorten-steps=-1" "--shorten-candidates=nonsense" "--shorten-candidates --candidate-loops=off" "--partial-lists=nonsense" "--partial-lists --candidate-loops=off" "--loop-limit=-1" "--loop-limit=nonsense" "--saturation-limit=-1" "--saturation-limit=nonsense" \
           "--induction-aug=nonsense" "--induction-candidates=nonsense" "--counting=nonsense" "--counting-max-rounds=0" "--loop-walk=nonsense" "--relevant-loops=nonsense" "--ordering=nonsense" "extra-file"; do
    check "refusal status ($bad)" 1 "$(status $bad tests/loop_search5.in)"
    check "refusal prints no answer ($bad)" "" "$(first $bad tests/loop_search5.in)"
done
check "explicit off" Unsatisfiable \
    "$(first --induction-candidates=off --induction-aug=off --relevant-loops=off tests/loop_search5.in)"
check "pair without the filter" Unsatisfiable \
    "$(first --loop-conclusion=pair tests/loop_search5.in)"

# the filter and the skipped search have an effect (--shorten would leave
# them less to do)
R="--no-lasso --counting=off --literal-loops=off --candidate-loops=off --shorten=off --profile --relevant-loops=candidates"
check "candidates dropped" yes \
    "$(positive "$(count relevant-dropped $R tests/regression_waiting_name_2.in)")"
check "search skipped" yes \
    "$(positive "$(count relevant-skipped-searches $R tests/regression_relevant_skip.in)")"

# a limited loop search is stopped and goes on later; so an easy loop for
# another eventuality can come first
R="--no-lasso --counting=off --literal-loops=off --candidate-loops=off --shorten=off --profile"
check "no loop search is stopped without a limit" 0 "$(count stopped-loop-searches $R --loop-limit=0 tests/loop_limit.in)"
check "loop searches are stopped at the limit" yes \
    "$(positive "$(count stopped-loop-searches $R --loop-limit=200 tests/loop_limit.in)")"
for limit in 0 1 7 200 1000000; do
    check "answer with --loop-limit=$limit" Unsatisfiable "$(first $R --loop-limit=$limit tests/loop_limit.in)"
    check "answer with --loop-limit=$limit, satisfiable" Satisfiable "$(first $R --loop-limit=$limit tests/regression_relevant_skip.in)"
done
all=$(count total-resolvents $R --loop-limit=0 tests/loop_limit.in)
limited=$(count total-resolvents $R --loop-limit=200 tests/loop_limit.in)
check "easy loops come before hard ones" yes "$([[ $((2 * limited)) -lt $all ]] && echo yes || echo "no ($limited, $all)")"
# a saturation after a loop is stopped and finished later
check "no saturation is stopped without a limit" 0 "$(count stopped-saturations $R --saturation-limit=0 tests/very_tough.in)"
check "saturations are stopped at the limit" yes \
    "$(positive "$(count stopped-saturations $R --saturation-limit=1 tests/very_tough.in)")"
check "they are finished before the answer Satisfiable" "Satisfiable yes" \
    "$(first $R --saturation-limit=1 tests/anatoli.in) $(positive "$(count finished-saturations $R --saturation-limit=1 tests/anatoli.in)")"
for f in loop_search4 loop_search5 frank3 very_tough loop_limit anatoli regression_wrong_sat_1 \
         regression_wrong_sat_2 regression_waiting_name_2 unique Clare_tlalphar2b; do
    f=tests/$f.in
    answer=$(first $R --saturation-limit=0 $f)
    for with in 1 "7 --loop-limit=5" "1 --loop-limit=0 --relevant-loops=off" "3 --FSR --loop-conclusion=both"; do
        check "answer with --saturation-limit=$with ($f)" "$answer" "$(first $R --saturation-limit=$with $f)"
    done
done
# What the limits cost at most (Theorem 2 of doc/hybrid_ideas/F_literal_loops.md),
# where most goals are soon done and the first one, which gives the
# refutation, takes c = 2048 resolvents. A search for x(i)a0 takes as many
# as the length of the chain i.
R="$R --saturation-limit=0"
costly=$(mktemp)
python3 - > "$costly" <<'PY'
h, c = 4, 2048
lengths = [c - 1] + [4**i for i in range(h) for _ in range(3 * 4**(h - i - 1))] + [4**h]
clauses = [f'not x0a{c - 1}']
clauses += [f'x{i}a{j}, not x{i}a{j - 1}' for i, d in enumerate(lengths) for j in range(d, 0, -1)]
clauses += [f'sometime(x{i}a0)' for i in range(len(lengths))]
print('and([' + ',\n'.join(f'always(or([{x}]))' for x in clauses) + ']).')
PY
R="$R --ordering=input"
check "the loop search without limits takes c" 2048 "$(count loop-search-resolvents $R --loop-limit=0 "$costly")"
limited=$(count loop-search-resolvents $R --loop-limit=2 "$costly")
check "the limits cost at most 28/9 c more" yes "$([[ $((9 * limited)) -le $((37 * 2048)) ]] && echo yes || echo "no ($limited)")"
# two eventualities with one goal: it is the only one, and has no limit
# after the first
echo "and([always(or([not a9])), $(for j in 9 8 7 6 5 4 3 2 1; do echo "always(or([a$j, not a$((j - 1))])),"; done)
      always(or([b, sometime(a0)])), always(or([not b, sometime(a0)]))])." > "$costly"
check "a goal with two eventualities is one goal" "Unsatisfiable 1" \
    "$(first $R --loop-limit=1 "$costly") $(count stopped-loop-searches $R --loop-limit=1 "$costly")"
rm -f "$costly"

check "time limit" "Time limit reached" "$(first --no-lasso --time-limit 1 --ordering=input tests/FO/5/ring5.in)"
check "time limit status" 3 "$(status --no-lasso --time-limit 1 --ordering=input tests/FO/5/ring5.in)"

# the ordering of the propositions, from the least to the greatest. In these
# clauses a, b, c, d occur 5, 3, 2 and 1 times; they have 3, 2, 1 and 2
# neighbours; and only a and c occur with both signs
ORDERED='and([or([a,b]),always(or([not a,next(c)])),always(or([not a,b])),always(or([a,not c])),always(or([a,b,d]))]).'
order() { "$BIN" --snf -i "$@" /dev/stdin 2>/dev/null | sed -n 's/^order(\(.*\)).*/\1/p' | head -n 1; }
check "--ordering=input" "a, b, c, d" "$(echo "$ORDERED" | order --ordering=input)"
check "--ordering=degree" "a, d, b, c" "$(echo "$ORDERED" | order --ordering=degree)"
check "--ordering=product" "a, d, c, b" "$(echo "$ORDERED" | order --ordering=product)"
check "the default ordering" "a, d, c, b" "$(echo "$ORDERED" | order)"
for how in input degree product; do
    check "order(...) in the input comes before --ordering=$how" "b, a, d, c" \
        "$(echo "order(b,a,d,c). $ORDERED" | order --ordering=$how)"
    check "a syntax error with --ordering=$how is reported once" "line 1: syntax error" \
        "$(echo 'and([or([a,,b])]).' | "$BIN" --snf --ordering=$how /dev/stdin 2>&1)"
done
orders=$(mktemp)
echo 'order(d,c,b,a).' > "$orders"
check "-o comes before --ordering" "d, c, b, a" \
    "$(echo "$ORDERED" | order --ordering=product -o "$orders")"
# whatever is wrong with an order file, it says nothing about the problem
for wrong in 'order(p). and([or([])]).' 'and([or([])]).' 'and([always(or([]))]).' \
             'and([or([p])]).' 'order(p). and([or([]), or([' 'order(p). and' 'order(p' '?'; do
    echo "$wrong" > "$orders"
    for how in "" --ordering=input; do
        check "an order file with '$wrong' $how gives no answer" " 1" \
            "$(first -o "$orders" $how tests/anatoli.in) $(status -o "$orders" $how tests/anatoli.in)"
    done
done
rm -f "$orders"
# an empty clause refutes a problem, not something else that contains one
for how in input degree product; do
    check "an empty clause with --ordering=$how" Unsatisfiable \
        "$(echo 'and([or([p]), or([]), or([q])]).' | first --ordering=$how --snf /dev/stdin)"
    check "an empty clause and a syntax error with --ordering=$how" "" \
        "$(echo 'and([or([]), or([p,,q])]).' | first --ordering=$how --snf /dev/stdin)"
done

# input from a pipe, which can be read only once
check "SNF from a pipe" Satisfiable "$(cat tests/anatoli.in | first --no-lasso -q /dev/stdin)"
check "LTL from a pipe" Unsatisfiable "$(echo 'always p & sometime ~p' | first -q /dev/stdin)"
# the time limit covers reading and translating the input: the first command
# keeps the pipe open and writes nothing
check "time limit while reading" "Time limit reached 3" \
    "$(sleep 3 | { "$BIN" -q --time-limit 1 /dev/stdin 2>/dev/null; echo $?; } | tr '\n' ' ' | sed 's/ $//')"

# ltl2snf, built next to trp++
SNF="$(dirname "$BIN")/ltl2snf"
if [[ -x "$SNF" ]]; then
    dir=$(mktemp -d)
    echo 'order & always ~order' > "$dir/keyword.ltl"
    echo 'p &' > "$dir/wrong.ltl"
    echo kept > "$dir/out"
    check "ltl2snf refuses a wrong formula" 1 \
        "$("$SNF" -r -s -i "$dir/wrong.ltl" -o "$dir/out" 2>/dev/null; echo $?)"
    check "ltl2snf keeps the output file then" kept "$(cat "$dir/out")"
    "$SNF" -r -s -i "$dir/wrong.ltl" -o "$dir/wrong.ltl" 2>/dev/null
    check "ltl2snf keeps the input file then" "p &" "$(cat "$dir/wrong.ltl")"
    "$SNF" -r -s -i "$dir/keyword.ltl" -o "$dir/out"
    check "ltl2snf renames SNF keywords" Unsatisfiable "$(first -q --snf "$dir/out")"
    check "ltl2snf --legacy does not" "or([order])," \
        "$("$SNF" -r -s --legacy -i "$dir/keyword.ltl" | sed -n 2p)"
    rm -f "$dir/keyword.ltl" "$dir/wrong.ltl" "$dir/out"
    rmdir "$dir"
fi

ALL="-s RR --relevant-loops=candidates --ordering=product --loop-limit=20000 --saturation-limit=1000"
if [[ $cadical == yes ]]; then
    ALL="$ALL --induction-candidates=on --induction-aug=pending --literal-loops=on --early-loops=on --candidate-loops=on --shorten=on --shorten-steps=200000 --shorten-candidates=on --partial-lists=on"
    check "pending-or-done concluded" yes \
        "$(positive "$(count "pending-or-done concluded" --no-lasso --counting=off --early-loops=off --induction-candidates=off --induction-aug=pending tests/loop_search5.in)")"
    check "literals concluded" yes \
        "$(positive "$(count "literals concluded" --no-lasso --counting=off --early-loops=off --induction-candidates=off --induction-aug=pending tests/loop_search2.in)")"
    check "--induction-aug without a value is all" \
        "$(plain --induction-aug=all tests/loop_search2.in)" \
        "$(plain --induction-aug tests/loop_search2.in)"
    check "--induction-candidates without a value is on" \
        "$(plain --induction-candidates=on tests/loop_search2.in)" \
        "$(plain --induction-candidates tests/loop_search2.in)"
    check "--induction-candidates=off has an effect" no \
        "$([[ "$(plain tests/loop_search2.in)" == "$(plain --induction-candidates=off tests/loop_search2.in)" ]] && echo yes || echo no)"
    R="--no-lasso --counting=off --profile"
    check "a literal loop is used" 1 "$(count literal-loops $R tests/literal_loop.in)"
    check "no loop search after a literal loop" 0 "$(count " loop-searches" $R tests/literal_loop.in)"
    check "--literal-loops=off" 0 "$(count literal-loops $R --literal-loops=off tests/literal_loop.in)"
    check "--literal-loops without a value is on" \
        "$(plain --literal-loops=on tests/literal_loop.in)" "$(plain --literal-loops tests/literal_loop.in)"
    check "no literal loops with --loop-conclusion=pair" "Unsatisfiable 0" \
        "$(first $R --loop-conclusion=pair tests/literal_loop.in) $(count literal-loops $R --loop-conclusion=pair tests/literal_loop.in)"
    for f in literal_loop waiting_loop impossible_literal loop_limit loop_search5 regression_relevant_skip; do
        check "literal loops do not change the answer ($f)" \
            "$(first $R --literal-loops=off tests/$f.in)" "$(first $R tests/$f.in)"
        check "nor does it matter when they are found ($f)" \
            "$(first $R --early-loops=off tests/$f.in)" "$(first $R tests/$f.in)"
    done
    check "clauses are made shorter" "2 1 3" \
        "$(count "Shortened clauses:" $R tests/shorten.in) $("$BIN" $R tests/shorten.in | sed -n 's/^Shortened.*(\([0-9]*\) step clauses, \([0-9]*\) literals.*/\1 \2/p')"
    check "and there are fewer resolvents" "4 8" \
        "$(count total-resolvents $R tests/shorten.in) $(count total-resolvents $R --shorten=off tests/shorten.in)"
    check "--shorten=off" "" "$(count "Shortened clauses:" $R --shorten=off tests/shorten.in)"
    check "--shorten without a value is on" \
        "$(plain --shorten=on tests/shorten.in)" "$(plain --shorten tests/shorten.in)"
    check "a shortened clause says where it comes from" yes \
        "$(positive "$("$BIN" --no-lasso --counting=off -r tests/anatoli.in | grep -c ': shortened([0-9]*)')")"
    for f in shorten frank3 very_tough impossible_literal loop_limit loop_search5 anatoli; do
        for with in "" --FSR --loop-conclusion=dfk --loop-conclusion=pair "--early-loops=off --relevant-loops=lhs"; do
            check "shorter clauses do not change the answer ($f $with)" \
                "$(first $R $with --shorten=off tests/$f.in)" "$(first $R $with tests/$f.in)"
        done
    done
    # here the first loop is made of some of the candidates of an iteration;
    # by default the search goes on and finds one of all of them
    f=tests/loop_search4.in
    check "loops made of candidates" "2 1" \
        "$(count "Loops made of candidates:" $R $f) $("$BIN" $R $f | sed -n 's/^Loops made of candidates.*(\([0-9]*\) of all.*/\1/p')"
    check "they save resolvents" "65 79 89" \
        "$(count total-resolvents $R --candidate-loops=first $f) $(count total-resolvents $R $f) $(count total-resolvents $R --candidate-loops=off $f)"
    check "--candidate-loops=off" 0 "$(count candidate-loops $R --candidate-loops=off $f)"
    check "--candidate-loops without a value is on" \
        "$(plain --candidate-loops=on $f)" "$(plain --candidate-loops $f)"
    check "no loops made of candidates with --loop-conclusion=dfk" 0 \
        "$(count candidate-loops $R --loop-conclusion=dfk $f)"
    # shorter step clauses, from the start
    check "step clauses are made shorter" yes \
        "$(positive "$("$BIN" $R --shorten-steps=1 tests/frank3.in | sed -n 's/^Shortened.*, \([0-9]*\) to step clauses.*/\1/p')")"
    check "--shorten-steps=0" "" \
        "$("$BIN" $R --shorten-steps=0 tests/very_tough.in | sed -n 's/^Shortened.*, \([0-9]*\) to step clauses.*/\1/p')"
    # shorter candidates (few of the small inputs need more than one
    # iteration)
    f=tests/unique.in
    check "candidates are made shorter" yes \
        "$(positive "$("$BIN" $R $f | sed -n 's/.*candidates made shorter \([0-9]*\) of.*/\1/p')")"
    check "--shorten-candidates=off" "" \
        "$("$BIN" $R --shorten-candidates=off $f | sed -n 's/.*candidates made shorter \([0-9]*\) of.*/\1/p')"
    check "--shorten-candidates without a value is on" \
        "$(plain $R --shorten=on --candidate-loops=on --shorten-candidates=on $f)" \
        "$(plain $R --shorten=on --candidate-loops=on --shorten-candidates $f)"
    for f in unique unique-orig Clare_tlalphar2b regression_wrong_sat_1 regression_wrong_sat_2 regression_waiting_name_2 loop_search5; do
        for with in "" --loop-conclusion=both "--relevant-loops=lhs" "--loop-limit=5"; do
            check "shorter candidates do not change the answer ($f $with)" \
                "$(first $R $with --shorten-candidates=off tests/$f.in)" "$(first $R $with --shorten-candidates tests/$f.in)"
        done
    done
    # candidates of an iteration that was stopped
    with="--literal-loops=off --loop-limit=20"
    f=tests/very_tough.in
    check "loops in partial lists" yes "$(positive "$(count partial-list-loops $R $with $f)")"
    check "--partial-lists=off" 0 "$(count partial-list-loops $R $with --partial-lists=off $f)"
    check "--partial-lists without a value is on" \
        "$(plain $R $with --partial-lists=on $f)" "$(plain $R $with --partial-lists $f)"
    check "no partial lists without --candidate-loops" 0 \
        "$(count partial-list-loops $R $with --candidate-loops=off $f)"
    check "nor without a limit" 0 "$(count partial-list-loops $R --literal-loops=off --loop-limit=0 $f)"
    for f in loop_search4 frank3 very_tough loop_limit loop_search5 anatoli unique Clare_tlalphar2b; do
        for with in "--loop-limit=1" "--loop-limit=5 --FSR" "--loop-limit=5 --literal-loops=off --loop-conclusion=both" "--loop-limit=20 --early-loops=off --relevant-loops=lhs"; do
            check "partial lists do not change the answer ($f $with)" \
                "$(first $R $with --partial-lists=off tests/$f.in)" "$(first $R $with --partial-lists tests/$f.in)"
        done
    done
    for f in loop_search4 frank3 very_tough loop_limit loop_search5 anatoli regression_relevant_skip; do
        for with in "" --FSR --loop-conclusion=both "--early-loops=off --relevant-loops=lhs" "--loop-limit=5 --literal-loops=off"; do
            check "loops made of candidates do not change the answer ($f $with)" \
                "$(first $R $with --candidate-loops=off tests/$f.in)" "$(first $R $with tests/$f.in)"
            check "nor do the first ones ($f $with)" \
                "$(first $R $with --candidate-loops=off tests/$f.in)" "$(first $R $with --candidate-loops=first tests/$f.in)"
            check "nor do shorter step clauses ($f $with)" \
                "$(first $R $with --shorten-steps=0 tests/$f.in)" "$(first $R $with --shorten-steps=1 tests/$f.in)"
        done
    done
    R="$R --induction-candidates=off --induction-aug=off"
    check "a loop in the waiting states only" "1 0" \
        "$(count literal-loops $R --early-loops=off tests/waiting_loop.in) $(count " loop-searches" $R --early-loops=off tests/waiting_loop.in)"
    check "early loops come before the rounds" "1 0" \
        "$(count literal-loops $R tests/waiting_loop.in) $(count " rounds" $R tests/waiting_loop.in)"
    check "early loops off" 1 "$(count " rounds" $R --early-loops=off tests/waiting_loop.in)"
    check "literals false in every state" 2 "$(count "false in every state:" $R tests/impossible_literal.in)"
    check "only looked for early" "" "$(count "false in every state:" $R --early-loops=off tests/impossible_literal.in)"
    # 300 goals that no state with a successor has, all needed: the effort
    # allowed is used up before the early search has come to all of them
    many=$(mktemp)
    { echo "and([or([a0$(printf ', a%d' {1..299})])"
      for i in {0..299}; do echo ", always(or([not a$i, sometime(g$i)])), always(or([not g$i, next(q)])), always(or([not g$i, next(not q)]))"; done
      echo "])."; } > "$many"
    check "no limit for goals that are false in every state" "Unsatisfiable 300 0" \
        "$(first $R "$many") $(count literal-loops $R "$many") $(count " rounds" $R "$many")"
    rm -f "$many"
    check "--early-loops without a value is on" \
        "$(plain --early-loops=on tests/loop_limit.in)" "$(plain --early-loops tests/loop_limit.in)"
    check "no early loops without literal loops" 0 "$(count literal-loops $R --literal-loops=off tests/waiting_loop.in)"
    for when in early late both; do
        check "--counting=$when proves" yes \
            "$(positive "$(count "rounds proved" --no-lasso --early-loops=off --counting=$when tests/loop_search5.in)")"
        check "--counting=$when, satisfiable" Satisfiable \
            "$(first --no-lasso --counting=$when tests/anatoli.in)"
    done
    # the loop walk, on its own: it always has an answer
    W="--no-lasso --counting=early --loop-walk=only"
    walk() { "$BIN" $W "$1" | sed -nE 's/^Loop walk: (model|loops) [1o].*/\1/p; s/^Loop walk: (loops) [2-9].*/\1/p'; }
    for f in loop_search5 frank3 very_tough loop_limit counting_invariant regression_wrong_sat_1 regression_wrong_sat_2; do
        check "the loop walk refutes $f" "Unsatisfiable loops" "$(first $W tests/$f.in) $(walk tests/$f.in)"
    done
    for f in anatoli loop_search4 Clare_tlalphar2b frank262 strange; do
        check "the loop walk finds a model of $f" "Satisfiable model" "$(first $W tests/$f.in) $(walk tests/$f.in)"
    done
    check "no loop walk with --loop-walk=off" 0 \
        "$("$BIN" --no-lasso --counting=early --loop-walk=off tests/loop_search5.in | grep -c '^Loop walk')"
    check "no loop walk with --counting-certificate" 0 \
        "$("$BIN" --no-lasso --counting=early --counting-certificate=/dev/null tests/loop_search5.in 2>/dev/null | grep -c '^Loop walk')"
    check "no loop walk with --counting=late" 0 \
        "$("$BIN" --no-lasso --counting=late tests/loop_search5.in | grep -c '^Loop walk')"
    check "a model of the loop walk does not cut off -r" yes \
        "$("$BIN" -r $W tests/anatoli.in | grep -q '^At the end' && echo yes || echo no)"
    # in a thread: with the old search options, the prover itself does not
    # finish on counting_thread.in (O2formula10 of the ATVA 2011 set)
    THREAD="--no-lasso -s DFS --induction-candidates=off --induction-aug=off --relevant-loops=off --ordering=input --loop-limit=0 --saturation-limit=0 --literal-loops=off --candidate-loops=off --shorten=off --counting=thread"
    check "--counting=thread answers" Unsatisfiable \
        "$(first $THREAD --time-limit 60 tests/counting_thread.in)"
    check "--counting without a value is the thread" yes \
        "$("$BIN" ${THREAD%=thread} --time-limit 60 tests/counting_thread.in 2>/dev/null | grep -q '^Counting (thread).*rounds proved [1-9]' && echo yes || echo no)"
    check "the thread is the default" yes \
        "$("$BIN" ${THREAD%--counting=thread} --time-limit 60 tests/counting_thread.in 2>/dev/null | grep -q '^Counting (thread).*rounds proved [1-9]' && echo yes || echo no)"
    check "--counting=off" no \
        "$("$BIN" --no-lasso --counting=off tests/loop_search5.in 2>/dev/null | grep -q '^Counting' && echo yes || echo no)"
    check "--counting=thread, time limit" 3 \
        "$(status $THREAD --counting-max-rounds=1 --time-limit 1 tests/FO/5/ring5.in)"
    check "--counting=thread is off with -r" 0 "$("$BIN" -r --counting=thread tests/loop_search5.in | grep -c '^Counting')"
    for i in 1 2 3 4 5 6 7 8 9 10; do
        # (and no warning: a thread that is told to stop is not a failed check)
        check "one answer with the counting thread" Unsatisfiable "$("$BIN" -q --counting tests/loop_search5.in 2>&1)"
        check "one answer with the counting thread" Unsatisfiable "$("$BIN" -q --counting tests/counting_thread.in 2>&1)"
        check "one answer with the counting thread" Satisfiable "$("$BIN" -q --counting tests/anatoli.in 2>&1)"
    done
    # the certificate, checked by a program of its own, with the input. (On
    # counting_invariant.in, --induction-candidates concludes a clause that
    # counting needs: it must not become a premise)
    if command -v cadical >/dev/null; then
        cert=$(mktemp)
        for run in "--no-lasso --counting=early tests/loop_search5.in" "$THREAD tests/counting_thread.in" \
                   "--no-lasso --counting=early tests/counting_invariant.in"; do
            "$BIN" --counting-certificate="$cert" $run >/dev/null 2>&1
            python3 tools/check_counting.py --layers --input "${run##* }" "$cert" >/dev/null 2>&1
            check "certificate ($run)" 0 $?
            python3 tools/check_counting.py --input tests/anatoli.in "$cert" >/dev/null 2>&1
            check "certificate of another input ($run)" 1 $?
            : > "$cert"
        done
        # the last layer of this certificate has a state, but without a successor
        python3 tools/check_counting.py --layers --input tests/counting_last_layer.in \
            tests/counting_last_layer.cert >/dev/null 2>&1
        check "certificate with a state in the last layer" 0 $?
        # the names of the counter are new, whatever the input uses
        renamed=$(mktemp)
        for name in cnt_w0 cnt_e0 cnt_d0 cnt_q cnt_c1 cnt__c1 cnt_other; do
            sed "s/lp/$name/g" tests/counting_invariant.in > "$renamed"
            "$BIN" --no-lasso --counting=early --counting-certificate="$cert" "$renamed" >/dev/null 2>&1
            python3 tools/check_counting.py --layers --input "$renamed" "$cert" >/dev/null 2>&1
            check "certificate for an input with $name" 0 $?
        done
        rm -f "$cert" "$renamed"
    fi
    # the file for the certificate: never one of the others, and a failure
    # does not go unnoticed
    dir=$(mktemp -d)
    cp tests/counting_invariant.in "$dir/in"
    ln -s in "$dir/soft"; ln "$dir/in" "$dir/hard"; mkdir "$dir/folder"
    echo 'order(p).' > "$dir/order"; echo old > "$dir/old"
    E="-q --no-lasso --counting=early"
    for file in in ./in soft hard folder no/such/file; do
        check "the certificate in $file is refused" " 1" \
            "$(first $E --counting-certificate="$dir/$file" "$dir/in") $(status $E --counting-certificate="$dir/$file" "$dir/in")"
    done
    check "the certificate in the order file is refused" 1 \
        "$(status $E --counting-certificate="$dir/order" -o "$dir/order" "$dir/in")"
    check "a refusal changes nothing" "old same" \
        "$(status $E --proof="$dir/old" --counting-certificate="$dir/in" "$dir/in" >/dev/null; cat "$dir/old") $(cmp -s "$dir/in" tests/counting_invariant.in && echo same)"
    status --no-lasso --counting=off --counting-certificate="$dir/old" "$dir/in" >/dev/null
    check "an old certificate does not survive a run without one" no "$([[ -e "$dir/old" ]] && echo yes || echo no)"
    if [[ -w /dev/full ]]; then
        for when in early thread; do
            check "a certificate that is lost, --counting=$when" "Unsatisfiable 4" \
                "$(first -q ${THREAD%=thread}=$when --counting-certificate=/dev/full tests/counting_thread.in) $(status ${THREAD%=thread}=$when --counting-certificate=/dev/full tests/counting_thread.in)"
        done
    fi
    rm -rf "$dir"
    check "lasso finds a model" Satisfiable "$(first --lasso-only 10 tests/anatoli.in)"
    check "lasso without a model" Unknown "$(first --lasso-only 10 tests/loop_search5.in)"
    check "lasso-only keeps the time limit" 3 \
        "$(status --lasso-only 100000000 --time-limit 1 tests/loop_search5.in)"
    check "time limit with the lasso" 3 "$(status --time-limit 1 --ordering=input tests/FO/5/ring5.in)"
    # -r: the clause set is printed whatever the lasso search would find
    check "-r prints the clause set" \
        "$("$BIN" --no-lasso -r tests/anatoli.in | grep -vi '^Elapsed' | sed 's/time [0-9.]*s//g')" \
        "$("$BIN" -r tests/anatoli.in | grep -vi '^Elapsed' | sed 's/time [0-9.]*s//g')"
    for i in 1 2 3 4 5 6 7 8 9 10; do
        check "one answer with the lasso" Satisfiable "$("$BIN" -q tests/anatoli.in)"
    done
else
    check "no counting without CaDiCaL" 0 "$("$BIN" tests/loop_search5.in | grep -c '^Counting')"
    check "counting refused without CaDiCaL" 1 "$(status --counting tests/loop_search5.in)"
    check "literal loops refused without CaDiCaL" 1 "$(status --literal-loops tests/loop_search5.in)"
    check "early loops refused without CaDiCaL" 1 "$(status --early-loops tests/loop_search5.in)"
    check "loops made of candidates refused without CaDiCaL" 1 "$(status --candidate-loops tests/loop_search5.in)"
    check "--candidate-loops=off without CaDiCaL" Satisfiable "$(first --candidate-loops=off tests/loop_search4.in)"
    check "--shorten refused without CaDiCaL" 1 "$(status --shorten tests/loop_search5.in)"
    check "--shorten-candidates refused without CaDiCaL" 1 "$(status --shorten-candidates tests/loop_search5.in)"
    check "--partial-lists refused without CaDiCaL" 1 "$(status --partial-lists tests/loop_search5.in)"
    check "--shorten=off without CaDiCaL" Unsatisfiable "$(first --shorten=off tests/shorten.in)"
    check "no literal loops without CaDiCaL" "Unsatisfiable 0" \
        "$(first --literal-loops=off tests/literal_loop.in) $(count literal-loops --profile tests/literal_loop.in)"
    check "candidates refused without CaDiCaL" 1 "$(status --induction-candidates tests/loop_search5.in)"
    check "induction refused without CaDiCaL" 1 "$(status --induction-aug=pending tests/loop_search5.in)"
fi

# the defaults are these options: the same run, with the same counts
for test in tests/regression_waiting_name_2.in tests/loop_search2.in tests/very_tough.in; do
    check "the defaults are $ALL ($test)" "$(plain $ALL $test)" "$(plain $test)"
done
OLD="-s DFS --induction-candidates=off --induction-aug=off --relevant-loops=off --ordering=input --loop-limit=0 --saturation-limit=0 --literal-loops=off --candidate-loops=off --shorten=off"
check "the defaults are not $OLD" no \
    "$([[ "$(plain $OLD tests/very_tough.in)" == "$(plain tests/very_tough.in)" ]] && echo yes || echo no)"
for other in "--loop-conclusion=pair" "--loop-conclusion=dfk" "--loop-conclusion=both" \
             "-s BFS" "-s DFS" "--FSR" "-p"; do
    check "defaults with $other, unsatisfiable" Unsatisfiable \
        "$(first --no-lasso --counting=off $other tests/loop_search5.in)"
    check "defaults with $other, satisfiable" Satisfiable \
        "$(first --no-lasso --counting=off $other tests/anatoli.in)"
done

# the answers of the snapshot with all search options (not the slow tests)
while IFS=$'\t' read -r test want; do
    check "$ALL $test" "$want" "$(first --no-lasso --counting=off --time-limit 120 $ALL "$test")"
done < <(python3 - <<'PY'
import json
for line in open('tests/snapshot.jsonl'):
    r = json.loads(line)
    a = (r['stdout'].splitlines() or [''])[0].strip()
    if a in ('Satisfiable', 'Unsatisfiable') and 'ring5' not in r['test']:
        print(r['test'], a, sep='\t')
PY
)
echo "passed $passed failed $failed (CaDiCaL: $cadical)"
[[ $failed -eq 0 ]]
