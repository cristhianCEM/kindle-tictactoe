#include "sk_gfx.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb/stb_truetype.h"

#define SK_TILE_SIZE  16
#define SK_GLYPH_MAX  320

typedef struct {
    bool used;
    uint32_t codepoint;
    int px_h;
    bool bold;
    uint64_t stamp;
    int w;
    int h;
    int xoff;
    int yoff;
    int advance;
    uint8_t *alpha;
} SK_Glyph;

static struct {
    bool ready;
    stbtt_fontinfo info;
    uint64_t clock;
    SK_Glyph cache[SK_GLYPH_MAX];
} g_font;

/* ---------- Canvas lifecycle & dirty diff ---------- */

bool sk_canvas_init(SK_Canvas *c, int w, int h) {
    memset(c, 0, sizeof(*c));
    c->w = w;
    c->h = h;
    c->tiles_x = (w + SK_TILE_SIZE - 1) / SK_TILE_SIZE;
    c->tiles_y = (h + SK_TILE_SIZE - 1) / SK_TILE_SIZE;
    size_t px = (size_t)w * (size_t)h;
    c->curr = (uint8_t *)malloc(px);
    c->prev = (uint8_t *)malloc(px);
    c->dirty = (uint8_t *)calloc((size_t)c->tiles_x * (size_t)c->tiles_y, 1);
    if (!c->curr || !c->prev || !c->dirty) {
        sk_canvas_free(c);
        return false;
    }
    memset(c->curr, 0xFF, px);
    memset(c->prev, 0xFF, px);
    c->force_full = true;
    return true;
}

void sk_canvas_free(SK_Canvas *c) {
    free(c->curr);
    free(c->prev);
    free(c->dirty);
    memset(c, 0, sizeof(*c));
}

void sk_canvas_invalidate(SK_Canvas *c) {
    c->force_full = true;
}

int sk_canvas_diff(SK_Canvas *c, SK_Rect *out_rects, int max_rects) {
    if (!c->curr || !c->prev || !out_rects || max_rects <= 0) return 0;

    if (c->force_full) {
        memcpy(c->prev, c->curr, (size_t)c->w * (size_t)c->h);
        c->force_full = false;
        out_rects[0].x = 0;
        out_rects[0].y = 0;
        out_rects[0].w = c->w;
        out_rects[0].h = c->h;
        return 1;
    }

    int tx_n = c->tiles_x;
    int ty_n = c->tiles_y;
    int any = 0;

    for (int ty = 0; ty < ty_n; ty++) {
        int y0 = ty * SK_TILE_SIZE;
        int y1 = y0 + SK_TILE_SIZE;
        if (y1 > c->h) y1 = c->h;
        for (int tx = 0; tx < tx_n; tx++) {
            int x0 = tx * SK_TILE_SIZE;
            int x1 = x0 + SK_TILE_SIZE;
            if (x1 > c->w) x1 = c->w;
            int span = x1 - x0;
            uint8_t d = 0;
            for (int y = y0; y < y1; y++) {
                size_t off = (size_t)y * (size_t)c->w + (size_t)x0;
                if (memcmp(c->curr + off, c->prev + off, (size_t)span) != 0) {
                    d = 1;
                    break;
                }
            }
            c->dirty[ty * tx_n + tx] = d;
            if (d) {
                any = 1;
                for (int y = y0; y < y1; y++) {
                    size_t off = (size_t)y * (size_t)c->w + (size_t)x0;
                    memcpy(c->prev + off, c->curr + off, (size_t)span);
                }
            }
        }
    }
    if (!any) return 0;

    /* Greedy merge of adjacent dirty tiles into clean minimal bounding rects */
    int n_rects = 0;
    for (int ty = 0; ty < ty_n; ty++) {
        for (int tx = 0; tx < tx_n; tx++) {
            if (!c->dirty[ty * tx_n + tx]) continue;
            int rx0 = tx, rx1 = tx, ry0 = ty, ry1 = ty;

            /* Expand horizontally while dirty */
            while (rx1 + 1 < tx_n && c->dirty[ty * tx_n + (rx1 + 1)]) {
                rx1++;
            }
            /* Expand vertically while entire row span is dirty */
            while (ry1 + 1 < ty_n) {
                bool ok = true;
                for (int k = rx0; k <= rx1; k++) {
                    if (!c->dirty[(ry1 + 1) * tx_n + k]) { ok = false; break; }
                }
                if (!ok) break;
                ry1++;
            }
            for (int yy = ry0; yy <= ry1; yy++) {
                for (int xx = rx0; xx <= rx1; xx++) {
                    c->dirty[yy * tx_n + xx] = 0;
                }
            }

            SK_Rect nr;
            nr.x = rx0 * SK_TILE_SIZE;
            nr.y = ry0 * SK_TILE_SIZE;
            nr.w = (rx1 + 1) * SK_TILE_SIZE - nr.x;
            nr.h = (ry1 + 1) * SK_TILE_SIZE - nr.y;
            if (nr.x + nr.w > c->w) nr.w = c->w - nr.x;
            if (nr.y + nr.h > c->h) nr.h = c->h - nr.y;

            if (n_rects < max_rects) {
                out_rects[n_rects++] = nr;
            } else {
                /* Merge into smallest-area-increase existing rect */
                int best = 0;
                int64_t best_cost = 1LL << 60;
                for (int i = 0; i < n_rects; i++) {
                    SK_Rect a = out_rects[i];
                    int mx0 = (a.x < nr.x) ? a.x : nr.x;
                    int my0 = (a.y < nr.y) ? a.y : nr.y;
                    int mx1 = ((a.x + a.w) > (nr.x + nr.w)) ? (a.x + a.w) : (nr.x + nr.w);
                    int my1 = ((a.y + a.h) > (nr.y + nr.h)) ? (a.y + a.h) : (nr.y + nr.h);
                    int64_t cost = (int64_t)(mx1 - mx0) * (my1 - my0) - (int64_t)a.w * a.h;
                    if (cost < best_cost) { best_cost = cost; best = i; }
                }
                SK_Rect *a = &out_rects[best];
                int mx0 = (a->x < nr.x) ? a->x : nr.x;
                int my0 = (a->y < nr.y) ? a->y : nr.y;
                int mx1 = ((a->x + a->w) > (nr.x + nr.w)) ? (a->x + a->w) : (nr.x + nr.w);
                int my1 = ((a->y + a->h) > (nr.y + nr.h)) ? (a->y + a->h) : (nr.y + nr.h);
                a->x = mx0; a->y = my0; a->w = mx1 - mx0; a->h = my1 - my0;
            }
        }
    }

    /* Second pass: merge overlapping or touching rects (reduces EPDC refresh calls) */
    bool merged = true;
    while (merged && n_rects > 1) {
        merged = false;
        for (int i = 0; i < n_rects && !merged; i++) {
            for (int j = i + 1; j < n_rects; j++) {
                SK_Rect a = out_rects[i], b = out_rects[j];
                bool touch = !(a.x + a.w + 8 < b.x || b.x + b.w + 8 < a.x ||
                               a.y + a.h + 8 < b.y || b.y + b.h + 8 < a.y);
                if (touch) {
                    int mx0 = (a.x < b.x) ? a.x : b.x;
                    int my0 = (a.y < b.y) ? a.y : b.y;
                    int mx1 = ((a.x + a.w) > (b.x + b.w)) ? (a.x + a.w) : (b.x + b.w);
                    int my1 = ((a.y + a.h) > (b.y + b.h)) ? (a.y + a.h) : (b.y + b.h);
                    int64_t union_area = (int64_t)(mx1 - mx0) * (my1 - my0);
                    int64_t sum_area = (int64_t)a.w * a.h + (int64_t)b.w * b.h;
                    if (union_area <= sum_area + sum_area / 2 + 8000) {
                        out_rects[i].x = mx0;
                        out_rects[i].y = my0;
                        out_rects[i].w = mx1 - mx0;
                        out_rects[i].h = my1 - my0;
                        out_rects[j] = out_rects[n_rects - 1];
                        n_rects--;
                        merged = true;
                        break;
                    }
                }
            }
        }
    }

    return n_rects;
}

/* ---------- Font subsystem ---------- */

bool sk_font_init(const uint8_t *ttf_data, int ttf_size) {
    (void)ttf_size;
    sk_font_shutdown();
    if (!ttf_data) return false;
    int offset = stbtt_GetFontOffsetForIndex(ttf_data, 0);
    if (offset < 0) return false;
    if (!stbtt_InitFont(&g_font.info, ttf_data, offset)) return false;
    g_font.ready = true;
    return true;
}

void sk_font_shutdown(void) {
    for (int i = 0; i < SK_GLYPH_MAX; i++) {
        free(g_font.cache[i].alpha);
        g_font.cache[i].alpha = NULL;
        g_font.cache[i].used = false;
    }
    g_font.ready = false;
    g_font.clock = 0;
}

static uint32_t utf8_next(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    if (!*s) return 0;
    uint32_t cp = *s++;
    if (cp < 0x80) {
        *p = (const char *)s;
        return cp;
    } else if ((cp & 0xE0) == 0xC0 && s[0]) {
        cp = ((cp & 0x1F) << 6) | (s[0] & 0x3F);
        *p = (const char *)(s + 1);
        return cp;
    } else if ((cp & 0xF0) == 0xE0 && s[0] && s[1]) {
        cp = ((cp & 0x0F) << 12) | ((uint32_t)(s[0] & 0x3F) << 6) | (s[1] & 0x3F);
        *p = (const char *)(s + 2);
        return cp;
    } else if ((cp & 0xF8) == 0xF0 && s[0] && s[1] && s[2]) {
        cp = ((cp & 0x07) << 18) | ((uint32_t)(s[0] & 0x3F) << 12) |
             ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        *p = (const char *)(s + 3);
        return cp;
    }
    *p = (const char *)s;
    return '?';
}

/* Proportional stroke thickening for crisp printed-book bold clues */
static uint8_t *dilate_bold(const uint8_t *src, int w, int h, int pad, int *out_w, int *out_h) {
    int nw = w + pad * 2;
    int nh = h + pad * 2;
    uint8_t *dst = (uint8_t *)calloc((size_t)nw * (size_t)nh, 1);
    if (!dst) { *out_w = 0; *out_h = 0; return NULL; }

    float r = (float)pad;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint8_t v = src[y * w + x];
            if (v == 0) continue;
            int dy0 = -pad, dy1 = pad;
            for (int dy = dy0; dy <= dy1; dy++) {
                for (int dx = -pad; dx <= pad; dx++) {
                    float d = sqrtf((float)(dx * dx + dy * dy));
                    if (d > r + 0.35f) continue;
                    /* Strong solid horizontal stem bias, gentler vertical thickening */
                    float wgt = 1.0f;
                    if (d > 0.0f) {
                        float vertical_penalty = (float)abs(dy) * 0.18f;
                        wgt = 1.0f - ((d / (r + 0.6f)) * 0.25f) - vertical_penalty;
                        if (wgt < 0.0f) continue;
                        if (wgt > 1.0f) wgt = 1.0f;
                    }
                    int val = (int)((float)v * wgt);
                    int tx = x + pad + dx;
                    int ty = y + pad + dy;
                    uint8_t *cell = &dst[ty * nw + tx];
                    if (val > *cell) *cell = (uint8_t)val;
                }
            }
        }
    }
    *out_w = nw;
    *out_h = nh;
    return dst;
}

static const SK_Glyph *get_glyph(uint32_t cp, int px_h, bool bold) {
    if (!g_font.ready) return NULL;
    if (px_h < 6) px_h = 6;
    g_font.clock++;

    int empty_idx = -1;
    int lru_idx = 0;
    uint64_t lru_stamp = g_font.cache[0].stamp;

    for (int i = 0; i < SK_GLYPH_MAX; i++) {
        SK_Glyph *g = &g_font.cache[i];
        if (g->used && g->codepoint == cp && g->px_h == px_h && g->bold == bold) {
            g->stamp = g_font.clock;
            return g;
        }
        if (!g->used && empty_idx < 0) empty_idx = i;
        if (g->stamp < lru_stamp) { lru_stamp = g->stamp; lru_idx = i; }
    }

    int slot = (empty_idx >= 0) ? empty_idx : lru_idx;
    SK_Glyph *g = &g_font.cache[slot];
    free(g->alpha);
    memset(g, 0, sizeof(*g));

    float scale = stbtt_ScaleForPixelHeight(&g_font.info, (float)px_h);
    int glyph_idx = stbtt_FindGlyphIndex(&g_font.info, (int)cp);
    if (glyph_idx == 0 && cp != ' ') {
        glyph_idx = stbtt_FindGlyphIndex(&g_font.info, '?');
    }

    int adv = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(&g_font.info, glyph_idx, &adv, &lsb);
    g->advance = (int)lroundf((float)adv * scale);

    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetGlyphBitmapBox(&g_font.info, glyph_idx, scale, scale, &x0, &y0, &x1, &y1);
    int gw = x1 - x0;
    int gh = y1 - y0;

    if (gw > 0 && gh > 0) {
        uint8_t *raw = (uint8_t *)calloc((size_t)gw * (size_t)gh, 1);
        if (raw) {
            stbtt_MakeGlyphBitmap(&g_font.info, raw, gw, gh, gw, scale, scale, glyph_idx);
            if (bold && px_h >= 16) {
                int pad = px_h / 32;
                if (pad < 1) pad = 1;
                if (pad > 3) pad = 3;
                int bw = 0, bh = 0;
                uint8_t *bmap = dilate_bold(raw, gw, gh, pad, &bw, &bh);
                free(raw);
                g->alpha = bmap;
                g->w = bw;
                g->h = bh;
                g->xoff = x0 - pad;
                g->yoff = y0 - pad;
                g->advance += pad;
            } else {
                g->alpha = raw;
                g->w = gw;
                g->h = gh;
                g->xoff = x0;
                g->yoff = y0;
            }
        }
    }

    g->used = true;
    g->codepoint = cp;
    g->px_h = px_h;
    g->bold = bold;
    g->stamp = g_font.clock;
    return g;
}

/* ---------- Drawing primitives ---------- */

void sk_clear(SK_Canvas *c, uint8_t gray) {
    memset(c->curr, gray, (size_t)c->w * (size_t)c->h);
}

void sk_blend_px(SK_Canvas *c, int x, int y, uint8_t fg, uint8_t alpha) {
    if ((unsigned)x >= (unsigned)c->w || (unsigned)y >= (unsigned)c->h || alpha == 0) return;
    uint8_t *dst = &c->curr[(size_t)y * (size_t)c->w + (size_t)x];
    if (alpha >= 255) {
        *dst = fg;
    } else {
        uint32_t bg = *dst;
        *dst = (uint8_t)((bg * (255u - alpha) + (uint32_t)fg * alpha + 127u) / 255u);
    }
}

void sk_fill_rect(SK_Canvas *c, int x, int y, int w, int h, uint8_t gray) {
    if (w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->w ? c->w : x + w;
    int y1 = y + h > c->h ? c->h : y + h;
    if (x0 >= x1 || y0 >= y1) return;
    for (int yy = y0; yy < y1; yy++) {
        memset(c->curr + (size_t)yy * (size_t)c->w + (size_t)x0, gray, (size_t)(x1 - x0));
    }
}

void sk_rect_outline(SK_Canvas *c, int x, int y, int w, int h, int t, uint8_t gray) {
    if (t <= 0 || w <= 0 || h <= 0) return;
    sk_fill_rect(c, x, y, w, t, gray);
    sk_fill_rect(c, x, y + h - t, w, t, gray);
    sk_fill_rect(c, x, y, t, h, gray);
    sk_fill_rect(c, x + w - t, y, t, h, gray);
}

static inline float clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static float sd_round_box(float px, float py, float bx, float by, float r) {
    float dx = fabsf(px) - bx;
    float dy = fabsf(py) - by;
    float ox = dx > 0.0f ? dx : 0.0f;
    float oy = dy > 0.0f ? dy : 0.0f;
    float inside = (dx > dy ? dx : dy);
    if (inside > 0.0f) inside = 0.0f;
    return sqrtf(ox * ox + oy * oy) + inside - r;
}

void sk_fill_round_rect(SK_Canvas *c, int x, int y, int w, int h, int radius, uint8_t gray) {
    if (w <= 0 || h <= 0) return;
    int max_r = (w < h ? w : h) / 2;
    if (radius > max_r) radius = max_r;
    if (radius <= 0) { sk_fill_rect(c, x, y, w, h, gray); return; }

    /* Fast solid interior */
    sk_fill_rect(c, x + radius, y, w - 2 * radius, h, gray);
    sk_fill_rect(c, x, y + radius, radius, h - 2 * radius, gray);
    sk_fill_rect(c, x + w - radius, y + radius, radius, h - 2 * radius, gray);

    /* Anti-aliased 4 corners */
    float cx = (float)x + (float)w * 0.5f;
    float cy = (float)y + (float)h * 0.5f;
    float bx = (float)w * 0.5f - (float)radius;
    float by = (float)h * 0.5f - (float)radius;
    float rf = (float)radius;

    int x_ranges[2][2] = { { x, x + radius }, { x + w - radius, x + w } };
    int y_ranges[2][2] = { { y, y + radius }, { y + h - radius, y + h } };

    for (int yr = 0; yr < 2; yr++) {
        for (int xr = 0; xr < 2; xr++) {
            for (int yy = y_ranges[yr][0]; yy < y_ranges[yr][1]; yy++) {
                for (int xx = x_ranges[xr][0]; xx < x_ranges[xr][1]; xx++) {
                    float d = sd_round_box((float)xx + 0.5f - cx, (float)yy + 0.5f - cy, bx, by, rf);
                    float a = clamp01(0.5f - d);
                    if (a > 0.0f) sk_blend_px(c, xx, yy, gray, (uint8_t)lroundf(a * 255.0f));
                }
            }
        }
    }
}

void sk_round_rect_outline(SK_Canvas *c, int x, int y, int w, int h, int radius, int t, uint8_t gray) {
    if (w <= 0 || h <= 0 || t <= 0) return;
    int max_r = (w < h ? w : h) / 2;
    if (radius > max_r) radius = max_r;
    if (radius <= 0) { sk_rect_outline(c, x, y, w, h, t, gray); return; }

    /* Straight edge spans */
    sk_fill_rect(c, x + radius, y, w - 2 * radius, t, gray);
    sk_fill_rect(c, x + radius, y + h - t, w - 2 * radius, t, gray);
    sk_fill_rect(c, x, y + radius, t, h - 2 * radius, gray);
    sk_fill_rect(c, x + w - t, y + radius, t, h - 2 * radius, gray);

    float cx = (float)x + (float)w * 0.5f;
    float cy = (float)y + (float)h * 0.5f;
    float bx = (float)w * 0.5f - (float)radius;
    float by = (float)h * 0.5f - (float)radius;
    float rf = (float)radius;
    float tf = (float)t;
    int pad = radius + t;
    if (pad > w / 2) pad = w / 2;
    if (pad > h / 2) pad = h / 2;

    int x_ranges[2][2] = { { x, x + pad }, { x + w - pad, x + w } };
    int y_ranges[2][2] = { { y, y + pad }, { y + h - pad, y + h } };

    for (int yr = 0; yr < 2; yr++) {
        for (int xr = 0; xr < 2; xr++) {
            for (int yy = y_ranges[yr][0]; yy < y_ranges[yr][1]; yy++) {
                for (int xx = x_ranges[xr][0]; xx < x_ranges[xr][1]; xx++) {
                    float d = sd_round_box((float)xx + 0.5f - cx, (float)yy + 0.5f - cy, bx, by, rf);
                    float outer_a = clamp01(0.5f - d);
                    float inner_a = clamp01(0.5f - (d + tf));
                    float a = outer_a - inner_a;
                    if (a > 0.0f) sk_blend_px(c, xx, yy, gray, (uint8_t)lroundf(a * 255.0f));
                }
            }
        }
    }
}

void sk_round_rect_dashed(SK_Canvas *c, int x, int y, int w, int h, int radius, int t, int dash, uint8_t gray) {
    if (dash < 2) dash = 2;
    int period = dash * 2;
    int x0 = x + radius + 2, x1 = x + w - radius - 2;
    int y0 = y + radius + 2, y1 = y + h - radius - 2;
    for (int xx = x0; xx < x1; xx++) {
        if (((xx - x0) % period) < dash) {
            sk_fill_rect(c, xx, y, 1, t, gray);
            sk_fill_rect(c, xx, y + h - t, 1, t, gray);
        }
    }
    for (int yy = y0; yy < y1; yy++) {
        if (((yy - y0) % period) < dash) {
            sk_fill_rect(c, x, yy, t, 1, gray);
            sk_fill_rect(c, x + w - t, yy, t, 1, gray);
        }
    }
    /* Solid crisp quarter-corner brackets (zero overlap with dashed spans) */
    int cs = radius + 1;
    if (cs > 2) {
        sk_fill_rect(c, x, y, cs, t, gray);
        sk_fill_rect(c, x, y, t, cs, gray);
        sk_fill_rect(c, x + w - cs, y, cs, t, gray);
        sk_fill_rect(c, x + w - t, y, t, cs, gray);
        sk_fill_rect(c, x, y + h - t, cs, t, gray);
        sk_fill_rect(c, x, y + h - cs, t, cs, gray);
        sk_fill_rect(c, x + w - cs, y + h - t, cs, t, gray);
        sk_fill_rect(c, x + w - t, y + h - cs, t, cs, gray);
    }
}

void sk_fill_circle(SK_Canvas *c, int cx, int cy, int r, uint8_t gray) {
    if (r <= 0) return;
    float rf = (float)r;
    float outer = rf + 0.5f;
    float inner = rf - 0.5f;
    float outer2 = outer * outer;
    float inner2 = (inner > 0.0f) ? inner * inner : 0.0f;

    int y0 = cy - r - 1; if (y0 < 0) y0 = 0;
    int y1 = cy + r + 1; if (y1 >= c->h) y1 = c->h - 1;
    int x0 = cx - r - 1; if (x0 < 0) x0 = 0;
    int x1 = cx + r + 1; if (x1 >= c->w) x1 = c->w - 1;

    for (int yy = y0; yy <= y1; yy++) {
        float dy = (float)yy + 0.5f - (float)cy;
        float dy2 = dy * dy;
        uint8_t *row = c->curr + (size_t)yy * (size_t)c->w;
        for (int xx = x0; xx <= x1; xx++) {
            float dx = (float)xx + 0.5f - (float)cx;
            float d2 = dx * dx + dy2;
            if (d2 >= outer2) continue;
            if (d2 <= inner2) { row[xx] = gray; continue; }
            float a = clamp01(outer - sqrtf(d2));
            if (a > 0.0f) {
                uint32_t bg = row[xx];
                uint32_t al = (uint32_t)lroundf(a * 255.0f);
                row[xx] = (uint8_t)((bg * (255u - al) + (uint32_t)gray * al + 127u) / 255u);
            }
        }
    }
}

void sk_circle_outline(SK_Canvas *c, int cx, int cy, int r, int t, uint8_t gray) {
    if (r <= 0 || t <= 0) return;
    float rf = (float)r;
    float tf = (float)t;
    float outer = rf + 0.5f;
    float outer_in = rf - 0.5f;
    float inner_out = rf - tf + 0.5f;
    float inner = rf - tf - 0.5f;
    float outer2 = outer * outer;
    float outer_in2 = (outer_in > 0.0f) ? outer_in * outer_in : 0.0f;
    float inner_out2 = (inner_out > 0.0f) ? inner_out * inner_out : -1.0f;
    float inner2 = (inner > 0.0f) ? inner * inner : -1.0f;

    int y0 = cy - r - 2; if (y0 < 0) y0 = 0;
    int y1 = cy + r + 2; if (y1 >= c->h) y1 = c->h - 1;
    int x0 = cx - r - 2; if (x0 < 0) x0 = 0;
    int x1 = cx + r + 2; if (x1 >= c->w) x1 = c->w - 1;

    for (int yy = y0; yy <= y1; yy++) {
        float dy = (float)yy + 0.5f - (float)cy;
        float dy2 = dy * dy;
        uint8_t *row = c->curr + (size_t)yy * (size_t)c->w;
        for (int xx = x0; xx <= x1; xx++) {
            float dx = (float)xx + 0.5f - (float)cx;
            float d2 = dx * dx + dy2;
            if (d2 >= outer2 || d2 <= inner2) continue;
            if (d2 <= outer_in2 && d2 >= inner_out2) { row[xx] = gray; continue; }
            float d = sqrtf(d2);
            float a = clamp01(outer - d) - clamp01(inner_out - d);
            if (a > 0.0f) {
                uint32_t bg = row[xx];
                uint32_t al = (uint32_t)lroundf(a * 255.0f);
                row[xx] = (uint8_t)((bg * (255u - al) + (uint32_t)gray * al + 127u) / 255u);
            }
        }
    }
}

void sk_line_aa(SK_Canvas *c, float x0, float y0, float x1, float y1, float width, uint8_t gray) {
    float r = width * 0.5f;
    float outer = r + 0.5f;
    float inner = r - 0.5f;
    float outer2 = outer * outer;
    float inner2 = (inner > 0.0f) ? inner * inner : 0.0f;

    int minx = (int)floorf((x0 < x1 ? x0 : x1) - r - 1.5f);
    int maxx = (int)ceilf((x0 > x1 ? x0 : x1) + r + 1.5f);
    int miny = (int)floorf((y0 < y1 ? y0 : y1) - r - 1.5f);
    int maxy = (int)ceilf((y0 > y1 ? y0 : y1) + r + 1.5f);
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= c->w) maxx = c->w - 1;
    if (maxy >= c->h) maxy = c->h - 1;

    float vx = x1 - x0, vy = y1 - y0;
    float vlen2 = vx * vx + vy * vy;
    float inv_vlen2 = (vlen2 > 1e-6f) ? (1.0f / vlen2) : 0.0f;

    for (int yy = miny; yy <= maxy; yy++) {
        float py = (float)yy + 0.5f;
        float dy0 = (py - y0) * vy;
        uint8_t *row = c->curr + (size_t)yy * (size_t)c->w;
        for (int xx = minx; xx <= maxx; xx++) {
            float px = (float)xx + 0.5f;
            float t = ((px - x0) * vx + dy0) * inv_vlen2;
            if (t < 0.0f) t = 0.0f;
            else if (t > 1.0f) t = 1.0f;
            float cx = x0 + t * vx;
            float cy = y0 + t * vy;
            float dx = px - cx;
            float dy = py - cy;
            float d2 = dx * dx + dy * dy;
            if (d2 >= outer2) continue;
            if (d2 <= inner2) { row[xx] = gray; continue; }
            float a = clamp01(outer - sqrtf(d2));
            if (a > 0.0f) {
                uint32_t bg = row[xx];
                uint32_t al = (uint32_t)lroundf(a * 255.0f);
                row[xx] = (uint8_t)((bg * (255u - al) + (uint32_t)gray * al + 127u) / 255u);
            }
        }
    }
}

static float edge_fn(float ax, float ay, float bx, float by, float px, float py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

void sk_fill_triangle(SK_Canvas *c, int x0, int y0, int x1, int y1, int x2, int y2, uint8_t gray) {
    int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    int maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    int maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    float area = edge_fn((float)x0, (float)y0, (float)x1, (float)y1, (float)x2, (float)y2);
    float sgn = (area >= 0.0f) ? 1.0f : -1.0f;

    for (int yy = miny; yy <= maxy; yy++) {
        for (int xx = minx; xx <= maxx; xx++) {
            float px = (float)xx + 0.5f;
            float py = (float)yy + 0.5f;
            float e0 = sgn * edge_fn((float)x0, (float)y0, (float)x1, (float)y1, px, py);
            float e1 = sgn * edge_fn((float)x1, (float)y1, (float)x2, (float)y2, px, py);
            float e2 = sgn * edge_fn((float)x2, (float)y2, (float)x0, (float)y0, px, py);
            if (e0 >= 0.0f && e1 >= 0.0f && e2 >= 0.0f) {
                sk_blend_px(c, xx, yy, gray, 255);
            }
        }
    }
}

void sk_fill_dots(SK_Canvas *c, int x, int y, int w, int h, int spacing, int dot_sz, uint8_t gray) {
    if (spacing < 2) spacing = 2;
    if (dot_sz < 1) dot_sz = 1;
    for (int yy = y + spacing / 2; yy < y + h - 1; yy += spacing) {
        for (int xx = x + spacing / 2; xx < x + w - 1; xx += spacing) {
            sk_fill_rect(c, xx, yy, dot_sz, dot_sz, gray);
        }
    }
}

void sk_fill_hatch(SK_Canvas *c, int x, int y, int w, int h, int spacing, uint8_t gray) {
    if (spacing < 3) spacing = 3;
    for (int yy = y; yy < y + h; yy++) {
        for (int xx = x; xx < x + w; xx++) {
            if (((xx - x) + (yy - y)) % spacing == 0) {
                sk_blend_px(c, xx, yy, gray, 255);
            }
        }
    }
}

/* ---------- Vector UI icons ---------- */

void sk_draw_icon(SK_Canvas *c, SK_Icon icon, int x, int y, int size, uint8_t gray) {
    float s = (float)size;
    float w = s * 0.11f;
    if (w < 1.8f) w = 1.8f;
    float cx = (float)x + s * 0.5f;
    float cy = (float)y + s * 0.5f;

    switch (icon) {
        case SK_ICON_UNDO:
            sk_line_aa(c, x + s * 0.22f, y + s * 0.36f, x + s * 0.68f, y + s * 0.36f, w, gray);
            sk_line_aa(c, x + s * 0.68f, y + s * 0.36f, x + s * 0.78f, y + s * 0.46f, w, gray);
            sk_line_aa(c, x + s * 0.78f, y + s * 0.46f, x + s * 0.78f, y + s * 0.66f, w, gray);
            sk_line_aa(c, x + s * 0.78f, y + s * 0.66f, x + s * 0.68f, y + s * 0.76f, w, gray);
            sk_line_aa(c, x + s * 0.68f, y + s * 0.76f, x + s * 0.34f, y + s * 0.76f, w, gray);
            sk_line_aa(c, x + s * 0.20f, y + s * 0.36f, x + s * 0.38f, y + s * 0.18f, w, gray);
            sk_line_aa(c, x + s * 0.20f, y + s * 0.36f, x + s * 0.38f, y + s * 0.54f, w, gray);
            break;

        case SK_ICON_ERASE:
            sk_line_aa(c, x + s * 0.22f, y + s * 0.62f, x + s * 0.58f, y + s * 0.22f, w, gray);
            sk_line_aa(c, x + s * 0.58f, y + s * 0.22f, x + s * 0.80f, y + s * 0.42f, w, gray);
            sk_line_aa(c, x + s * 0.80f, y + s * 0.42f, x + s * 0.46f, y + s * 0.80f, w, gray);
            sk_line_aa(c, x + s * 0.46f, y + s * 0.80f, x + s * 0.22f, y + s * 0.62f, w, gray);
            sk_line_aa(c, x + s * 0.36f, y + s * 0.46f, x + s * 0.58f, y + s * 0.66f, w * 0.9f, gray);
            sk_line_aa(c, x + s * 0.20f, y + s * 0.82f, x + s * 0.82f, y + s * 0.82f, w, gray);
            break;

        case SK_ICON_PENCIL:
            sk_line_aa(c, x + s * 0.24f, y + s * 0.76f, x + s * 0.66f, y + s * 0.22f, w, gray);
            sk_line_aa(c, x + s * 0.36f, y + s * 0.84f, x + s * 0.78f, y + s * 0.30f, w, gray);
            sk_line_aa(c, x + s * 0.66f, y + s * 0.22f, x + s * 0.78f, y + s * 0.30f, w, gray);
            sk_line_aa(c, x + s * 0.24f, y + s * 0.76f, x + s * 0.36f, y + s * 0.84f, w * 0.9f, gray);
            sk_line_aa(c, x + s * 0.24f, y + s * 0.76f, x + s * 0.18f, y + s * 0.88f, w * 0.9f, gray);
            sk_line_aa(c, x + s * 0.36f, y + s * 0.84f, x + s * 0.18f, y + s * 0.88f, w * 0.9f, gray);
            break;

        case SK_ICON_AUTO: {
            /* 3x3 mini-grid representing automatic corner guides */
            int pad = (int)(s * 0.16f);
            int g = size - 2 * pad;
            int t = (int)(w * 0.85f); if (t < 1) t = 1;
            int cell = g / 3;
            for (int r = 0; r < 3; r++) {
                for (int col = 0; col < 3; col++) {
                    if ((r + col) % 2 == 0) {
                        sk_fill_rect(c, x + pad + col * cell + t, y + pad + r * cell + t,
                                     cell - t * 2 + 1, cell - t * 2 + 1, gray);
                    } else {
                        sk_rect_outline(c, x + pad + col * cell + 1, y + pad + r * cell + 1,
                                        cell - 1, cell - 1, 1, gray);
                    }
                }
            }
            break;
        }

        case SK_ICON_HINT:
            sk_circle_outline(c, (int)cx, (int)(y + s * 0.40f), (int)(s * 0.25f), (int)ceilf(w), gray);
            sk_line_aa(c, cx - s * 0.12f, y + s * 0.72f, cx + s * 0.12f, y + s * 0.72f, w, gray);
            sk_line_aa(c, cx - s * 0.10f, y + s * 0.84f, cx + s * 0.10f, y + s * 0.84f, w, gray);
            sk_line_aa(c, cx, y + s * 0.06f, cx, y + s * 0.12f, w * 0.8f, gray);
            sk_line_aa(c, x + s * 0.12f, y + s * 0.40f, x + s * 0.19f, y + s * 0.40f, w * 0.8f, gray);
            sk_line_aa(c, x + s * 0.81f, y + s * 0.40f, x + s * 0.88f, y + s * 0.40f, w * 0.8f, gray);
            break;

        case SK_ICON_CLEAR:
            /* Clean sparkle / refresh diamond */
            sk_line_aa(c, cx, y + s * 0.12f, cx, y + s * 0.88f, w, gray);
            sk_line_aa(c, x + s * 0.12f, cy, x + s * 0.88f, cy, w, gray);
            sk_line_aa(c, cx - s * 0.22f, cy - s * 0.22f, cx + s * 0.22f, cy + s * 0.22f, w * 0.75f, gray);
            sk_line_aa(c, cx + s * 0.22f, cy - s * 0.22f, cx - s * 0.22f, cy + s * 0.22f, w * 0.75f, gray);
            break;

        case SK_ICON_MENU:
            for (int i = 0; i < 3; i++) {
                float ly = y + s * (0.26f + 0.24f * (float)i);
                sk_line_aa(c, x + s * 0.16f, ly, x + s * 0.84f, ly, w * 1.1f, gray);
            }
            break;

        case SK_ICON_CHECK:
            sk_line_aa(c, x + s * 0.18f, y + s * 0.54f, x + s * 0.42f, y + s * 0.78f, w * 1.25f, gray);
            sk_line_aa(c, x + s * 0.42f, y + s * 0.78f, x + s * 0.84f, y + s * 0.24f, w * 1.25f, gray);
            break;

        case SK_ICON_BACK:
            sk_line_aa(c, x + s * 0.76f, cy, x + s * 0.22f, cy, w * 1.15f, gray);
            sk_line_aa(c, x + s * 0.22f, cy, x + s * 0.48f, y + s * 0.24f, w * 1.15f, gray);
            sk_line_aa(c, x + s * 0.22f, cy, x + s * 0.48f, y + s * 0.76f, w * 1.15f, gray);
            break;

        case SK_ICON_SOLVE:
            /* Crisp wand / double-lightning solve emblem */
            sk_line_aa(c, x + s * 0.56f, y + s * 0.14f, x + s * 0.28f, y + s * 0.54f, w * 1.05f, gray);
            sk_line_aa(c, x + s * 0.28f, y + s * 0.54f, x + s * 0.58f, y + s * 0.54f, w * 1.05f, gray);
            sk_line_aa(c, x + s * 0.58f, y + s * 0.54f, x + s * 0.42f, y + s * 0.88f, w * 1.05f, gray);
            sk_line_aa(c, x + s * 0.74f, y + s * 0.26f, x + s * 0.86f, y + s * 0.26f, w * 0.75f, gray);
            sk_line_aa(c, x + s * 0.80f, y + s * 0.20f, x + s * 0.80f, y + s * 0.32f, w * 0.75f, gray);
            break;

        case SK_ICON_FOLDER: {
            int fx = x + (int)(s * 0.10f);
            int fy = y + (int)(s * 0.26f);
            int fw = (int)(s * 0.80f);
            int fh = (int)(s * 0.56f);
            int tab_w = (int)(s * 0.34f);
            int tab_h = (int)(s * 0.12f);
            sk_fill_round_rect(c, fx, fy - tab_h + 2, tab_w, tab_h + 4, 3, gray);
            sk_fill_round_rect(c, fx, fy, fw, fh, 5, gray);
            break;
        }

        case SK_ICON_FILE: {
            int fx = x + (int)(s * 0.18f);
            int fy = y + (int)(s * 0.12f);
            int fw = (int)(s * 0.64f);
            int fh = (int)(s * 0.76f);
            int t = (int)ceilf(w);
            sk_round_rect_outline(c, fx, fy, fw, fh, 4, t > 1 ? t - 1 : 1, gray);
            for (int r = 0; r < 3; r++) {
                int ly = fy + (int)(fh * (0.30f + 0.22f * (float)r));
                sk_fill_rect(c, fx + (int)(fw * 0.20f), ly, (int)(fw * 0.60f), 2, gray);
            }
            break;
        }

        case SK_ICON_PLUS:
            sk_line_aa(c, cx, y + s * 0.20f, cx, y + s * 0.80f, w * 1.2f, gray);
            sk_line_aa(c, x + s * 0.20f, cy, x + s * 0.80f, cy, w * 1.2f, gray);
            break;

        case SK_ICON_MORE: {
            int dr = (int)(s * 0.085f);
            if (dr < 2) dr = 2;
            sk_fill_circle(c, (int)(x + s * 0.24f), (int)cy, dr, gray);
            sk_fill_circle(c, (int)cx, (int)cy, dr, gray);
            sk_fill_circle(c, (int)(x + s * 0.76f), (int)cy, dr, gray);
            break;
        }

        case SK_ICON_GEAR: {
            float r_ring = s * 0.25f;
            float r_in   = s * 0.26f;
            float r_out  = s * 0.39f;
            float tw     = s * 0.17f;
            if (tw < 2.6f) tw = 2.6f;
            int rt = (int)(s * 0.13f);
            if (rt < 2) rt = 2;
            const float d = 0.70710678f;
            const float dirs[8][2] = {
                { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f },
                { d, d }, { -d, d }, { d, -d }, { -d, -d }
            };
            for (int k = 0; k < 8; k++) {
                sk_line_aa(c, cx + dirs[k][0] * r_in,  cy + dirs[k][1] * r_in,
                              cx + dirs[k][0] * r_out, cy + dirs[k][1] * r_out,
                              tw, gray);
            }
            sk_circle_outline(c, (int)(cx + 0.5f), (int)(cy + 0.5f),
                              (int)(r_ring + 0.5f), rt, gray);
            break;
        }

        default:
            break;
    }
}

/* ---------- Text rendering ---------- */

int sk_text_width(const char *utf8, int px_h, bool bold) {
    if (!utf8 || !*utf8 || !g_font.ready) return 0;
    const char *p = utf8;
    int total = 0;
    uint32_t cp;
    while ((cp = utf8_next(&p)) != 0) {
        const SK_Glyph *g = get_glyph(cp, px_h, bold);
        if (g) total += g->advance;
    }
    return total;
}

static void blit_glyph(SK_Canvas *c, const SK_Glyph *g, int pen_x, int baseline_y, uint8_t fg) {
    if (!g || !g->alpha) return;
    int gx = pen_x + g->xoff;
    int gy = baseline_y + g->yoff;
    for (int r = 0; r < g->h; r++) {
        int dy = gy + r;
        if ((unsigned)dy >= (unsigned)c->h) continue;
        const uint8_t *arow = g->alpha + (size_t)r * (size_t)g->w;
        for (int col = 0; col < g->w; col++) {
            uint8_t a = arow[col];
            if (a > 0) sk_blend_px(c, gx + col, dy, fg, a);
        }
    }
}

void sk_text_draw(SK_Canvas *c, int x, int y, const char *utf8, int px_h, bool bold, uint8_t fg) {
    if (!utf8 || !*utf8 || !g_font.ready) return;
    float scale = stbtt_ScaleForPixelHeight(&g_font.info, (float)px_h);
    int ascent = 0, descent = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&g_font.info, &ascent, &descent, &line_gap);
    int baseline = y + (int)lroundf((float)ascent * scale);
    int pen_x = x;
    const char *p = utf8;
    uint32_t cp;
    while ((cp = utf8_next(&p)) != 0) {
        const SK_Glyph *g = get_glyph(cp, px_h, bold);
        if (g) {
            blit_glyph(c, g, pen_x, baseline, fg);
            pen_x += g->advance;
        }
    }
}

void sk_text_draw_aligned(SK_Canvas *c, int x, int y, int w, int h,
                          const char *utf8, int px_h, bool bold, uint8_t fg, SK_Align align) {
    if (!utf8 || !*utf8 || !g_font.ready) return;
    int tw = sk_text_width(utf8, px_h, bold);
    int tx = x;
    if (align == SK_ALIGN_CENTER) tx = x + (w - tw) / 2;
    else if (align == SK_ALIGN_RIGHT) tx = x + w - tw;

    /* Center visually on cap-height ('H') for rock-steady button baselines */
    float scale = stbtt_ScaleForPixelHeight(&g_font.info, (float)px_h);
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetCodepointBitmapBox(&g_font.info, 'H', scale, scale, &x0, &y0, &x1, &y1);
    int cap_h = y1 - y0;
    if (cap_h <= 0) cap_h = (int)(px_h * 0.72f);
    int baseline = y + (h + cap_h) / 2;

    int pen_x = tx;
    const char *p = utf8;
    uint32_t cp;
    while ((cp = utf8_next(&p)) != 0) {
        const SK_Glyph *g = get_glyph(cp, px_h, bold);
        if (g) {
            blit_glyph(c, g, pen_x, baseline, fg);
            pen_x += g->advance;
        }
    }
}

void sk_digit_draw_center(SK_Canvas *c, int x, int y, int w, int h,
                          int digit, int px_h, bool bold, uint8_t fg) {
    if (digit < 0 || digit > 9 || !g_font.ready) return;
    uint32_t cp = (uint32_t)('0' + digit);
    const SK_Glyph *g = get_glyph(cp, px_h, bold);
    if (!g || !g->alpha) return;

    /* Uniform vertical baseline anchored to '8' height so every digit aligns cleanly */
    const SK_Glyph *ref = get_glyph('8', px_h, bold);
    int ref_h = (ref && ref->h > 0) ? ref->h : g->h;
    int ref_yoff = (ref && ref->h > 0) ? ref->yoff : g->yoff;

    int baseline = y + (h - ref_h) / 2 - ref_yoff;
    int ink_x = x + (w - g->w) / 2;
    int pen_x = ink_x - g->xoff;
    blit_glyph(c, g, pen_x, baseline, fg);
}
