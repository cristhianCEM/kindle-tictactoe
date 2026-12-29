#include "sk_quick.h"

#include <stdio.h>
#include <string.h>

static inline int qsc(int val, int ref_h, int actual_h) {
    int out = (val * actual_h + ref_h / 2) / ref_h;
    return out < 1 ? 1 : out;
}

static int qfont(int px, int h) {
    int out = (px * h + 724) / 1448;
    return out < 10 ? 10 : out;
}

static int qstroke(int px, int w) {
    int out = (px * w + 536) / 1072;
    return out < 1 ? 1 : out;
}

static bool qhit(SK_Rect r, int x, int y) {
    return (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h);
}

typedef struct {
    SK_Rect panel;
    SK_Rect btn_close_top;
    SK_Rect br_minus, br_bar, br_plus;
    SK_Rect wm_minus, wm_bar, wm_plus;
    SK_Rect ct_btns[2];
    SK_Rect ap_toggle;
    SK_Rect btn_clean;
    SK_Rect btn_close;
} QuickLayout;

static void compute_layout(QuickLayout *l, int w, int h) {
    memset(l, 0, sizeof(*l));
    int px = qsc(26, 1072, w);
    if (px < 12) px = 12;
    int py = qsc(18, 1448, h);
    if (py < 10) py = 10;

    int pw = w - px * 2;
    int pad = qsc(28, 1072, w);
    int inner = pw - pad * 2;
    int hdr_h = qsc(68, 1448, h);
    int slider_row_h = qsc(104, 1448, h);
    int opt_row_h = qsc(86, 1448, h);
    int gap = qsc(14, 1448, h);
    int btm_h = qsc(74, 1448, h);

    int ph = pad + hdr_h + gap + slider_row_h + gap + slider_row_h + gap
           + opt_row_h + gap + opt_row_h + gap + btm_h + pad;
    l->panel = (SK_Rect){ px, py, pw, ph };

    int x0 = px + pad;
    int y = py + pad;

    int close_w = qsc(140, 1072, w);
    l->btn_close_top = (SK_Rect){ x0 + inner - close_w, y + qsc(4, 1448, h), close_w, hdr_h - qsc(8, 1448, h) };
    y += hdr_h + gap;

    int step_w = qsc(74, 1072, w);
    int bar_h = qsc(56, 1448, h);
    int sg = qsc(12, 1072, w);

    /* Brightness row */
    int by = y + qsc(38, 1448, h);
    l->br_minus = (SK_Rect){ x0, by, step_w, bar_h };
    l->br_plus  = (SK_Rect){ x0 + inner - step_w, by, step_w, bar_h };
    l->br_bar   = (SK_Rect){ x0 + step_w + sg, by, inner - (step_w + sg) * 2, bar_h };
    y += slider_row_h + gap;

    /* Warmth row */
    int wy = y + qsc(38, 1448, h);
    l->wm_minus = (SK_Rect){ x0, wy, step_w, bar_h };
    l->wm_plus  = (SK_Rect){ x0 + inner - step_w, wy, step_w, bar_h };
    l->wm_bar   = (SK_Rect){ x0 + step_w + sg, wy, inner - (step_w + sg) * 2, bar_h };
    y += slider_row_h + gap;

    /* Theme segmented pills: Claro | Oscuro */
    int ct_lbl_w = qsc(260, 1072, w);
    int ct_x = x0 + ct_lbl_w;
    int ct_avail = inner - ct_lbl_w;
    int ct_gap = qsc(12, 1072, w);
    int ct_w = (ct_avail - ct_gap) / 2;
    int ct_h = qsc(60, 1448, h);
    int ct_y = y + (opt_row_h - ct_h) / 2;
    for (int i = 0; i < 2; i++) {
        int bx = ct_x + i * (ct_w + ct_gap);
        int bw = (i == 1) ? (x0 + inner - bx) : ct_w;
        l->ct_btns[i] = (SK_Rect){ bx, ct_y, bw, ct_h };
    }
    y += opt_row_h + gap;

    /* Airplane mode toggle */
    int ap_w = qsc(220, 1072, w);
    int ap_h = qsc(60, 1448, h);
    l->ap_toggle = (SK_Rect){ x0 + inner - ap_w, y + (opt_row_h - ap_h) / 2, ap_w, ap_h };
    y += opt_row_h + gap;

    /* Bottom action row */
    int bg = qsc(14, 1072, w);
    int bw_clean = (inner - bg) * 58 / 100;
    l->btn_clean = (SK_Rect){ x0, y, bw_clean, btm_h };
    l->btn_close = (SK_Rect){ x0 + bw_clean + bg, y, inner - bw_clean - bg, btm_h };
}

void sk_quick_init(SK_QuickUI *q, uint8_t contrast_mode) {
    memset(q, 0, sizeof(*q));
    q->contrast_mode = (contrast_mode == 1) ? 1 : 0;
    sk_fb_set_contrast(q->contrast_mode);
}

void sk_quick_open(SK_QuickUI *q) {
    sk_hw_probe(&q->hw);
    q->probed = true;
    q->open = true;
    memset(q->seen_press, 0, sizeof(q->seen_press));
}

void sk_quick_close(SK_QuickUI *q) {
    q->open = false;
    memset(q->seen_press, 0, sizeof(q->seen_press));
}

void sk_quick_draw_handle(SK_Canvas *c, int w, int h) {
    int hw = qsc(76, 1072, w);
    int hh = qsc(5, 1448, h);
    if (hh < 3) hh = 3;
    int hx = (w - hw) / 2;
    int hy = qsc(4, 1448, h);
    sk_fill_round_rect(c, hx, hy, hw, hh, hh / 2, 0xB8);
}

bool sk_quick_detect_swipe(const SK_InputState *in, int w, int h) {
    int top_zone = (h * 9) / 100;
    if (top_zone < 60) top_zone = 60;
    int min_dy = (h * 5) / 100;
    if (min_dy < 44) min_dy = 44;
    (void)w;

    for (int i = 0; i < SK_MAX_TOUCHES; i++) {
        const SK_TouchPoint *t = &in->touches[i];
        if (!t->just_released) continue;
        int dy = t->y - t->down_y;
        int dx = t->x - t->down_x;
        if (dx < 0) dx = -dx;
        if (t->down_y <= top_zone && dy >= min_dy && dy * 2 > dx * 3) {
            return true;
        }
    }
    return false;
}

static void draw_slider_row(SK_Canvas *c, int x0, int w_inner, int row_y,
                            const char *label, bool available, int val, int max_val,
                            SK_Rect r_minus, SK_Rect r_bar, SK_Rect r_plus,
                            const char *unavail_msg, int sw, int sh) {
    int rad = qsc(12, 1072, sw);
    sk_text_draw_aligned(c, x0, row_y, w_inner / 2, qsc(34, 1448, sh),
                         label, qfont(24, sh), true, 0x11, SK_ALIGN_LEFT);

    if (!available || max_val <= 0) {
        sk_fill_round_rect(c, x0, r_bar.y, w_inner, r_bar.h, rad, 0xF2);
        sk_round_rect_outline(c, x0, r_bar.y, w_inner, r_bar.h, rad, qstroke(2, sw), 0xCC);
        sk_text_draw_aligned(c, x0, r_bar.y, w_inner, r_bar.h,
                             unavail_msg, qfont(20, sh), false, 0x66, SK_ALIGN_CENTER);
        return;
    }

    char vbuf[32];
    snprintf(vbuf, sizeof(vbuf), "%d / %d", val, max_val);
    sk_text_draw_aligned(c, x0, row_y, w_inner, qsc(34, 1448, sh),
                         vbuf, qfont(23, sh), true, 0x18, SK_ALIGN_RIGHT);

    /* Minus button */
    sk_fill_round_rect(c, r_minus.x, r_minus.y, r_minus.w, r_minus.h, rad, 0xFF);
    sk_round_rect_outline(c, r_minus.x, r_minus.y, r_minus.w, r_minus.h, rad, qstroke(2, sw), 0x18);
    sk_text_draw_aligned(c, r_minus.x, r_minus.y, r_minus.w, r_minus.h,
                         "-", qfont(36, sh), true, val > 0 ? 0x11 : 0xB0, SK_ALIGN_CENTER);

    /* Plus button */
    sk_fill_round_rect(c, r_plus.x, r_plus.y, r_plus.w, r_plus.h, rad, 0xFF);
    sk_round_rect_outline(c, r_plus.x, r_plus.y, r_plus.w, r_plus.h, rad, qstroke(2, sw), 0x18);
    sk_text_draw_aligned(c, r_plus.x, r_plus.y, r_plus.w, r_plus.h,
                         "+", qfont(34, sh), true, val < max_val ? 0x11 : 0xB0, SK_ALIGN_CENTER);

    /* Tappable bar */
    sk_fill_round_rect(c, r_bar.x, r_bar.y, r_bar.w, r_bar.h, rad, 0xEE);
    int fill_w = (val * r_bar.w + max_val / 2) / max_val;
    if (fill_w > 0) {
        if (fill_w < rad) fill_w = rad;
        if (fill_w > r_bar.w) fill_w = r_bar.w;
        sk_fill_round_rect(c, r_bar.x, r_bar.y, fill_w, r_bar.h, rad, 0x18);
    }
    sk_round_rect_outline(c, r_bar.x, r_bar.y, r_bar.w, r_bar.h, rad, qstroke(2, sw), 0x18);
}

void sk_quick_render(SK_Canvas *c, const SK_QuickUI *q, int w, int h) {
    if (!q || !q->open) return;
    QuickLayout l;
    compute_layout(&l, w, h);

    int rad = qsc(20, 1072, w);
    /* Soft stippled scrim behind panel so board stays visible */
    sk_fill_dots(c, 0, l.panel.y + l.panel.h - qsc(16, 1448, h), w,
                 h - (l.panel.y + l.panel.h - qsc(16, 1448, h)), 8, 2, 0xAA);

    sk_fill_round_rect(c, l.panel.x + qsc(6, 1072, w), l.panel.y + qsc(6, 1448, h),
                       l.panel.w, l.panel.h, rad, 0x66);
    sk_fill_round_rect(c, l.panel.x, l.panel.y, l.panel.w, l.panel.h, rad, 0xFF);
    sk_round_rect_outline(c, l.panel.x, l.panel.y, l.panel.w, l.panel.h, rad, qstroke(4, w), 0x18);

    int x0 = l.br_minus.x;
    int inner = l.panel.w - (x0 - l.panel.x) * 2;
    int hdr_y = l.panel.y + qsc(28, 1072, w);

    sk_text_draw_aligned(c, x0, hdr_y, inner - l.btn_close_top.w - 16, qsc(38, 1448, h),
                         "CONFIGURACIÓN RÁPIDA KINDLE", qfont(27, h), true, 0x11, SK_ALIGN_LEFT);
    sk_text_draw_aligned(c, x0, hdr_y + qsc(36, 1448, h), inner - l.btn_close_top.w - 16, qsc(28, 1448, h),
                         "Desliza desde arriba para abrir · Toca las barras", qfont(18, h), false, 0x66, SK_ALIGN_LEFT);

    int br = qsc(12, 1072, w);
    sk_fill_round_rect(c, l.btn_close_top.x, l.btn_close_top.y,
                       l.btn_close_top.w, l.btn_close_top.h, br, 0xEE);
    sk_round_rect_outline(c, l.btn_close_top.x, l.btn_close_top.y,
                          l.btn_close_top.w, l.btn_close_top.h, br, qstroke(2, w), 0x18);
    sk_text_draw_aligned(c, l.btn_close_top.x, l.btn_close_top.y,
                         l.btn_close_top.w, l.btn_close_top.h,
                         "LISTO", qfont(21, h), true, 0x11, SK_ALIGN_CENTER);

    /* Brightness */
    int br_row_y = l.br_bar.y - qsc(38, 1448, h);
    draw_slider_row(c, x0, inner, br_row_y,
                    "Luz frontal", q->hw.has_brightness, q->hw.brightness, q->hw.brightness_max,
                    l.br_minus, l.br_bar, l.br_plus,
                    "No disponible en este modelo", w, h);

    /* Warmth */
    int wm_row_y = l.wm_bar.y - qsc(38, 1448, h);
    draw_slider_row(c, x0, inner, wm_row_y,
                    "Luz cálida (ámbar)", q->hw.has_warmth, q->hw.warmth, q->hw.warmth_max,
                    l.wm_minus, l.wm_bar, l.wm_plus,
                    "No compatible con este modelo Kindle", w, h);

    /* Theme: Claro | Oscuro */
    int ct_row_y = l.ct_btns[0].y;
    sk_text_draw_aligned(c, x0, ct_row_y, qsc(250, 1072, w), l.ct_btns[0].h,
                         "Tema de pantalla", qfont(24, h), true, 0x11, SK_ALIGN_LEFT);
    const char *ct_lbls[2] = { "Claro", "Oscuro" };
    for (int i = 0; i < 2; i++) {
        SK_Rect cr = l.ct_btns[i];
        bool sel = (q->contrast_mode == (uint8_t)i);
        sk_fill_round_rect(c, cr.x, cr.y, cr.w, cr.h, br, sel ? 0x18 : 0xFF);
        if (!sel) {
            sk_round_rect_outline(c, cr.x, cr.y, cr.w, cr.h, br, qstroke(2, w), 0x18);
        }
        sk_text_draw_aligned(c, cr.x, cr.y, cr.w, cr.h,
                             ct_lbls[i], qfont(22, h), true, sel ? 0xFF : 0x11, SK_ALIGN_CENTER);
    }

    /* Airplane mode */
    int ap_y = l.ap_toggle.y;
    sk_text_draw_aligned(c, x0, ap_y, inner - l.ap_toggle.w - 16, l.ap_toggle.h,
                         "Modo avión", qfont(24, h), true, 0x11, SK_ALIGN_LEFT);
    if (q->hw.has_airplane) {
        bool on = q->hw.airplane_on;
        sk_fill_round_rect(c, l.ap_toggle.x, l.ap_toggle.y, l.ap_toggle.w, l.ap_toggle.h, br,
                           on ? 0x18 : 0xFF);
        if (!on) {
            sk_round_rect_outline(c, l.ap_toggle.x, l.ap_toggle.y, l.ap_toggle.w, l.ap_toggle.h,
                                  br, qstroke(2, w), 0x18);
        }
        sk_text_draw_aligned(c, l.ap_toggle.x, l.ap_toggle.y, l.ap_toggle.w, l.ap_toggle.h,
                             on ? "ACTIVADO" : "DESACTIVADO", qfont(21, h), true,
                             on ? 0xFF : 0x11, SK_ALIGN_CENTER);
    } else {
        sk_text_draw_aligned(c, l.ap_toggle.x, l.ap_toggle.y, l.ap_toggle.w, l.ap_toggle.h,
                             "No disponible", qfont(20, h), false, 0x66, SK_ALIGN_RIGHT);
    }

    /* Bottom buttons */
    sk_fill_round_rect(c, l.btn_clean.x, l.btn_clean.y, l.btn_clean.w, l.btn_clean.h, br, 0xEE);
    sk_round_rect_outline(c, l.btn_clean.x, l.btn_clean.y, l.btn_clean.w, l.btn_clean.h,
                          br, qstroke(2, w), 0x18);
    sk_text_draw_aligned(c, l.btn_clean.x, l.btn_clean.y, l.btn_clean.w, l.btn_clean.h,
                         "LIMPIAR PANTALLA (GC16)", qfont(20, h), true, 0x11, SK_ALIGN_CENTER);

    sk_fill_round_rect(c, l.btn_close.x, l.btn_close.y, l.btn_close.w, l.btn_close.h, br, 0x18);
    sk_text_draw_aligned(c, l.btn_close.x, l.btn_close.y, l.btn_close.w, l.btn_close.h,
                         "CERRAR", qfont(22, h), true, 0xFF, SK_ALIGN_CENTER);
}

static int bar_to_value(SK_Rect bar, int x, int max_val) {
    if (bar.w <= 0 || max_val <= 0) return 0;
    int rel = x - bar.x;
    if (rel < 0) rel = 0;
    if (rel > bar.w) rel = bar.w;
    int v = (rel * max_val + bar.w / 2) / bar.w;
    if (v < 0) v = 0;
    if (v > max_val) v = max_val;
    return v;
}

SK_QuickAction sk_quick_handle_input(SK_QuickUI *q, const SK_InputState *in, int w, int h) {
    if (!q || !q->open) return SK_QA_NONE;
    if (in->keys_pressed & SK_KEY_BACK) {
        q->open = false;
        return SK_QA_CLOSE;
    }

    QuickLayout l;
    compute_layout(&l, w, h);

    for (int i = 0; i < SK_MAX_TOUCHES; i++) {
        if (in->touches[i].just_pressed) {
            q->seen_press[i] = true;
        }
        if (!in->touches[i].just_released) continue;
        if (!q->seen_press[i]) continue; /* Ignore release of the tap that opened the panel */
        q->seen_press[i] = false;
        int x = in->touches[i].x;
        int y = in->touches[i].y;

        if (!qhit(l.panel, x, y) || qhit(l.btn_close, x, y) || qhit(l.btn_close_top, x, y)) {
            q->open = false;
            return SK_QA_CLOSE;
        }
        if (qhit(l.btn_clean, x, y)) {
            q->open = false;
            return SK_QA_FORCE_CLEAR;
        }

        if (q->hw.has_brightness) {
            if (qhit(l.br_minus, x, y)) {
                sk_hw_set_brightness(&q->hw, q->hw.brightness - 1);
                return SK_QA_HW_CHANGED;
            }
            if (qhit(l.br_plus, x, y)) {
                sk_hw_set_brightness(&q->hw, q->hw.brightness + 1);
                return SK_QA_HW_CHANGED;
            }
            if (qhit(l.br_bar, x, y)) {
                sk_hw_set_brightness(&q->hw, bar_to_value(l.br_bar, x, q->hw.brightness_max));
                return SK_QA_HW_CHANGED;
            }
        }

        if (q->hw.has_warmth) {
            if (qhit(l.wm_minus, x, y)) {
                sk_hw_set_warmth(&q->hw, q->hw.warmth - 1);
                return SK_QA_HW_CHANGED;
            }
            if (qhit(l.wm_plus, x, y)) {
                sk_hw_set_warmth(&q->hw, q->hw.warmth + 1);
                return SK_QA_HW_CHANGED;
            }
            if (qhit(l.wm_bar, x, y)) {
                sk_hw_set_warmth(&q->hw, bar_to_value(l.wm_bar, x, q->hw.warmth_max));
                return SK_QA_HW_CHANGED;
            }
        }

        for (int c = 0; c < 2; c++) {
            if (qhit(l.ct_btns[c], x, y)) {
                q->contrast_mode = (uint8_t)c;
                sk_fb_set_contrast((uint8_t)c);
                return SK_QA_CONTRAST;
            }
        }

        if (q->hw.has_airplane && qhit(l.ap_toggle, x, y)) {
            sk_hw_set_airplane(&q->hw, !q->hw.airplane_on);
            return SK_QA_HW_CHANGED;
        }
        return SK_QA_NONE;
    }
    return SK_QA_NONE;
}
