#!/usr/bin/env bash
# Run the findMUS that ci_build.sh installed into $ROOT/findMUS before it is
# packaged: it must start, report the version that its solver configuration
# states, and find the 12 MUSes of the bundled latin squares model. This catches
# a build that compiles but cannot run where it was built (a missing library,
# the wrong architecture).
#
# Env: ROOT (as for ci_build.sh), with the libminizinc SDK in $ROOT/minizinc.
set -euxo pipefail

: "${ROOT:?ROOT must be set}"

bin="$ROOT/findMUS/bin/findMUS"
[ -f "$bin" ] || bin="$bin.exe"
msc="$ROOT/findMUS/share/minizinc/solvers/findmus.msc"
model="$ROOT/examples/minizinc/latin_squares/latin_squares.mzn"

# The standard library's place differs between the SDKs; find it.
# (The trailing slash follows $ROOT/minizinc if it is a link.)
stdlib_mzn="$(find "$ROOT/minizinc/" -path '*/std/stdlib.mzn' | head -1)"
[ -n "$stdlib_mzn" ] || { echo "no MiniZinc standard library under $ROOT/minizinc" >&2; exit 1; }
stdlib="$(dirname "$(dirname "$stdlib_mzn")")"

# Git Bash on Windows gives /d/a/... paths, which the native binary cannot
# open: convert the ones it is given.
if command -v cygpath >/dev/null; then
  stdlib="$(cygpath -m "$stdlib")"
  model="$(cygpath -m "$model")"
fi

version="$("$bin" --version | tr -d '\r' | sed -nE 's/^findMUS version (.+)$/\1/p')"
[ -n "$version" ] || { echo "findMUS --version printed no version" >&2; exit 1; }
grep -q "\"version\": \"$version\"" "$msc" \
  || { echo "findmus.msc does not state version $version" >&2; exit 1; }

# MZN_STDLIB_DIR, not --stdlib-dir: with the option alone the sub-solver's
# library is not found (see plan item E5).
out="$(MZN_STDLIB_DIR="$stdlib" "$bin" "$model" -a --output-brief --no-progress | tr -d '\r')"
muses="$(grep -c '^MUS:' <<<"$out" || true)"
[ "$muses" -eq 12 ] || { echo "expected 12 MUSes, found $muses:" >&2; echo "$out" >&2; exit 1; }
echo "findMUS $version: smoke test passed"
