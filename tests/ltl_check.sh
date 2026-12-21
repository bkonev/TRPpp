#!/usr/bin/env bash
# Runs trp++ on the LTL tests in tests/ltl and compares the answers with the
# "expect:" line of each file. Files named std_* are in the standard syntax
# (--ltl-syntax=standard), the others in the clausifier's (the default).
# Arguments are passed on to trp++; with --ltl-legacy, the files marked
# "share-only" (out of reach of the legacy translation) are skipped.
set -u
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="${BIN:-$ROOT_DIR/bin/trp++}"
fail=0
total=0
legacy=0
for a in "$@"; do [ "$a" = --ltl-legacy ] && legacy=1; done
for f in "$ROOT_DIR"/tests/ltl/*.ltl; do
  if [ "$legacy" = 1 ] && grep -q '^; share-only' "$f"; then continue; fi
  total=$((total + 1))
  expect=$(grep -m1 -o 'expect: [A-Za-z]*' "$f" | cut -d' ' -f2)
  syntax=()
  case "$(basename "$f")" in std_*) syntax=(--ltl-syntax=standard) ;; esac
  got=$("$BIN" -q ${syntax[@]+"${syntax[@]}"} "$@" "$f" 2>&1 | head -1)
  if [ "$got" != "$expect" ]; then
    echo "FAIL $(basename "$f"): expected $expect, got $got"
    fail=$((fail + 1))
  fi
done
echo "$((total - fail)) of $total LTL tests passed"
[ "$fail" -eq 0 ]
