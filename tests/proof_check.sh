#!/usr/bin/env bash
# Asks for a proof or a model of every answer on the small tests, for several
# option sets, and has it checked by trp_check, which shares no code with
# trp++ (doc/proof_format.md).
#   proof_check.sh [trp++ [trp_check]]
# LIMIT: seconds per problem (default 3); an answer that needs longer is not
# counted. JOBS: option sets run at the same time (default 4).
cd "$(dirname "${BASH_SOURCE[0]}")/.." || exit 1
BIN="${1:-bin/trp++}" CHECK="${2:-$(dirname "${1:-bin/trp++}")/trp_check}"
SNF="$(dirname "$BIN")/ltl2snf"
for p in "$BIN" "$CHECK"; do [[ -x "$p" ]] || { echo "ERROR: no program at $p" >&2; exit 1; }; done
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cadical=yes
"$BIN" --lasso-only=1 tests/anatoli.in >/dev/null 2>&1 || cadical=no

# one PROBLEM NAME OPTIONS...: prints ok, late or a line starting with FAILED
one() {
    local problem=$1 name=$2; shift 2
    local answer status checked snf=$problem
    answer=$("$BIN" -q --time-limit="${LIMIT:-3}" --proof="$name.prf" "$@" "$problem" 2>"$name.err")
    status=$?
    answer=${answer%%$'\n'*}
    if [[ $status == 3 && $answer == "Time limit"* ]]; then echo late; return; fi
    grep -q "out of time" "$name.err" && { echo late; return; }
    if [[ $problem == *.ltl ]]; then
        [[ $status == 1 && -z $answer ]] && { echo late; return; }   # a test of an error
        snf=$name.snf
        "$SNF" -r -s "${@/#--ltl-syntax/--syntax}" -i "$problem" -o "$snf" || { echo "FAILED ltl2snf $problem"; return; }
    fi
    # without CaDiCaL there is no model after saturation, and trp++ says so
    if [[ $cadical == no && $answer == Satisfiable ]]; then
        [[ $status == 4 && -s $name.err && ! -e $name.prf ]] && echo ok || echo "FAILED to complain: $problem $*"
        return
    fi
    checked=$("$CHECK" "$snf" "$name.prf" 2>&1 | head -n 1)
    if [[ $status == 0 && $checked == "VERIFIED $answer" ]]; then echo ok
    else echo "FAILED $problem $*: $answer, status $status, $checked $(head -n 1 "$name.err")"; fi
}

suite() {   # number, options...
    local n=$1 f; shift
    mkdir "$dir/$n"
    for f in tests/*.in; do one "$f" "$dir/$n/p" "$@"; rm -f "$dir/$n/p".*; done > "$dir/$n.out"
}
ltl() {
    local f; mkdir "$dir/ltl"
    for f in tests/ltl/*.ltl; do
        case "$(basename "$f")" in
            spot_*) one "$f" "$dir/ltl/p" --ltl-syntax=spot ;;
            nusmv_*) one "$f" "$dir/ltl/p" --ltl-syntax=nusmv ;;
            *) one "$f" "$dir/ltl/p" ;;
        esac
        rm -f "$dir/ltl/p".*
    done > "$dir/ltl.out"
}

R="--no-lasso --counting=off"
sets=("" "$R" "--loop-conclusion=dfk $R" "$R --FSR"
      "$R --loop-conclusion=pair --relevant-loops=off" "$R --loop-conclusion=both"
      "$R --relevant-loops=lhs" "$R --ordering=degree"
      "$R --loop-limit=1" "$R --saturation-limit=1" "$R --saturation-limit=2 --loop-limit=5 --relevant-loops=off" "$R --loop-limit=5 --literal-loops=off --relevant-loops=lhs"
      "$R --select-by=DFS --induction-candidates=off --induction-aug=off --ordering=input")
if [[ $cadical == yes ]]; then
    sets+=("$R --induction" "$R --loop-search=frames" "$R --early-loops=off"
           "$R --shorten=off" "$R --early-loops=off --literal-loops=off --induction-candidates=off --induction-aug=off"
           "$R --candidate-loops=off" "$R --shorten-steps=1"
           "$R --loop-limit=5 --literal-loops=off --early-loops=off" "$R --loop-limit=20 --relevant-loops=lhs --saturation-limit=2"
           "$R --candidate-loops=first --early-loops=off --literal-loops=off --shorten-steps=1"
           "--no-lasso --counting=early --induction-candidates=off --induction-aug=off"
           "--no-lasso --counting=early --loop-walk=only" "--no-lasso --counting=early --loop-walk=off"
           "--no-lasso --counting=late --induction-candidates=off"
          "--no-lasso --counting=late --loop-search=frames --induction --loop-conclusion=single -p")
fi
ltl &
n=0
for s in "${sets[@]}"; do
    n=$((n + 1))
    # shellcheck disable=SC2086
    suite $n $s &
    (( (n + 1) % ${JOBS:-4} == 0 )) && wait
done
wait
cat "$dir"/*.out | grep FAILED

# the options and errors of --proof itself
failed=0
expect() { if [[ "$2" != "$3" ]]; then failed=$((failed + 1)); echo "FAILED $1: expected '$2', got '$3'"; fi; }
status() { "$@" >/dev/null 2>&1; echo $?; }
expect "a file that cannot be written: refused at once" 1 \
    "$(status "$BIN" --proof="$dir/no/such/dir" tests/loop_search5.in)"
echo old > "$dir/old"
"$BIN" -q --time-limit=1 $R --ordering=input --proof="$dir/old" tests/FO/5/ring5.in >/dev/null
expect "an old proof does not survive a run without an answer" no "$([[ -e $dir/old ]] && echo yes || echo no)"
# files that --proof must not touch: refused, and still there
refused() {     # name, file for the proof, file that must stay, options...
    local name=$1 file=$2 kept=$3 before message; shift 3
    before=$(cksum < "$kept")
    message=$("$BIN" -q --proof="$file" "$@" 2>&1); local status=$?
    expect "$name is refused" "1 --proof:" "$status ${message%% *}"
    expect "$name is not changed" "$before" "$(cksum < "$kept" 2>&1)"
}
cp tests/anatoli.in "$dir/mine.in"
ln -s mine.in "$dir/soft"; ln "$dir/mine.in" "$dir/hard"
echo 'order(x).' > "$dir/order"
refused "the input file" "$dir/mine.in" "$dir/mine.in" "$dir/mine.in"
refused "the input file by another path" "$dir/./mine.in" "$dir/mine.in" "$dir/mine.in"
refused "a symbolic link to the input" "$dir/soft" "$dir/mine.in" "$dir/mine.in"
refused "a hard link to the input" "$dir/hard" "$dir/mine.in" "$dir/mine.in"
refused "the order file" "$dir/order" "$dir/order" -o "$dir/order" "$dir/mine.in"
if [[ $cadical == yes ]]; then
    # as in options_check.sh: the proof needs 300 loops of all waiting states
    { echo "and([or([a0$(printf ', a%d' {1..299})])"
      for i in {0..299}; do echo ", always(or([not a$i, sometime(g$i)])), always(or([not g$i, next(q)])), always(or([not g$i, next(not q)]))"; done
      echo "])."; } > "$dir/many.in"
    expect "goals that are false in every state" ok "$(one "$dir/many.in" "$dir/many" $R)"
    refused "the certificate, not there yet," "$dir/cert" "$dir/mine.in" \
        --counting=thread --counting-certificate="$dir/./cert" "$dir/mine.in"
    # two new names that may be one file: that depends on the file system.
    # (The second pair is an e with an accent, as one character and as two)
    for pair in "Pair pair" $'caf\xc3\xa9 cafe\xcc\x81' "one two"; do
        a="$dir/names/${pair% *}" b="$dir/names/${pair#* }"
        mkdir "$dir/names"
        echo > "$a"
        [[ -e "$b" ]] && want="1 nothing" || want="0 both"
        rm "$a"
        answer=$(status "$BIN" -q --no-lasso --counting=early --proof="$a" \
            --counting-certificate="$b" tests/counting_invariant.in)
        case $(ls -A "$dir/names" | wc -l | tr -d ' ') in
            0) answer="$answer nothing";; 2) answer="$answer both";; *) answer="$answer one lost";;
        esac
        expect "a proof and a certificate with the names $pair" "$want" "$answer"
        rm -r "$dir/names"
    done
fi
mkdir "$dir/folder"
refused "a folder" "$dir/folder" "$dir/mine.in" "$dir/mine.in"
# the temporary file is a new one, and gone afterwards
echo mine > "$dir/c.part"
"$BIN" -q $R --proof="$dir/c" tests/loop_search5.in >/dev/null
expect "a file FILE.part stays" mine "$(cat "$dir/c.part" 2>&1)"
expect "no temporary file is left" "c c.part" "$(cd "$dir" && echo c c.*)"
echo 'and([ or([]) ]).' > "$dir/empty.in"
"$BIN" -q --proof="$dir/empty" "$dir/empty.in" >/dev/null
expect "an empty clause in the input" "VERIFIED Unsatisfiable" "$("$CHECK" "$dir/empty.in" "$dir/empty")"
"$BIN" -q $R --proof="$dir/a" tests/loop_search5.in >/dev/null
expect "a proof of another problem" 1 "$(status "$CHECK" tests/loop_search2.in "$dir/a")"
sed '$d' "$dir/a" > "$dir/b"
expect "a proof without its end" 1 "$(status "$CHECK" tests/loop_search5.in "$dir/b")"

ok=$(cat "$dir"/*.out | grep -c '^ok') bad=$(cat "$dir"/*.out | grep -c '^FAILED')
echo "$ok proofs and models verified, $((bad + failed)) failed, $(cat "$dir"/*.out | grep -c '^late') without an answer"
[[ $((bad + failed)) == 0 ]]
