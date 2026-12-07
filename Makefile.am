SUBDIRS = src
EXTRA_DIST = \
	README.md \
	LICENSE \
	grammar_src \
	tests/edge_cases_test.sh \
	tests/test_long_inputs.sh \
	tests/valgrind_test.sh

AM_TESTS_ENVIRONMENT = \
	VLC_BIN="$(abs_top_builddir)/src/vlcGrammarTools$(EXEEXT)" \
	GRAMMAR_DIR="$(abs_top_srcdir)/grammar_src"; \
	export VLC_BIN GRAMMAR_DIR;

TESTS = tests/edge_cases_test.sh tests/test_long_inputs.sh tests/valgrind_test.sh
