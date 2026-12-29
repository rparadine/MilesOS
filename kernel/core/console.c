/*
 * File: console.c
 * Description: Implements the text console declared in console.h.
 *
 * The text is kept in ordinary memory as well as on the screen. Scrolling
 * redraws from that copy, and only the characters that changed.
 *
 * Future features:
 *   - Show a cursor where typed text will appear
 *   - Understand the color and cursor codes that terminal programs send
 *   - Show characters outside ASCII
 *   - Keep text from different CPU cores from mixing
 */

#include "console.h"

#include "framebuffer.h"

/*
 * A PSF version 1 font contains two magic bytes, a mode, the height of a character,
 * then one byte per pixel row. Characters are always 8 pixels wide, and the
 * first 128 in our font are in ASCII order.
 */
extern const uint8_t font_file[];

#define FONT_MAGIC_0 0x36
#define FONT_MAGIC_1 0x04
#define FONT_HEADER  4
#define FONT_WIDTH   8

// Larger screens leave the rest empty. Enough for 5120x1440 without scaling.
#define MAX_COLUMNS 640
#define MAX_ROWS    100

#define TAB_WIDTH 8

// Enlarge text by one step for every this many pixels of screen height...
#define HEIGHT_PER_SCALE 800
// ...as long as this many columns still fit.
#define MIN_COLUMNS 80

// A character in the low byte, its colors in the high byte.
typedef uint16_t cell_t;

static const uint32_t palette_rgb[16] = {
    [CONSOLE_BLACK] = 0x000000,
    [CONSOLE_RED] = 0xAA0000,
    [CONSOLE_GREEN] = 0x00AA00,
    [CONSOLE_YELLOW] = 0xAA5500,
    [CONSOLE_BLUE] = 0x0000AA,
    [CONSOLE_MAGENTA] = 0xAA00AA,
    [CONSOLE_CYAN] = 0x00AAAA,
    [CONSOLE_WHITE] = 0xC0C0C0,
    [CONSOLE_GRAY] = 0x808080,
    [CONSOLE_BRIGHT_RED] = 0xFF5555,
    [CONSOLE_BRIGHT_GREEN] = 0x55FF55,
    [CONSOLE_BRIGHT_YELLOW] = 0xFFFF55,
    [CONSOLE_BRIGHT_BLUE] = 0x5555FF,
    [CONSOLE_BRIGHT_MAGENTA] = 0xFF55FF,
    [CONSOLE_BRIGHT_CYAN] = 0x55FFFF,
    [CONSOLE_BRIGHT_WHITE] = 0xFFFFFF,
};

// Nothing locks these yet, so only one CPU may use the console.
static uint32_t palette[16]; // as this screen stores them
static cell_t cells[MAX_ROWS][MAX_COLUMNS];
static size_t columns, rows; // both 0 without a usable screen
static size_t scale;
static size_t column, row; // where the next character goes
static uint8_t colors;     // text color in the low half, background in the high half

static size_t min(size_t a, size_t b)
{
    return a < b ? a : b;
}

static cell_t make_cell(char c)
{
    return (cell_t)(colors << 8 | (uint8_t)c);
}

// Change a character, and draw it only if it is different.
static void set_cell(size_t to_row, size_t to_column, cell_t cell)
{
    const size_t height = font_file[3];

    if (cells[to_row][to_column] == cell) {
        return;
    }
    cells[to_row][to_column] = cell;

    size_t glyph_x = to_column * FONT_WIDTH * scale;
    size_t glyph_y = to_row * height * scale;
    const uint8_t *glyph_rows = font_file + FONT_HEADER + (cell & 0xFF) * height;
    uint32_t foreground = palette[cell >> 8 & 0xF];
    uint32_t background = palette[cell >> 12];

    framebuffer_draw_glyph(glyph_x, glyph_y, glyph_rows, height, scale, foreground, background);
}

bool console_init(const struct boot_framebuffer *layout, void *pixels)
{
    const size_t height = font_file[3];

    // Stay switched off unless both the font and the screen can be used.
    columns = rows = 0;
    if (font_file[0] != FONT_MAGIC_0 || font_file[1] != FONT_MAGIC_1 || height == 0 ||
        !framebuffer_init(layout, pixels)) {
        return false;
    }

    // Enlarge the text on high-resolution screens.
    scale = min(layout->height / HEIGHT_PER_SCALE, layout->width / (FONT_WIDTH * MIN_COLUMNS));
    if (scale == 0) {
        scale = 1;
    }

    // Work out how many characters fit.
    columns = min(layout->width / (FONT_WIDTH * scale), MAX_COLUMNS);
    rows = min(layout->height / (height * scale), MAX_ROWS);
    if (columns == 0 || rows == 0) {
        columns = 0;
        rows = 0;
        return false;
    }

    // Convert the colors to this screen's pixel format.
    for (size_t i = 0; i < 16; i++) {
        palette[i] = framebuffer_color(palette_rgb[i]);
    }

    // Start with an empty screen, and a matching copy of its text in memory.
    console_set_color(CONSOLE_WHITE, CONSOLE_BLACK);
    column = row = 0;
    framebuffer_fill(0, 0, layout->width, layout->height, palette[CONSOLE_BLACK]);
    for (size_t i = 0; i < rows; i++) {
        for (size_t j = 0; j < columns; j++) {
            cells[i][j] = make_cell(' ');
        }
    }
    return true;
}

void console_set_color(enum console_color text, enum console_color background)
{
    colors = (uint8_t)(background << 4 | text);
}

static void scroll(void)
{
    for (size_t i = 0; i + 1 < rows; i++) {
        for (size_t j = 0; j < columns; j++) {
            set_cell(i, j, cells[i + 1][j]);
        }
    }
    for (size_t j = 0; j < columns; j++) {
        set_cell(rows - 1, j, make_cell(' '));
    }
}

static void new_line(void)
{
    column = 0;
    if (row + 1 < rows) {
        row++;
    } else {
        scroll();
    }
}

static void write_visible(char c)
{
    /*
     * Move down only when there is more to show. Otherwise a line that exactly
     * fills the screen's width would be followed by an empty one.
     */
    if (column == columns) {
        new_line();
    }
    set_cell(row, column++, make_cell(c));
}

void console_write_char(char c)
{
    if (rows == 0) {
        return;
    }
    switch (c) {
    case '\n':
        new_line();
        break;
    case '\r':
        column = 0;
        break;
    case '\t':
        column = min((column / TAB_WIDTH + 1) * TAB_WIDTH, columns);
        break;
    case '\b':
        if (column > 0) {
            column--;
        }
        break;
    default:
        if (c >= ' ' && c <= '~') {
            write_visible(c);
        } else if (((uint8_t)c & 0xC0) != 0x80) {
            // Skipping UTF-8's follow-up bytes gives one "?" per character.
            write_visible('?');
        }
    }
}

void console_write(const char *text)
{
    for (; *text; text++) {
        console_write_char(*text);
    }
}
