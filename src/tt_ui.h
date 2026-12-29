#ifndef TT_UI_H
#define TT_UI_H

#include <stdbool.h>
#include <stdint.h>
#include "sk_gfx.h"
#include "sk_platform.h"
#include "tt_game.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TT_SCREEN_TITLE   = 0,
    TT_SCREEN_GAME    = 1,
    TT_SCREEN_OPTIONS = 2
} TT_Screen;

typedef enum {
    TT_ACT_NONE = 0,
    TT_ACT_REDRAW,
    TT_ACT_FORCE_CLEAR,
    TT_ACT_START_GAME,
    TT_ACT_REMATCH,
    TT_ACT_PLAY_CELL,
    TT_ACT_AI_STEP,
    TT_ACT_UNDO,
    TT_ACT_HINT,
    TT_ACT_SWITCH_MODE,
    TT_ACT_SAVE,
    TT_ACT_OPEN_QUICK,
    TT_ACT_FLIP_180,
    TT_ACT_QUIT
} TT_Action;

typedef struct {
    int w, h;
    int pad_x, pad_y;

    /* Title screen */
    SK_Rect t_continue;
    SK_Rect t_mode[2];       /* Normal / Infinito */
    SK_Rect t_multi;         /* 2 Jugadores */
    SK_Rect t_diff[4];       /* Fácil / Normal / Difícil / Extremo */
    SK_Rect t_options;
    SK_Rect t_quit;

    /* Game screen */
    SK_Rect header;
    SK_Rect btn_quick;
    SK_Rect btn_menu;
    SK_Rect score_cards[3];  /* X | EMP/∞ | O */
    SK_Rect board;
    int cell_sz;
    SK_Rect info_strip;
    SK_Rect toolbar[4];      /* DESH | PISTA | NUEVA | LIMPIAR */
    SK_Rect footer;

    /* Bottom result card (keeps winning board 100% visible!) */
    SK_Rect res_card;
    SK_Rect res_rematch;
    SK_Rect res_view;
    SK_Rect res_home;

    /* In-game pause menu modal */
    SK_Rect gm_card;
    SK_Rect gm_resume;
    SK_Rect gm_restart;
    SK_Rect gm_switch_mode;
    SK_Rect gm_reset_scores;
    SK_Rect gm_settings;
    SK_Rect gm_home;

    /* Confirm reset scores modal */
    SK_Rect cf_card;
    SK_Rect cf_cancel;
    SK_Rect cf_confirm;

    /* Options screen */
    SK_Rect o_back;
    SK_Rect o_rows[6];
    SK_Rect o_quick_btn;
    SK_Rect o_clean_screen;
} TT_Layout;

typedef struct {
    TT_Screen screen;
    TT_Screen options_return_to;
    TT_Layout lay;

    TT_Mode selected_mode;     /* Highlighted mode on Title screen */
    TT_Mode pending_mode;
    TT_Rival pending_rival;
    TT_Diff pending_diff;
    int pending_cell;

    bool game_menu;
    bool confirm_reset_scores;
    bool viewing_board;        /* True when user dismisses result card to inspect board */
    bool ai_thinking;          /* True between human move and AI reply */
    char status_msg[96];
} TT_UI;

void      tt_ui_init(TT_UI *ui, int w, int h);
void      tt_ui_layout(TT_Layout *l, int w, int h);
void      tt_ui_set_status(TT_UI *ui, const char *msg);
void      tt_ui_render(SK_Canvas *c, const TT_UI *ui, const TT_Game *g);
TT_Action tt_ui_handle_input(TT_UI *ui, TT_Game *g, const SK_InputState *in);

#ifdef __cplusplus
}
#endif

#endif /* TT_UI_H */
