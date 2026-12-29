/*
 * File: console.c
 * Description: Tests the kernel's text console and pixel drawing on screens held in memory.
 *
 * A second, much simpler console works out what each screen should look like.
 * Every byte is then compared, including those that must stay untouched.
 *
 * Future features:
 *   - Test images and windows once the kernel can draw them
 */

#include "test.h"

#include "../../kernel/include/boot.h"

#include <stdlib.h>
#include <string.h>

bool k_console_init(const struct boot_framebuffer *layout, void *pixels);
void k_console_set_color(int text, int background);
void k_console_write_char(char c);
void k_console_write(const char *text);
void k_kprintf(int level, const char *pattern, ...);

#define UNTOUCHED 0xA5
#define GUARD     4096

#define LAYOUT(w, h, p, bpp, rs, r, gs, g, bs, b)                                                  \
    {                                                                                              \
        .phys = 1, .width = w, .height = h, .pitch = p, .bits_per_pixel = bpp, .red_size = rs,     \
        .red_shift = r, .green_size = gs, .green_shift = g, .blue_size = bs, .blue_shift = b       \
    }

static const struct {
    struct boot_framebuffer layout;
    int scale; // the size of text we expect
} screens[] = {
    {LAYOUT(1280, 800, 5120, 32, 8, 16, 8, 8, 8, 0), 1},
    {LAYOUT(1366, 768, 5504, 32, 8, 16, 8, 8, 8, 0), 1}, // pitch wider than the picture
    {LAYOUT(800, 600, 3200, 32, 8, 0, 8, 8, 8, 16), 1},  // red and blue swapped
    {LAYOUT(640, 480, 2560, 32, 10, 20, 10, 10, 10, 0), 1},
    {LAYOUT(1024, 768, 3100, 24, 8, 16, 8, 8, 8, 0), 1},
    {LAYOUT(1024, 768, 2048, 16, 5, 11, 6, 5, 5, 0), 1},
    {LAYOUT(640, 480, 1290, 15, 5, 10, 5, 5, 5, 0), 1},
    {LAYOUT(101, 37, 404, 32, 8, 16, 8, 8, 8, 0), 1}, // neither side fits whole characters
    {LAYOUT(8, 16, 32, 32, 8, 16, 8, 8, 8, 0), 1},    // a single character
    {LAYOUT(2560, 1600, 10240, 32, 8, 16, 8, 8, 8, 0), 2},
    {LAYOUT(3840, 2160, 16384, 32, 8, 16, 8, 8, 8, 0), 2},
    {LAYOUT(1080, 1920, 4352, 32, 8, 16, 8, 8, 8, 0), 1},  // on its side
    {LAYOUT(5200, 1440, 20800, 32, 8, 16, 8, 8, 8, 0), 1}, // wider than the console allows
    {LAYOUT(3200, 4000, 12800, 32, 8, 16, 8, 8, 8, 0), 5},
};

static unsigned char font[4 + 256 * 16];

// The simple console.
static int columns, rows, column, row, text_color, back_color;
static struct {
    char c;
    int text, back;
} model[100][640];

static void model_new_line(void)
{
    column = 0;
    if (++row == rows) {
        row--;
        memmove(model[0], model[1], sizeof(model[0]) * (rows - 1));
        for (int i = 0; i < columns; i++) {
            model[row][i].c = ' ';
            model[row][i].text = text_color;
            model[row][i].back = back_color;
        }
    }
}

static void model_write(char c)
{
    if (c == '\n') {
        model_new_line();
    } else if (c == '\r') {
        column = 0;
    } else if (c == '\b') {
        column -= column > 0;
    } else if (c == '\t') {
        do {
            column++;
        } while (column % 8);
        column = column > columns ? columns : column;
    } else if ((c & 0xC0) != 0x80) {
        if (column == columns) {
            model_new_line();
        }
        model[row][column].c = c < ' ' || c > '~' ? '?' : c;
        model[row][column].text = text_color;
        model[row][column].back = back_color;
        column++;
    }
}

static void set_color(int text, int back)
{
    text_color = text;
    back_color = back;
    k_console_set_color(text, back);
}

static void write_both(char c)
{
    model_write(c);
    k_console_write_char(c);
}

static uint64_t channel(int value, int size, int shift)
{
    uint64_t fitted = size > 8 ? value * (1 << (size - 8)) : value / (1 << (8 - size));

    return fitted << shift;
}

static uint64_t pixel_value(const struct boot_framebuffer *s, int color)
{
    static const int rgb[16][3] = {
        {0, 0, 0},       {170, 0, 0},    {0, 170, 0},    {170, 85, 0},
        {0, 0, 170},     {170, 0, 170},  {0, 170, 170},  {192, 192, 192},
        {128, 128, 128}, {255, 85, 85},  {85, 255, 85},  {255, 255, 85},
        {85, 85, 255},   {255, 85, 255}, {85, 255, 255}, {255, 255, 255},
    };

    uint64_t red = channel(rgb[color][0], s->red_size, s->red_shift);
    uint64_t green = channel(rgb[color][1], s->green_size, s->green_shift);
    uint64_t blue = channel(rgb[color][2], s->blue_size, s->blue_shift);

    return red + green + blue;
}

// Draw the model into 'to' one pixel at a time, by asking what belongs there.
static void draw_model(const struct boot_framebuffer *s, int scale, unsigned char *to)
{
    uint64_t values[16];
    int size = (s->bits_per_pixel + 7) / 8;

    for (int i = 0; i < 16; i++) {
        values[i] = pixel_value(s, i);
    }
    for (int y = 0; y < (int)s->height; y++) {
        for (int x = 0; x < (int)s->width; x++) {
            int r = y / scale / 16, c = x / scale / 8, color = 0;

            if (r < rows && c < columns) {
                int bits = font[4 + model[r][c].c * 16 + y / scale % 16];

                color = bits >> (7 - x / scale % 8) & 1 ? model[r][c].text : model[r][c].back;
            }
            for (int i = 0; i < size; i++) {
                to[y * s->pitch + x * size + i] = values[color] >> (8 * i) & 0xFF;
            }
        }
    }
}

static void test_screen(const struct boot_framebuffer *s, int scale)
{
    static const char special[] = "\n\n\r\t\b\x01\x7F\xC3\xA9";
    size_t size = s->pitch * s->height + 2 * GUARD;
    unsigned char *ours = malloc(size), *expected = malloc(size);

    if (!ours || !expected) {
        puts("FAIL  out of memory");
        exit(EXIT_FAILURE);
    }
    memset(ours, UNTOUCHED, size);
    memset(expected, UNTOUCHED, size);

    columns = s->width / (8 * scale);
    columns = columns > 640 ? 640 : columns;
    rows = s->height / (16 * scale);
    rows = rows > 100 ? 100 : rows;
    column = row = 0;
    for (int i = 0; i < rows; i++) {
        for (int j = 0; j < columns; j++) {
            model[i][j].c = ' ';
            model[i][j].text = 7;
            model[i][j].back = 0;
        }
    }
    text_color = 7;
    back_color = 0;
    CHECK(k_console_init(s, ours + GUARD));
    draw_model(s, scale, expected + GUARD);
    CHECK(memcmp(ours, expected, size) == 0);

    // A line that exactly fills the width, then one that is a character longer.
    for (int extra = 0; extra < 2; extra++) {
        for (int i = 0; i < columns + extra; i++) {
            write_both((char)('A' + i % 26));
        }
        write_both('\n');
    }
    draw_model(s, scale, expected + GUARD);
    CHECK(memcmp(ours, expected, size) == 0);

    // Random text, with enough new lines to scroll even the tallest screen.
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 8000; i++) {
            int pick = rand() % 100;

            if (pick == 0) {
                set_color(rand() % 16, rand() % 16);
            }
            write_both(pick < 12 ? special[rand() % (sizeof(special) - 1)]
                                 : (char)(' ' + rand() % 95));
        }
        draw_model(s, scale, expected + GUARD);
        CHECK(memcmp(ours, expected, size) == 0);
    }
    free(ours);
    free(expected);
}

// Screens the console has to turn down without drawing anything.
static void test_unusable_screens(void)
{
    static const struct boot_framebuffer bad[] = {
        {.phys = 0},
        LAYOUT(0, 480, 2560, 32, 8, 16, 8, 8, 8, 0),
        LAYOUT(640, 0, 2560, 32, 8, 16, 8, 8, 8, 0),
        LAYOUT(640, 480, 2559, 32, 8, 16, 8, 8, 8, 0),
        LAYOUT(640, 480, 640, 8, 3, 5, 3, 2, 2, 0),
        LAYOUT(640, 480, 5120, 64, 16, 32, 16, 16, 16, 0),
        LAYOUT(640, 480, 2560, 32, 8, 30, 8, 8, 8, 0),
        LAYOUT(640, 480, 2560, 32, 0, 16, 8, 8, 8, 0),
        LAYOUT(7, 480, 28, 32, 8, 16, 8, 8, 8, 0),
        LAYOUT(640, 15, 2560, 32, 8, 16, 8, 8, 8, 0),
    };

    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        // Drawing would crash, since nothing is at this address.
        CHECK(!k_console_init(&bad[i], NULL));
        k_console_write("text\n\t\b\r");
    }
}

// kprintf has to reach the screen, with only the level in color.
static void test_messages(void)
{
    const struct boot_framebuffer *s = &screens[0].layout;
    size_t size = s->pitch * s->height;
    unsigned char *by_kprintf = malloc(size), *by_hand = malloc(size);

    if (!by_kprintf || !by_hand) {
        puts("FAIL  out of memory");
        exit(EXIT_FAILURE);
    }
    CHECK(k_console_init(s, by_kprintf));
    k_kprintf(2, "low on %s", "paper");
    k_kprintf(3, "%d", 42);

    CHECK(k_console_init(s, by_hand));
    k_console_set_color(11, 0);
    k_console_write("[warn]  ");
    k_console_set_color(7, 0);
    k_console_write("low on paper\n");
    k_console_set_color(9, 0);
    k_console_write("[error] ");
    k_console_set_color(7, 0);
    k_console_write("42\n");
    CHECK(memcmp(by_kprintf, by_hand, size) == 0);

    // Leave the console without a screen, since this one is about to go.
    k_console_init(&(struct boot_framebuffer){.phys = 0}, NULL);
    free(by_kprintf);
    free(by_hand);
}

void test_console(void)
{
    FILE *file = fopen("third_party/terminus/Lat15-Terminus16.psf", "rb");

    CHECK(file && fread(font, 1, sizeof(font), file) == sizeof(font));
    if (file) {
        fclose(file);
    }
    test_unusable_screens();
    for (size_t i = 0; i < sizeof(screens) / sizeof(screens[0]); i++) {
        test_screen(&screens[i].layout, screens[i].scale);
    }
    test_messages();
}
