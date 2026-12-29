#ifndef SK_GFX_H
#define SK_GFX_H

#include <stdbool.h>
#include <stdint.h>
#include "sk_platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Kindle Sudoku - High-DPI Portrait Grayscale Renderer
 * - Full native resolution 8-bit grayscale backbuffer with dirty-tile diffing
 * - Analytical anti-aliased rounded rectangles & vector UI icons
 * - Embedded TrueType rendering via stb_truetype with LRU glyph cache,
 *   full Spanish UTF-8 support, and proportional bold dilation for clues
 * ============================================================================ */

typedef enum {
    SK_ALIGN_LEFT = 0,
    SK_ALIGN_CENTER = 1,
    SK_ALIGN_RIGHT = 2
} SK_Align;

typedef enum {
    SK_ICON_NONE = 0,
    SK_ICON_UNDO,
    SK_ICON_ERASE,
    SK_ICON_PENCIL,
    SK_ICON_AUTO,
    SK_ICON_HINT,
    SK_ICON_CLEAR,
    SK_ICON_MENU,
    SK_ICON_CHECK,
    SK_ICON_BACK,
    SK_ICON_SOLVE,
    SK_ICON_FOLDER,
    SK_ICON_FILE,
    SK_ICON_PLUS,
    SK_ICON_MORE,
    SK_ICON_GEAR
} SK_Icon;

typedef struct {
    int w;
    int h;
    int tiles_x;
    int tiles_y;
    uint8_t *curr;
    uint8_t *prev;
    uint8_t *dirty;
    bool force_full;
} SK_Canvas;

bool sk_canvas_init(SK_Canvas *c, int w, int h);
void sk_canvas_free(SK_Canvas *c);
void sk_canvas_invalidate(SK_Canvas *c);
int  sk_canvas_diff(SK_Canvas *c, SK_Rect *out_rects, int max_rects);

/* TrueType font subsystem */
bool sk_font_init(const uint8_t *ttf_data, int ttf_size);
void sk_font_shutdown(void);

/* Primitives */
void sk_clear(SK_Canvas *c, uint8_t gray);
void sk_blend_px(SK_Canvas *c, int x, int y, uint8_t fg, uint8_t alpha);
void sk_fill_rect(SK_Canvas *c, int x, int y, int w, int h, uint8_t gray);
void sk_rect_outline(SK_Canvas *c, int x, int y, int w, int h, int thickness, uint8_t gray);
void sk_fill_round_rect(SK_Canvas *c, int x, int y, int w, int h, int radius, uint8_t gray);
void sk_round_rect_outline(SK_Canvas *c, int x, int y, int w, int h, int radius, int thickness, uint8_t gray);
void sk_round_rect_dashed(SK_Canvas *c, int x, int y, int w, int h, int radius, int thickness, int dash, uint8_t gray);
void sk_fill_circle(SK_Canvas *c, int cx, int cy, int r, uint8_t gray);
void sk_circle_outline(SK_Canvas *c, int cx, int cy, int r, int thickness, uint8_t gray);
void sk_line_aa(SK_Canvas *c, float x0, float y0, float x1, float y1, float width, uint8_t gray);
void sk_fill_triangle(SK_Canvas *c, int x0, int y0, int x1, int y1, int x2, int y2, uint8_t gray);
void sk_fill_dots(SK_Canvas *c, int x, int y, int w, int h, int spacing, int dot_sz, uint8_t gray);
void sk_fill_hatch(SK_Canvas *c, int x, int y, int w, int h, int spacing, uint8_t gray);

/* Crisp vector icons drawn inside (x, y, size, size) */
void sk_draw_icon(SK_Canvas *c, SK_Icon icon, int x, int y, int size, uint8_t gray);

/* Anti-aliased TrueType text (UTF-8) */
int  sk_text_width(const char *utf8, int px_h, bool bold);
void sk_text_draw(SK_Canvas *c, int x, int y, const char *utf8, int px_h, bool bold, uint8_t fg);
void sk_text_draw_aligned(SK_Canvas *c, int x, int y, int w, int h,
                          const char *utf8, int px_h, bool bold, uint8_t fg, SK_Align align);
/* Centers a single digit (1..9) mathematically inside a box using uniform numeral cap metrics */
void sk_digit_draw_center(SK_Canvas *c, int x, int y, int w, int h,
                          int digit, int px_h, bool bold, uint8_t fg);

#ifdef __cplusplus
}
#endif

#endif /* SK_GFX_H */
