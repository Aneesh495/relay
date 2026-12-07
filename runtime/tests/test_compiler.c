#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "relay_compiler.h"
#include "relay_vm.h"
#include "relay_ffi.h"

static int g_tests_run = 0;
static int g_tests_passed = 0;

#define TEST_ASSERT(cond, msg) do { \
    g_tests_run++; \
    if (cond) { \
        g_tests_passed++; \
    } else { \
        fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
    } \
} while (0)

static void test_lexer_tokens(void) {
    const char *source = "DIM temp AS DOUBLE\nIF temp >= 100.5 THEN PRINT \"ALARM\" END IF";
    Lexer lex;
    lexer_init(&lex, source);

    Token t = lexer_next_token(&lex);
    TEST_ASSERT(t.type == TOK_DIM, "Lexed DIM keyword");

    t = lexer_next_token(&lex);
    TEST_ASSERT(t.type == TOK_IDENTIFIER, "Lexed identifier 'temp'");

    t = lexer_next_token(&lex);
    TEST_ASSERT(t.type == TOK_AS, "Lexed AS keyword");

    t = lexer_next_token(&lex);
    TEST_ASSERT(t.type == TOK_DOUBLE, "Lexed DOUBLE keyword");

    t = lexer_next_token(&lex);
    TEST_ASSERT(t.type == TOK_NEWLINE, "Lexed NEWLINE");

    t = lexer_next_token(&lex);
    TEST_ASSERT(t.type == TOK_IF, "Lexed IF keyword");
}

static void test_compiler_and_run(void) {
    const char *source =
        "DIM x AS INTEGER\n"
        "x = 15 + 25\n"
        "PRINT x\n";

    Chunk chunk;
    chunk_init(&chunk);

    char err_buf[256] = {0};
    bool ok = relay_compile(source, &chunk, err_buf, sizeof(err_buf));
    TEST_ASSERT(ok, "Compilation of assignment and print succeeded");

    VM vm;
    vm_init(&vm);
    relay_register_host_syscalls(&vm);

    int res = vm_run(&vm, &chunk);
    TEST_ASSERT(res == 0, "VM executed compiled BASIC chunk");

    chunk_free(&chunk);
    vm_free(&vm);
}

static void expect_compile_error(const char *source, const char *expected, const char *msg) {
    Chunk chunk;
    chunk_init(&chunk);
    char err_buf[256] = {0};
    bool ok = relay_compile(source, &chunk, err_buf, sizeof(err_buf));
    TEST_ASSERT(!ok && strcmp(err_buf, expected) == 0, msg);
    if (ok || strcmp(err_buf, expected) != 0) {
        fprintf(stderr, "  expected: %s\n  got:      %s\n", expected, err_buf);
    }
    chunk_free(&chunk);
}

/* Lexer errors must point at the offending character, not at the token
 * before it (which does not exist when the error is the first token). */
static void test_lexer_error_location(void) {
    expect_compile_error("@\n",
        "[Line 1, Col 1] Error: Unexpected character",
        "Lexer error on first token reports line 1, col 1");
    expect_compile_error("PRINT 1\nx = 2 @ 3\n",
        "[Line 2, Col 7] Error: Unexpected character",
        "Lexer error reports the bad character's line and column");
    expect_compile_error("PRINT \"abc\n",
        "[Line 1, Col 7] Error: Unterminated string literal",
        "Unterminated string reports where the literal starts");
}

int main(void) {
    printf("=== Running Relay Compiler Unit Tests ===\n");
    test_lexer_tokens();
    test_compiler_and_run();
    test_lexer_error_location();

    printf("Results: %d/%d tests passed.\n", g_tests_passed, g_tests_run);
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
