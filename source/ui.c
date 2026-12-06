#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include "ui.h"
#include "font.h"

#define FB_W 1280
#define FB_H 720
#define MARGIN_X 48
#define HEADER_H 72
#define FOOTER_H 60
#define CONTENT_TOP (HEADER_H + 20)
#define CONTENT_BOTTOM (FB_H - FOOTER_H - 12)
#define MAX_ROWS 64
#define LINE_BYTES 1024
#define TAB_GAP 16
#define BADGE_R 13
#define STEP_STATUS_X 620
#define BAR_X (MARGIN_X + STEP_STATUS_X)
#define BAR_W 440
#define BAR_H 14

#define COL(r, g, b) ((u32)(r) | ((u32)(g) << 8) | ((u32)(b) << 16) | 0xFF000000u)
#define BG_COLOR      COL(0x16, 0x18, 0x20)
#define BAR_BG_COLOR  COL(0x22, 0x26, 0x33)
#define BORDER_COLOR  COL(0x33, 0x39, 0x4A)
#define SEL_BG_COLOR  COL(0x2A, 0x36, 0x4C)
#define TRACK_COLOR   COL(0x33, 0x39, 0x4A)
#define TEXT_COLOR    COL(0xEC, 0xEE, 0xF2)
#define MUTED_COLOR   COL(0x8A, 0x93, 0xA6)
#define ACCENT_COLOR  COL(0x4F, 0xC3, 0xF7)
#define GREEN_COLOR   COL(0x6B, 0xD9, 0x8A)
#define YELLOW_COLOR  COL(0xF2, 0xC9, 0x4C)
#define RED_COLOR     COL(0xFF, 0x6B, 0x6B)

const int UI_TABS_GAMES[] = { 760, 920, 0 };
const int UI_TABS_LABEL[] = { 260, 0 };
static const int TABS_STEP[] = { STEP_STATUS_X, 0 };
static const int TABS_NONE[] = { 0 };

typedef struct {
    char text[LINE_BYTES];
    size_t len;
    const int *tabs;
    bool selected;
    int progress;   // 0-100 draws a bar, -1 none
} Line;

static Line g_lines[MAX_ROWS];
static int g_row = 0;
static int g_rows_visible = 16;
static const int *g_tabs = TABS_NONE;
static char g_title[256];
static char g_footer[256];
static char g_footer_right[64];
static Framebuffer g_fb;
static bool g_ready = false;
static int g_last_progress = -1;

PadState g_pad;

// ---------------------------------------------------------------------------
// Text buffer
// ---------------------------------------------------------------------------

void ui_set_tabs(const int *stops) {
    g_tabs = stops ? stops : TABS_NONE;
}

static void line_clear(Line *l) {
    l->len = 0;
    l->text[0] = '\0';
    l->tabs = g_tabs;
    l->selected = false;
    l->progress = -1;
}

static void clear_all(void) {
    for (int i = 0; i < MAX_ROWS; i++) line_clear(&g_lines[i]);
    g_row = 0;
}

static void new_line(void) {
    if (g_row + 1 < MAX_ROWS) {
        g_row++;
    } else {
        memmove(&g_lines[0], &g_lines[1], sizeof(Line) * (MAX_ROWS - 1));
    }
    line_clear(&g_lines[g_row]);
}

static void put_text(const char *s) {
    for (; *s; s++) {
        Line *l = &g_lines[g_row];
        if (*s == '\n') {
            new_line();
        } else if (*s == '\r') {
            line_clear(l);
        } else if (*s == UI_SELECTED[0]) {
            l->selected = true;
        } else {
            if (l->len == 0) l->tabs = g_tabs;
            if (l->len + 1 < LINE_BYTES) {
                l->text[l->len++] = *s;
                l->text[l->len] = '\0';
            }
        }
    }
}

void ui_printf(const char *fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    put_text(buf);
}

int ui_rows_left(void) {
    int used = g_row + (g_lines[g_row].len > 0 ? 1 : 0);
    return g_rows_visible - used;
}

// ---------------------------------------------------------------------------
// Drawing primitives
// ---------------------------------------------------------------------------

static u32 *g_px;
static u32 g_stride;

static void fill_rect(int x, int y, int w, int h, u32 color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > FB_W) w = FB_W - x;
    if (y + h > FB_H) h = FB_H - y;
    for (int j = 0; j < h; j++) {
        u32 *row = &g_px[(y + j) * g_stride + x];
        for (int i = 0; i < w; i++) row[i] = color;
    }
}

static void blend_pixel(int x, int y, u32 color, float a) {
    if (x < 0 || y < 0 || x >= FB_W || y >= FB_H || a <= 0.0f) return;
    if (a > 1.0f) a = 1.0f;
    u32 *dst = &g_px[y * g_stride + x];
    u32 d = *dst;
    u32 r = (u32)((d & 0xFF) * (1 - a) + (color & 0xFF) * a);
    u32 g = (u32)(((d >> 8) & 0xFF) * (1 - a) + ((color >> 8) & 0xFF) * a);
    u32 b = (u32)(((d >> 16) & 0xFF) * (1 - a) + ((color >> 16) & 0xFF) * a);
    *dst = r | (g << 8) | (b << 16) | 0xFF000000u;
}

static void fill_circle(float cx, float cy, float r, u32 color) {
    for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++) {
        for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            blend_pixel(x, y, color, r + 0.5f - sqrtf(dx * dx + dy * dy));
        }
    }
}

static u32 utf8_next(const char **p) {
    const u8 *s = (const u8 *)*p;
    u32 cp;
    int n;

    if (s[0] < 0x80)                { cp = s[0];        n = 1; }
    else if ((s[0] & 0xE0) == 0xC0) { cp = s[0] & 0x1F; n = 2; }
    else if ((s[0] & 0xF0) == 0xE0) { cp = s[0] & 0x0F; n = 3; }
    else if ((s[0] & 0xF8) == 0xF0) { cp = s[0] & 0x07; n = 4; }
    else { *p += 1; return 0xFFFD; }

    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) { *p += i; return 0xFFFD; }
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    *p += n;
    return cp;
}

// Consumes an "\033[<n>m" sequence; returns false if s doesn't start with one.
static bool parse_escape(const char **p, const char *end, int *code) {
    const char *s = *p;
    if (s + 1 >= end || s[0] != '\033' || s[1] != '[') return false;
    s += 2;
    int n = 0;
    while (s < end && *s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0');
    if (s < end && *s == 'm') s++;
    *p = s;
    *code = n;
    return true;
}

static u32 ansi_color(int code, u32 current, u32 base) {
    switch (code) {
        case 0:  return base;
        case 31: return RED_COLOR;
        case 32: return GREEN_COLOR;
        case 33: return YELLOW_COLOR;
        case 36: return ACCENT_COLOR;
        case 37: return TEXT_COLOR;
        case 90: return MUTED_COLOR;
        default: return current;
    }
}

// Baseline that puts the middle of capital letters on center_y.
static int baseline_for_center(int center_y) {
    return center_y + (font_cap_height() + 1) / 2;
}

static int badge_width(void) {
    return 2 * BADGE_R + 2;
}

static void draw_badge(int x, int baseline, char label) {
    float cx = x + BADGE_R, cy = baseline - font_cap_height() / 2.0f;
    fill_circle(cx, cy, BADGE_R, TEXT_COLOR);
    int adv = font_draw(NULL, 0, 0, 0, 0, 0, (u8)label, 0);
    int lb = baseline;
    font_draw(g_px, g_stride, FB_W, FB_H, (int)(cx - adv / 2.0f + 0.5f), lb, (u8)label, BG_COLOR);
}

// One visual unit of text: a badge, a style code or a codepoint. Returns its width.
static int next_unit(const char **s, const char *end, int *code, u32 *cp, char *badge) {
    *code = -1;
    *badge = 0;
    if (parse_escape(s, end, code)) return 0;
    if (**s == BTN_A[0] && *s + 1 < end) {
        *badge = (*s)[1];
        *s += 2;
        return badge_width();
    }
    *cp = utf8_next(s);
    return font_draw(NULL, 0, 0, 0, 0, 0, *cp, 0);
}

static int text_width(const char *s, const char *end) {
    int w = 0, code;
    u32 cp;
    char badge;
    while (s < end) w += next_unit(&s, end, &code, &cp, &badge);
    return w;
}

// Draws [s, end) at x; clips with "..." at limit. Returns the x after the text.
static int draw_text(int x, int baseline, const char *s, const char *end, u32 *color, u32 base, int limit) {
    bool fits = x + text_width(s, end) <= limit;
    int dots = 3 * font_draw(NULL, 0, 0, 0, 0, 0, '.', 0);
    int code;
    u32 cp;
    char badge;

    while (s < end) {
        const char *before = s;
        int w = next_unit(&s, end, &code, &cp, &badge);
        if (code >= 0) {
            *color = ansi_color(code, *color, base);
            continue;
        }
        if (!fits && x + w > limit - dots) {
            for (int i = 0; i < 3; i++) x += font_draw(g_px, g_stride, FB_W, FB_H, x, baseline, '.', *color);
            // Keep colour state consistent for what follows.
            s = before;
            while (s < end) {
                if (next_unit(&s, end, &code, &cp, &badge) == 0 && code >= 0)
                    *color = ansi_color(code, *color, base);
            }
            break;
        }
        if (badge) draw_badge(x, baseline, badge);
        else font_draw(g_px, g_stride, FB_W, FB_H, x, baseline, cp, *color);
        x += w;
    }
    return x;
}

static void draw_cstr(int x, int baseline, const char *s, u32 color, int limit) {
    u32 c = color;
    draw_text(x, baseline, s, s + strlen(s), &c, color, limit);
}

static void draw_line(const Line *l, int top, u32 *color) {
    int row_h = font_line_height();
    int baseline = baseline_for_center(top + row_h / 2);

    if (l->selected) {
        fill_rect(MARGIN_X - 16, top, FB_W - 2 * MARGIN_X + 32, row_h, SEL_BG_COLOR);
        fill_rect(MARGIN_X - 16, top, 4, row_h, ACCENT_COLOR);
    }

    const char *s = l->text;
    const char *end = s + l->len;
    const int *tabs = l->tabs ? l->tabs : TABS_NONE;
    int x = MARGIN_X;
    int field = 0;

    for (;;) {
        const char *fend = memchr(s, '\t', end - s);
        bool has_tab = fend != NULL;
        if (!fend) fend = end;

        int limit = (has_tab && tabs[field]) ? MARGIN_X + tabs[field] - TAB_GAP : FB_W - MARGIN_X;
        if (l->progress >= 0 && limit > BAR_X - TAB_GAP) limit = BAR_X - TAB_GAP;
        x = draw_text(x, baseline, s, fend, color, TEXT_COLOR, limit);

        if (!has_tab) break;
        s = fend + 1;
        if (tabs[field]) {
            int tx = MARGIN_X + tabs[field];
            x = x < tx ? tx : x + TAB_GAP;
            field++;
        } else {
            x += TAB_GAP;
        }
    }

    if (l->progress >= 0) {
        int bar_y = top + row_h / 2 - BAR_H / 2;
        fill_rect(BAR_X, bar_y, BAR_W, BAR_H, TRACK_COLOR);
        fill_rect(BAR_X, bar_y, BAR_W * l->progress / 100, BAR_H, ACCENT_COLOR);
        char pct[8];
        snprintf(pct, sizeof(pct), "%d%%", l->progress);
        draw_cstr(BAR_X + BAR_W + 16, baseline, pct, MUTED_COLOR, FB_W);
    }
}

static void draw_header(void) {
    fill_rect(0, 0, FB_W, HEADER_H, BAR_BG_COLOR);
    fill_rect(0, HEADER_H - 1, FB_W, 1, BORDER_COLOR);
    int baseline = baseline_for_center(HEADER_H / 2);

    const char *version = "v" APP_VERSION;
    int vw = text_width(version, version + strlen(version));
    draw_cstr(FB_W - MARGIN_X - vw, baseline, version, MUTED_COLOR, FB_W);

    const char *app = "VersionForge";
    int x = MARGIN_X;
    u32 c = ACCENT_COLOR;
    x = draw_text(x, baseline, app, app + strlen(app), &c, ACCENT_COLOR, FB_W);
    if (g_title[0]) {
        const char *sep = "   /   ";
        c = MUTED_COLOR;
        x = draw_text(x, baseline, sep, sep + strlen(sep), &c, MUTED_COLOR, FB_W);
        c = TEXT_COLOR;
        draw_text(x, baseline, g_title, g_title + strlen(g_title), &c, TEXT_COLOR, FB_W - MARGIN_X - vw - 32);
    }
}

static void draw_footer(void) {
    fill_rect(0, FB_H - FOOTER_H, FB_W, FOOTER_H, BAR_BG_COLOR);
    fill_rect(0, FB_H - FOOTER_H, FB_W, 1, BORDER_COLOR);
    int baseline = baseline_for_center(FB_H - FOOTER_H / 2);

    int right_w = 0;
    if (g_footer_right[0]) {
        right_w = text_width(g_footer_right, g_footer_right + strlen(g_footer_right));
        draw_cstr(FB_W - MARGIN_X - right_w, baseline, g_footer_right, MUTED_COLOR, FB_W);
    }
    draw_cstr(MARGIN_X, baseline, g_footer, TEXT_COLOR, FB_W - MARGIN_X - right_w - 32);
}

void ui_present(void) {
    if (!g_ready) return;

    u32 stride_bytes = 0;
    g_px = framebufferBegin(&g_fb, &stride_bytes);
    if (!g_px) return;
    g_stride = stride_bytes / sizeof(u32);

    for (u32 x = 0; x < FB_W; x++) g_px[x] = BG_COLOR;
    for (u32 y = 1; y < FB_H; y++) memcpy(&g_px[y * g_stride], g_px, FB_W * sizeof(u32));

    draw_header();

    int used = g_row + (g_lines[g_row].len > 0 || g_lines[g_row].progress >= 0 ? 1 : 0);
    int first = used - g_rows_visible;
    if (first < 0) first = 0;

    for (int r = first; r < used; r++) {
        u32 color = TEXT_COLOR;
        draw_line(&g_lines[r], CONTENT_TOP + (r - first) * font_line_height(), &color);
    }

    draw_footer();
    framebufferEnd(&g_fb);
}

// ---------------------------------------------------------------------------
// Lifecycle and screens
// ---------------------------------------------------------------------------

Result ui_init(void) {
    Result rc = font_init();
    if (R_FAILED(rc)) return rc;

    rc = framebufferCreate(&g_fb, nwindowGetDefault(), FB_W, FB_H, PIXEL_FORMAT_RGBA_8888, 2);
    if (R_FAILED(rc)) {
        font_exit();
        return rc;
    }
    rc = framebufferMakeLinear(&g_fb);
    if (R_FAILED(rc)) {
        framebufferClose(&g_fb);
        font_exit();
        return rc;
    }

    g_rows_visible = (CONTENT_BOTTOM - CONTENT_TOP) / font_line_height();
    clear_all();
    g_ready = true;
    return 0;
}

void ui_exit(void) {
    if (!g_ready) return;
    framebufferClose(&g_fb);
    font_exit();
    g_ready = false;
}

void ui_screen(const char *title) {
    ui_set_tabs(NULL);
    clear_all();
    g_last_progress = -1;
    snprintf(g_title, sizeof(g_title), "%s", title ? title : "");
    g_footer[0] = g_footer_right[0] = '\0';
}

void ui_footer(const char *hints, const char *right) {
    snprintf(g_footer, sizeof(g_footer), "%s", hints ? hints : "");
    snprintf(g_footer_right, sizeof(g_footer_right), "%s", right ? right : "");
}

void ui_text(const char *msg)    { ui_printf("%s\n", msg); }
void ui_note(const char *msg)    { ui_printf(COLOR_MUTED "%s" COLOR_RESET "\n", msg); }
void ui_warn(const char *msg)    { ui_printf(COLOR_YELLOW "%s" COLOR_RESET "\n", msg); }
void ui_error(const char *msg)   { ui_printf(COLOR_RED "%s" COLOR_RESET "\n", msg); }
void ui_success(const char *msg) { ui_printf(COLOR_GREEN "%s" COLOR_RESET "\n", msg); }

void ui_error_code(Result rc) {
    ui_printf(COLOR_MUTED "Error code: %04u-%04u" COLOR_RESET "\n", 2000 + R_MODULE(rc), R_DESCRIPTION(rc));
}

// ---------------------------------------------------------------------------
// Steps and progress
// ---------------------------------------------------------------------------

static void step_line(const char *label, const char *status) {
    const int *saved = g_tabs;
    ui_set_tabs(TABS_STEP);
    ui_printf("\r%s\t%s", label, status);
    ui_set_tabs(saved);
}

void ui_step_start(const char *label) {
    g_last_progress = -1;
    step_line(label, COLOR_MUTED "Working..." COLOR_RESET);
    ui_present();
}

void ui_progress(const char *label, u64 current, u64 total) {
    if (total == 0) return;
    int pct = (int)((current * 100) / total);
    if (pct > 100) pct = 100;
    // Presenting waits for vsync, so only redraw when the percentage moves.
    if (pct == g_last_progress) return;
    g_last_progress = pct;

    ui_printf("\r%s", label);
    g_lines[g_row].progress = pct;
    ui_present();
}

void ui_step_done(const char *label, bool ok) {
    g_last_progress = -1;
    step_line(label, ok ? COLOR_GREEN "Done" COLOR_RESET : COLOR_RED "Failed" COLOR_RESET);
    ui_printf("\n");
    ui_present();
}

void ui_format_size(u64 bytes, char *out, size_t out_size) {
    const double kb = 1024.0, mb = kb * 1024, gb = mb * 1024;
    if (bytes >= gb)      snprintf(out, out_size, "%.1f GB", bytes / gb);
    else if (bytes >= mb) snprintf(out, out_size, "%.0f MB", bytes / mb);
    else                  snprintf(out, out_size, "%.0f KB", bytes / kb);
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

static u64 wait_buttons(u64 mask) {
    ui_present();
    while (appletMainLoop()) {
        padUpdate(&g_pad);
        u64 down = padGetButtonsDown(&g_pad) & mask;
        if (down) return down;
        svcSleepThread(16000000);
    }
    return 0;
}

int ui_confirm(const char *yes_label, const char *no_label) {
    char hints[128];
    snprintf(hints, sizeof(hints), BTN_A " %s      " BTN_B " %s", yes_label, no_label);
    ui_footer(hints, NULL);
    return (wait_buttons(HidNpadButton_A | HidNpadButton_B) & HidNpadButton_A) ? 1 : 0;
}

void ui_wait_ok(void) {
    ui_footer(BTN_A " OK", NULL);
    wait_buttons(HidNpadButton_A | HidNpadButton_B | HidNpadButton_Plus);
}
