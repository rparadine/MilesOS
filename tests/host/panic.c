/*
 * File: panic.c
 * Description: Tests what the kernel reports when it panics, including when reporting fails.
 *
 * A panic never returns, so each one happens in a child process.
 *
 * Future features:
 *   - Check the list of function calls once panics print one
 */

#include "test.h"

#include "../../kernel/include/boot.h"

// The kernel's functions have a k_ prefix here.
#define panic_at k_panic_at
#include "../../kernel/include/panic.h"

#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

bool k_console_init(const struct boot_framebuffer *layout, void *pixels);

static const char *expected;
static int expected_line; // if known
static bool interrupts_off;
static int characters;

void k_cpu_disable_interrupts(void)
{
    interrupts_off = true;
}

// Change every "name.c:123" to "name.c:N", so that editing a file breaks no test.
static void hide_line_numbers(char *text)
{
    while ((text = strstr(text, ".c:"))) {
        text += 3;
        size_t digits = strspn(text, "0123456789");

        if (digits > 0) {
            *text = 'N';
            memmove(text + 1, text + digits, strlen(text + digits) + 1);
        }
    }
}

// The end of every panic, so this is where the child checks the result.
_Noreturn void k_cpu_halt_forever(void)
{
    char line[32];

    snprintf(line, sizeof(line), ".c:%d\n", expected_line);
    if (expected_line && !strstr(printed, line)) {
        printf("FAIL  panic did not mention line %d\n", expected_line);
        fflush(stdout);
        _exit(1);
    }
    hide_line_numbers(printed);
    if (!interrupts_off || strcmp(printed, expected) != 0) {
        printf("FAIL  panic printed:\n%s\nbut expected:\n%s\n", printed, expected);
        fflush(stdout);
        _exit(1);
    }
    _exit(0);
}

// Whether 'run' panics and prints exactly 'text'.
static bool panics_with(void (*run)(void), const char *text)
{
    int status = -1;
    pid_t child;

    fflush(stdout);
    child = fork();
    if (child == 0) {
        clear_printed();
        expected = text;
        alarm(10); // in case it never stops
        run();
        _exit(2); // it returned
    }
    return child > 0 && waitpid(child, &status, 0) == child && status == 0;
}

static void simple(void)
{
    expected_line = __LINE__ + 1;
    panic("disk %d is %s", 7, "on fire");
}

static void failed_assert(void)
{
    ASSERT_ALWAYS(1 + 1 == 3);
}

static void failed_debug_assert(void)
{
    ASSERT(10 % 3 == 0);
}

static void break_at_30(void)
{
    if (++characters == 30) {
        panic_at("second place", "cable %d", 1);
    }
}

static void second_panic(void)
{
    before_serial = break_at_30;
    panic_at("first place", "disk %d", 7);
}

static void always_break(void)
{
    panic("no cable");
}

static void endless_panic(void)
{
    before_serial = always_break;
    panic("disk %d", 7);
}

static void draw_outside(void)
{
    static unsigned char pixels[64 * 64 * 4];
    void k_framebuffer_fill(size_t x, size_t y, size_t width, size_t height, uint32_t color);

    k_console_init(&(struct boot_framebuffer){.phys = 1,
                                              .width = 64,
                                              .height = 64,
                                              .pitch = 256,
                                              .bits_per_pixel = 32,
                                              .red_size = 8,
                                              .red_shift = 16,
                                              .green_size = 8,
                                              .green_shift = 8,
                                              .blue_size = 8},
                   pixels);
    k_framebuffer_fill(60, 0, 5, 1, 0);
}

#define STOPPED "[panic] MilesOS has stopped. Restart the computer to continue.\n"

void test_panic(void)
{
    int evaluated = 0;

    CHECK(panics_with(simple,
                      "\n[panic] disk 7 is on fire\n[panic] at tests/host/panic.c:N\n" STOPPED));
    CHECK(panics_with(failed_assert, "\n[panic] assertion failed: 1 + 1 == 3\n"
                                     "[panic] at tests/host/panic.c:N\n" STOPPED));
    // The first report breaks off, then a plain one names both problems.
    CHECK(panics_with(second_panic, "\n[panic] disk 7\n[panic] at fi"
                                    "\n[panic] disk %d\n[panic] at first place"
                                    "\n[panic] reporting that failed: cable %d"
                                    "\n[panic] at second place\n"));
    CHECK(panics_with(endless_panic, ""));

    ASSERT(++evaluated);
    CHECK(evaluated == CONFIG_DEBUG);
    ASSERT_ALWAYS(++evaluated);
    CHECK(evaluated == CONFIG_DEBUG + 1);
#if CONFIG_DEBUG
    CHECK(panics_with(failed_debug_assert, "\n[panic] assertion failed: 10 % 3 == 0\n"
                                           "[panic] at tests/host/panic.c:N\n" STOPPED));
    CHECK(panics_with(draw_outside, "\n[panic] assertion failed: x + width <= format.width && "
                                    "y + height <= format.height\n"
                                    "[panic] at kernel/drivers/video/framebuffer.c:N\n" STOPPED));
#else
    failed_debug_assert();
    (void)draw_outside;
#endif
}
