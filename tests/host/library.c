/*
 * File: library.c
 * Description: Tests the kernel's memory, string, formatting and message code on Linux, and runs
 * the other tests in this folder.
 *
 * The kernel's functions have a k_ prefix here. Where possible, their results
 * are compared with those of the C library.
 *
 * Future features:
 *   - Test more parts of the kernel that do not need real hardware
 */

#include "test.h"

#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void *k_memcpy(void *to, const void *from, size_t size);
void *k_memmove(void *to, const void *from, size_t size);
void *k_memset(void *to, int value, size_t size);
int k_memcmp(const void *a, const void *b, size_t size);
size_t k_strlen(const char *s);
size_t k_strnlen(const char *s, size_t max);
int k_strcmp(const char *a, const char *b);
int k_strncmp(const char *a, const char *b, size_t max);
char *k_strchr(const char *s, int c);
bool k_has_word(const char *text, const char *word);
size_t k_strlcpy(char *to, const char *from, size_t size);
int k_snprintf(char *to, size_t size, const char *pattern, ...);
void k_log_show_debug(void);
void k_kprintf(int level, const char *pattern, ...);

int checks, failures;

// Format with both the kernel and the C library, and compare.
#define SAME(...)                                                                                  \
    do {                                                                                           \
        char ours[256], theirs[256];                                                               \
        int our_length = k_snprintf(ours, sizeof(ours), __VA_ARGS__);                              \
        int their_length = snprintf(theirs, sizeof(theirs), __VA_ARGS__);                          \
        checks++;                                                                                  \
        if (our_length != their_length || strcmp(ours, theirs) != 0) {                             \
            failures++;                                                                            \
            printf("FAIL  line %d: got \"%s\" (%d), expected \"%s\" (%d)\n", __LINE__, ours,       \
                   our_length, theirs, their_length);                                              \
        }                                                                                          \
    } while (0)

// Format something the C library does differently.
#define GIVES(expected, ...)                                                                       \
    do {                                                                                           \
        char ours[256];                                                                            \
        int length = k_snprintf(ours, sizeof(ours), __VA_ARGS__);                                  \
        CHECK(strcmp(ours, expected) == 0 && length == (int)strlen(expected));                     \
    } while (0)

static int sign(int x)
{
    return (x > 0) - (x < 0);
}

// Every size and distance up to 40 bytes, in both directions.
static void test_memory(void)
{
    unsigned char ours[128], theirs[128];

    for (int size = 0; size <= 40; size++) {
        for (int from = 0; from <= 40; from++) {
            for (int to = 0; to <= 40; to++) {
                for (int i = 0; i < 128; i++) {
                    ours[i] = theirs[i] = (unsigned char)(i * 7 + 1);
                }
                memmove(theirs + to, theirs + from, size);
                CHECK(k_memmove(ours + to, ours + from, size) == ours + to);
                CHECK(memcmp(ours, theirs, 128) == 0);
            }
        }
        memset(ours, 1, 128);
        memset(theirs, 1, 128);
        memset(theirs + 3, 0xAB, size);
        CHECK(k_memset(ours + 3, 0x7AB, size) == ours + 3);
        CHECK(memcmp(ours, theirs, 128) == 0);

        for (int i = 0; i < 128; i++) {
            theirs[i] = (unsigned char)i;
        }
        memset(ours, 0xEE, 128);
        CHECK(k_memcpy(ours + 5, theirs, size) == ours + 5);
        CHECK(memcmp(ours + 5, theirs, size) == 0 && ours[4] == 0xEE && ours[5 + size] == 0xEE);
    }
    CHECK(k_memcmp("abc", "abc", 3) == 0);
    CHECK(k_memcmp("abc", "abd", 3) < 0);
    CHECK(k_memcmp("abd", "abc", 3) > 0);
    CHECK(k_memcmp("abc", "abd", 2) == 0);
    CHECK(k_memcmp("\xFF", "\x01", 1) > 0);
    CHECK(k_memcmp("a", "b", 0) == 0);
}

static void test_strings(void)
{
    static const char *const samples[] = {"", "a", "ab", "abc", "abd", "b", "\xFF", "abc\xFF"};
    const int count = sizeof(samples) / sizeof(samples[0]);
    char ours[8], theirs[8];

    for (int i = 0; i < count; i++) {
        const char *a = samples[i];

        CHECK(k_strlen(a) == strlen(a));
        CHECK(k_strchr(a, 'b') == strchr(a, 'b'));
        CHECK(k_strchr(a, 0) == strchr(a, 0));
        CHECK(k_strchr(a, 0xFF) == strchr(a, 0xFF));
        for (int j = 0; j < count; j++) {
            CHECK(sign(k_strcmp(a, samples[j])) == sign(strcmp(a, samples[j])));
            for (size_t max = 0; max < 6; max++) {
                CHECK(sign(k_strncmp(a, samples[j], max)) == sign(strncmp(a, samples[j], max)));
            }
        }
        for (size_t size = 0; size < 6; size++) {
            CHECK(k_strnlen(a, size) == strnlen(a, size));
            memset(ours, '#', sizeof(ours));
            memset(theirs, '#', sizeof(theirs));
            if (size > 0) {
                snprintf(theirs, size, "%s", a);
            }
            CHECK(k_strlcpy(ours, a, size) == strlen(a));
            // Up to the zero byte must match, and nothing past size may change.
            CHECK(size == 0 || strcmp(ours, theirs) == 0);
            CHECK(memcmp(ours + size, "########", sizeof(ours) - size) == 0);
        }
    }
}

static void test_words(void)
{
    CHECK(k_has_word("verbose", "verbose"));
    CHECK(k_has_word("a verbose b", "verbose"));
    CHECK(k_has_word("  a  verbose ", "verbose"));
    CHECK(k_has_word("verbosely verbose", "verbose"));
    CHECK(!k_has_word("", "verbose"));
    CHECK(!k_has_word("   ", "verbose"));
    CHECK(!k_has_word("verb", "verbose"));
    CHECK(!k_has_word("verbosely noverbose", "verbose"));
    CHECK(!k_has_word("a  b", ""));
}

// Patterns are built at run time, which GCC cannot check.
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#pragma GCC diagnostic ignored "-Wformat"
#pragma GCC diagnostic ignored "-Wformat-zero-length"
#pragma GCC diagnostic ignored "-Wformat-truncation"
#pragma GCC diagnostic ignored "-Wformat-overflow"
#pragma GCC diagnostic ignored "-Wformat-extra-args"

static void test_format(void)
{
    static const char *const flags[] = {"", "0", "-", "-0"};
    static const char *const sizes[] = {"l", "ll", "z"};
    static const long numbers[] = {0,    1,       -1,      9,        10,      255,
                                   4096, INT_MIN, INT_MAX, LONG_MIN, LONG_MAX};
    char small[8];

    for (int f = 0; f < 4; f++) {
        for (int width = 0; width <= 24; width += 6) {
            char start[16], pattern[32];

            snprintf(start, sizeof(start), width ? "<%%%s%d" : "<%%%s", flags[f], width);
            for (const char *type = "diuxX"; *type; type++) {
                for (int n = 0; n < 11; n++) {
                    snprintf(pattern, sizeof(pattern), "%s%c>", start, *type);
                    SAME(pattern, (int)numbers[n]);
                    for (int s = 0; s < 3; s++) {
                        snprintf(pattern, sizeof(pattern), "%s%s%c>", start, sizes[s], *type);
                        SAME(pattern, numbers[n]);
                    }
                }
            }
        }
    }

    SAME("plain text");
    SAME("");
    SAME("100%%");
    SAME("%s|%10s|%-10s|%.2s|%.0s|%8.3s", "hello", "hello", "hello", "hello", "hello", "hello");
    SAME("%c|%3c|%-3c|", 'a', 'b', 'c');
    SAME("%*d|%*d|%-*d|%.*s", 6, 42, -6, 42, 6, 42, 2, "hello");
    SAME("%.*s", -1, "hello");
    SAME("%d %s %lu %c %zu %x", 1, "two", 3UL, '4', (size_t)5, 6);
    SAME("%llu %lld", ULLONG_MAX, LLONG_MIN);
    // More arguments than fit in registers.
    SAME("%d %d %d %d %d %d %d %d %d", 1, 2, 3, 4, 5, 6, 7, 8, 9);
    // A cut-off string does not need to end in a zero byte.
    SAME("%.3s", (char[]){'a', 'b', 'c'});

    GIVES("(null)", "%s", (char *)NULL);
    GIVES("0x0000000000000000", "%p", NULL);
    GIVES("0xffffffff80001234", "%p", (void *)0xFFFFFFFF80001234);
    // Anything unsupported is printed as it is, along with the rest.
    GIVES("1 %f %d", "%d %f %d", 1, 2.0, 3);
    GIVES("50%", "50%");
    GIVES("a %-08", "a %-08");

    for (size_t size = 0; size < sizeof(small); size++) {
        memset(small, '#', sizeof(small));
        CHECK(k_snprintf(small, size, "%s%d", "abc", 123) == 6);
        CHECK(size == 0 || strncmp(small, "abc123", size - 1) == 0);
        CHECK(size == 0 || small[size - 1 < 6 ? size - 1 : 6] == '\0');
        CHECK(small[size] == '#');
    }
    CHECK(k_snprintf(NULL, 0, "%d", 12345) == 5);
}

// Stands in for the serial port, which kprintf writes to.
char printed[1024];
void (*before_serial)(void);
static size_t printed_length;

void clear_printed(void)
{
    printed_length = 0;
    printed[0] = '\0';
}

void k_serial_write_char(char c)
{
    if (before_serial) {
        before_serial();
    }
    if (printed_length + 1 < sizeof(printed)) {
        printed[printed_length++] = c;
        printed[printed_length] = '\0';
    }
}

void k_serial_write(const char *text)
{
    while (*text) {
        k_serial_write_char(*text++);
    }
}

static void test_log(void)
{
    const char *all = "[debug] a 1\n[info]  b\n[warn]  c\n[error] d x\n";

    k_kprintf(0, "a %d", 1);
    k_kprintf(1, "b");
    k_kprintf(2, "c");
    k_kprintf(3, "d %s", "x");
    // Release builds leave out the debug line.
    CHECK(strcmp(printed, all) == 0 || strcmp(printed, strchr(all, '\n') + 1) == 0);

    // Unless they are asked to show it.
    clear_printed();
    k_log_show_debug();
    k_kprintf(0, "a %d", 1);
    CHECK(strcmp(printed, "[debug] a 1\n") == 0);
}

int main(void)
{
    test_memory();
    test_strings();
    test_words();
    test_format();
    test_log();
    test_console();
    test_panic();
    test_cpu_features();
    test_acpi();
    test_madt();
    printf("%s  kernel library: %d checks, %d failed\n", failures ? "FAIL" : "ok  ", checks,
           failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
