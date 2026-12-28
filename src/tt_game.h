#ifndef TT_GAME_H
#define TT_GAME_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Kindle 3 en Raya (Tic-Tac-Toe) - Core Engine
 * Supports:
 * - Normal mode (classic 3x3 with draws)
 * - Infinite mode (FIFO max 3 marks per player; oldest disappears first)
 * - Local 2-Player Multiplayer (pass-and-play)
 * - 4 AI difficulty levels (Fácil, Normal, Difícil, Extremo) in BOTH modes
 * - Full exact undo stack, persistent scoreboards, and best-move hints
 * ============================================================================ */

#define TT_CELLS       9
#define TT_INF_MAX_Q   3
#define TT_UNDO_MAX    128

typedef enum {
    TT_EMPTY = 0,
    TT_X     = 1,
    TT_O     = 2
} TT_Mark;

typedef enum {
    TT_MODE_NORMAL   = 0,
    TT_MODE_INFINITE = 1
} TT_Mode;

typedef enum {
    TT_RIVAL_AI = 0,
    TT_RIVAL_2P = 1
} TT_Rival;

typedef enum {
    TT_DIFF_EASY    = 0,
    TT_DIFF_NORMAL  = 1,
    TT_DIFF_HARD    = 2,
    TT_DIFF_EXTREME = 3
} TT_Diff;

typedef enum {
    TT_PHASE_PLAYING = 0,
    TT_PHASE_WIN     = 1,
    TT_PHASE_DRAW    = 2
} TT_Phase;

typedef struct {
    uint64_t state;
} TT_Rng;

typedef struct {
    uint32_t wins_p1; /* Human (vs AI) or X (2P) */
    uint32_t wins_p2; /* AI (vs AI) or O (2P) */
    uint32_t draws;
} TT_Score;

typedef struct {
    uint8_t human_side;     /* 0 = X (first), 1 = O (second), 2 = alternate */
    uint8_t p2_starter;     /* 0 = X always, 1 = O always, 2 = alternate */
    uint8_t refresh_mode;   /* 0 = DU, 1 = DU4, 2 = GL16 */
    uint8_t inf_label_mode; /* 0 = "SALE" + age, 1 = age only (1-3) */
    uint8_t highlight_last; /* 1 = highlight last placed cell */
    uint8_t flip_180;       /* 0 = normal portrait, 1 = flipped 180 deg */
    uint8_t next_alt_human; /* TT_X or TT_O for next alternating vs-AI round */
    uint8_t next_alt_p2;    /* TT_X or TT_O for next alternating 2P round */
    uint8_t contrast_mode;  /* 0 = Normal, 1 = Alto, 2 = Máximo */
} TT_Options;

typedef struct {
    uint8_t board[TT_CELLS];
    uint8_t queue[2][TT_INF_MAX_Q]; /* [0]=X FIFO, [1]=O FIFO; index 0 is oldest */
    uint8_t qcount[2];
    uint8_t turn;
    uint8_t phase;
    uint8_t winner;
    uint8_t win_line[3];
    int16_t moves;
    int8_t  last_move;
    int8_t  last_vanished;
} TT_Snapshot;

typedef struct {
    bool active;          /* True if a round has been started */
    TT_Mode mode;
    TT_Rival rival;
    TT_Diff diff;
    TT_Mark human_mark;   /* TT_X or TT_O when rival == TT_RIVAL_AI */
    TT_Mark starter;      /* Who started the current round */

    uint8_t board[TT_CELLS];
    uint8_t queue[2][TT_INF_MAX_Q];
    uint8_t qcount[2];
    TT_Mark turn;
    TT_Phase phase;
    TT_Mark winner;
    uint8_t win_line[3];
    int moves;
    int last_move;        /* -1 if none */
    int last_vanished;    /* -1 if none */
    int hint_cell;        /* -1 if none */
    int moves_since_clean;

    /* Undo stack */
    TT_Snapshot undo[TT_UNDO_MAX];
    int undo_len;

    /* Persistent options & scoreboards */
    TT_Options opts;
    TT_Score score_ai_normal[4];
    TT_Score score_ai_inf[4];
    TT_Score score_2p_normal;
    TT_Score score_2p_inf;
} TT_Game;

/* RNG */
void     tt_rng_seed(TT_Rng *rng, uint64_t seed);
uint32_t tt_rng_next(TT_Rng *rng);

/* Labels */
const char *tt_mode_name(TT_Mode mode);
const char *tt_diff_name(TT_Diff diff);
const char *tt_diff_desc(TT_Diff diff);
const char *tt_mark_name(TT_Mark m);
TT_Mark     tt_opponent(TT_Mark m);

/* Lifecycle */
void tt_game_defaults(TT_Game *g);
void tt_game_start(TT_Game *g, TT_Mode mode, TT_Rival rival, TT_Diff diff, bool advance_alt);
void tt_game_rematch(TT_Game *g);
void tt_game_reset_scores(TT_Game *g, bool only_current);

/* Active scoreboard pointer for current mode/rival/diff */
TT_Score       *tt_game_current_score(TT_Game *g);
const TT_Score *tt_game_current_score_const(const TT_Game *g);

/* Queries */
bool tt_game_is_ai_turn(const TT_Game *g);
bool tt_game_can_undo(const TT_Game *g);
int  tt_game_next_vanish(const TT_Game *g, TT_Mark player);
int  tt_game_mark_age(const TT_Game *g, int cell); /* 1=oldest .. 3=newest, 0 if N/A */
int  tt_game_check_win(const uint8_t board[TT_CELLS], uint8_t out_line[3]);

/* Actions */
bool tt_game_play(TT_Game *g, int cell);
bool tt_game_undo(TT_Game *g);
int  tt_game_ai_choose(const TT_Game *g, TT_Diff diff, TT_Rng *rng);
int  tt_game_hint(TT_Game *g, TT_Rng *rng);

/* Helper exposed for testing optimal play against any state */
uint32_t tt_inf_encode_key(const uint8_t queue[2][TT_INF_MAX_Q],
                           const uint8_t qcount[2], TT_Mark turn);

#ifdef __cplusplus
}
#endif

#endif /* TT_GAME_H */
