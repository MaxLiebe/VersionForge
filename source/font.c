#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include "font.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#pragma GCC diagnostic pop

#define GLYPH_CACHE_SIZE 4096

typedef struct {
    stbtt_fontinfo info;
    float scale;
    bool ok;
} Face;

typedef struct {
    u32 codepoint;
    bool used;
    int w, h, xoff, yoff, advance;
    u8 *bitmap;
} Glyph;

static Face g_faces[PlSharedFontType_Total];
static Glyph g_cache[GLYPH_CACHE_SIZE];
static int g_ascent;
static int g_line_height;
static int g_cap_height;

Result font_init(void) {
    Result rc = plInitialize(PlServiceType_User);
    if (R_FAILED(rc)) return rc;

    // Standard covers Latin and Japanese; the others fill in Chinese, Korean and Nintendo symbols.
    for (int t = 0; t < PlSharedFontType_Total; t++) {
        PlFontData data;
        if (R_FAILED(plGetSharedFontByType(&data, (PlSharedFontType)t))) continue;

        Face *f = &g_faces[t];
        const u8 *ttf = data.address;
        if (!stbtt_InitFont(&f->info, ttf, stbtt_GetFontOffsetForIndex(ttf, 0))) continue;
        f->scale = stbtt_ScaleForPixelHeight(&f->info, FONT_PIXEL_SIZE);
        f->ok = true;
    }

    if (!g_faces[PlSharedFontType_Standard].ok) {
        plExit();
        return MAKERESULT(Module_Libnx, LibnxError_NotFound);
    }

    Face *std = &g_faces[PlSharedFontType_Standard];
    int ascent, descent, gap;
    stbtt_GetFontVMetrics(&std->info, &ascent, &descent, &gap);
    g_ascent = (int)(ascent * std->scale + 0.5f);
    g_line_height = (int)((ascent - descent + gap) * std->scale + 0.5f) + 4;

    int x0, y0, x1, y1;
    if (stbtt_GetCodepointBox(&std->info, 'H', &x0, &y0, &x1, &y1))
        g_cap_height = (int)(y1 * std->scale + 0.5f);
    else
        g_cap_height = g_ascent * 7 / 10;
    return 0;
}

int font_cap_height(void) {
    return g_cap_height;
}

void font_exit(void) {
    for (int i = 0; i < GLYPH_CACHE_SIZE; i++) {
        if (g_cache[i].bitmap) stbtt_FreeBitmap(g_cache[i].bitmap, NULL);
    }
    memset(g_cache, 0, sizeof(g_cache));
    memset(g_faces, 0, sizeof(g_faces));
    plExit();
}

int font_ascent(void) {
    return g_ascent;
}

int font_line_height(void) {
    return g_line_height;
}

static void render_glyph(Glyph *g, u32 codepoint) {
    Face *face = NULL;
    int index = 0;
    for (int t = 0; t < PlSharedFontType_Total && !index; t++) {
        if (!g_faces[t].ok) continue;
        index = stbtt_FindGlyphIndex(&g_faces[t].info, codepoint);
        if (index) face = &g_faces[t];
    }
    if (!index) {
        face = &g_faces[PlSharedFontType_Standard];
        index = stbtt_FindGlyphIndex(&face->info, '?');
    }

    int advance, lsb;
    stbtt_GetGlyphHMetrics(&face->info, index, &advance, &lsb);
    g->advance = (int)(advance * face->scale + 0.5f);
    g->bitmap = stbtt_GetGlyphBitmap(&face->info, face->scale, face->scale, index,
        &g->w, &g->h, &g->xoff, &g->yoff);
    g->codepoint = codepoint;
    g->used = true;
}

static Glyph *get_glyph(u32 codepoint) {
    u32 start = (codepoint * 2654435761u) & (GLYPH_CACHE_SIZE - 1);
    for (u32 i = 0; i < GLYPH_CACHE_SIZE; i++) {
        Glyph *g = &g_cache[(start + i) & (GLYPH_CACHE_SIZE - 1)];
        if (!g->used) {
            render_glyph(g, codepoint);
            return g;
        }
        if (g->codepoint == codepoint) return g;
    }
    return NULL;
}

int font_draw(u32 *fb, u32 stride_px, u32 fb_w, u32 fb_h, int x, int y, u32 codepoint, u32 color) {
    Glyph *g = get_glyph(codepoint);
    if (!g) return 0;
    if (!fb || !g->bitmap) return g->advance;

    const u32 cr = color & 0xFF, cg = (color >> 8) & 0xFF, cb = (color >> 16) & 0xFF;

    for (int j = 0; j < g->h; j++) {
        int py = y + g->yoff + j;
        if (py < 0 || py >= (int)fb_h) continue;

        for (int i = 0; i < g->w; i++) {
            int px = x + g->xoff + i;
            if (px < 0 || px >= (int)fb_w) continue;

            u32 a = g->bitmap[j * g->w + i];
            if (!a) continue;

            u32 *dst = &fb[py * stride_px + px];
            u32 d = *dst;
            u32 r = ((d & 0xFF) * (255 - a) + cr * a) / 255;
            u32 gg = (((d >> 8) & 0xFF) * (255 - a) + cg * a) / 255;
            u32 b = (((d >> 16) & 0xFF) * (255 - a) + cb * a) / 255;
            *dst = r | (gg << 8) | (b << 16) | 0xFF000000u;
        }
    }
    return g->advance;
}
