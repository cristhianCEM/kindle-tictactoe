#include "tt_ui.h"

#include <stdio.h>
#include <string.h>

/* Palette (matches kindle-sudoku editorial high-DPI e-ink aesthetic) */
#define COL_WHITE     0xFF
#define COL_PAPER     0xF8
#define COL_SOFT      0xEE
#define COL_TINT      0xE4
#define COL_LINE_LT   0xC8
#define COL_GRAY_LT   0xB0
#define COL_GRAY_MID  0x8E
#define COL_GRAY_DIM  0x66
#define COL_GRAY_DARK 0x38
#define COL_INK       0x18
#define COL_BLACK     0x11

static bool hit(SK_Rect r, int x, int y) {
    return (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h);
}

static inline int sc(int val, int ref_h, int actual_h) {
    int out = (val * actual_h + ref_h / 2) / ref_h;
    return out < 1 ? 1 : out;
}

static int font_sc(int px, int h) {
    int out = (px * h + 724) / 1448;
    return out < 10 ? 10 : out;
}

static int stroke_sc(int px, int w) {
    int out = (px * w + 536) / 1072;
    return out < 1 ? 1 : out;
}

static bool is_win_cell(const TT_Game *g, int cell) {
    if (g->phase != TT_PHASE_WIN) return false;
    return g->win_line[0] == cell || g->win_line[1] == cell || g->win_line[2] == cell;
}

/* ---------- Vector X and O drawing ---------- */

static void draw_mark_x(SK_Canvas *c, float cx, float cy, float r, float stroke, uint8_t col) {
    sk_line_aa(c, cx - r, cy - r, cx + r, cy + r, stroke, col);
    sk_line_aa(c, cx + r, cy - r, cx - r, cy + r, stroke, col);
}

static void draw_mark_o(SK_Canvas *c, float cx, float cy, float r, float stroke, uint8_t col) {
    /* Anti-aliased ring matching stroke width */
    int ri = (int)(r + 0.5f);
    int ti = (int)(stroke + 0.5f);
    if (ti < 2) ti = 2;
    sk_circle_outline(c, (int)(cx + 0.5f), (int)(cy + 0.5f), ri, ti, col);
}

static void draw_dots_rating(SK_Canvas *c, int right_x, int cy, int level, int total, int r, int gap, uint8_t col_on, uint8_t col_off) {
    int total_w = total * (r * 2) + (total - 1) * gap;
    int x = right_x - total_w + r;
    for (int i = 0; i < total; i++) {
        if (i < level) {
            sk_fill_circle(c, x, cy, r, col_on);
        } else {
            sk_circle_outline(c, x, cy, r, stroke_sc(2, c->w), col_off);
        }
        x += r * 2 + gap;
    }
}

static void draw_button(SK_Canvas *c, SK_Rect r, const char *label, int px_h,
                        bool filled, bool enabled, int radius) {
    uint8_t bg = filled ? (enabled ? COL_INK : COL_GRAY_LT) : COL_WHITE;
    uint8_t fg = filled ? COL_PAPER : (enabled ? COL_INK : COL_GRAY_MID);
    uint8_t bd = filled ? bg : (enabled ? COL_INK : COL_LINE_LT);
    int t = filled ? 0 : stroke_sc(3, c->w);

    sk_fill_round_rect(c, r.x, r.y, r.w, r.h, radius, bg);
    if (t > 0) {
        sk_round_rect_outline(c, r.x, r.y, r.w, r.h, radius, t, bd);
    }
    sk_text_draw_aligned(c, r.x, r.y, r.w, r.h, label, px_h, true, fg, SK_ALIGN_CENTER);
}

static void draw_pill(SK_Canvas *c, int x, int y, int w, int h, const char *text,
                      int px_h, bool filled) {
    int rad = h / 2;
    if (filled) {
        sk_fill_round_rect(c, x, y, w, h, rad, COL_INK);
        sk_text_draw_aligned(c, x, y, w, h, text, px_h, true, COL_PAPER, SK_ALIGN_CENTER);
    } else {
        sk_fill_round_rect(c, x, y, w, h, rad, COL_SOFT);
        sk_round_rect_outline(c, x, y, w, h, rad, stroke_sc(2, c->w), COL_INK);
        sk_text_draw_aligned(c, x, y, w, h, text, px_h, true, COL_INK, SK_ALIGN_CENTER);
    }
}

/* ---------- Layout ---------- */

void tt_ui_layout(TT_Layout *l, int w, int h) {
    memset(l, 0, sizeof(*l));
    l->w = w;
    l->h = h;

    int pad_x = (30 * w) / 1072;
    if (pad_x < 14) pad_x = 14;
    int pad_y = (16 * h) / 1448;
    if (pad_y < 10) pad_y = 10;
    l->pad_x = pad_x;
    l->pad_y = pad_y;
    int inner_w = w - pad_x * 2;

    /* ---- Title Screen Layout ---- */
    int card_pad = sc(48, 1072, w);
    int cw = w - card_pad * 2;
    int cx = card_pad;
    int ty = sc(390, 1448, h);
    int cont_h = sc(106, 1448, h);
    l->t_continue = (SK_Rect){ cx, ty, cw, cont_h };
    ty += cont_h + sc(28, 1448, h);

    int mode_gap = sc(16, 1072, w);
    int mode_w = (cw - mode_gap) / 2;
    int mode_h = sc(112, 1448, h);
    l->t_mode[0] = (SK_Rect){ cx, ty, mode_w, mode_h };
    l->t_mode[1] = (SK_Rect){ cx + mode_w + mode_gap, ty, cw - mode_w - mode_gap, mode_h };
    ty += mode_h + sc(24, 1448, h);

    int multi_h = sc(108, 1448, h);
    l->t_multi = (SK_Rect){ cx, ty, cw, multi_h };
    ty += multi_h + sc(52, 1448, h); /* room for section label */

    int diff_gap = sc(16, 1072, w);
    int diff_w = (cw - diff_gap) / 2;
    int diff_h = sc(118, 1448, h);
    for (int i = 0; i < 4; i++) {
        int col = i % 2;
        int row = i / 2;
        int dx = cx + col * (diff_w + diff_gap);
        int dw = (col == 1) ? (cw - diff_w - diff_gap) : diff_w;
        int dy = ty + row * (diff_h + diff_gap);
        l->t_diff[i] = (SK_Rect){ dx, dy, dw, diff_h };
    }
    ty += 2 * diff_h + diff_gap + sc(32, 1448, h);

    int btm_h = sc(88, 1448, h);
    l->t_options = (SK_Rect){ cx, ty, diff_w, btm_h };
    l->t_quit    = (SK_Rect){ cx + diff_w + diff_gap, ty, cw - diff_w - diff_gap, btm_h };

    /* ---- Game Screen Layout ---- */
    int header_h = sc(88, 1448, h);
    int gap = sc(16, 1448, h);
    if (gap < 8) gap = 8;

    l->header = (SK_Rect){ pad_x, pad_y, inner_w, header_h };
    int menu_w = sc(150, 1072, w);
    int menu_h = (header_h * 72) / 100;
    int qgap = sc(12, 1072, w);
    l->btn_menu = (SK_Rect){
        pad_x + inner_w - menu_w,
        pad_y + (header_h - menu_h) / 2,
        menu_w, menu_h
    };
    l->btn_quick = (SK_Rect){
        l->btn_menu.x - qgap - menu_h,
        l->btn_menu.y,
        menu_h, menu_h
    };

    int score_h = sc(114, 1448, h);
    int ft_h    = sc(30, 1448, h);

    int top_after_hdr = pad_y + header_h + gap;
    int score_y = top_after_hdr;
    int board_top = score_y + score_h + sc(20, 1448, h);
    int rc_h = sc(204, 1448, h);
    int bottom_zone = sc(20, 1448, h) + rc_h + sc(12, 1448, h) + ft_h + pad_y;
    int avail_h = h - board_top - bottom_zone;
    int max_board = (inner_w < avail_h) ? inner_w : avail_h;
    l->cell_sz = max_board / 3;
    int board_px = l->cell_sz * 3;
    int bx = (w - board_px) / 2;
    int by = board_top + (avail_h - board_px) / 2;
    l->board = (SK_Rect){ bx, by, board_px, board_px };

    /* Score cards aligned with board */
    int sc_gap = sc(14, 1072, w);
    int mid_w = (board_px * 24) / 100;
    int side_w = (board_px - mid_w - sc_gap * 2) / 2;
    l->score_cards[0] = (SK_Rect){ bx, score_y, side_w, score_h };
    l->score_cards[1] = (SK_Rect){ bx + side_w + sc_gap, score_y, mid_w, score_h };
    l->score_cards[2] = (SK_Rect){ bx + side_w + sc_gap + mid_w + sc_gap, score_y,
                                   board_px - (side_w + sc_gap + mid_w + sc_gap), score_h };

    int after_board = by + board_px + sc(18, 1448, h);
    int avail_btm = h - pad_y - ft_h - sc(10, 1448, h) - after_board;
    int tb_gap_v = sc(14, 1448, h);
    int info_h_dyn = sc(48, 1448, h);
    int tb_h_dyn = avail_btm - info_h_dyn - tb_gap_v;
    if (tb_h_dyn > sc(108, 1448, h)) tb_h_dyn = sc(108, 1448, h);
    if (tb_h_dyn < sc(72, 1448, h)) tb_h_dyn = sc(72, 1448, h);
    int info_y = after_board + (avail_btm - (info_h_dyn + tb_gap_v + tb_h_dyn)) / 2;
    l->info_strip = (SK_Rect){ bx, info_y, board_px, info_h_dyn };

    int tb_y = info_y + info_h_dyn + tb_gap_v;
    int tb_gap = sc(12, 1072, w);
    int tb_w = (board_px - tb_gap * 3) / 4;
    for (int i = 0; i < 4; i++) {
        int x = bx + i * (tb_w + tb_gap);
        int ww = (i == 3) ? (bx + board_px - x) : tb_w;
        l->toolbar[i] = (SK_Rect){ x, tb_y, ww, tb_h_dyn };
    }
    l->footer = (SK_Rect){ bx, h - pad_y - ft_h, board_px, ft_h };

    /* ---- Bottom Result Card (sits cleanly BELOW the 3x3 board!) ---- */
    int rc_y = after_board + (avail_btm - rc_h) / 2;
    l->res_card = (SK_Rect){ bx, rc_y, board_px, rc_h };
    int rcp = sc(22, 1072, w);
    int rbg = sc(12, 1072, w);
    int rbh = sc(68, 1448, h);
    int rby = rc_y + rc_h - sc(18, 1448, h) - rbh;
    int rbw1 = (board_px - rcp * 2 - rbg * 2) * 44 / 100;
    int rbw2 = (board_px - rcp * 2 - rbg * 2 - rbw1) / 2;
    l->res_rematch = (SK_Rect){ bx + rcp, rby, rbw1, rbh };
    l->res_view    = (SK_Rect){ bx + rcp + rbw1 + rbg, rby, rbw2, rbh };
    l->res_home    = (SK_Rect){ bx + rcp + rbw1 + rbg + rbw2 + rbg, rby,
                                board_px - rcp * 2 - rbw1 - rbg * 2 - rbw2, rbh };

    /* ---- In-Game Pause Menu ---- */
    int gmw = (w * 84) / 100;
    int gmh = sc(790, 1448, h);
    int gmx = (w - gmw) / 2;
    int gmy = (h - gmh) / 2;
    int gmp = sc(34, 1072, w);
    int gmb_h = sc(86, 1448, h);
    int gmgap = sc(14, 1448, h);
    int gy = gmy + sc(178, 1448, h);
    l->gm_card         = (SK_Rect){ gmx, gmy, gmw, gmh };
    l->gm_resume       = (SK_Rect){ gmx + gmp, gy, gmw - gmp * 2, gmb_h }; gy += gmb_h + gmgap;
    l->gm_restart      = (SK_Rect){ gmx + gmp, gy, gmw - gmp * 2, gmb_h }; gy += gmb_h + gmgap;
    l->gm_switch_mode  = (SK_Rect){ gmx + gmp, gy, gmw - gmp * 2, gmb_h }; gy += gmb_h + gmgap;
    l->gm_reset_scores = (SK_Rect){ gmx + gmp, gy, gmw - gmp * 2, gmb_h }; gy += gmb_h + sc(38, 1448, h);
    int gmw2 = (gmw - gmp * 2 - gmgap) / 2;
    l->gm_settings     = (SK_Rect){ gmx + gmp, gy, gmw2, gmb_h };
    l->gm_home         = (SK_Rect){ gmx + gmp + gmw2 + gmgap, gy, gmw - gmp * 2 - gmw2 - gmgap, gmb_h };

    /* ---- Confirm Reset Scores Modal ---- */
    int cfw = (w * 82) / 100;
    int cfh = sc(350, 1448, h);
    int cfx = (w - cfw) / 2;
    int cfy = (h - cfh) / 2;
    int cfp = sc(34, 1072, w);
    int cfbh = sc(82, 1448, h);
    int cfbg = sc(16, 1072, w);
    int cfbw = (cfw - cfp * 2 - cfbg) / 2;
    l->cf_card    = (SK_Rect){ cfx, cfy, cfw, cfh };
    l->cf_cancel  = (SK_Rect){ cfx + cfp, cfy + cfh - cfp - cfbh, cfbw, cfbh };
    l->cf_confirm = (SK_Rect){ cfx + cfp + cfbw + cfbg, cfy + cfh - cfp - cfbh,
                               cfw - cfp * 2 - cfbw - cfbg, cfbh };

    /* ---- Options Screen ---- */
    int nav_w = sc(170, 1072, w);
    int nav_h = sc(72, 1448, h);
    l->o_back = (SK_Rect){ pad_x, pad_y + sc(10, 1448, h), nav_w, nav_h };
    int oy = l->o_back.y + nav_h + sc(52, 1448, h);
    int orow_h = sc(114, 1448, h);
    int ogap = sc(16, 1448, h);
    for (int i = 0; i < 6; i++) {
        l->o_rows[i] = (SK_Rect){ pad_x, oy + i * (orow_h + ogap), inner_w, orow_h };
    }
    int util_y = oy + 6 * (orow_h + ogap) + sc(38, 1448, h);
    int util_h = sc(92, 1448, h);
    l->o_quick_btn = (SK_Rect){ pad_x, util_y, inner_w, util_h };
    l->o_clean_screen = (SK_Rect){ pad_x, util_y + util_h + sc(18, 1448, h), inner_w, util_h };
}

void tt_ui_init(TT_UI *ui, int w, int h) {
    memset(ui, 0, sizeof(*ui));
    ui->screen = TT_SCREEN_TITLE;
    ui->options_return_to = TT_SCREEN_TITLE;
    ui->selected_mode = TT_MODE_NORMAL;
    ui->pending_cell = -1;
    tt_ui_layout(&ui->lay, w, h);
    snprintf(ui->status_msg, sizeof(ui->status_msg), "Toca una casilla libre para jugar");
}

void tt_ui_set_status(TT_UI *ui, const char *msg) {
    snprintf(ui->status_msg, sizeof(ui->status_msg), "%s", msg ? msg : "");
}

/* ---------- Screen Renderers ---------- */

static void draw_title_emblem(SK_Canvas *c, int cx, int y, int size) {
    int cell = size / 3;
    int bs = cell * 3;
    int bx = cx - bs / 2;

    sk_fill_round_rect(c, bx, y, bs, bs, stroke_sc(12, c->w), COL_WHITE);
    for (int i = 1; i <= 2; i++) {
        sk_fill_rect(c, bx + i * cell - stroke_sc(2, c->w), y + stroke_sc(4, c->w),
                     stroke_sc(4, c->w), bs - stroke_sc(8, c->w), COL_INK);
        sk_fill_rect(c, bx + stroke_sc(4, c->w), y + i * cell - stroke_sc(2, c->w),
                     bs - stroke_sc(8, c->w), stroke_sc(4, c->w), COL_INK);
    }
    sk_round_rect_outline(c, bx, y, bs, bs, stroke_sc(12, c->w), stroke_sc(4, c->w), COL_INK);

    float r = (float)cell * 0.27f;
    float st = (float)stroke_sc(6, c->w);
    draw_mark_x(c, (float)(bx + cell * 0 + cell / 2), (float)(y + cell * 0 + cell / 2), r, st, COL_INK);
    draw_mark_x(c, (float)(bx + cell * 1 + cell / 2), (float)(y + cell * 1 + cell / 2), r, st, COL_INK);
    draw_mark_x(c, (float)(bx + cell * 2 + cell / 2), (float)(y + cell * 2 + cell / 2), r, st, COL_INK);
    draw_mark_o(c, (float)(bx + cell * 2 + cell / 2), (float)(y + cell * 0 + cell / 2), r, st, COL_GRAY_DIM);
    /* Faded O to hint at Infinite mode */
    draw_mark_o(c, (float)(bx + cell * 0 + cell / 2), (float)(y + cell * 2 + cell / 2), r, st * 0.85f, COL_GRAY_LT);

    sk_line_aa(c, (float)(bx + cell / 4), (float)(y + cell / 4),
               (float)(bx + bs - cell / 4), (float)(y + bs - cell / 4), st * 1.9f, COL_WHITE);
    sk_line_aa(c, (float)(bx + cell / 4), (float)(y + cell / 4),
               (float)(bx + bs - cell / 4), (float)(y + bs - cell / 4), st * 0.9f, COL_BLACK);
}

static void render_title(SK_Canvas *c, const TT_UI *ui, const TT_Game *g) {
    const TT_Layout *l = &ui->lay;
    sk_clear(c, COL_PAPER);

    /* Crisp double frame matching Kindle Sudoku */
    int m = sc(16, 1072, l->w);
    int r = sc(18, 1072, l->w);
    sk_round_rect_outline(c, m, m, l->w - m * 2, l->h - m * 2, r, stroke_sc(3, l->w), COL_INK);

    int emb_sz = sc(168, 1448, l->h);
    draw_title_emblem(c, l->w / 2, sc(68, 1448, l->h), emb_sz);

    sk_text_draw_aligned(c, 0, sc(250, 1448, l->h), l->w, sc(76, 1448, l->h),
                         "3 EN RAYA", font_sc(66, l->h), true, COL_BLACK, SK_ALIGN_CENTER);
    sk_text_draw_aligned(c, 0, sc(326, 1448, l->h), l->w, sc(36, 1448, l->h),
                         "EDICIÓN E-INK · MODO PORTRAIT", font_sc(21, l->h), false, COL_GRAY_DIM, SK_ALIGN_CENTER);

    /* Continue active in-progress game card */
    int btn_r = sc(16, 1072, l->w);
    if (g->active && g->phase == TT_PHASE_PLAYING) {
        sk_fill_round_rect(c, l->t_continue.x, l->t_continue.y, l->t_continue.w, l->t_continue.h, btn_r, COL_INK);
        sk_text_draw_aligned(c, l->t_continue.x, l->t_continue.y + sc(16, 1448, l->h),
                             l->t_continue.w, sc(42, 1448, l->h),
                             "CONTINUAR PARTIDA", font_sc(31, l->h), true, COL_PAPER, SK_ALIGN_CENTER);
        char sub[96];
        if (g->rival == TT_RIVAL_2P) {
            snprintf(sub, sizeof(sub), "%s · 2 Jugadores · Turno %s · Mov. %d",
                     tt_mode_name(g->mode), tt_mark_name(g->turn), g->moves);
        } else {
            snprintf(sub, sizeof(sub), "%s · vs IA %s · Turno %s · Mov. %d",
                     tt_mode_name(g->mode), tt_diff_name(g->diff), tt_mark_name(g->turn), g->moves);
        }
        sk_text_draw_aligned(c, l->t_continue.x, l->t_continue.y + sc(60, 1448, l->h),
                             l->t_continue.w, sc(30, 1448, l->h),
                             sub, font_sc(21, l->h), false, COL_LINE_LT, SK_ALIGN_CENTER);
    } else {
        sk_fill_round_rect(c, l->t_continue.x, l->t_continue.y, l->t_continue.w, l->t_continue.h, btn_r, COL_SOFT);
        sk_round_rect_outline(c, l->t_continue.x, l->t_continue.y, l->t_continue.w, l->t_continue.h,
                              btn_r, stroke_sc(2, l->w), COL_LINE_LT);
        sk_text_draw_aligned(c, l->t_continue.x, l->t_continue.y, l->t_continue.w, l->t_continue.h,
                             "ELIGE UN MODO Y EMPIEZA A JUGAR", font_sc(24, l->h), true, COL_GRAY_DIM, SK_ALIGN_CENTER);
    }

    /* Mode selector (Normal / Infinito) */
    const char *m_titles[2] = { "MODO NORMAL", "MODO INFINITO" };
    const char *m_subs[2]   = { "Clásico 3×3 · Con empate", "Máx. 3 fichas · Desaparecen" };
    for (int i = 0; i < 2; i++) {
        SK_Rect mr = l->t_mode[i];
        bool sel = (ui->selected_mode == (TT_Mode)i);
        sk_fill_round_rect(c, mr.x, mr.y, mr.w, mr.h, btn_r, sel ? COL_INK : COL_WHITE);
        if (!sel) {
            sk_round_rect_outline(c, mr.x, mr.y, mr.w, mr.h, btn_r, stroke_sc(3, l->w), COL_INK);
        }
        if (sel) {
            sk_draw_icon(c, SK_ICON_CHECK, mr.x + mr.w - sc(50, 1072, l->w), mr.y + sc(18, 1448, l->h),
                         sc(30, 1072, l->w), COL_PAPER);
        }
        sk_text_draw_aligned(c, mr.x + sc(22, 1072, l->w), mr.y + sc(18, 1448, l->h),
                             mr.w - sc(64, 1072, l->w), sc(40, 1448, l->h),
                             m_titles[i], font_sc(26, l->h), true, sel ? COL_PAPER : COL_INK, SK_ALIGN_LEFT);
        sk_text_draw_aligned(c, mr.x + sc(22, 1072, l->w), mr.y + sc(62, 1448, l->h),
                             mr.w - sc(32, 1072, l->w), sc(32, 1448, l->h),
                             m_subs[i], font_sc(19, l->h), false, sel ? COL_LINE_LT : COL_GRAY_DIM, SK_ALIGN_LEFT);
    }

    /* 2-Player Multiplayer button */
    SK_Rect mp = l->t_multi;
    sk_fill_round_rect(c, mp.x, mp.y, mp.w, mp.h, btn_r, COL_SOFT);
    sk_round_rect_outline(c, mp.x, mp.y, mp.w, mp.h, btn_r, stroke_sc(3, l->w), COL_INK);
    char mp_sub[80];
    snprintf(mp_sub, sizeof(mp_sub), "Local en el mismo Kindle · X vs O · %s",
             tt_mode_name(ui->selected_mode));
    sk_text_draw_aligned(c, mp.x + sc(28, 1072, l->w), mp.y + sc(16, 1448, l->h),
                         mp.w - sc(56, 1072, l->w), sc(40, 1448, l->h),
                         "2 JUGADORES (MULTIJUGADOR)", font_sc(27, l->h), true, COL_BLACK, SK_ALIGN_LEFT);
    sk_text_draw_aligned(c, mp.x + sc(28, 1072, l->w), mp.y + sc(60, 1448, l->h),
                         mp.w - sc(56, 1072, l->w), sc(30, 1448, l->h),
                         mp_sub, font_sc(20, l->h), false, COL_GRAY_DARK, SK_ALIGN_LEFT);
    /* Right chevron / mini X-O badge */
    draw_pill(c, mp.x + mp.w - sc(136, 1072, l->w), mp.y + (mp.h - sc(46, 1448, l->h)) / 2,
              sc(108, 1072, l->w), sc(46, 1448, l->h), "JUGAR", font_sc(20, l->h), true);

    /* Section label for AI difficulties */
    char sec[80];
    snprintf(sec, sizeof(sec), "CONTRA LA IA · MODO %s",
             (ui->selected_mode == TT_MODE_INFINITE) ? "INFINITO" : "NORMAL");
    sk_text_draw_aligned(c, l->t_diff[0].x, l->t_diff[0].y - sc(38, 1448, l->h),
                         l->t_continue.w, sc(28, 1448, l->h),
                         sec, font_sc(20, l->h), true, COL_GRAY_DIM, SK_ALIGN_LEFT);

    /* 4 Difficulty Cards */
    for (int i = 0; i < 4; i++) {
        SK_Rect dr = l->t_diff[i];
        TT_Diff d = (TT_Diff)i;
        sk_fill_round_rect(c, dr.x, dr.y, dr.w, dr.h, btn_r, COL_WHITE);
        sk_round_rect_outline(c, dr.x, dr.y, dr.w, dr.h, btn_r, stroke_sc(3, l->w), COL_INK);
        sk_text_draw_aligned(c, dr.x + sc(24, 1072, l->w), dr.y + sc(20, 1448, l->h),
                             dr.w - sc(140, 1072, l->w), sc(38, 1448, l->h),
                             tt_diff_name(d), font_sc(28, l->h), true, COL_BLACK, SK_ALIGN_LEFT);
        draw_dots_rating(c, dr.x + dr.w - sc(22, 1072, l->w), dr.y + sc(39, 1448, l->h),
                         i + 1, 4, sc(8, 1072, l->w), sc(8, 1072, l->w), COL_INK, COL_GRAY_MID);
        sk_text_draw_aligned(c, dr.x + sc(24, 1072, l->w), dr.y + sc(66, 1448, l->h),
                             dr.w - sc(36, 1072, l->w), sc(30, 1448, l->h),
                             tt_diff_desc(d), font_sc(19, l->h), false, COL_GRAY_DIM, SK_ALIGN_LEFT);
    }

    draw_button(c, l->t_options, "AJUSTES", font_sc(25, l->h), false, true, btn_r);
    draw_button(c, l->t_quit, "SALIR", font_sc(25, l->h), false, true, btn_r);

#ifndef APP_VERSION
#define APP_VERSION "1.1.0"
#endif
    sk_text_draw_aligned(c, 0, l->h - sc(72, 1448, l->h), l->w, sc(32, 1448, l->h),
                         "v" APP_VERSION " · Marcadores guardados automáticamente · Kindle E-Ink",
                         font_sc(19, l->h), true, COL_GRAY_DIM, SK_ALIGN_CENTER);
}

static void draw_score_card(SK_Canvas *c, SK_Rect r, const char *label, const char *value,
                            const char *sub, bool active, bool dim) {
    int rad = sc(14, 1072, c->w);
    uint8_t bg = active ? COL_INK : (dim ? COL_PAPER : COL_WHITE);
    uint8_t fg = active ? COL_PAPER : COL_BLACK;
    uint8_t sg = active ? COL_LINE_LT : COL_GRAY_DIM;

    sk_fill_round_rect(c, r.x, r.y, r.w, r.h, rad, bg);
    sk_round_rect_outline(c, r.x, r.y, r.w, r.h, rad,
                          stroke_sc(active ? 4 : 2, c->w),
                          active ? COL_INK : COL_LINE_LT);

    sk_text_draw_aligned(c, r.x + sc(8, 1072, c->w), r.y + sc(10, 1448, c->h),
                         r.w - sc(16, 1072, c->w), sc(26, 1448, c->h),
                         label, font_sc(19, c->h), true, sg, SK_ALIGN_CENTER);
    sk_text_draw_aligned(c, r.x, r.y + sc(36, 1448, c->h),
                         r.w, sc(46, 1448, c->h),
                         value, font_sc(40, c->h), true, fg, SK_ALIGN_CENTER);
    if (sub && sub[0]) {
        int sub_y = r.y + sc(82, 1448, c->h);
        int sub_h = sc(24, 1448, c->h);
        if (active) {
            int px = font_sc(16, c->h);
            int tw = sk_text_width(sub, px, true);
            int dot_r = sc(5, 1072, c->w);
            int dot_gap = sc(8, 1072, c->w);
            int total_w = dot_r * 2 + dot_gap + tw;
            int sx = r.x + (r.w - total_w) / 2;
            sk_fill_circle(c, sx + dot_r, sub_y + sub_h / 2, dot_r, COL_WHITE);
            sk_text_draw_aligned(c, sx + dot_r * 2 + dot_gap, sub_y, tw + 6, sub_h,
                                 sub, px, true, COL_WHITE, SK_ALIGN_LEFT);
        } else {
            sk_text_draw_aligned(c, r.x + sc(4, 1072, c->w), sub_y,
                                 r.w - sc(8, 1072, c->w), sub_h,
                                 sub, font_sc(16, c->h), true, COL_GRAY_DIM, SK_ALIGN_CENTER);
        }
    }
}

static void render_board(SK_Canvas *c, const TT_UI *ui, const TT_Game *g) {
    const TT_Layout *l = &ui->lay;
    SK_Rect b = l->board;
    int cs = l->cell_sz;
    int rad = sc(20, 1072, l->w);

    sk_fill_round_rect(c, b.x, b.y, b.w, b.h, rad, COL_WHITE);

    int next_v_turn = tt_game_next_vanish(g, g->turn);
    int next_v_x = tt_game_next_vanish(g, TT_X);
    int next_v_o = tt_game_next_vanish(g, TT_O);

    /* Cell backgrounds */
    for (int cell = 0; cell < TT_CELLS; cell++) {
        int row = cell / 3, col = cell % 3;
        int cx = b.x + col * cs;
        int cy = b.y + row * cs;
        int pad = stroke_sc(4, l->w);
        if (is_win_cell(g, cell)) {
            sk_fill_round_rect(c, cx + pad, cy + pad, cs - pad * 2, cs - pad * 2,
                               sc(10, 1072, l->w), COL_TINT);
        } else if (g->phase == TT_PHASE_PLAYING && g->opts.highlight_last && cell == g->last_move) {
            sk_fill_round_rect(c, cx + pad, cy + pad, cs - pad * 2, cs - pad * 2,
                               sc(10, 1072, l->w), COL_PAPER);
        }
    }

    /* Thick crisp inner grid lines */
    int line_t = stroke_sc(6, l->w);
    int inset = sc(12, 1072, l->w);
    for (int i = 1; i <= 2; i++) {
        sk_fill_round_rect(c, b.x + i * cs - line_t / 2, b.y + inset,
                           line_t, b.h - inset * 2, line_t / 2, COL_INK);
        sk_fill_round_rect(c, b.x + inset, b.y + i * cs - line_t / 2,
                           b.w - inset * 2, line_t, line_t / 2, COL_INK);
    }
    sk_round_rect_outline(c, b.x, b.y, b.w, b.h, rad, stroke_sc(5, l->w), COL_INK);

    /* Draw marks + Infinite FIFO badges + hint + last vanished ghost */
    float mark_r = (float)cs * 0.255f;
    float mark_st = (float)cs * 0.088f;
    if (mark_st < 5.0f) mark_st = 5.0f;

    for (int cell = 0; cell < TT_CELLS; cell++) {
        int row = cell / 3, col = cell % 3;
        int x0 = b.x + col * cs;
        int y0 = b.y + row * cs;
        float cx = (float)(x0 + cs / 2);
        float cy = (float)(y0 + cs / 2);
        uint8_t m = g->board[cell];

        /* Subtle indicator on the empty cell where the oldest mark just vanished */
        if (m == TT_EMPTY && g->mode == TT_MODE_INFINITE &&
            g->phase == TT_PHASE_PLAYING && cell == g->last_vanished) {
            int gp = cs / 5;
            sk_round_rect_dashed(c, x0 + gp, y0 + gp, cs - gp * 2, cs - gp * 2,
                                 sc(12, 1072, l->w), stroke_sc(2, l->w),
                                 sc(10, 1072, l->w), COL_GRAY_LT);
            sk_text_draw_aligned(c, x0, y0, cs, cs,
                                 "salió", font_sc(21, l->h), false, COL_GRAY_MID, SK_ALIGN_CENTER);
        }

        /* Hint highlight */
        if (m == TT_EMPTY && g->phase == TT_PHASE_PLAYING && cell == g->hint_cell) {
            int hp = sc(18, 1072, l->w);
            sk_round_rect_dashed(c, x0 + hp, y0 + hp, cs - hp * 2, cs - hp * 2,
                                 sc(14, 1072, l->w), stroke_sc(4, l->w),
                                 sc(14, 1072, l->w), COL_INK);
            int pw = sc(96, 1072, l->w), ph = sc(32, 1448, l->h);
            draw_pill(c, x0 + (cs - pw) / 2, y0 + (cs - ph) / 2, pw, ph,
                      "PISTA", font_sc(19, l->h), true);
        }

        if (m == TT_EMPTY) continue;

        bool is_win = is_win_cell(g, cell);
        bool will_vanish_now = (g->phase == TT_PHASE_PLAYING && cell == next_v_turn);
        bool oldest_opp = (g->phase == TT_PHASE_PLAYING && g->mode == TT_MODE_INFINITE &&
                           (cell == next_v_x || cell == next_v_o) && !will_vanish_now);

        uint8_t col_mark = COL_BLACK;
        float st = mark_st;
        if (g->phase == TT_PHASE_WIN && !is_win) {
            col_mark = COL_GRAY_MID;
        } else if (will_vanish_now) {
            col_mark = COL_GRAY_MID;
            st = mark_st * 0.78f;
            int dp = sc(20, 1072, l->w);
            sk_round_rect_dashed(c, x0 + dp, y0 + dp, cs - dp * 2, cs - dp * 2,
                                 sc(14, 1072, l->w), stroke_sc(3, l->w),
                                 sc(12, 1072, l->w), COL_GRAY_DIM);
        } else if (oldest_opp) {
            col_mark = COL_GRAY_DIM;
        }

        if (m == TT_X) {
            draw_mark_x(c, cx, cy, mark_r, st, col_mark);
        } else {
            draw_mark_o(c, cx, cy, mark_r, st, col_mark);
        }

        /* Infinite mode FIFO age & SALE badge */
        if (g->mode == TT_MODE_INFINITE && g->phase == TT_PHASE_PLAYING) {
            int age = tt_game_mark_age(g, cell);
            if (age > 0) {
                char age_s[4];
                snprintf(age_s, sizeof(age_s), "%d", age);
                int bs = sc(34, 1072, l->w);
                int bx = x0 + cs - bs - sc(18, 1072, l->w);
                int by = y0 + sc(16, 1448, l->h);
                sk_fill_circle(c, bx + bs / 2, by + bs / 2, bs / 2,
                               will_vanish_now ? COL_INK : COL_SOFT);
                sk_circle_outline(c, bx + bs / 2, by + bs / 2, bs / 2,
                                  stroke_sc(2, l->w), COL_INK);
                sk_text_draw_aligned(c, bx, by, bs, bs, age_s, font_sc(18, l->h), true,
                                     will_vanish_now ? COL_PAPER : COL_INK, SK_ALIGN_CENTER);
            }
            if (will_vanish_now && g->opts.inf_label_mode == 0) {
                int pw = sc(84, 1072, l->w), ph = sc(28, 1448, l->h);
                draw_pill(c, x0 + (cs - pw) / 2, y0 + cs - ph - sc(14, 1448, l->h),
                          pw, ph, "SALE", font_sc(17, l->h), true);
            }
        }
    }

    /* Bold winning strike line with white halo so it pops cleanly */
    if (g->phase == TT_PHASE_WIN) {
        int c0 = g->win_line[0], c2 = g->win_line[2];
        float x0 = (float)(b.x + (c0 % 3) * cs + cs / 2);
        float y0 = (float)(b.y + (c0 / 3) * cs + cs / 2);
        float x1 = (float)(b.x + (c2 % 3) * cs + cs / 2);
        float y1 = (float)(b.y + (c2 / 3) * cs + cs / 2);

        /* Slight extension past centers */
        float dx = x1 - x0, dy = y1 - y0;
        float ext = 0.16f;
        x0 -= dx * ext; y0 -= dy * ext;
        x1 += dx * ext; y1 += dy * ext;

        float lw = (float)stroke_sc(16, l->w);
        sk_line_aa(c, x0, y0, x1, y1, lw * 1.9f, COL_WHITE);
        sk_line_aa(c, x0, y0, x1, y1, lw, COL_BLACK);
    }
}

static void render_result_card(SK_Canvas *c, const TT_UI *ui, const TT_Game *g) {
    const TT_Layout *l = &ui->lay;
    SK_Rect rc = l->res_card;
    int rad = sc(20, 1072, l->w);

    sk_fill_round_rect(c, rc.x, rc.y, rc.w, rc.h, rad, COL_WHITE);
    sk_round_rect_outline(c, rc.x, rc.y, rc.w, rc.h, rad, stroke_sc(4, l->w), COL_INK);

    const char *headline = "¡EMPATE!";
    if (g->phase == TT_PHASE_WIN) {
        if (g->rival == TT_RIVAL_AI) {
            headline = (g->winner == g->human_mark) ? "¡GANASTE!" : "¡GANÓ LA IA!";
        } else {
            headline = (g->winner == TT_X) ? "¡GANÓ J1 (X)!" : "¡GANÓ J2 (O)!";
        }
    }

    char sub[96];
    const TT_Score *sc_cur = tt_game_current_score_const(g);
    if (g->rival == TT_RIVAL_AI) {
        if (g->mode == TT_MODE_INFINITE) {
            snprintf(sub, sizeof(sub), "Infinito · %s · %d mov.  |  Tú %u · IA %u",
                     tt_diff_name(g->diff), g->moves, sc_cur->wins_p1, sc_cur->wins_p2);
        } else {
            snprintf(sub, sizeof(sub), "Normal · %s · %d mov.  |  Tú %u · Emp %u · IA %u",
                     tt_diff_name(g->diff), g->moves, sc_cur->wins_p1, sc_cur->draws, sc_cur->wins_p2);
        }
    } else {
        if (g->mode == TT_MODE_INFINITE) {
            snprintf(sub, sizeof(sub), "Infinito · 2J · %d mov.  |  J1 %u · J2 %u",
                     g->moves, sc_cur->wins_p1, sc_cur->wins_p2);
        } else {
            snprintf(sub, sizeof(sub), "Normal · 2J · %d mov.  |  J1 %u · Emp %u · J2 %u",
                     g->moves, sc_cur->wins_p1, sc_cur->draws, sc_cur->wins_p2);
        }
    }

    sk_text_draw_aligned(c, rc.x + sc(20, 1072, l->w), rc.y + sc(16, 1448, l->h),
                         rc.w - sc(40, 1072, l->w), sc(48, 1448, l->h),
                         headline, font_sc(38, l->h), true, COL_BLACK, SK_ALIGN_CENTER);
    sk_text_draw_aligned(c, rc.x + sc(20, 1072, l->w), rc.y + sc(66, 1448, l->h),
                         rc.w - sc(40, 1072, l->w), sc(32, 1448, l->h),
                         sub, font_sc(20, l->h), false, COL_GRAY_DARK, SK_ALIGN_CENTER);

    int br = sc(14, 1072, l->w);
    draw_button(c, l->res_rematch, "REVANCHA", font_sc(24, l->h), true, true, br);
    draw_button(c, l->res_view, "VER TABLERO", font_sc(20, l->h), false, true, br);
    draw_button(c, l->res_home, "INICIO", font_sc(21, l->h), false, true, br);
}

static void render_game_menu(SK_Canvas *c, const TT_UI *ui, const TT_Game *g) {
    const TT_Layout *l = &ui->lay;
    SK_Rect mc = l->gm_card;
    int rad = sc(22, 1072, l->w);

    /* Subtle scrim border shadow */
    sk_fill_round_rect(c, mc.x + sc(8, 1072, l->w), mc.y + sc(8, 1448, l->h),
                       mc.w, mc.h, rad, COL_GRAY_LT);
    sk_fill_round_rect(c, mc.x, mc.y, mc.w, mc.h, rad, COL_WHITE);
    sk_round_rect_outline(c, mc.x, mc.y, mc.w, mc.h, rad, stroke_sc(4, l->w), COL_INK);

    sk_text_draw_aligned(c, mc.x, mc.y + sc(42, 1448, l->h), mc.w, sc(52, 1448, l->h),
                         "MENÚ DE PARTIDA", font_sc(38, l->h), true, COL_BLACK, SK_ALIGN_CENTER);
    char sub[80];
    if (g->rival == TT_RIVAL_2P) {
        snprintf(sub, sizeof(sub), "Modo %s · 2 Jugadores (Local)", tt_mode_name(g->mode));
    } else {
        snprintf(sub, sizeof(sub), "Modo %s · vs IA (%s)", tt_mode_name(g->mode), tt_diff_name(g->diff));
    }
    sk_text_draw_aligned(c, mc.x, mc.y + sc(100, 1448, l->h), mc.w, sc(36, 1448, l->h),
                         sub, font_sc(22, l->h), false, COL_GRAY_DIM, SK_ALIGN_CENTER);

    int br = sc(14, 1072, l->w);
    draw_button(c, l->gm_resume, "REANUDAR", font_sc(26, l->h), true, true, br);
    draw_button(c, l->gm_restart, "REINICIAR RONDA", font_sc(24, l->h), false, true, br);
    draw_button(c, l->gm_switch_mode,
                (g->mode == TT_MODE_INFINITE) ? "CAMBIAR A MODO NORMAL" : "CAMBIAR A MODO INFINITO",
                font_sc(24, l->h), false, true, br);
    draw_button(c, l->gm_reset_scores, "REINICIAR MARCADOR", font_sc(24, l->h), false, true, br);
    draw_button(c, l->gm_settings, "AJUSTES", font_sc(24, l->h), false, true, br);
    draw_button(c, l->gm_home, "INICIO", font_sc(24, l->h), false, true, br);
}

static void render_confirm_reset(SK_Canvas *c, const TT_UI *ui) {
    const TT_Layout *l = &ui->lay;
    SK_Rect cc = l->cf_card;
    int rad = sc(20, 1072, l->w);

    sk_fill_round_rect(c, cc.x + sc(6, 1072, l->w), cc.y + sc(6, 1448, l->h),
                       cc.w, cc.h, rad, COL_GRAY_LT);
    sk_fill_round_rect(c, cc.x, cc.y, cc.w, cc.h, rad, COL_WHITE);
    sk_round_rect_outline(c, cc.x, cc.y, cc.w, cc.h, rad, stroke_sc(4, l->w), COL_INK);

    sk_text_draw_aligned(c, cc.x + sc(28, 1072, l->w), cc.y + sc(42, 1448, l->h),
                         cc.w - sc(56, 1072, l->w), sc(48, 1448, l->h),
                         "¿Reiniciar marcador?", font_sc(34, l->h), true, COL_BLACK, SK_ALIGN_CENTER);
    sk_text_draw_aligned(c, cc.x + sc(32, 1072, l->w), cc.y + sc(104, 1448, l->h),
                         cc.w - sc(64, 1072, l->w), sc(68, 1448, l->h),
                         "Se pondrán en 0 las victorias y empates de este modo.",
                         font_sc(22, l->h), false, COL_GRAY_DARK, SK_ALIGN_CENTER);

    int br = sc(14, 1072, l->w);
    draw_button(c, l->cf_cancel, "CANCELAR", font_sc(24, l->h), false, true, br);
    draw_button(c, l->cf_confirm, "REINICIAR", font_sc(24, l->h), true, true, br);
}

static void render_game(SK_Canvas *c, const TT_UI *ui, const TT_Game *g) {
    const TT_Layout *l = &ui->lay;
    sk_clear(c, COL_PAPER);

    /* Header */
    int title_y = l->header.y + sc(6, 1448, l->h);
    sk_text_draw(c, l->header.x, title_y, "3 EN RAYA", font_sc(38, l->h), true, COL_BLACK);
    int tw = sk_text_width("3 EN RAYA", font_sc(38, l->h), true);
    int pw = sc(120, 1072, l->w), ph = sc(34, 1448, l->h);
    draw_pill(c, l->header.x + tw + sc(14, 1072, l->w), title_y + sc(6, 1448, l->h),
              pw, ph, (g->mode == TT_MODE_INFINITE) ? "INFINITO" : "NORMAL",
              font_sc(17, l->h), g->mode == TT_MODE_INFINITE);

    char hsub[80];
    if (g->rival == TT_RIVAL_2P) {
        snprintf(hsub, sizeof(hsub), "2 Jugadores · Local · Mov. %d", g->moves);
    } else {
        snprintf(hsub, sizeof(hsub), "vs IA · %s · Juegas con %s · Mov. %d",
                 tt_diff_name(g->diff), tt_mark_name(g->human_mark), g->moves);
    }
    sk_text_draw(c, l->header.x, l->header.y + sc(52, 1448, l->h),
                 hsub, font_sc(20, l->h), false, COL_GRAY_DIM);

    /* Quick settings gear button */
    SK_Rect bq = l->btn_quick;
    sk_fill_round_rect(c, bq.x, bq.y, bq.w, bq.h, sc(14, 1072, l->w), COL_WHITE);
    sk_round_rect_outline(c, bq.x, bq.y, bq.w, bq.h, sc(14, 1072, l->w), stroke_sc(3, l->w), COL_INK);
    int gsz = (bq.h * 56) / 100;
    sk_draw_icon(c, SK_ICON_GEAR, bq.x + (bq.w - gsz) / 2, bq.y + (bq.h - gsz) / 2, gsz, COL_INK);

    /* Menu button */
    SK_Rect bm = l->btn_menu;
    sk_fill_round_rect(c, bm.x, bm.y, bm.w, bm.h, sc(14, 1072, l->w), COL_WHITE);
    sk_round_rect_outline(c, bm.x, bm.y, bm.w, bm.h, sc(14, 1072, l->w), stroke_sc(3, l->w), COL_INK);
    sk_draw_icon(c, SK_ICON_MENU, bm.x + sc(16, 1072, l->w), bm.y + (bm.h - sc(28, 1072, l->w)) / 2,
                 sc(28, 1072, l->w), COL_INK);
    sk_text_draw_aligned(c, bm.x + sc(48, 1072, l->w), bm.y, bm.w - sc(58, 1072, l->w), bm.h,
                         "MENÚ", font_sc(22, l->h), true, COL_INK, SK_ALIGN_CENTER);

    /* Scoreboard strip */
    const TT_Score *sc_cur = tt_game_current_score_const(g);
    uint32_t x_wins = (g->rival == TT_RIVAL_AI && g->human_mark == TT_O) ? sc_cur->wins_p2 : sc_cur->wins_p1;
    uint32_t o_wins = (g->rival == TT_RIVAL_AI && g->human_mark == TT_O) ? sc_cur->wins_p1 : sc_cur->wins_p2;
    const char *x_lbl = (g->rival == TT_RIVAL_2P) ? "J1 · X" : ((g->human_mark == TT_X) ? "TÚ · X" : "IA · X");
    const char *o_lbl = (g->rival == TT_RIVAL_2P) ? "J2 · O" : ((g->human_mark == TT_O) ? "TÚ · O" : "IA · O");

    char xv[16], ov[16], mv[16];
    snprintf(xv, sizeof(xv), "%u", x_wins);
    snprintf(ov, sizeof(ov), "%u", o_wins);
    snprintf(mv, sizeof(mv), "%u", sc_cur->draws);

    bool x_active = (g->phase == TT_PHASE_PLAYING && g->turn == TT_X);
    bool o_active = (g->phase == TT_PHASE_PLAYING && g->turn == TT_O);
    draw_score_card(c, l->score_cards[0], x_lbl, xv, x_active ? "TURNO" : "", x_active, false);
    if (g->mode == TT_MODE_INFINITE) {
        draw_score_card(c, l->score_cards[1], "MODO", "∞", "MÁX 3/JUG", false, true);
    } else {
        draw_score_card(c, l->score_cards[1], "EMPATES", mv, "CLÁSICO", false, true);
    }
    draw_score_card(c, l->score_cards[2], o_lbl, ov, o_active ? "TURNO" : "", o_active, false);

    /* Main 3x3 Board */
    render_board(c, ui, g);

    /* Info strip beneath the board */
    char info[96] = "";
    if (g->phase == TT_PHASE_PLAYING) {
        if (g->mode == TT_MODE_INFINITE) {
            int nv = tt_game_next_vanish(g, g->turn);
            if (nv >= 0) {
                snprintf(info, sizeof(info),
                         "Al tirar %s desaparecerá la ficha más antigua (#1 · SALE)",
                         tt_mark_name(g->turn));
            } else {
                int p = (g->turn == TT_X) ? 0 : 1;
                snprintf(info, sizeof(info),
                         "Infinito · %s tiene %d/3 fichas activas",
                         tt_mark_name(g->turn), g->qcount[p]);
            }
        } else {
            snprintf(info, sizeof(info),
                     ui->ai_thinking ? "Pensando movimiento de la IA..." : "Turno de %s · %s",
                     tt_mark_name(g->turn),
                     (g->rival == TT_RIVAL_2P)
                     ? ((g->turn == TT_X) ? "Jugador 1" : "Jugador 2")
                     : ((g->turn == g->human_mark) ? "Tu turno" : "IA"));
        }
    } else {
        snprintf(info, sizeof(info), "Ronda terminada · Toca REVANCHA para jugar otra");
    }
    sk_fill_round_rect(c, l->info_strip.x, l->info_strip.y, l->info_strip.w, l->info_strip.h,
                       sc(12, 1072, l->w), COL_SOFT);
    sk_text_draw_aligned(c, l->info_strip.x + sc(16, 1072, l->w), l->info_strip.y,
                         l->info_strip.w - sc(32, 1072, l->w), l->info_strip.h,
                         info, font_sc(20, l->h), true, COL_INK, SK_ALIGN_CENTER);

    /* Toolbar (hidden beneath result card when result card is open) */
    if (g->phase == TT_PHASE_PLAYING || ui->viewing_board) {
        const char *tb_lbls[4] = { "DESH.", "PISTA", "NUEVA", "LIMPIAR" };
        SK_Icon tb_icons[4] = { SK_ICON_UNDO, SK_ICON_HINT, SK_ICON_PLUS, SK_ICON_CLEAR };
        bool tb_en[4] = {
            tt_game_can_undo(g),
            (g->phase == TT_PHASE_PLAYING && !ui->ai_thinking),
            true,
            true
        };
        for (int i = 0; i < 4; i++) {
            SK_Rect tr = l->toolbar[i];
            int rad = sc(14, 1072, l->w);
            uint8_t fg = tb_en[i] ? COL_INK : COL_GRAY_LT;
            uint8_t bd = tb_en[i] ? COL_INK : COL_LINE_LT;
            sk_fill_round_rect(c, tr.x, tr.y, tr.w, tr.h, rad, COL_WHITE);
            sk_round_rect_outline(c, tr.x, tr.y, tr.w, tr.h, rad, stroke_sc(2, l->w), bd);
            int isz = sc(30, 1072, l->w);
            sk_draw_icon(c, tb_icons[i], tr.x + (tr.w - isz) / 2, tr.y + sc(16, 1448, l->h), isz, fg);
            sk_text_draw_aligned(c, tr.x, tr.y + sc(52, 1448, l->h), tr.w, sc(32, 1448, l->h),
                                 tb_lbls[i], font_sc(18, l->h), true, fg, SK_ALIGN_CENTER);
        }
    } else {
        render_result_card(c, ui, g);
    }

    /* Footer */
    const char *rm_name = (g->opts.refresh_mode == 0) ? "DU" : (g->opts.refresh_mode == 1 ? "DU4" : "GL16");
    sk_text_draw_aligned(c, l->footer.x, l->footer.y, l->footer.w - sc(80, 1072, l->w), l->footer.h,
                         ui->status_msg, font_sc(18, l->h), false, COL_GRAY_DIM, SK_ALIGN_LEFT);
    sk_text_draw_aligned(c, l->footer.x, l->footer.y, l->footer.w, l->footer.h,
                         rm_name, font_sc(18, l->h), true, COL_GRAY_DIM, SK_ALIGN_RIGHT);

    if (ui->game_menu) {
        render_game_menu(c, ui, g);
    }
    if (ui->confirm_reset_scores) {
        render_confirm_reset(c, ui);
    }
}

static void render_options(SK_Canvas *c, const TT_UI *ui, const TT_Game *g) {
    const TT_Layout *l = &ui->lay;
    sk_clear(c, COL_PAPER);

    /* Back button + title */
    SK_Rect bk = l->o_back;
    int rad = sc(14, 1072, l->w);
    sk_fill_round_rect(c, bk.x, bk.y, bk.w, bk.h, rad, COL_WHITE);
    sk_round_rect_outline(c, bk.x, bk.y, bk.w, bk.h, rad, stroke_sc(3, l->w), COL_INK);
    sk_draw_icon(c, SK_ICON_BACK, bk.x + sc(16, 1072, l->w), bk.y + (bk.h - sc(26, 1072, l->w)) / 2,
                 sc(26, 1072, l->w), COL_INK);
    sk_text_draw_aligned(c, bk.x + sc(44, 1072, l->w), bk.y, bk.w - sc(54, 1072, l->w), bk.h,
                         "VOLVER", font_sc(22, l->h), true, COL_INK, SK_ALIGN_CENTER);

    sk_text_draw_aligned(c, bk.x + bk.w + sc(22, 1072, l->w), bk.y,
                         l->w - bk.x - bk.w - sc(48, 1072, l->w), bk.h,
                         "AJUSTES", font_sc(38, l->h), true, COL_BLACK, SK_ALIGN_LEFT);

    const char *human_vals[3] = { "X (Primero)", "O (Segundo)", "Alternar" };
    const char *p2_vals[3]    = { "X siempre", "O siempre", "Alternar" };
    const char *ref_vals[3]   = { "DU (B/N rápido)", "DU4 (4 grises)", "GL16 (16 grises)" };
    const char *inf_vals[2]   = { "SALE + edad", "Solo edad (1-3)" };

    const char *titles[6] = {
        "Tu ficha (contra la IA)",
        "Quién inicia (2 Jugadores)",
        "Modo de refresco e-ink",
        "Indicador FIFO (Infinito)",
        "Resaltar último movimiento",
        "Rotación de pantalla 180°"
    };
    const char *descs[6] = {
        "Aplica al iniciar o reiniciar una ronda vs IA",
        "Elige quién tira primero en multijugador local",
        "GL16 es más suave; DU es más veloz",
        "Marca claramente qué ficha desaparece al tirar",
        "Sombrea la casilla del tiro más reciente",
        "Útil si sujetas el Kindle al revés"
    };
    const char *vals[6] = {
        human_vals[g->opts.human_side % 3],
        p2_vals[g->opts.p2_starter % 3],
        ref_vals[g->opts.refresh_mode % 3],
        inf_vals[g->opts.inf_label_mode % 2],
        g->opts.highlight_last ? "Sí" : "No",
        g->opts.flip_180 ? "Invertida" : "Normal"
    };

    for (int i = 0; i < 6; i++) {
        SK_Rect rr = l->o_rows[i];
        sk_fill_round_rect(c, rr.x, rr.y, rr.w, rr.h, sc(16, 1072, l->w), COL_WHITE);
        sk_round_rect_outline(c, rr.x, rr.y, rr.w, rr.h, sc(16, 1072, l->w), stroke_sc(2, l->w), COL_INK);
        int pill_w = sc(248, 1072, l->w);
        int pill_h = sc(52, 1448, l->h);
        sk_text_draw_aligned(c, rr.x + sc(26, 1072, l->w), rr.y + sc(18, 1448, l->h),
                             rr.w - pill_w - sc(64, 1072, l->w), sc(38, 1448, l->h),
                             titles[i], font_sc(25, l->h), true, COL_BLACK, SK_ALIGN_LEFT);
        sk_text_draw_aligned(c, rr.x + sc(26, 1072, l->w), rr.y + sc(62, 1448, l->h),
                             rr.w - pill_w - sc(64, 1072, l->w), sc(30, 1448, l->h),
                             descs[i], font_sc(19, l->h), false, COL_GRAY_DIM, SK_ALIGN_LEFT);
        draw_pill(c, rr.x + rr.w - pill_w - sc(22, 1072, l->w),
                  rr.y + (rr.h - pill_h) / 2, pill_w, pill_h, vals[i], font_sc(20, l->h), false);
    }

    draw_button(c, l->o_quick_btn, "LUZ FRONTAL, ÁMBAR, MODO OSCURO Y AVIÓN",
                font_sc(22, l->h), true, true, sc(16, 1072, l->w));
    draw_button(c, l->o_clean_screen, "LIMPIAR PANTALLA (GC16 ANTI-GHOSTING)",
                font_sc(22, l->h), false, true, sc(16, 1072, l->w));
    sk_text_draw_aligned(c, l->pad_x, l->o_clean_screen.y + l->o_clean_screen.h + sc(26, 1448, l->h),
                         l->w - l->pad_x * 2, sc(32, 1448, l->h),
                         "Consejo: desliza hacia abajo desde el borde superior en cualquier pantalla",
                         font_sc(19, l->h), false, COL_GRAY_DIM, SK_ALIGN_CENTER);
}

void tt_ui_render(SK_Canvas *c, const TT_UI *ui, const TT_Game *g) {
    switch (ui->screen) {
        case TT_SCREEN_TITLE:   render_title(c, ui, g); break;
        case TT_SCREEN_GAME:    render_game(c, ui, g); break;
        case TT_SCREEN_OPTIONS: render_options(c, ui, g); break;
        default:                render_title(c, ui, g); break;
    }
    sk_fill_round_rect(c, (c->w - sc(76, 1072, c->w)) / 2, sc(4, 1448, c->h),
                       sc(76, 1072, c->w), sc(5, 1448, c->h) < 3 ? 3 : sc(5, 1448, c->h),
                       2, 0xB8);
}

/* ---------- Input Handling ---------- */

static TT_Action handle_tap_title(TT_UI *ui, TT_Game *g, int x, int y) {
    const TT_Layout *l = &ui->lay;

    if (g->active && g->phase == TT_PHASE_PLAYING && hit(l->t_continue, x, y)) {
        ui->screen = TT_SCREEN_GAME;
        ui->game_menu = false;
        ui->confirm_reset_scores = false;
        ui->viewing_board = false;
        ui->ai_thinking = tt_game_is_ai_turn(g);
        tt_ui_set_status(ui, "Partida reanudada");
        return ui->ai_thinking ? TT_ACT_AI_STEP : TT_ACT_REDRAW;
    }
    for (int i = 0; i < 2; i++) {
        if (hit(l->t_mode[i], x, y)) {
            ui->selected_mode = (TT_Mode)i;
            return TT_ACT_REDRAW;
        }
    }
    if (hit(l->t_multi, x, y)) {
        ui->pending_mode = ui->selected_mode;
        ui->pending_rival = TT_RIVAL_2P;
        ui->pending_diff = g->diff;
        return TT_ACT_START_GAME;
    }
    for (int i = 0; i < 4; i++) {
        if (hit(l->t_diff[i], x, y)) {
            ui->pending_mode = ui->selected_mode;
            ui->pending_rival = TT_RIVAL_AI;
            ui->pending_diff = (TT_Diff)i;
            return TT_ACT_START_GAME;
        }
    }
    if (hit(l->t_options, x, y)) {
        ui->options_return_to = TT_SCREEN_TITLE;
        ui->screen = TT_SCREEN_OPTIONS;
        return TT_ACT_REDRAW;
    }
    if (hit(l->t_quit, x, y)) {
        return TT_ACT_QUIT;
    }
    return TT_ACT_NONE;
}

static TT_Action handle_tap_game(TT_UI *ui, TT_Game *g, int x, int y) {
    const TT_Layout *l = &ui->lay;

    /* Confirm reset modal */
    if (ui->confirm_reset_scores) {
        if (hit(l->cf_cancel, x, y)) {
            ui->confirm_reset_scores = false;
            return TT_ACT_REDRAW;
        }
        if (hit(l->cf_confirm, x, y)) {
            tt_game_reset_scores(g, true);
            ui->confirm_reset_scores = false;
            ui->game_menu = false;
            tt_ui_set_status(ui, "Marcador reiniciado");
            return TT_ACT_SAVE;
        }
        return TT_ACT_NONE;
    }

    /* In-game pause menu */
    if (ui->game_menu) {
        if (hit(l->gm_resume, x, y)) {
            ui->game_menu = false;
            return TT_ACT_REDRAW;
        }
        if (hit(l->gm_restart, x, y)) {
            ui->game_menu = false;
            return TT_ACT_REMATCH;
        }
        if (hit(l->gm_switch_mode, x, y)) {
            ui->game_menu = false;
            return TT_ACT_SWITCH_MODE;
        }
        if (hit(l->gm_reset_scores, x, y)) {
            ui->confirm_reset_scores = true;
            return TT_ACT_REDRAW;
        }
        if (hit(l->gm_settings, x, y)) {
            ui->game_menu = false;
            ui->options_return_to = TT_SCREEN_GAME;
            ui->screen = TT_SCREEN_OPTIONS;
            return TT_ACT_REDRAW;
        }
        if (hit(l->gm_home, x, y)) {
            ui->game_menu = false;
            ui->ai_thinking = false;
            ui->screen = TT_SCREEN_TITLE;
            ui->selected_mode = g->mode;
            return TT_ACT_SAVE;
        }
        if (!hit(l->gm_card, x, y)) {
            ui->game_menu = false;
            return TT_ACT_REDRAW;
        }
        return TT_ACT_NONE;
    }

    /* Quick settings gear button */
    if (hit(l->btn_quick, x, y)) {
        return TT_ACT_OPEN_QUICK;
    }

    /* Top Menu button */
    if (hit(l->btn_menu, x, y)) {
        ui->game_menu = true;
        return TT_ACT_REDRAW;
    }

    /* Result card actions */
    if (g->phase != TT_PHASE_PLAYING && !ui->viewing_board) {
        if (hit(l->res_rematch, x, y)) {
            return TT_ACT_REMATCH;
        }
        if (hit(l->res_view, x, y)) {
            ui->viewing_board = true;
            tt_ui_set_status(ui, "Viendo tablero final · Toca NUEVA para revancha");
            return TT_ACT_REDRAW;
        }
        if (hit(l->res_home, x, y)) {
            ui->screen = TT_SCREEN_TITLE;
            ui->selected_mode = g->mode;
            return TT_ACT_SAVE;
        }
        return TT_ACT_NONE;
    }

    /* Toolbar */
    if (hit(l->toolbar[0], x, y) && tt_game_can_undo(g)) return TT_ACT_UNDO;
    if (hit(l->toolbar[1], x, y) && g->phase == TT_PHASE_PLAYING && !ui->ai_thinking) return TT_ACT_HINT;
    if (hit(l->toolbar[2], x, y)) return TT_ACT_REMATCH;
    if (hit(l->toolbar[3], x, y)) return TT_ACT_FORCE_CLEAR;

    /* Board cell tap */
    if (g->phase == TT_PHASE_PLAYING && !ui->ai_thinking && hit(l->board, x, y)) {
        int col = (x - l->board.x) / l->cell_sz;
        int row = (y - l->board.y) / l->cell_sz;
        if (col >= 0 && col < 3 && row >= 0 && row < 3) {
            int cell = row * 3 + col;
            if (g->board[cell] == TT_EMPTY) {
                ui->pending_cell = cell;
                return TT_ACT_PLAY_CELL;
            }
            tt_ui_set_status(ui, "Esa casilla ya está ocupada");
            return TT_ACT_REDRAW;
        }
    }

    return TT_ACT_NONE;
}

static TT_Action handle_tap_options(TT_UI *ui, TT_Game *g, int x, int y) {
    const TT_Layout *l = &ui->lay;
    if (hit(l->o_back, x, y)) {
        ui->screen = ui->options_return_to;
        return TT_ACT_SAVE;
    }
    if (hit(l->o_rows[0], x, y)) {
        g->opts.human_side = (uint8_t)((g->opts.human_side + 1) % 3);
        return TT_ACT_SAVE;
    }
    if (hit(l->o_rows[1], x, y)) {
        g->opts.p2_starter = (uint8_t)((g->opts.p2_starter + 1) % 3);
        return TT_ACT_SAVE;
    }
    if (hit(l->o_rows[2], x, y)) {
        g->opts.refresh_mode = (uint8_t)((g->opts.refresh_mode + 1) % 3);
        return TT_ACT_SAVE;
    }
    if (hit(l->o_rows[3], x, y)) {
        g->opts.inf_label_mode = (uint8_t)(g->opts.inf_label_mode ? 0 : 1);
        return TT_ACT_SAVE;
    }
    if (hit(l->o_rows[4], x, y)) {
        g->opts.highlight_last = (uint8_t)(g->opts.highlight_last ? 0 : 1);
        return TT_ACT_SAVE;
    }
    if (hit(l->o_rows[5], x, y)) {
        g->opts.flip_180 = (uint8_t)(g->opts.flip_180 ? 0 : 1);
        return TT_ACT_FLIP_180;
    }
    if (hit(l->o_quick_btn, x, y)) {
        return TT_ACT_OPEN_QUICK;
    }
    if (hit(l->o_clean_screen, x, y)) {
        return TT_ACT_FORCE_CLEAR;
    }
    return TT_ACT_NONE;
}

TT_Action tt_ui_handle_input(TT_UI *ui, TT_Game *g, const SK_InputState *in) {
    if (in->quit_requested || (in->keys_pressed & SK_KEY_QUIT)) {
        return TT_ACT_QUIT;
    }
    if (in->keys_pressed & SK_KEY_BACK) {
        if (ui->confirm_reset_scores) { ui->confirm_reset_scores = false; return TT_ACT_REDRAW; }
        if (ui->game_menu) { ui->game_menu = false; return TT_ACT_REDRAW; }
        if (ui->screen == TT_SCREEN_OPTIONS) { ui->screen = ui->options_return_to; return TT_ACT_SAVE; }
        if (ui->screen == TT_SCREEN_GAME) { ui->game_menu = true; return TT_ACT_REDRAW; }
        return TT_ACT_QUIT;
    }

    for (int i = 0; i < SK_MAX_TOUCHES; i++) {
        if (in->touches[i].just_released) {
            int x = in->touches[i].x;
            int y = in->touches[i].y;
            switch (ui->screen) {
                case TT_SCREEN_TITLE:   return handle_tap_title(ui, g, x, y);
                case TT_SCREEN_GAME:    return handle_tap_game(ui, g, x, y);
                case TT_SCREEN_OPTIONS: return handle_tap_options(ui, g, x, y);
                default: break;
            }
        }
    }
    return TT_ACT_NONE;
}
