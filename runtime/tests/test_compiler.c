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

/* Regression: the 257th distinct global was silently given slot 0, so
 * writing it overwrote the first variable. It must be a compile error. */
static void test_global_slot_overflow(void) {
    char *src = malloc(16 * 300);
    TEST_ASSERT(src != NULL, "Allocated global overflow source");
    if (!src) return;

    /* Copy V0 around so the program uses a single constant. */
    size_t n = (size_t)sprintf(src, "V0 = 1\n");
    for (int i = 1; i < 256; ++i) {
        n += (size_t)sprintf(src + n, "V%d = V0\n", i);
    }
    Chunk chunk;
    chunk_init(&chunk);
    char err_buf[256] = {0};
    bool ok = relay_compile(src, &chunk, err_buf, sizeof(err_buf));
    TEST_ASSERT(ok, "256 distinct globals still compile");
    chunk_free(&chunk);

    sprintf(src + n, "V256 = V0\n");
    chunk_init(&chunk);
    memset(err_buf, 0, sizeof(err_buf));
    ok = relay_compile(src, &chunk, err_buf, sizeof(err_buf));
    TEST_ASSERT(!ok && strstr(err_buf, "Too many global variables") != NULL,
                "257th distinct global is rejected instead of aliasing slot 0");
    if (ok) {
        fprintf(stderr, "  compiled without error\n");
    } else if (!strstr(err_buf, "Too many global variables")) {
        fprintf(stderr, "  got: %s\n", err_buf);
    }
    chunk_free(&chunk);
    free(src);
}

/* Regression: the REPL compiles and runs one line at a time on the same VM.
 * vm_run never cleared the halted flag set by the first line's OP_HALT, so
 * every later line was a no-op, and each line restarted global slot
 * numbering at 0, so X and Y typed on separate lines shared a slot. */
static void test_repl_lines_share_vm_and_globals(void) {
    const char *lines[] = { "X = 5", "Y = 7", "Z = X + Y" };
    RelayGlobalScope scope;
    relay_global_scope_init(&scope);

    VM vm;
    vm_init(&vm);
    relay_register_host_syscalls(&vm);

    for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); ++i) {
        Chunk chunk;
        chunk_init(&chunk);
        char err_buf[256] = {0};
        bool ok = relay_compile_in_scope(lines[i], &chunk, err_buf, sizeof(err_buf), &scope);
        TEST_ASSERT(ok, "REPL line compiles in a shared scope");
        if (ok) {
            vm_run(&vm, &chunk);
        }
        chunk_free(&chunk);
    }

    TEST_ASSERT(scope.count == 3, "Shared scope assigned three distinct global slots");
    TEST_ASSERT(vm.globals[0].type == VAL_INT && vm.globals[0].as.int_val == 5,
                "X keeps its value after later lines");
    TEST_ASSERT(vm.globals[1].type == VAL_INT && vm.globals[1].as.int_val == 7,
                "Y lives in its own slot");
    TEST_ASSERT(vm.globals[2].type == VAL_INT && vm.globals[2].as.int_val == 12,
                "A later line runs and sees earlier globals");

    vm_free(&vm);
}

/* Regression: every literal used its own constant slot, so a program with
 * more than 256 literal occurrences failed with "Too many constants" even if
 * they were all the same few values. */
static void test_repeated_literals_share_constants(void) {
    char *src = malloc(64 * 400);
    TEST_ASSERT(src != NULL, "Allocated literal source");
    if (!src) return;
    size_t n = (size_t)sprintf(src, "DIM total AS INTEGER\ntotal = 0\n");
    for (int i = 0; i < 400; ++i) {
        n += (size_t)sprintf(src + n, "total = total + 1\nPRINT \"x\"\nPRINT 2.5\n");
        if (n > 64 * 400 - 100) break;
    }
    Chunk chunk;
    chunk_init(&chunk);
    char err_buf[256] = {0};
    bool ok = relay_compile(src, &chunk, err_buf, sizeof(err_buf));
    TEST_ASSERT(ok, "400 repeated literals compile");
    if (!ok) fprintf(stderr, "  got: %s\n", err_buf);
    TEST_ASSERT(chunk.const_count <= 8, "repeated literals reuse constant slots");
    chunk_free(&chunk);
    free(src);
}

int main(void) {
    printf("=== Running Relay Compiler Unit Tests ===\n");
    test_lexer_tokens();
    test_compiler_and_run();
    test_lexer_error_location();
    test_global_slot_overflow();
    test_repl_lines_share_vm_and_globals();
    test_repeated_literals_share_constants();

    printf("Results: %d/%d tests passed.\n", g_tests_passed, g_tests_run);
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
