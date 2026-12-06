#pragma once

#include <switch.h>

#define FONT_PIXEL_SIZE 22

Result font_init(void);
void font_exit(void);

int font_ascent(void);
int font_line_height(void);
// Height of capital letters above the baseline, for centring text vertically.
int font_cap_height(void);

// Draws one codepoint with its baseline at y; pass fb == NULL to only measure. Returns the advance in pixels.
int font_draw(u32 *fb, u32 stride_px, u32 fb_w, u32 fb_h, int x, int y, u32 codepoint, u32 color);
