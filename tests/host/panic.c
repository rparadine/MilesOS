/*
 * File: panic.c
 * Description: Tests what the kernel reports when it panics, including when reporting fails.
 *
 * A panic never returns, so each one happens in a child process.
 *
 * Future features:
 *   - Check reports from programs, once those exist
 */

#include "test.h"

#include "../../kernel/include/boot.h"
#include "../../kernel/include/interrupt.h"
#include "../../kernel/include/symbols.h"

// The kernel's functions have a k_ prefix here.
#define panic_at k_panic_at
#include "../../kernel/include/panic.h"

#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

const char *k_symbols_find(uint64_t address, uint64_t *offset);
void k_backtrace_print(uint64_t frame_pointer);
void k_interrupt_handle(const struct interrupt_frame *frame);
bool k_console_init(const struct boot_framebuffer *layout, void *pixels);

static const char *expected;
static int expected_line; // if known
static bool interrupts_off;
static int characters;

void k_cpu_disable_interrupts(void)
{
    interrupts_off = true;
}

uint64_t k_cpu_page_fault_address(void)
{
    return 0xBAD000;
}

// A made-up kernel, which starts at 0x10. Nothing is listed below that.
const struct symbol k_symbol_table[] = {
    {0x10, "first"},
    {0x12, "second"},
    {0x100, "last"},
    {0x200, NULL},
};

// A made-up stack. Everything outside it counts as unmapped.
static uint64_t stack[64];
static size_t stack_mapped;

bool k_paging_is_mapped(uint64_t address)
{
    return firmware_is_mapped(address) ||
           (address >= (uint64_t)stack && address < (uint64_t)(stack + stack_mapped));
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

// Every value is different, so that a mix-up cannot go unnoticed.
static struct interrupt_frame frame = {
    .rax = 0xA1,
    .rbx = 0xB1,
    .rcx = 0xC1,
    .rdx = 0xD1,
    .rsi = 0x51,
    .rdi = 0xD2,
    .rbp = 0xB2,
    .r8 = 8,
    .r9 = 9,
    .r10 = 0x10,
    .r11 = 0x11,
    .r12 = 0x12,
    .r13 = 0x13,
    .r14 = 0x14,
    .r15 = 0x15,
    .rsp = 0x52,
    .cs = 0x8,
    .ss = 0x18,
    .rip = 0xFFFFFFFF80001234,
    .rflags = 0x246,
};

static void exception(void)
{
    k_interrupt_handle(&frame);
}

// The explanation is a whole line, or empty.
static bool reports(uint64_t vector, uint64_t error_code, const char *message,
                    const char *explanation)
{
    char text[1024];

    frame.vector = vector;
    frame.error_code = error_code;
    snprintf(text, sizeof(text),
             "\n[panic] %s\n"
             "[panic] in the code at 0xffffffff80001234\n"
             "%s"
             "[panic] rax 00000000000000a1  rbx 00000000000000b1  rcx 00000000000000c1\n"
             "[panic] rdx 00000000000000d1  rsi 0000000000000051  rdi 00000000000000d2\n"
             "[panic] rbp 00000000000000b2  rsp 0000000000000052  r8  0000000000000008\n"
             "[panic] r9  0000000000000009  r10 0000000000000010  r11 0000000000000011\n"
             "[panic] r12 0000000000000012  r13 0000000000000013  r14 0000000000000014\n"
             "[panic] r15 0000000000000015  rflags 0x246  cs 0x8  ss 0x18\n"
             "[panic] MilesOS has stopped. Restart the computer to continue.\n",
             message, explanation);
    return panics_with(exception, text);
}

// Put a function call on the stack. 'caller' is the position of the next one up.
static void add_call(size_t position, size_t caller, uint64_t return_address)
{
    stack[position] = (uint64_t)(stack + caller);
    stack[position + 1] = return_address;
}

static void print_calls(void)
{
    interrupts_off = true;
    k_backtrace_print(frame.rbp);
    k_cpu_halt_forever();
}

static bool lists(size_t position, const char *text)
{
    frame.rbp = (uint64_t)(stack + position);
    return panics_with(print_calls, text);
}

static bool names(uint64_t return_address, const char *description)
{
    char text[128];

    add_call(40, 50, return_address);
    snprintf(text, sizeof(text), "[panic] called from, latest first:\n[panic]   %s\n", description);
    return lists(40, text);
}

static bool locates(uint64_t address, const char *description)
{
    uint64_t offset;
    const char *name = k_symbols_find(address, &offset);
    char text[64] = "";

    if (name) {
        snprintf(text, sizeof(text), "%s+0x%lx", name, offset);
    }
    return strcmp(text, description) == 0;
}

static void test_symbols(void)
{
    // The address of an exception is the instruction itself, not the one after.
    CHECK(locates(0, ""));
    CHECK(locates(0xF, ""));
    CHECK(locates(0x10, "first+0x0"));
    CHECK(locates(0x11, "first+0x1"));
    CHECK(locates(0x12, "second+0x0"));
    CHECK(locates(0xFF, "second+0xed"));
    CHECK(locates(0x1FF, "last+0xff"));
    CHECK(locates(0x200, ""));
    CHECK(locates(UINT64_MAX, ""));
}

static void test_backtrace(void)
{
#define CALLED "[panic] called from, latest first:\n"
#define A      "[panic]   0x000000000000000a\n"
#define B      "[panic]   0x000000000000000b\n"
#define C      "[panic]   0x000000000000000c\n"
    stack_mapped = 64;
    add_call(0, 4, 0xA + 1);
    add_call(4, 10, 0xB + 1);
    add_call(10, 20, 0xC + 1);
    CHECK(lists(0, CALLED A B C)); // ends at a return address of 0
    CHECK(lists(4, CALLED B C));
    CHECK(lists(20, ""));

    // What gets listed is the call, which ends just before the return address.
    CHECK(names(0x10, "0x000000000000000f"));
    CHECK(names(0x11, "0x0000000000000010  first+0x0"));
    CHECK(names(0x12, "0x0000000000000011  first+0x1"));
    CHECK(names(0x13, "0x0000000000000012  second+0x0"));
    CHECK(names(0x200, "0x00000000000001ff  last+0xff"));
    CHECK(names(0x201, "0x0000000000000200"));

    // Damaged in ways that must not cause a crash or an endless list.
    add_call(10, 0, 0xC + 1);
    CHECK(lists(0, CALLED A B C)); // goes back to the start
    add_call(10, 10, 0xC + 1);
    CHECK(lists(0, CALLED A B C)); // leads to itself
    stack[10] = (uint64_t)stack + 0x10000;
    CHECK(lists(0, CALLED A B C)); // leads out of the stack
    stack[10] = (uint64_t)(stack + 20) + 4;
    CHECK(lists(0, CALLED A B C)); // points into the middle of a value
    stack_mapped = 11;
    CHECK(lists(0, CALLED A B)); // only half of the last one is there
    stack_mapped = 0;
    CHECK(lists(0, ""));

    // Too many to fit on the screen.
    char text[1024] = CALLED;

    stack_mapped = 64;
    for (size_t i = 0; i < 20; i++) {
        add_call(i * 2, i * 2 + 2, 0xA + 1);
        if (i < 16) {
            strcat(text, A);
        }
    }
    strcat(text, "[panic]   and more\n");
    CHECK(lists(0, text));
    stack_mapped = 0;
}

static bool explains(uint64_t error_code, const char *explanation)
{
    char message[128];
    char line[128];

    snprintf(message, sizeof(message), "page fault (CPU exception 14), error code 0x%lx",
             error_code);
    snprintf(line, sizeof(line), "[panic] %s\n", explanation);
    return reports(14, error_code, message, line);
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

    // The first and last names, one with a gap before it, and numbers without a name.
    expected_line = 0;
    CHECK(reports(0, 0, "divide error (CPU exception 0), error code 0x0", ""));
    CHECK(reports(16, 0, "x87 floating point error (CPU exception 16), error code 0x0", ""));
    CHECK(reports(30, 1, "security exception (CPU exception 30), error code 0x1", ""));
    CHECK(reports(31, 0, "unknown problem (CPU exception 31), error code 0x0", ""));
    CHECK(reports(32, 0, "unexpected interrupt 32", ""));
    CHECK(reports(255, 0, "unexpected interrupt 255", ""));

    CHECK(explains(0x0, "the kernel tried to read from 0xbad000, but it is not mapped"));
    CHECK(explains(0x2, "the kernel tried to write to 0xbad000, but it is not mapped"));
    CHECK(explains(0x3, "the kernel tried to write to 0xbad000, but that is not allowed"));
    CHECK(explains(0x5, "a user program tried to read from 0xbad000, but that is not allowed"));
    CHECK(explains(0x10, "the kernel tried to run code at 0xbad000, but it is not mapped"));
    CHECK(explains(0x15, "a user program tried to run code at 0xbad000, but that is not allowed"));
    CHECK(explains(0xB, "the kernel tried to write to 0xbad000, "
                        "but its page table entry is invalid"));

    test_symbols();
    test_backtrace();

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
