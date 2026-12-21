#!/usr/bin/env bash
# Runs trp++ on the LTL tests in tests/ltl and compares the answers with the
# "expect:" line of each file. Files named spot_* are in Spot's syntax
# (--ltl-syntax=spot), nusmv_* in NuSMV's (--ltl-syntax=nusmv), the others
# in the clausifier's (the default). "expect: Error" means trp++ must refuse
# the input.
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
  case "$(basename "$f")" in
    spot_*) syntax=(--ltl-syntax=spot) ;;
    nusmv_*) syntax=(--ltl-syntax=nusmv) ;;
  esac
  got=$("$BIN" -q ${syntax[@]+"${syntax[@]}"} "$@" "$f" 2>&1 | head -1)
  # expect: Error means the input is refused
  if [ "$expect" = Error ] && [ "${got#LTL input: }" != "$got" ]; then got=Error; fi
  if [ "$got" != "$expect" ]; then
    echo "FAIL $(basename "$f"): expected $expect, got $got"
    fail=$((fail + 1))
  fi
done
echo "$((total - fail)) of $total LTL tests passed"
[ "$fail" -eq 0 ]
