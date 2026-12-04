#!/usr/bin/env bash
# Experiments for the wrong results of the win64-arm build: on the latin squares
# model it reports 28 "MUSes" instead of 12, some of them satisfiable. See
# .github/workflows/debug-win-arm.yml. Temporary: remove once that is resolved.
#
# Builds findMUS several ways (with and without /Zc:__cplusplus, unoptimised,
# with clang-cl when present) and, for each, runs the test suite and findMUS on
# the latin squares model and on small satisfiable models. Keeps going when a
# step fails: what matters is the summary at the end, also written to the run's
# summary page. Full outputs go to $ROOT/debug-out.
#
# Env: ROOT, with the libminizinc SDK and Gecode fetched by fetch_minizinc.sh.
set -uo pipefail

: "${ROOT:?ROOT must be set}"
cd "$ROOT"

out_dir="$ROOT/debug-out"
models="$out_dir/models"
mkdir -p "$models"

# Native Windows programs need D:/... paths, not Git Bash's /d/....
win() { if command -v cygpath >/dev/null; then cygpath -m "$1"; else echo "$1"; fi; }
banner() { echo; echo "===================== $* ====================="; }

stdlib="$(win "$ROOT/minizinc/share/minizinc")"
summary=()
note() { summary+=("$*"); echo ">>> $*"; }

# ---------------------------------------------------------------------------
banner "Inventory"
{
  echo "--- vendor.lock"; cat vendor.lock
  echo "--- compiler"; cl 2>&1 | head -2
  echo "--- clang-cl"; command -v clang-cl && clang-cl --version
  echo "--- executables, libraries, solver configs"
  find minizinc/ vendor/ \( -iname '*.exe' -o -iname '*.dll' -o -iname '*.lib' -o -iname '*.msc' \) | sort
  echo "--- Gecode's configuration"
  find vendor/ -ipath '*gecode/support/config.hpp' -exec cat {} \;
  echo "--- Gecode's CMake package (compile definitions and options)"
  find vendor/ -iname '*.cmake' -ipath '*gecode*' \
    -exec grep -Hn 'INTERFACE_COMPILE\|INTERFACE_LINK\|Zc' {} \;
} 2>&1 | tee "$out_dir/inventory.txt"

# ---------------------------------------------------------------------------
# The three constraints the win64-arm build reported as a MUS, which have a
# solution (column 1 = 1,2,3 and column 2 = 1,1,1), each pair of them, and each
# of them alone. All are satisfiable.
ad='constraint alldifferent(X[..,1]);'
lg='constraint lex_greater(X[..,1], X[..,2]);'
ll='constraint lex_less(X[2,..], X[3,..]);'
sat_model() {
  local name="$1"; shift
  { echo 'include "globals.mzn";'
    echo 'array[1..3, 1..3] of var 1..3: X;'
    printf '%s\n' "$@"
    echo 'solve satisfy;'; } >"$models/$name.mzn"
}
sat_model sat3            "$ad" "$lg" "$ll"
sat_model sat_ad_lg       "$ad" "$lg"
sat_model sat_ad_ll       "$ad" "$ll"
sat_model sat_lg_ll       "$lg" "$ll"
sat_model sat_alldiff     "$ad"
sat_model sat_lex_greater "$lg"
sat_model sat_lex_less    "$ll"
sat_models="sat3 sat_ad_lg sat_ad_ll sat_lg_ll sat_alldiff sat_lex_greater sat_lex_less"

# sat3 as MiniZinc 2.11.1 compiles it for Gecode on Linux x64, where fzn-gecode
# solves it. Given to this platform's fzn-gecode, it tells a wrong compilation
# here from a wrong Gecode.
cat >"$models/sat3-linux.fzn" <<'EOF'
predicate fzn_all_different_int(array [int] of var int: xs);
predicate array_int_lt(array [int] of var int: x,array [int] of var int: y);
var 1..3: X_INTRODUCED_17_;
var 1..3: X_INTRODUCED_18_;
var 1..3: X_INTRODUCED_19_;
var 1..3: X_INTRODUCED_20_;
var 1..3: X_INTRODUCED_21_;
var 1..3: X_INTRODUCED_22_;
var 1..3: X_INTRODUCED_23_;
var 1..3: X_INTRODUCED_24_;
var 1..3: X_INTRODUCED_25_;
array [1..9] of var int: X_INTRODUCED_16_:: output_array([1..9]) = [X_INTRODUCED_17_,X_INTRODUCED_18_,X_INTRODUCED_19_,X_INTRODUCED_20_,X_INTRODUCED_21_,X_INTRODUCED_22_,X_INTRODUCED_23_,X_INTRODUCED_24_,X_INTRODUCED_25_];
array [1..3] of var int: X_INTRODUCED_27_ ::var_is_introduced  = [X_INTRODUCED_17_,X_INTRODUCED_20_,X_INTRODUCED_23_];
array [1..3] of var int: X_INTRODUCED_29_ ::var_is_introduced :: promise_ctx_antitone = [X_INTRODUCED_18_,X_INTRODUCED_21_,X_INTRODUCED_24_];
array [1..3] of var int: X_INTRODUCED_32_ ::var_is_introduced :: promise_ctx_antitone = [X_INTRODUCED_20_,X_INTRODUCED_21_,X_INTRODUCED_22_];
array [1..3] of var int: X_INTRODUCED_33_ ::var_is_introduced :: promise_ctx_monotone = [X_INTRODUCED_23_,X_INTRODUCED_24_,X_INTRODUCED_25_];
constraint fzn_all_different_int(X_INTRODUCED_27_);
constraint array_int_lt(X_INTRODUCED_29_,X_INTRODUCED_27_);
constraint array_int_lt(X_INTRODUCED_32_,X_INTRODUCED_33_);
solve  satisfy;
EOF
latin="$ROOT/examples/minizinc/latin_squares/latin_squares.mzn"

# What fzn-gecode printed: a solution, or wrongly none.
gecode_verdict() {
  if grep -q '=====UNSATISFIABLE=====' "$1"; then echo "WRONG: unsatisfiable"
  elif grep -q '^----------' "$1"; then echo "ok, solution found"
  else echo "unclear, see $(basename "$1")"; fi
}

# ---------------------------------------------------------------------------
# The SDK's minizinc compiles each model for its Gecode (the FlatZinc is kept
# for comparison with Linux) and fzn-gecode solves it, with no findMUS code.
banner "Gecode without findMUS"
mzn="$(find minizinc/ -iname 'minizinc.exe' | head -1)"
fzn_gecode="$(find vendor/ -iname 'fzn-gecode*.exe' | head -1)"
gecode_msc="$(find vendor/ -iname 'gecode.msc' | head -1)"
echo "minizinc: ${mzn:-none}; fzn-gecode: ${fzn_gecode:-none}; gecode.msc: ${gecode_msc:-none}"
if [ -n "$mzn" ] && [ -n "$fzn_gecode" ] && [ -n "$gecode_msc" ]; then
  msc_w="$(win "$gecode_msc")"
  for m in $sat_models; do
    log="$out_dir/gecode-$m.txt"
    { "$mzn" --stdlib-dir "$stdlib" --solver "$msc_w" -c --no-output-ozn \
        --fzn "$(win "$models/$m.fzn")" "$(win "$models/$m.mzn")" \
      && "$fzn_gecode" "$(win "$models/$m.fzn")"
      echo "(exit $?)"; } >"$log" 2>&1
    cat "$log"
    note "[Gecode alone] $m: $(gecode_verdict "$log")"
  done
  log="$out_dir/gecode-sat3-linux.txt"
  { "$fzn_gecode" "$(win "$models/sat3-linux.fzn")"; echo "(exit $?)"; } >"$log" 2>&1
  cat "$log"
  note "[Gecode alone] sat3 compiled on Linux: $(gecode_verdict "$log")"
  if [ -f "$models/sat3.fzn" ]; then
    diff <(grep -v '^%' "$models/sat3-linux.fzn" | tr -d '\r') \
         <(grep -v '^%' "$models/sat3.fzn" | tr -d '\r') >"$out_dir/sat3-fzn.diff"
    note "[Gecode alone] sat3 FlatZinc here and on Linux: $([ -s "$out_dir/sat3-fzn.diff" ] && echo "DIFFER, see sat3-fzn.diff" || echo same)"
  fi
else
  note "[Gecode alone] not run: needs minizinc, fzn-gecode and gecode.msc"
fi

# ---------------------------------------------------------------------------
# variant <name> <build type> [cmake args...]; $VFLAGS is its CXXFLAGS.
variant() {
  local name="$1" type="$2"; shift 2
  local dir="$ROOT/build-$name" log="$out_dir/$name"
  banner "[$name] configure & build (CXXFLAGS='$VFLAGS' $*)"
  if ! CXXFLAGS="$VFLAGS" cmake -S "$ROOT" -B "$dir" -G Ninja \
      -DCMAKE_BUILD_TYPE="$type" \
      -DBUILD_FINDMUS_TESTS=ON \
      -Dlibminizinc_DIR="$ROOT/minizinc/CMake/libminizinc" \
      -DGecode_ROOT="$ROOT/vendor/gecode" \
      "$@" >"$log-build.txt" 2>&1 \
    || ! cmake --build "$dir" >>"$log-build.txt" 2>&1; then
    tail -40 "$log-build.txt"
    note "[$name] build FAILED (see $name-build.txt)"
    return
  fi
  local bin="$dir/findMUS.exe"

  banner "[$name] test suite"
  (cd "$dir" && MZN_STDLIB_DIR="$stdlib" ctest --output-on-failure --timeout 300 \
     --parallel "${NUMBER_OF_PROCESSORS:-4}") >"$log-ctest.txt" 2>&1
  cat "$log-ctest.txt"
  local failed
  failed="$(sed -n '/The following tests FAILED/,$p' "$log-ctest.txt" | grep -oE '[0-9]+ - [^ ]+' | tr '\n' ' ')"
  note "[$name] tests: $(grep -E 'tests passed' "$log-ctest.txt" | tr -d '\r')${failed:+; failed: $failed}"

  banner "[$name] latin squares"
  MZN_STDLIB_DIR="$stdlib" "$bin" "$(win "$latin")" -a --output-brief --no-progress \
    >"$log-latin.txt" 2>&1
  note "[$name] latin squares: exit $?, $(grep -c '^MUS:' "$log-latin.txt") MUSes (12 expected)"
  MZN_STDLIB_DIR="$stdlib" "$bin" "$(win "$latin")" -a --no-progress --verbose-subsolve 2 \
    >"$log-latin-subsolve.txt" 2>&1
  head -30 "$log-latin-subsolve.txt"

  for m in $sat_models; do
    MZN_STDLIB_DIR="$stdlib" "$bin" "$(win "$models/$m.mzn")" -a --no-progress \
      --verbose-subsolve 2 >"$log-$m.txt" 2>&1
    local code=$? verdict
    if grep -q '^MUS:' "$log-$m.txt"; then verdict="WRONG: reports a MUS"
    elif grep -q 'The model is satisfiable' "$log-$m.txt"; then verdict="ok, satisfiable"
    else verdict="unclear, see $name-$m.txt"; fi
    note "[$name] $m: exit $code, $verdict"
  done
}

VFLAGS="/Zc:__cplusplus" variant release-zc Release        # what CI builds
VFLAGS=""                variant release    Release        # the flag's effect
# Unoptimised, but with the release runtime the SDK was built with (-MD):
# a Debug build would link the debug runtime and clash with it. Dashes, as Git
# Bash would turn "/MD" into a path.
VFLAGS="/Zc:__cplusplus" variant od-zc      Release -DCMAKE_CXX_FLAGS_RELEASE="-MD -Od"
if command -v clang-cl >/dev/null; then
  VFLAGS=""              variant clang-cl   Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl
else
  note "[clang-cl] not installed on this runner, skipped"
fi

# ---------------------------------------------------------------------------
banner "Summary"
printf '%s\n' "${summary[@]}" | tee "$out_dir/summary.txt"
if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
  { echo '## win64-arm experiments'; echo '```'; printf '%s\n' "${summary[@]}"; echo '```'; } \
    >>"$GITHUB_STEP_SUMMARY"
fi
exit 0
