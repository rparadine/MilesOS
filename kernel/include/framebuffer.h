/*
 * File: framebuffer.h
 * Description: Draws characters and filled areas on the screen the firmware set up.
 *
 * Future features:
 *   - Draw images and windows for the desktop
 *   - Use more than one screen
 */

#ifndef MILESOS_FRAMEBUFFER_H
#define MILESOS_FRAMEBUFFER_H

#include "boot.h"

/*
 * Use the screen described by 'layout', whose first pixel is at 'pixels'.
 * Returns false if there is no screen or its layout is not supported. Nothing
 * may be drawn in that case.
 */
bool framebuffer_init(const struct boot_framebuffer *layout, void *pixels);

// Turn a 0xRRGGBB color into the value this screen stores for a pixel.
uint32_t framebuffer_color(uint32_t rgb);

// What the functions below draw must fit on the screen. Only debug builds check.

void framebuffer_fill(size_t x, size_t y, size_t width, size_t height, uint32_t color);

/*
 * Draw a character 8 pixels wide. 'rows' holds one byte per pixel row, with the
 * leftmost pixel in the highest bit. Every pixel becomes a scale x scale square.
 */
void framebuffer_draw_glyph(size_t x, size_t y, const uint8_t *rows, size_t row_count, size_t scale,
                            uint32_t foreground, uint32_t background);

#endif
