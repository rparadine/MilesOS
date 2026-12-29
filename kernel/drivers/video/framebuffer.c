/*
 * File: framebuffer.c
 * Description: Draws on the screen the firmware set up, whatever its pixel layout.
 *
 * This only ever writes to the screen's memory. Reading it back is extremely
 * slow on real hardware.
 *
 * Future features:
 *   - Draw images and windows for the desktop
 *   - Use more than one screen
 */

#include "framebuffer.h"

#include "panic.h"

static uint8_t *screen;
static size_t pitch;
static size_t pixel_size; // Bytes per pixel
static struct boot_framebuffer format;

static bool channel_fits(uint8_t size, uint8_t shift)
{
    return size > 0 && size <= 16 && size + shift <= format.bits_per_pixel;
}

bool framebuffer_init(const struct boot_framebuffer *layout, void *pixels)
{
    format = *layout;
    screen = pixels;
    pitch = layout->pitch;
    pixel_size = (layout->bits_per_pixel + 7) / 8;

    // Checked first, because the division below must not run with a size of 0.
    bool pixel_size_ok = pixel_size >= 2 && pixel_size <= 4;
    bool row_fits = pixel_size_ok && layout->width <= pitch / pixel_size;
    bool has_screen = layout->phys && layout->width > 0 && layout->height > 0;

    bool red_fit = channel_fits(format.red_size, format.red_shift);
    bool green_fit = channel_fits(format.green_size, format.green_shift);
    bool blue_fit = channel_fits(format.blue_size, format.blue_shift);
    bool colors_fit = red_fit && green_fit && blue_fit;

    return has_screen && row_fits && colors_fit;
}

// Fit an 8-bit brightness into a channel of 'size' bits.
static uint32_t channel(uint32_t value, uint8_t size, uint8_t shift)
{
    value &= 0xFF;
    uint32_t fitted = size >= 8 ? value << (size - 8) : value >> (8 - size);

    return fitted << shift;
}

uint32_t framebuffer_color(uint32_t rgb)
{
    uint32_t red = channel(rgb >> 16, format.red_size, format.red_shift);
    uint32_t green = channel(rgb >> 8, format.green_size, format.green_shift);
    uint32_t blue = channel(rgb, format.blue_size, format.blue_shift);
    return red | green | blue;
}

// Store one pixel and return where the next one goes.
static inline uint8_t *put_pixel(uint8_t *to, uint32_t color, size_t size)
{
    // Fixed sizes, so that each copy compiles to one or two store instructions.
    switch (size) {
    case 2:
        __builtin_memcpy(to, &color, 2);
        return to + 2;
    case 3:
        __builtin_memcpy(to, &color, 3);
        return to + 3;
    default:
        __builtin_memcpy(to, &color, 4);
        return to + 4;
    }
}

void framebuffer_fill(size_t x, size_t y, size_t width, size_t height, uint32_t color)
{
    // A local copy, because GCC must assume that drawing could change the original.
    const size_t size = pixel_size;

    ASSERT(x + width <= format.width && y + height <= format.height);

    for (size_t row = 0; row < height; row++) {
        uint8_t *to = screen + (y + row) * pitch + x * size;

        for (size_t i = 0; i < width; i++) {
            to = put_pixel(to, color, size);
        }
    }
}

void framebuffer_draw_glyph(size_t x, size_t y, const uint8_t *rows, size_t row_count, size_t scale,
                            uint32_t foreground, uint32_t background)
{
    // A local copy, because GCC must assume that drawing could change the original.
    const size_t size = pixel_size;

    ASSERT(x + 8 * scale <= format.width && y + row_count * scale <= format.height);

    for (size_t row = 0; row < row_count * scale; row++) {
        uint8_t *to = screen + (y + row) * pitch + x * size;
        uint8_t bits = rows[row / scale];

        for (uint8_t mask = 0x80; mask; mask >>= 1) {
            for (size_t i = 0; i < scale; i++) {
                to = put_pixel(to, bits & mask ? foreground : background, size);
            }
        }
    }
}
