#!/usr/bin/env bash
set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
GRAMMAR_DIR="${GRAMMAR_DIR:-$ROOT_DIR/grammar_src}"

if [ -n "${VLC_BIN:-}" ] && [ -x "$VLC_BIN" ]; then
    BIN="$VLC_BIN"
elif [ -x "$PWD/src/vlcGrammarTools" ]; then
    BIN="$PWD/src/vlcGrammarTools"
elif [ -x "$ROOT_DIR/src/vlcGrammarTools" ]; then
    BIN="$ROOT_DIR/src/vlcGrammarTools"
elif [ -x "/usr/local/bin/vlcGrammarTools" ]; then
    BIN="/usr/local/bin/vlcGrammarTools"
elif command -v vlcGrammarTools >/dev/null 2>&1; then
    BIN="$(command -v vlcGrammarTools)"
else
    echo "Error: vlcGrammarTools binary not found."
    exit 1
fi

VG="valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes --error-exitcode=42"

if [ "${VLC_NO_VALGRIND:-0}" = "1" ] || ! command -v valgrind >/dev/null 2>&1; then
    echo "valgrind disabled or not installed; skipping."
    exit 77
fi

TMP_DIR="$(mktemp -d /tmp/vlc_vg.XXXXXX)"
trap 'rm -rf "$TMP_DIR"' EXIT
cd "$TMP_DIR" || exit 1

PASS=0
FAIL=0

run_vg() {
    local desc="$1"
    shift
    echo "------------------------------------------------------------"
    echo "[TEST] $desc"
    $VG "$BIN" "$@" > /dev/null 2> "$TMP_DIR/vg_out.txt"
    local rc=$?
    if [ $rc -ne 0 ] && [ $rc -ne 1 ]; then
        echo "  --> [FAIL] Valgrind detected memory errors or leaks!"
        grep -E "ERROR SUMMARY|definitely lost|indirectly lost|Invalid read|Invalid write|uninitialised" "$TMP_DIR/vg_out.txt"
        FAIL=$((FAIL + 1))
    else
        echo "  --> [OK] Clean (exit code: $rc)"
        PASS=$((PASS + 1))
    fi
}

# 1. CLI Options & Error Handling
run_vg "Option --help" --help
run_vg "Option --version" --version
run_vg "Option --info" --info
run_vg "Non-existent input file" "$GRAMMAR_DIR/non_existent_file.grm"

# 2. Native LL(1) & LL(1) -> LALR(1) Conversion
run_vg "Native LL(1) analysis (grammar_001.grm)" -o vg_test_ll1 "$GRAMMAR_DIR/grammar_001.grm"
run_vg "Convert LL(1) -> LALR(1) (grammar_001.grm)" -c -o vg_test_to_lalr "$GRAMMAR_DIR/grammar_001.grm"

# 3. Native LALR(1) & LALR(1) -> LL(1) Conversion
run_vg "Native LALR(1) analysis (grammar_022.grm)" -o vg_test_lalr "$GRAMMAR_DIR/grammar_022.grm"
run_vg "Convert LALR(1) -> LL(1) (grammar_022.grm)" -c -o vg_test_to_ll1 "$GRAMMAR_DIR/grammar_022.grm"
run_vg "Convert LALR(1) -> LL(1) (grammar_024.grm)" -c -o vg_test_024 "$GRAMMAR_DIR/grammar_024.grm"

# 4. Syntax Errors & Unsupported Grammars
run_vg "Lexical/Syntax error handling (grammar_003.grm)" "$GRAMMAR_DIR/grammar_003.grm"
run_vg "Syntax error handling (grammar_011.grm)" "$GRAMMAR_DIR/grammar_011.grm"
run_vg "Unsupported grammar handling (grammar_023.grm)" "$GRAMMAR_DIR/grammar_023.grm"

# 5. Semantic Actions (with and without --make_c_parser)
run_vg "Semantic actions ignored without --make_c_parser (calc_actions.grm)" -o vg_test_no_c "$GRAMMAR_DIR/calc_actions.grm"
run_vg "Semantic actions C parser generation (calc_actions.grm)" --make_c_parser -o vg_test_with_c "$GRAMMAR_DIR/calc_actions.grm"

# 6. Generated LL(1) parser (actions) on long input
echo "------------------------------------------------------------"
echo "[TEST] Generated LL(1) parser (actions) — long input + valgrind"
if VLC_BIN="$BIN" GRAMMAR_DIR="$GRAMMAR_DIR" "$SCRIPT_DIR/test_long_inputs.sh" "$GRAMMAR_DIR/expr_ll1.grm" >/dev/null 2>&1; then
    echo "  --> [OK] Clean (exit code: 0)"
    PASS=$((PASS + 1))
else
    echo "  --> [FAIL] See 'tests/test_long_inputs.sh' output"
    FAIL=$((FAIL + 1))
fi

# 7. Generated LALR(1) parser (actions) on long input
echo "------------------------------------------------------------"
echo "[TEST] Generated parser (actions) — long input + valgrind"
if VLC_BIN="$BIN" GRAMMAR_DIR="$GRAMMAR_DIR" "$SCRIPT_DIR/test_long_inputs.sh" "$GRAMMAR_DIR/calc_actions.grm" >/dev/null 2>&1; then
    echo "  --> [OK] Clean (exit code: 0)"
    PASS=$((PASS + 1))
else
    echo "  --> [FAIL] See 'tests/test_long_inputs.sh' output"
    FAIL=$((FAIL + 1))
fi

echo "============================================================"
echo "VALGRIND SUMMARY: $PASS passed, $FAIL failed."
echo "============================================================"

[ $FAIL -eq 0 ]
