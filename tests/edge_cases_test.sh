#!/bin/bash
set -euo pipefail
export ASAN_OPTIONS="exitcode=99"
export UBSAN_OPTIONS="halt_on_error=1:exitcode=99"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
GRAMMAR_DIR="${GRAMMAR_DIR:-$ROOT_DIR/grammar_src}"

if [ -n "${VLC_BIN:-}" ] && [ -x "$VLC_BIN" ]; then
    :
elif [ -x "$PWD/src/vlcGrammarTools" ]; then
    VLC_BIN="$PWD/src/vlcGrammarTools"
elif [ -x "$ROOT_DIR/src/vlcGrammarTools" ]; then
    VLC_BIN="$ROOT_DIR/src/vlcGrammarTools"
elif command -v vlcGrammarTools >/dev/null 2>&1; then
    VLC_BIN="$(command -v vlcGrammarTools)"
else
    echo "ERRORE: vlcGrammarTools non trovato (compila con ./configure && make)."
    exit 1
fi

TMP_DIR="$(mktemp -d /tmp/vlc_edge_cases.XXXXXX)"
trap 'rm -rf "$TMP_DIR"' EXIT

PASS=0
FAIL=0

run_vg() {
    if [ "${VLC_NO_VALGRIND:-0}" != "1" ] && command -v valgrind >/dev/null 2>&1; then
        valgrind --leak-check=full --show-leak-kinds=all \
                 --errors-for-leak-kinds=definite,indirect,possible \
                 --error-exitcode=99 --log-file="$TMP_DIR/vg.log" "$@"
    else
        "$@"
    fi
}

pass() {
    echo "  --> [OK] $1"
    PASS=$((PASS + 1))
}

fail() {
    echo "  --> [FAIL] $1"
    if [ -f "$TMP_DIR/vg.log" ]; then
        cat "$TMP_DIR/vg.log"
    fi
    FAIL=$((FAIL + 1))
}

echo "Binario testato: $VLC_BIN"
echo "Workdir temporanea: $TMP_DIR"
cd "$TMP_DIR"

# ============================================================================
# 1. Azione semantica sull'ultima alternativa prima di ';' (LALR(1) e LL(1))
# ============================================================================
echo "[TEST 1] Azione semantica sull'ultima alternativa prima di ';' (LALR + LL)"
cat << 'EOF' > last_alt_lalr.grm
%{
#include <ctype.h>
#define YYSTYPE double
typedef struct { const char *input; size_t pos; } LexerState;
%}
expr : fact             { $$ = $1; }
     | '-' fact         { $$ = -$2; }
     | expr '+' fact    { $$ = $1 + $3; }
     ;
fact : NUM              { $$ = $1; }
     | '(' expr ')'     { $$ = $2; }
     ;
%%
int yylex(YYSTYPE *yylval_param, yyscan_t yyscanner) {
    LexerState *st = (LexerState *)yyscanner;
    while (isspace((unsigned char)st->input[st->pos])) st->pos++;
    char c = st->input[st->pos];
    if (c == '\0') return TOK_EOF;
    if (isdigit((unsigned char)c)) {
        char *ep = NULL;
        *yylval_param = strtod(st->input + st->pos, &ep);
        st->pos = (size_t)(ep - st->input);
        return TOK_NUM;
    }
    st->pos++;
    if (c == '-') return TOK_SYM_0;
    if (c == '+') return TOK_SYM_1;
    if (c == '(') return TOK_SYM_3;
    if (c == ')') return TOK_SYM_4;
    return -1;
}
void yyerror(yyscan_t yyscanner, const char *s) { (void)yyscanner; (void)s; }
int main(void) {
    LexerState st = { "-(3 + 4)", 0 };
    YYSTYPE res = 0.0;
    if (!ParseLALR1(&st, &res)) return 1;
    return (res == -7.0) ? 0 : 2;
}
EOF

if run_vg "$VLC_BIN" --make_c_parser -o last_alt_lalr last_alt_lalr.grm >/dev/null && \
   gcc -std=c11 -Wall -Wextra -pedantic -O2 output/last_alt_lalr.c -o last_alt_lalr_bin && \
   run_vg ./last_alt_lalr_bin; then
    pass "LALR(1): ultima alternativa prima di ';'"
else
    fail "LALR(1): ultima alternativa prima di ';'"
fi

cat << 'EOF' > last_alt_ll1.grm
%{
#include <ctype.h>
#define YYSTYPE double
typedef struct { const char *input; size_t pos; } LexerState;
%}
s : '-' fact { $$ = -$2; } ;
fact : NUM          { $$ = $1; }
     | '(' s ')'    { $$ = $2; }
     ;
%%
int yylex(YYSTYPE *yylval_param, yyscan_t yyscanner) {
    LexerState *st = (LexerState *)yyscanner;
    while (isspace((unsigned char)st->input[st->pos])) st->pos++;
    char c = st->input[st->pos];
    if (c == '\0') return TOK_EOF;
    if (isdigit((unsigned char)c)) {
        char *ep = NULL;
        *yylval_param = strtod(st->input + st->pos, &ep);
        st->pos = (size_t)(ep - st->input);
        return TOK_NUM;
    }
    st->pos++;
    if (c == '-') return TOK_SYM_0;
    if (c == '(') return TOK_SYM_2;
    if (c == ')') return TOK_SYM_3;
    return -1;
}
void yyerror(yyscan_t yyscanner, const char *s) { (void)yyscanner; (void)s; }
int main(void) {
    LexerState st = { "-(-5)", 0 };
    YYSTYPE res = 0.0;
    if (!ParseLL1(&st, &res)) return 1;
    return (res == 5.0) ? 0 : 2;
}
EOF

if run_vg "$VLC_BIN" --make_c_parser -o last_alt_ll1 last_alt_ll1.grm >/dev/null && \
   gcc -std=c11 -Wall -Wextra -pedantic -O2 output/last_alt_ll1.c -o last_alt_ll1_bin && \
   run_vg ./last_alt_ll1_bin; then
    pass "LL(1): ultima alternativa prima di ';'"
else
    fail "LL(1): ultima alternativa prima di ';'"
fi

# ============================================================================
# 2. ParseLL1 valStack overflow su produzioni epsilon (vtop >= cap mentre stop < cap)
# ============================================================================
echo "[TEST 2] ParseLL1: crescita valStack su produzioni epsilon (130x 'x a b')"
cat << 'EOF' > ll1_eps_overflow.grm
%{
#define YYSTYPE double
typedef struct { const char *input; size_t pos; } LexerState;
%}
s : r ;
r : 'x' a b r { $$ = $1 + $2 + $3 + $4; }
  |           { $$ = 0.0; }
  ;
a : { $$ = 1.0; } ;
b : { $$ = 2.0; } ;
%%
int yylex(YYSTYPE *yylval_param, yyscan_t yyscanner) {
    LexerState *st = (LexerState *)yyscanner;
    char c = st->input[st->pos];
    if (c == '\0') return TOK_EOF;
    st->pos++;
    if (c == 'x') { *yylval_param = 10.0; return TOK_x; }
    return -1;
}
void yyerror(yyscan_t yyscanner, const char *s) { (void)yyscanner; (void)s; }
int main(void) {
    char buf[131];
    for (int i = 0; i < 130; i++) buf[i] = 'x';
    buf[130] = '\0';
    LexerState st = { buf, 0 };
    YYSTYPE res = 0.0;
    if (!ParseLL1(&st, &res)) return 1;
    /* 130 * (10 + 1 + 2) = 1690 */
    return (res == 1690.0) ? 0 : 2;
}
EOF

if run_vg "$VLC_BIN" --make_c_parser -o ll1_eps ll1_eps_overflow.grm >/dev/null && \
   gcc -std=c11 -Wall -Wextra -pedantic -O2 output/ll1_eps.c -o ll1_eps_bin && \
   run_vg ./ll1_eps_bin; then
    pass "ParseLL1: valStack realloc su epsilon (valgrind clean, risultato esatto)"
else
    fail "ParseLL1: valStack realloc su epsilon"
fi

# ============================================================================
# 3. Conversione LALR(1) -> LL(1) (-c --make_c_parser): startSymbolId e reset azioni
# ============================================================================
echo "[TEST 3] Conversione -c su calc_actions.grm -> ParseLL1 parte da NT_expr"
if run_vg "$VLC_BIN" -c --make_c_parser -o calc_to_ll1 "$GRAMMAR_DIR/calc_actions.grm" >/dev/null; then
    START_NT=$(awk -F'= ' '/NT_expr =/{gsub(/,/,"",$2); print $2}' output/calc_to_ll1.c)
    if grep -q "LL_SYM_NT_BASE + ${START_NT};" output/calc_to_ll1.c && \
       ! grep -q "case " output/calc_to_ll1.c; then
        sed -E 's/^int main[[:space:]]*\(/int original_main(/; s/ParseLALR1/ParseLL1/g' output/calc_to_ll1.c > calc_to_ll1_lib.c
        cat << 'EOF' > test_conv.c
#include <stddef.h>
typedef struct { const char *input; size_t pos; } LexerState;
extern int ParseLL1(void *yyscanner, double *pResult);
int main(void) {
    LexerState st1 = { "5 + 8 * 2 / (4 + 4)", 0 };
    LexerState st2 = { "5 + * 2", 0 };
    double r = 0.0;
    if (!ParseLL1(&st1, &r)) return 1;
    if (ParseLL1(&st2, &r)) return 2;
    return 0;
}
EOF
        if gcc -std=c11 -Wall -Wextra -pedantic -O2 calc_to_ll1_lib.c test_conv.c -lm -o test_conv_bin && \
           run_vg ./test_conv_bin; then
            pass "Conversione -c: NT_expr iniziale, azioni resettate, ParseLL1 valida 5+8*2/(4+4)"
        else
            fail "Conversione -c: compilazione o esecuzione ParseLL1 fallita"
        fi
    else
        fail "Conversione -c: startSymbolId errato o azioni residue presenti in calc_to_ll1.c"
    fi
else
    fail "Conversione -c su calc_actions.grm"
fi

# ============================================================================
# 4. Nullable / FIRST / FOLLOW con dipendenze in ordine inverso
# ============================================================================
echo "[TEST 4] Punto fisso Nullable / FIRST / FOLLOW"
cat << 'EOF' > fixed_point.grm
%{
#define YYSTYPE double
typedef struct { const char *input; size_t pos; } LexerState;
%}
s : a b ;
a : d 'c' | b ;
d : e ;
e : 'x' ;
b : ;
%%
int yylex(YYSTYPE *yylval_param, yyscan_t yyscanner) {
    (void)yylval_param;
    LexerState *st = (LexerState *)yyscanner;
    char c = st->input[st->pos];
    if (c == '\0') return TOK_EOF;
    st->pos++;
    if (c == 'c') return TOK_c;
    if (c == 'x') return TOK_x;
    return -1;
}
void yyerror(yyscan_t yyscanner, const char *s) { (void)yyscanner; (void)s; }
int main(void) {
    LexerState ok1 = { "xc", 0 };
    LexerState ok2 = { "", 0 };
    LexerState bad = { "c", 0 };
    double r = 0.0;
    if (!ParseLL1(&ok1, &r)) return 1;
    if (!ParseLL1(&ok2, &r)) return 2;
    if (ParseLL1(&bad, &r)) return 3;
    return 0;
}
EOF

if run_vg "$VLC_BIN" --make_c_parser -o fixed_point fixed_point.grm >/dev/null && \
   gcc -std=c11 -Wall -Wextra -pedantic -O2 output/fixed_point.c -o fixed_point_bin && \
   run_vg ./fixed_point_bin; then
    pass "Punto fisso Nullable / FIRST / FOLLOW (incluso input vuoto)"
else
    fail "Punto fisso Nullable / FIRST / FOLLOW"
fi

# ============================================================================
# 5. Token invalido a EOF senza newline (regressione loop infinito)
# ============================================================================
echo "[TEST 5] Token invalido a EOF senza newline ('=')"
printf '=' > invalid_eof.grm
set +e
VG5=()
if [ "${VLC_NO_VALGRIND:-0}" != "1" ] && command -v valgrind >/dev/null 2>&1; then
    VG5=(valgrind --leak-check=full --error-exitcode=99 --log-file="$TMP_DIR/vg.log")
fi
timeout 5 ${VG5[@]+"${VG5[@]}"} "$VLC_BIN" invalid_eof.grm >/dev/null 2>&1
RC=$?
set -e
if [ "$RC" -eq 1 ]; then
    pass "Token invalido a EOF: exit=$RC, nessun loop infinito, valgrind clean"
else
    fail "Token invalido a EOF: exit=$RC (124=timeout, 99=valgrind)"
fi

# ============================================================================
# 6. Token speciali: "EOF", "*/", "a-b", "<" (collisioni enum, commenti C, HTML)
# ============================================================================
echo "[TEST 6] Token speciali ('EOF', '*/', 'a-b', '<')"
cat << 'EOF' > special_tokens.grm
%{
#define YYSTYPE int
typedef struct { const char *input; size_t pos; } LexerState;
%}
s : "EOF" "*/" "a-b" "<" ;
%%
int yylex(YYSTYPE *yylval_param, yyscan_t yyscanner) {
    (void)yylval_param;
    LexerState *st = (LexerState *)yyscanner;
    char c = st->input[st->pos];
    if (c == '\0') return TOK_EOF;
    st->pos++;
    if (c == '1') return TOK_SYM_0;
    if (c == '2') return TOK_SYM_1;
    if (c == '3') return TOK_SYM_2;
    if (c == '4') return TOK_SYM_3;
    return -1;
}
void yyerror(yyscan_t yyscanner, const char *s) { (void)yyscanner; (void)s; }
int main(void) {
    LexerState st = { "1234", 0 };
    return ParseLL1(&st, NULL) ? 0 : 1;
}
EOF

if run_vg "$VLC_BIN" --make_c_parser -o special_toks special_tokens.grm >/dev/null && \
   gcc -std=c11 -Wall -Wextra -pedantic -O2 output/special_toks.c -o special_toks_bin && \
   run_vg ./special_toks_bin && \
   grep -q "&lt;" output/special_toks.html; then
    pass "Token speciali ('EOF', '*/', 'a-b', '<'), pResult==NULL ed escaping HTML"
else
    fail "Token speciali o escaping HTML"
fi

# ============================================================================
# 7. Grammatica vuota / dangling else (conflitti) / NT irraggiungibile
# ============================================================================
echo "[TEST 7] Conflitto S/R (dangling else) e NT irraggiungibile"
cat << 'EOF' > dangling_else.grm
stmt : IF expr THEN stmt
     | IF expr THEN stmt ELSE stmt
     | OTHER
     ;
expr : ID ;
EOF

set +e
run_vg "$VLC_BIN" dangling_else.grm >/dev/null 2>&1
RC=$?
set -e
if [ "$RC" -eq 1 ]; then
    pass "Dangling else gestito senza leak (exit=$RC)"
else
    fail "Dangling else (exit=$RC)"
fi

cat << 'EOF' > unreachable_nt.grm
s : b ;
unused : 'u' ;
b : c ;
c : 'x' ;
EOF

if run_vg "$VLC_BIN" --make_c_parser -o unreach unreachable_nt.grm >/dev/null; then
    pass "Ordina() con NT irraggiungibile e ordine sparso (valgrind clean)"
else
    fail "Ordina() con NT irraggiungibile"
fi

# ============================================================================
# 8. Input vuoto, token -1 e pResult==NULL su ParseLALR1
# ============================================================================
echo "[TEST 8] Input vuoto, token -1, pResult==NULL su ParseLALR1"
run_vg "$VLC_BIN" --make_c_parser -o calc_edge "$GRAMMAR_DIR/calc_actions.grm" >/dev/null
sed -E 's/^int main[[:space:]]*\(/int original_main(/' output/calc_edge.c > calc_edge_lib.c
cat << 'EOF' > test_lalr_edge.c
#include <stddef.h>
typedef struct { const char *input; size_t pos; } LexerState;
extern int ParseLALR1(void *yyscanner, double *pResult);
int main(void) {
    LexerState empty_in = { "", 0 };
    LexerState bad_tok  = { "5 @ 2", 0 };
    LexerState ok_in    = { "5+2", 0 };
    if (ParseLALR1(&empty_in, NULL)) return 1;
    if (ParseLALR1(&bad_tok, NULL))  return 2;
    if (!ParseLALR1(&ok_in, NULL))   return 3;
    return 0;
}
EOF
if gcc -std=c11 -Wall -Wextra -pedantic -O2 calc_edge_lib.c test_lalr_edge.c -lm -o test_lalr_edge_bin && \
   run_vg ./test_lalr_edge_bin; then
    pass "ParseLALR1: input vuoto, token -1 e pResult==NULL"
else
    fail "ParseLALR1 edge cases"
fi

# ============================================================================
# 9. ThreadSanitizer + Rientranza su ParseLL1
# ============================================================================
echo "[TEST 9] ThreadSanitizer + rientranza su ParseLL1"
cat << 'EOF' > ll1_reentrant.grm
%{
#include <ctype.h>
#define YYSTYPE double
typedef struct { const char *input; size_t pos; } LexerState;
int ParseLL1(void *yyscanner, YYSTYPE *pResult);
%}
s : expr ;
expr : term exprp { $$ = $1 + $2; } ;
exprp : '+' term exprp { $$ = $2 + $3; }
      |                { $$ = 0.0; }
      ;
term : NUM { $$ = $1; }
     | '(' expr ')' { $$ = $2; }
     ;
%%
int yylex(YYSTYPE *yylval_param, yyscan_t yyscanner) {
    LexerState *st = (LexerState *)yyscanner;
    while (isspace((unsigned char)st->input[st->pos])) st->pos++;
    char c = st->input[st->pos];
    if (c == '\0') return TOK_EOF;
    if (isdigit((unsigned char)c)) {
        char *ep = NULL;
        *yylval_param = strtod(st->input + st->pos, &ep);
        st->pos = (size_t)(ep - st->input);
        return TOK_NUM;
    }
    st->pos++;
    if (c == '+') return TOK_SYM_0;
    if (c == '(') return TOK_SYM_2;
    if (c == ')') return TOK_SYM_3;
    return -1;
}
void yyerror(yyscan_t yyscanner, const char *s) { (void)yyscanner; (void)s; }
int main(void) { return 0; }
EOF

run_vg "$VLC_BIN" --make_c_parser -o ll1_ts ll1_reentrant.grm >/dev/null
sed -E 's/^int main[[:space:]]*\(/int original_main(/' output/ll1_ts.c > ll1_ts_lib.c
cat << 'EOF' > tsan_ll1_test.c
#include <stdio.h>
#include <pthread.h>

typedef struct { const char *input; size_t pos; } LexerState;
extern int ParseLL1(void *yyscanner, double *pResult);

typedef struct {
    const char *expr;
    double expected;
    int ok;
} Task;

static void *worker(void *arg) {
    Task *t = (Task *)arg;
    LexerState st = { t->expr, 0 };
    double res = 0.0;
    LexerState sub = { "1 + 2", 0 };
    double subres = 0.0;
    int ok_sub = ParseLL1(&sub, &subres) && (subres == 3.0);
    t->ok = ok_sub && ParseLL1(&st, &res) && (res == t->expected);
    return NULL;
}

int main(void) {
    Task t1 = { "(10 + 20) + 5 + 7", 42.0, 0 };
    Task t2 = { "1 + (2 + (3 + 4))", 10.0, 0 };
    pthread_t th1, th2;
    pthread_create(&th1, NULL, worker, &t1);
    pthread_create(&th2, NULL, worker, &t2);
    pthread_join(th1, NULL);
    pthread_join(th2, NULL);
    return (t1.ok && t2.ok) ? 0 : 1;
}
EOF

# ============================================================================
# 10. Regressioni critiche: epsilon-only, EOF in apici/escape, commento /** doc **/
# ============================================================================
echo "[TEST 10] Epsilon-only (s : ;), EOF in '/escape, commento /** doc **/"
printf 's : ;\n' > eps_only.grm
if run_vg "$VLC_BIN" -o eps_only eps_only.grm >/dev/null; then
    pass "s : ; nessun double-free in ReallocArrays"
else
    fail "s : ;"
fi

printf "s : '" > eof_squote.grm
set +e; run_vg "$VLC_BIN" eof_squote.grm >/dev/null 2>&1; RC1=$?; set -e
printf 's : "ab\\' > eof_escape.grm
set +e; run_vg "$VLC_BIN" eof_escape.grm >/dev/null 2>&1; RC2=$?; set -e
if [ "$RC1" -eq 1 ] && [ "$RC2" -eq 1 ]; then
    pass "EOF in apice/escape: nessuna lettura oltre buffer (exit=$RC1,$RC2)"
else
    fail "EOF in apice/escape (exit=$RC1,$RC2)"
fi

printf '/** doc **/\ns : "a" ;\n' > doc_comment.grm
if run_vg "$VLC_BIN" -o doc_cmt doc_comment.grm >/dev/null; then
    pass "Commento /** doc **/ accettato"
else
    fail "Commento /** doc **/"
fi

# ============================================================================
# 11. SerializeGrammar (>1024 char) e collisione terminale/non-terminale
# ============================================================================
echo "[TEST 11] Produzione >1024 char con -c e collisione \"x\" vs x"
python3 -c 'print("s : " + " ".join(["\"token\""]*200) + " ;\ns : \"u\" ;")' > long_prod.grm
if run_vg "$VLC_BIN" -c -o long_prod long_prod.grm >/dev/null; then
    pass "Produzione >1024 char serializzata senza overflow"
else
    fail "Produzione >1024 char"
fi

cat << 'EOF' > term_vs_nt.grm
s : "x" | x ;
x : "y" ;
EOF
if run_vg "$VLC_BIN" -o term_vs_nt term_vs_nt.grm >"$TMP_DIR/tvn.out" 2>"$TMP_DIR/tvn.err" && \
   grep -q "3 Productions:" "$TMP_DIR/tvn.out"; then
    pass "Terminale \"x\" e non-terminale x non collidono (3 produzioni)"
else
    fail "Collisione \"x\" vs x"
fi

# ============================================================================
# 12. Controesempio LL(1) non LALR(1) + escaping HTML nel report di conversione
# ============================================================================
echo "[TEST 12] LL(1) non LALR(1) e escaping HTML/CSS nel report"
cat << 'EOF' > ll1_not_lalr1.grm
s : '(' x | e ']' | f ')' ;
x : e ')' | f ']' ;
e : a ;
f : a ;
a : ;
EOF
set +e
run_vg "$VLC_BIN" -c --make_c_parser -o ll1_nl ll1_not_lalr1.grm >/dev/null 2>&1
RC=$?
set -e
if [ "$RC" -eq 1 ] && [ ! -f output/ll1_nl.c ] && \
   grep -q "<!DOCTYPE html>" output/ll1_nl.html && \
   ! grep -q "2pxsolid" output/ll1_nl.html; then
    pass "LL(1) non LALR(1): exit=$RC, nessun .c, HTML/CSS validi"
else
    fail "LL(1) non LALR(1) (exit=$RC)"
fi

cat << 'EOF' > html_conv_esc.grm
s : s '<' | 'a' ;
EOF
if run_vg "$VLC_BIN" -c -o html_conv_esc html_conv_esc.grm >/dev/null && \
   grep -q "&lt;" output/html_conv_esc.html; then
    pass "Report HTML di conversione esegue escape di '<'"
else
    fail "Escaping HTML nel report di conversione"
fi

# ============================================================================
# 13. Diagnostica errori: NT non definito, terminale a sinistra, path non scrivibile
# ============================================================================
echo "[TEST 13] NT non definito, terminale a sinistra, output non scrivibile"
printf "s : foo 'a' ;\n" > undef_nt.grm
set +e
run_vg "$VLC_BIN" undef_nt.grm >"$TMP_DIR/undef.out" 2>"$TMP_DIR/undef.err"
RC=$?
set -e
if [ "$RC" -eq 1 ] && grep -qi "never defined" "$TMP_DIR/undef.err"; then
    pass "Non-terminale non definito rilevato (exit=$RC)"
else
    fail "Non-terminale non definito (exit=$RC)"
fi

printf "'a' : 'b' ;\n" > term_lhs.grm
set +e
run_vg "$VLC_BIN" term_lhs.grm >"$TMP_DIR/tlhs.out" 2>"$TMP_DIR/tlhs.err"
RC=$?
set -e
if [ "$RC" -eq 1 ] && grep -qi "expected non-terminal" "$TMP_DIR/tlhs.err"; then
    pass "Terminale a sinistra produce messaggio esplicito (exit=$RC)"
else
    fail "Terminale a sinistra (exit=$RC)"
fi

set +e
run_vg "$VLC_BIN" -o ../../../nonexistent_dir_xyz/bad eps_only.grm >"$TMP_DIR/unw.out" 2>"$TMP_DIR/unw.err"
RC=$?
set -e
if [ "$RC" -eq 1 ] && ! grep -qi "generated" "$TMP_DIR/unw.out"; then
    pass "Output non scrivibile: exit=$RC, nessun falso 'File generated'"
else
    fail "Output non scrivibile (exit=$RC)"
fi

# ============================================================================
# 14. YYSTYPE come struct
# ============================================================================
echo "[TEST 14] YYSTYPE definito come struct"
cat << 'EOF' > struct_yystype.grm
%{
typedef struct { int v; } MyVal;
#define YYSTYPE MyVal
typedef struct { const char *input; size_t pos; } LexerState;
%}
s : 'a' { $$.v = $1.v + 1; } ;
%%
int yylex(YYSTYPE *yylval_param, yyscan_t yyscanner) {
    LexerState *st = (LexerState *)yyscanner;
    if (st->input[st->pos] == 'a') { st->pos++; yylval_param->v = 41; return TOK_a; }
    return TOK_EOF;
}
void yyerror(yyscan_t yyscanner, const char *s) { (void)yyscanner; (void)s; }
int main(void) {
    LexerState st = { "a", 0 };
    YYSTYPE res = {0};
    return (ParseLL1(&st, &res) && res.v == 42) ? 0 : 1;
}
EOF
if run_vg "$VLC_BIN" --make_c_parser -o struct_yys struct_yystype.grm >/dev/null && \
   gcc -std=c11 -Wall -Wextra -pedantic -Werror -O2 output/struct_yys.c -o struct_yys_bin && \
   run_vg ./struct_yys_bin; then
    pass "YYSTYPE come struct compila (-Wall -Wextra -pedantic -Werror) ed esegue OK"
else
    fail "YYSTYPE come struct"
fi

if gcc -std=c11 -Wall -Wextra -pedantic -fsanitize=thread -g -pthread ll1_ts_lib.c tsan_ll1_test.c -o tsan_ll1_bin 2>/dev/null; then
    if ./tsan_ll1_bin; then
        pass "ParseLL1: ThreadSanitizer + rientranza OK"
    else
        fail "ParseLL1: ThreadSanitizer o rientranza fallita"
    fi
elif gcc -std=c11 -Wall -Wextra -pedantic -O2 -pthread ll1_ts_lib.c tsan_ll1_test.c -o tsan_ll1_bin && ./tsan_ll1_bin; then
    pass "ParseLL1: rientranza multithread OK (TSan non disponibile su questa piattaforma)"
else
    fail "ParseLL1: rientranza multithread fallita"
fi

# ============================================================================
# 15. Analisi CFG (non generanti/irraggiungibili), file vuoto, token > 511 char
# ============================================================================
echo "[TEST 15] CFG non-produttiva, file vuoto, token >511 char"
cat << 'EOF' > non_prod.grm
s : a ;
a : a 'x' ;
EOF
set +e
run_vg "$VLC_BIN" non_prod.grm >"$TMP_DIR/np.out" 2>"$TMP_DIR/np.err"
RC=$?
set -e
if [ "$RC" -eq 1 ] && grep -qi "non-productive" "$TMP_DIR/np.err"; then
    pass "Start symbol non-produttivo rifiutato (exit=$RC)"
else
    fail "Start symbol non-produttivo (exit=$RC)"
fi

: > empty_file.grm
set +e
run_vg "$VLC_BIN" empty_file.grm >"$TMP_DIR/emp.out" 2>"$TMP_DIR/emp.err"
RC=$?
set -e
if [ "$RC" -eq 1 ] && grep -qi "empty" "$TMP_DIR/emp.err"; then
    pass "File vuoto produce errore esplicito (exit=$RC)"
else
    fail "File vuoto (exit=$RC)"
fi

python3 -c 'print("s : \"" + "a"*600 + "\" ;")' > long_tok.grm
set +e
run_vg "$VLC_BIN" long_tok.grm >"$TMP_DIR/lt.out" 2>"$TMP_DIR/lt.err"
RC=$?
set -e
if [ "$RC" -eq 1 ] && grep -qi "maximum length" "$TMP_DIR/lt.err"; then
    pass "Token >511 caratteri rifiutato senza troncamento silenzioso (exit=$RC)"
else
    fail "Token >511 caratteri (exit=$RC)"
fi

echo "============================================================"
echo "EDGE CASES SUMMARY: $PASS passed, $FAIL failed."
echo "============================================================"
[ "$FAIL" -eq 0 ]
