#ifndef FONT_H
#define FONT_H

#include <stdint.h>

#define FONT_CHAR_W 8
#define FONT_CHAR_H 8
#define FONT_CHAR_SPACING 1 // extra horizontal gap between glyphs

// Draw a text string using the built-in 8x8 bitmap font
void draw_text(int x, int y, const char* text, uint32_t color);

// Return the pixel width a text string will occupy
int text_width(const char* text);

#endif // FONT_H
