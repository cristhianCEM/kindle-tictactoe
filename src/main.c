#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sk_gfx.h"
#include "sk_platform.h"
#include "sk_quick.h"
#include "tt_game.h"
#include "tt_save.h"
#include "tt_ui.h"

extern const unsigned char sk_embedded_font[];
extern const size_t sk_embedded_font_size;

static SK_RefreshMode mode_from_opt(uint8_t m) {
    if (m == 0) return SK_REFRESH_DU;
    if (m == 1) return SK_REFRESH_DU4;
    return SK_REFRESH_GL16;
}

static bool parse_dims(const char *s, int *w, int *h) {
    int pw = 0, ph = 0;
    if (sscanf(s, "%dx%d", &pw, &ph) == 2 && pw >= 320 && ph >= 320) {
        if (pw > ph) { int tmp = pw; pw = ph; ph = tmp; }
        *w = pw; *h = ph;
        return true;
    }
    return false;
}

static void present_canvas(SK_Canvas *c, const TT_Game *g, bool force_clear) {
    if (force_clear) {
        sk_canvas_invalidate(c);
        SK_Rect full[1];
        sk_canvas_diff(c, full, 1);
        sk_fb_full_refresh(c->curr, c->w, c->h, c->w, SK_REFRESH_CLEAR);
        return;
    }
    SK_Rect rects[SK_MAX_DIRTY_RECTS];
    int n = sk_canvas_diff(c, rects, SK_MAX_DIRTY_RECTS);
    if (n <= 0) return;
    for (int i = 0; i < n; i++) {
        sk_fb_blit_gray(c->curr, c->w, c->h, c->w, rects[i].x, rects[i].y, rects[i].w, rects[i].h);
    }
    sk_fb_refresh(rects, n, mode_from_opt(g->opts.refresh_mode), false);
}

static void run_headless_scene(SK_Canvas *c, TT_UI *ui, TT_Game *g,
                               TT_Rng *rng, const char *scene) {
    if (!scene || !*scene) scene = "title";

    if (strcmp(scene, "title") == 0) {
        tt_game_start(g, TT_MODE_INFINITE, TT_RIVAL_AI, TT_DIFF_EXTREME, false);
        tt_game_play(g, 4);
        tt_game_play(g, 0);
        ui->selected_mode = TT_MODE_NORMAL;
        ui->screen = TT_SCREEN_TITLE;
    } else if (strcmp(scene, "title_infinite") == 0) {
        ui->selected_mode = TT_MODE_INFINITE;
        ui->screen = TT_SCREEN_TITLE;
    } else if (strcmp(scene, "game_normal") == 0) {
        tt_game_start(g, TT_MODE_NORMAL, TT_RIVAL_AI, TT_DIFF_EXTREME, false);
        g->score_ai_normal[TT_DIFF_EXTREME].wins_p1 = 1;
        g->score_ai_normal[TT_DIFF_EXTREME].draws = 4;
        g->score_ai_normal[TT_DIFF_EXTREME].wins_p2 = 2;
        tt_game_play(g, 4);
        tt_game_play(g, 0);
        tt_game_play(g, 2);
        tt_game_play(g, 6);
        ui->screen = TT_SCREEN_GAME;
    } else if (strcmp(scene, "game_infinite") == 0) {
        tt_game_start(g, TT_MODE_INFINITE, TT_RIVAL_AI, TT_DIFF_HARD, false);
        g->score_ai_inf[TT_DIFF_HARD].wins_p1 = 3;
        g->score_ai_inf[TT_DIFF_HARD].wins_p2 = 2;
        /* Set up 3 X and 3 O so the SALE badge + ages 1,2,3 + last_vanished are clearly shown */
        tt_game_play(g, 4); /* X1 */
        tt_game_play(g, 0); /* O1 */
        tt_game_play(g, 2); /* X2 */
        tt_game_play(g, 6); /* O2 */
        tt_game_play(g, 1); /* X3 */
        tt_game_play(g, 7); /* O3 */
        tt_game_play(g, 8); /* X4 -> X1(4) vanishes! Now it's O's turn and O1(0) will SALE */
        ui->screen = TT_SCREEN_GAME;
        tt_ui_set_status(ui, "La O marcada SALE desaparecerá en el siguiente tiro");
    } else if (strcmp(scene, "game_2p") == 0) {
        tt_game_start(g, TT_MODE_NORMAL, TT_RIVAL_2P, TT_DIFF_NORMAL, false);
        g->score_2p_normal.wins_p1 = 5;
        g->score_2p_normal.draws = 2;
        g->score_2p_normal.wins_p2 = 4;
        tt_game_play(g, 0);
        tt_game_play(g, 4);
        tt_game_play(g, 8);
        ui->screen = TT_SCREEN_GAME;
        tt_ui_set_status(ui, "Multijugador local · Turno de Jugador 2 (O)");
    } else if (strcmp(scene, "game_hint") == 0) {
        tt_game_start(g, TT_MODE_NORMAL, TT_RIVAL_AI, TT_DIFF_EXTREME, false);
        tt_game_play(g, 0);
        tt_game_play(g, 4);
        tt_game_play(g, 2);
        tt_game_play(g, 1);
        tt_game_hint(g, rng);
        ui->screen = TT_SCREEN_GAME;
        tt_ui_set_status(ui, "Pista: mejor jugada resaltada en el tablero");
    } else if (strcmp(scene, "victory_win") == 0) {
        tt_game_start(g, TT_MODE_NORMAL, TT_RIVAL_AI, TT_DIFF_HARD, false);
        g->score_ai_normal[TT_DIFF_HARD].wins_p1 = 2;
        g->score_ai_normal[TT_DIFF_HARD].draws = 1;
        g->score_ai_normal[TT_DIFF_HARD].wins_p2 = 1;
        tt_game_play(g, 0); /* X */
        tt_game_play(g, 1); /* O */
        tt_game_play(g, 4); /* X */
        tt_game_play(g, 2); /* O */
        tt_game_play(g, 8); /* X wins diagonal! */
        ui->screen = TT_SCREEN_GAME;
        ui->viewing_board = false;
        tt_ui_set_status(ui, "¡Ganaste la ronda!");
    } else if (strcmp(scene, "victory_draw") == 0) {
        tt_game_start(g, TT_MODE_NORMAL, TT_RIVAL_AI, TT_DIFF_EXTREME, false);
        tt_game_play(g, 0); tt_game_play(g, 4); tt_game_play(g, 8);
        tt_game_play(g, 1); tt_game_play(g, 7); tt_game_play(g, 6);
        tt_game_play(g, 2); tt_game_play(g, 5); tt_game_play(g, 3);
        ui->screen = TT_SCREEN_GAME;
        ui->viewing_board = false;
        tt_ui_set_status(ui, "Empate · sin ganador");
    } else if (strcmp(scene, "victory_view") == 0) {
        tt_game_start(g, TT_MODE_INFINITE, TT_RIVAL_2P, TT_DIFF_NORMAL, false);
        tt_game_play(g, 3); /* X */
        tt_game_play(g, 0); /* O */
        tt_game_play(g, 4); /* X */
        tt_game_play(g, 2); /* O */
        tt_game_play(g, 5); /* X wins row! */
        ui->screen = TT_SCREEN_GAME;
        ui->viewing_board = true;
    } else if (strcmp(scene, "game_menu") == 0) {
        tt_game_start(g, TT_MODE_INFINITE, TT_RIVAL_AI, TT_DIFF_EXTREME, false);
        tt_game_play(g, 4);
        tt_game_play(g, 0);
        ui->screen = TT_SCREEN_GAME;
        ui->game_menu = true;
    } else if (strcmp(scene, "options") == 0) {
        ui->screen = TT_SCREEN_OPTIONS;
    } else if (strcmp(scene, "du_mode") == 0) {
        tt_game_start(g, TT_MODE_INFINITE, TT_RIVAL_AI, TT_DIFF_EXTREME, false);
        g->opts.refresh_mode = 0;
        tt_game_play(g, 4);
        tt_game_play(g, 0);
        tt_game_play(g, 2);
        tt_game_play(g, 6);
        tt_game_play(g, 1);
        tt_game_play(g, 7);
        ui->screen = TT_SCREEN_GAME;
    } else if (strcmp(scene, "dark_mode") == 0) {
        sk_fb_set_contrast(1);
        tt_game_start(g, TT_MODE_INFINITE, TT_RIVAL_AI, TT_DIFF_HARD, false);
        tt_game_play(g, 4);
        tt_game_play(g, 0);
        tt_game_play(g, 2);
        tt_game_play(g, 6);
        tt_game_play(g, 1);
        tt_game_play(g, 7);
        tt_game_play(g, 8);
        ui->screen = TT_SCREEN_GAME;
        tt_ui_set_status(ui, "Modo oscuro activado · ideal para jugar de noche");
    } else if (strcmp(scene, "quick_settings") == 0) {
        SK_QuickUI q;
        sk_quick_init(&q, 1);
        sk_quick_open(&q);
        tt_game_start(g, TT_MODE_INFINITE, TT_RIVAL_AI, TT_DIFF_HARD, false);
        tt_game_play(g, 4);
        tt_game_play(g, 0);
        tt_game_play(g, 2);
        tt_game_play(g, 6);
        ui->screen = TT_SCREEN_GAME;
        tt_ui_render(c, ui, g);
        sk_quick_draw_handle(c, c->w, c->h);
        sk_quick_render(c, &q, c->w, c->h);
        sk_platform_dump_frame("preview", c->curr, c->w, c->h, c->w);
        return;
    } else {
        ui->screen = TT_SCREEN_TITLE;
    }

    tt_ui_render(c, ui, g);
    sk_quick_draw_handle(c, c->w, c->h);
    sk_platform_dump_frame("preview", c->curr, c->w, c->h, c->w);
}

static void update_status_after_move(TT_UI *ui, const TT_Game *g) {
    if (g->phase == TT_PHASE_WIN) {
        if (g->rival == TT_RIVAL_AI) {
            tt_ui_set_status(ui, (g->winner == g->human_mark) ? "¡Ganaste la ronda!" : "Ganó la IA");
        } else {
            tt_ui_set_status(ui, (g->winner == TT_X) ? "¡Ganó Jugador 1 (X)!" : "¡Ganó Jugador 2 (O)!");
        }
    } else if (g->phase == TT_PHASE_DRAW) {
        tt_ui_set_status(ui, "Empate · sin ganador");
    } else if (g->last_vanished >= 0 && g->mode == TT_MODE_INFINITE) {
        tt_ui_set_status(ui, "Una ficha antigua desapareció · sigue la partida");
    } else if (g->rival == TT_RIVAL_2P) {
        tt_ui_set_status(ui, (g->turn == TT_X) ? "Turno de Jugador 1 (X)" : "Turno de Jugador 2 (O)");
    } else {
        tt_ui_set_status(ui, (g->turn == g->human_mark) ? "Tu turno · toca una casilla libre" : "Pensando jugada...");
    }
}

int main(int argc, char **argv) {
    SK_PlatformConfig pcfg;
    memset(&pcfg, 0, sizeof(pcfg));
    pcfg.headless_w = 1072;
    pcfg.headless_h = 1448;
    uint64_t seed = 0;
    bool headless_mode = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--headless") == 0 && i + 1 < argc) {
            headless_mode = true;
            parse_dims(argv[++i], &pcfg.headless_w, &pcfg.headless_h);
        } else if (strcmp(argv[i], "--script") == 0 && i + 1 < argc) {
            pcfg.script_name = argv[++i];
        } else if (strcmp(argv[i], "--dump-dir") == 0 && i + 1 < argc) {
            pcfg.dump_dir = argv[++i];
        } else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            seed = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--rotate") == 0) {
            pcfg.flip_180 = true;
        } else if (strcmp(argv[i], "--no-grab") == 0) {
            pcfg.no_grab = true;
        } else if (strcmp(argv[i], "--probe") == 0) {
            pcfg.probe_only = true;
        }
    }

    if (seed == 0) {
        seed = (uint64_t)time(NULL) ^ (sk_now_us() * 0x9E3779B9ULL);
    }
    TT_Rng rng;
    tt_rng_seed(&rng, seed);

    SK_DisplayInfo dinfo;
    if (!sk_platform_init(&pcfg, &dinfo)) {
        fprintf(stderr, "[TT] Platform init failed\n");
        return 1;
    }
    if (pcfg.probe_only) {
        sk_platform_shutdown();
        return 0;
    }

    if (!sk_font_init(sk_embedded_font, (int)sk_embedded_font_size)) {
        fprintf(stderr, "[TT] Failed to initialize embedded TrueType font\n");
        sk_platform_shutdown();
        return 1;
    }

    SK_Canvas canvas;
    if (!sk_canvas_init(&canvas, dinfo.screen_w, dinfo.screen_h)) {
        fprintf(stderr, "[TT] Failed to allocate %dx%d canvas\n", dinfo.screen_w, dinfo.screen_h);
        sk_font_shutdown();
        sk_platform_shutdown();
        return 1;
    }

    TT_Game game;
    tt_game_defaults(&game);

    char save_path[256];
    sk_storage_file(".kindle_tictactoe_save", save_path, sizeof(save_path));

    TT_UI ui;
    tt_ui_init(&ui, dinfo.screen_w, dinfo.screen_h);

    if (headless_mode || !sk_platform_is_kindle()) {
        run_headless_scene(&canvas, &ui, &game, &rng, pcfg.script_name);
        sk_canvas_free(&canvas);
        sk_font_shutdown();
        sk_platform_shutdown();
        return 0;
    }

    if (tt_load_game(&game, save_path)) {
        ui.selected_mode = game.mode;
        if (game.opts.flip_180 != (uint8_t)dinfo.flip_180) {
            sk_platform_toggle_flip_180(&dinfo);
        }
    }

    SK_QuickUI quick;
    sk_quick_init(&quick, game.opts.contrast_mode);

    ui.screen = TT_SCREEN_TITLE;
    tt_ui_render(&canvas, &ui, &game);
    sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
    present_canvas(&canvas, &game, true);

    bool running = true;
    uint64_t ai_due_us = 0;

    while (running) {
        int wait_ms = (ui.ai_thinking && !quick.open) ? 40 : 250;
        sk_input_wait(wait_ms);
        SK_InputState in;
        sk_input_poll(&in);

        if (quick.open) {
            if (in.quit_requested || (in.keys_pressed & SK_KEY_QUIT)) {
                tt_save_game(&game, save_path);
                break;
            }
            SK_QuickAction qa = sk_quick_handle_input(&quick, &in, canvas.w, canvas.h);
            if (qa == SK_QA_CONTRAST) {
                game.opts.contrast_mode = quick.contrast_mode;
                tt_save_game(&game, save_path);
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                sk_quick_render(&canvas, &quick, canvas.w, canvas.h);
                present_canvas(&canvas, &game, true);
            } else if (qa == SK_QA_HW_CHANGED) {
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                sk_quick_render(&canvas, &quick, canvas.w, canvas.h);
                present_canvas(&canvas, &game, false);
            } else if (qa == SK_QA_CLOSE || qa == SK_QA_FORCE_CLEAR) {
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                present_canvas(&canvas, &game, true);
            }
            continue;
        }

        if (sk_quick_detect_swipe(&in, canvas.w, canvas.h)) {
            sk_quick_open(&quick);
            tt_ui_render(&canvas, &ui, &game);
            sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
            sk_quick_render(&canvas, &quick, canvas.w, canvas.h);
            present_canvas(&canvas, &game, false);
            continue;
        }

        TT_Screen prev_screen = ui.screen;
        TT_Action act = tt_ui_handle_input(&ui, &game, &in);
        bool screen_changed = (ui.screen != prev_screen);
        uint64_t now = sk_now_us();

        switch (act) {
            case TT_ACT_OPEN_QUICK:
                sk_quick_open(&quick);
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                sk_quick_render(&canvas, &quick, canvas.w, canvas.h);
                present_canvas(&canvas, &game, false);
                break;

            case TT_ACT_QUIT:
                tt_save_game(&game, save_path);
                running = false;
                break;

            case TT_ACT_START_GAME:
                tt_game_start(&game, ui.pending_mode, ui.pending_rival, ui.pending_diff, true);
                ui.screen = TT_SCREEN_GAME;
                ui.game_menu = false;
                ui.confirm_reset_scores = false;
                ui.viewing_board = false;
                ui.ai_thinking = tt_game_is_ai_turn(&game);
                ai_due_us = now + 220000ULL;
                update_status_after_move(&ui, &game);
                tt_save_game(&game, save_path);
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                present_canvas(&canvas, &game, true);
                break;

            case TT_ACT_REMATCH:
                tt_game_rematch(&game);
                ui.viewing_board = false;
                ui.game_menu = false;
                ui.ai_thinking = tt_game_is_ai_turn(&game);
                ai_due_us = now + 220000ULL;
                update_status_after_move(&ui, &game);
                tt_save_game(&game, save_path);
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                present_canvas(&canvas, &game, false);
                break;

            case TT_ACT_SWITCH_MODE: {
                TT_Mode next = (game.mode == TT_MODE_INFINITE) ? TT_MODE_NORMAL : TT_MODE_INFINITE;
                tt_game_start(&game, next, game.rival, game.diff, false);
                ui.selected_mode = next;
                ui.viewing_board = false;
                ui.ai_thinking = tt_game_is_ai_turn(&game);
                ai_due_us = now + 220000ULL;
                update_status_after_move(&ui, &game);
                tt_save_game(&game, save_path);
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                present_canvas(&canvas, &game, true);
                break;
            }

            case TT_ACT_PLAY_CELL:
                if (tt_game_play(&game, ui.pending_cell)) {
                    ui.pending_cell = -1;
                    ui.ai_thinking = tt_game_is_ai_turn(&game);
                    ai_due_us = now + 180000ULL;
                    update_status_after_move(&ui, &game);
                    tt_save_game(&game, save_path);
                    bool auto_clean = (game.moves_since_clean >= 36);
                    if (auto_clean) game.moves_since_clean = 0;
                    tt_ui_render(&canvas, &ui, &game);
                    sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                    present_canvas(&canvas, &game, auto_clean);
                }
                break;

            case TT_ACT_AI_STEP:
                ui.ai_thinking = true;
                ai_due_us = now + 140000ULL;
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                present_canvas(&canvas, &game, screen_changed);
                break;

            case TT_ACT_UNDO:
                if (tt_game_undo(&game)) {
                    ui.viewing_board = false;
                    ui.ai_thinking = false;
                    tt_ui_set_status(&ui, "Última jugada deshecha");
                    tt_save_game(&game, save_path);
                    tt_ui_render(&canvas, &ui, &game);
                    sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                    present_canvas(&canvas, &game, false);
                }
                break;

            case TT_ACT_HINT: {
                int hc = tt_game_hint(&game, &rng);
                if (hc >= 0) {
                    char msg[64];
                    snprintf(msg, sizeof(msg), "Pista: fila %d, columna %d", (hc / 3) + 1, (hc % 3) + 1);
                    tt_ui_set_status(&ui, msg);
                }
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                present_canvas(&canvas, &game, false);
                break;
            }

            case TT_ACT_SAVE:
                tt_save_game(&game, save_path);
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                present_canvas(&canvas, &game, screen_changed);
                break;

            case TT_ACT_FLIP_180:
                sk_platform_toggle_flip_180(&dinfo);
                tt_save_game(&game, save_path);
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                present_canvas(&canvas, &game, true);
                break;

            case TT_ACT_FORCE_CLEAR:
                game.moves_since_clean = 0;
                tt_save_game(&game, save_path);
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                present_canvas(&canvas, &game, true);
                break;

            case TT_ACT_REDRAW:
                tt_ui_render(&canvas, &ui, &game);
                sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                present_canvas(&canvas, &game, false);
                break;

            case TT_ACT_NONE:
            default:
                if (ui.ai_thinking && ui.screen == TT_SCREEN_GAME &&
                    !ui.game_menu && !ui.confirm_reset_scores && now >= ai_due_us) {
                    int move = tt_game_ai_choose(&game, game.diff, &rng);
                    if (move >= 0) {
                        tt_game_play(&game, move);
                    }
                    ui.ai_thinking = false;
                    update_status_after_move(&ui, &game);
                    tt_save_game(&game, save_path);
                    bool auto_clean = (game.moves_since_clean >= 36);
                    if (auto_clean) game.moves_since_clean = 0;
                    tt_ui_render(&canvas, &ui, &game);
                    sk_quick_draw_handle(&canvas, canvas.w, canvas.h);
                    present_canvas(&canvas, &game, auto_clean);
                }
                break;
        }
    }

    sk_canvas_free(&canvas);
    sk_font_shutdown();
    sk_platform_shutdown();
    return 0;
}
