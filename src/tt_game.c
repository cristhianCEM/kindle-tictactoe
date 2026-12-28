#include "tt_game.h"

#include <string.h>

static const uint8_t WIN_LINES[8][3] = {
    { 0, 1, 2 }, { 3, 4, 5 }, { 6, 7, 8 }, /* rows */
    { 0, 3, 6 }, { 1, 4, 7 }, { 2, 5, 8 }, /* cols */
    { 0, 4, 8 }, { 2, 4, 6 }               /* diagonals */
};

/* ---------- RNG (xorshift64*) ---------- */

void tt_rng_seed(TT_Rng *rng, uint64_t seed) {
    rng->state = seed ? seed : 0x9E3779B97F4A7C15ULL;
}

uint32_t tt_rng_next(TT_Rng *rng) {
    uint64_t x = rng->state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    rng->state = x;
    return (uint32_t)((x * 0x2545F4914F6CDD1DULL) >> 32);
}

/* ---------- Labels ---------- */

const char *tt_mode_name(TT_Mode mode) {
    return (mode == TT_MODE_INFINITE) ? "Infinito" : "Normal";
}

const char *tt_diff_name(TT_Diff diff) {
    switch (diff) {
        case TT_DIFF_EASY:    return "Fácil";
        case TT_DIFF_NORMAL:  return "Normal";
        case TT_DIFF_HARD:    return "Difícil";
        case TT_DIFF_EXTREME: return "Extremo";
        default:              return "Normal";
    }
}

const char *tt_diff_desc(TT_Diff diff) {
    switch (diff) {
        case TT_DIFF_EASY:    return "Movimientos aleatorios";
        case TT_DIFF_NORMAL:  return "Bloquea y busca ganar";
        case TT_DIFF_HARD:    return "Estrategia y horquillas";
        case TT_DIFF_EXTREME: return "Minimax invencible";
        default:              return "";
    }
}

const char *tt_mark_name(TT_Mark m) {
    if (m == TT_X) return "X";
    if (m == TT_O) return "O";
    return "-";
}

TT_Mark tt_opponent(TT_Mark m) {
    return (m == TT_X) ? TT_O : TT_X;
}

/* ---------- Win / State Helpers ---------- */

int tt_game_check_win(const uint8_t board[TT_CELLS], uint8_t out_line[3]) {
    for (int i = 0; i < 8; i++) {
        uint8_t a = WIN_LINES[i][0];
        uint8_t b = WIN_LINES[i][1];
        uint8_t c = WIN_LINES[i][2];
        uint8_t v = board[a];
        if (v != TT_EMPTY && v == board[b] && v == board[c]) {
            if (out_line) {
                out_line[0] = a;
                out_line[1] = b;
                out_line[2] = c;
            }
            return (int)v;
        }
    }
    return TT_EMPTY;
}

static bool board_is_full(const uint8_t board[TT_CELLS]) {
    for (int i = 0; i < TT_CELLS; i++) {
        if (board[i] == TT_EMPTY) return false;
    }
    return true;
}

uint32_t tt_inf_encode_key(const uint8_t queue[2][TT_INF_MAX_Q],
                           const uint8_t qcount[2], TT_Mark turn) {
    uint32_t key = 0;
    for (int p = 0; p < 2; p++) {
        for (int i = 0; i < TT_INF_MAX_Q; i++) {
            uint32_t slot = (i < qcount[p]) ? (uint32_t)queue[p][i] : 9u;
            key = (key << 4) | (slot & 0xFu);
        }
    }
    key = (key << 1) | ((turn == TT_O) ? 1u : 0u);
    return key;
}

/* ---------- Lifecycle ---------- */

void tt_game_defaults(TT_Game *g) {
    memset(g, 0, sizeof(*g));
    g->mode = TT_MODE_NORMAL;
    g->rival = TT_RIVAL_AI;
    g->diff = TT_DIFF_NORMAL;
    g->human_mark = TT_X;
    g->starter = TT_X;
    g->turn = TT_X;
    g->phase = TT_PHASE_PLAYING;
    g->winner = TT_EMPTY;
    g->last_move = -1;
    g->last_vanished = -1;
    g->hint_cell = -1;

    g->opts.human_side = 0;     /* X (first) */
    g->opts.p2_starter = 2;     /* alternate */
    g->opts.refresh_mode = 2;   /* GL16 */
    g->opts.inf_label_mode = 0; /* SALE + age */
    g->opts.highlight_last = 1;
    g->opts.flip_180 = 0;
    g->opts.next_alt_human = TT_X;
    g->opts.next_alt_p2 = TT_X;
}

static void clear_board(TT_Game *g) {
    memset(g->board, 0, sizeof(g->board));
    memset(g->queue, 0, sizeof(g->queue));
    memset(g->qcount, 0, sizeof(g->qcount));
    memset(g->win_line, 0, sizeof(g->win_line));
    g->turn = g->starter;
    g->phase = TT_PHASE_PLAYING;
    g->winner = TT_EMPTY;
    g->moves = 0;
    g->last_move = -1;
    g->last_vanished = -1;
    g->hint_cell = -1;
    g->undo_len = 0;
}

void tt_game_start(TT_Game *g, TT_Mode mode, TT_Rival rival, TT_Diff diff, bool advance_alt) {
    g->active = true;
    g->mode = mode;
    g->rival = rival;
    g->diff = (diff <= TT_DIFF_EXTREME) ? diff : TT_DIFF_NORMAL;

    if (rival == TT_RIVAL_AI) {
        if (g->opts.human_side == 0) {
            g->human_mark = TT_X;
        } else if (g->opts.human_side == 1) {
            g->human_mark = TT_O;
        } else {
            TT_Mark m = (g->opts.next_alt_human == TT_O) ? TT_O : TT_X;
            g->human_mark = m;
            if (advance_alt) {
                g->opts.next_alt_human = (uint8_t)tt_opponent(m);
            }
        }
        g->starter = TT_X; /* X always starts first */
    } else {
        g->human_mark = TT_X;
        if (g->opts.p2_starter == 0) {
            g->starter = TT_X;
        } else if (g->opts.p2_starter == 1) {
            g->starter = TT_O;
        } else {
            TT_Mark s = (g->opts.next_alt_p2 == TT_O) ? TT_O : TT_X;
            g->starter = s;
            if (advance_alt) {
                g->opts.next_alt_p2 = (uint8_t)tt_opponent(s);
            }
        }
    }

    clear_board(g);
}

void tt_game_rematch(TT_Game *g) {
    tt_game_start(g, g->mode, g->rival, g->diff, true);
}

TT_Score *tt_game_current_score(TT_Game *g) {
    if (g->rival == TT_RIVAL_2P) {
        return (g->mode == TT_MODE_INFINITE) ? &g->score_2p_inf : &g->score_2p_normal;
    }
    int d = (g->diff <= TT_DIFF_EXTREME) ? (int)g->diff : (int)TT_DIFF_NORMAL;
    return (g->mode == TT_MODE_INFINITE) ? &g->score_ai_inf[d] : &g->score_ai_normal[d];
}

const TT_Score *tt_game_current_score_const(const TT_Game *g) {
    if (g->rival == TT_RIVAL_2P) {
        return (g->mode == TT_MODE_INFINITE) ? &g->score_2p_inf : &g->score_2p_normal;
    }
    int d = (g->diff <= TT_DIFF_EXTREME) ? (int)g->diff : (int)TT_DIFF_NORMAL;
    return (g->mode == TT_MODE_INFINITE) ? &g->score_ai_inf[d] : &g->score_ai_normal[d];
}

void tt_game_reset_scores(TT_Game *g, bool only_current) {
    if (only_current) {
        TT_Score *s = tt_game_current_score(g);
        memset(s, 0, sizeof(*s));
    } else {
        memset(g->score_ai_normal, 0, sizeof(g->score_ai_normal));
        memset(g->score_ai_inf, 0, sizeof(g->score_ai_inf));
        memset(&g->score_2p_normal, 0, sizeof(g->score_2p_normal));
        memset(&g->score_2p_inf, 0, sizeof(g->score_2p_inf));
    }
}

/* ---------- Queries ---------- */

bool tt_game_is_ai_turn(const TT_Game *g) {
    return g->active && g->phase == TT_PHASE_PLAYING &&
           g->rival == TT_RIVAL_AI && g->turn != g->human_mark;
}

bool tt_game_can_undo(const TT_Game *g) {
    return g->active && g->undo_len > 0;
}

int tt_game_next_vanish(const TT_Game *g, TT_Mark player) {
    if (g->mode != TT_MODE_INFINITE) return -1;
    if (player != TT_X && player != TT_O) return -1;
    int p = (player == TT_X) ? 0 : 1;
    if (g->qcount[p] < TT_INF_MAX_Q) return -1;
    return (int)g->queue[p][0];
}

int tt_game_mark_age(const TT_Game *g, int cell) {
    if (g->mode != TT_MODE_INFINITE || cell < 0 || cell >= TT_CELLS) return 0;
    uint8_t m = g->board[cell];
    if (m != TT_X && m != TT_O) return 0;
    int p = (m == TT_X) ? 0 : 1;
    for (int i = 0; i < g->qcount[p]; i++) {
        if ((int)g->queue[p][i] == cell) {
            return i + 1; /* 1 = oldest .. 3 = newest */
        }
    }
    return 0;
}

/* ---------- Actions ---------- */

static void push_undo(TT_Game *g) {
    if (g->undo_len >= TT_UNDO_MAX) {
        memmove(&g->undo[0], &g->undo[1], sizeof(TT_Snapshot) * (TT_UNDO_MAX - 1));
        g->undo_len = TT_UNDO_MAX - 1;
    }
    TT_Snapshot *sn = &g->undo[g->undo_len++];
    memcpy(sn->board, g->board, sizeof(g->board));
    memcpy(sn->queue, g->queue, sizeof(g->queue));
    memcpy(sn->qcount, g->qcount, sizeof(g->qcount));
    sn->turn = (uint8_t)g->turn;
    sn->phase = (uint8_t)g->phase;
    sn->winner = (uint8_t)g->winner;
    memcpy(sn->win_line, g->win_line, sizeof(g->win_line));
    sn->moves = (int16_t)g->moves;
    sn->last_move = (int8_t)g->last_move;
    sn->last_vanished = (int8_t)g->last_vanished;
}

static void record_outcome(TT_Game *g) {
    TT_Score *sc = tt_game_current_score(g);
    if (g->phase == TT_PHASE_DRAW) {
        sc->draws++;
    } else if (g->phase == TT_PHASE_WIN) {
        if (g->rival == TT_RIVAL_AI) {
            if (g->winner == g->human_mark) sc->wins_p1++;
            else sc->wins_p2++;
        } else {
            if (g->winner == TT_X) sc->wins_p1++;
            else sc->wins_p2++;
        }
    }
}

static void unrecord_outcome(TT_Game *g) {
    TT_Score *sc = tt_game_current_score(g);
    if (g->phase == TT_PHASE_DRAW) {
        if (sc->draws > 0) sc->draws--;
    } else if (g->phase == TT_PHASE_WIN) {
        if (g->rival == TT_RIVAL_AI) {
            if (g->winner == g->human_mark) { if (sc->wins_p1 > 0) sc->wins_p1--; }
            else { if (sc->wins_p2 > 0) sc->wins_p2--; }
        } else {
            if (g->winner == TT_X) { if (sc->wins_p1 > 0) sc->wins_p1--; }
            else { if (sc->wins_p2 > 0) sc->wins_p2--; }
        }
    }
}

bool tt_game_play(TT_Game *g, int cell) {
    if (!g->active || g->phase != TT_PHASE_PLAYING) return false;
    if (cell < 0 || cell >= TT_CELLS) return false;
    if (g->board[cell] != TT_EMPTY) return false;

    push_undo(g);

    int vanished = -1;
    if (g->mode == TT_MODE_INFINITE) {
        int p = (g->turn == TT_X) ? 0 : 1;
        if (g->qcount[p] >= TT_INF_MAX_Q) {
            vanished = (int)g->queue[p][0];
            g->board[vanished] = TT_EMPTY;
            for (int i = 0; i < TT_INF_MAX_Q - 1; i++) {
                g->queue[p][i] = g->queue[p][i + 1];
            }
            g->qcount[p] = TT_INF_MAX_Q - 1;
        }
        g->queue[p][g->qcount[p]++] = (uint8_t)cell;
    }

    g->board[cell] = (uint8_t)g->turn;
    g->moves++;
    g->last_move = cell;
    g->last_vanished = vanished;
    g->hint_cell = -1;
    g->moves_since_clean++;

    uint8_t line[3];
    int w = tt_game_check_win(g->board, line);
    if (w != TT_EMPTY) {
        g->phase = TT_PHASE_WIN;
        g->winner = (TT_Mark)w;
        memcpy(g->win_line, line, 3);
        record_outcome(g);
    } else if (g->mode == TT_MODE_NORMAL && board_is_full(g->board)) {
        g->phase = TT_PHASE_DRAW;
        g->winner = TT_EMPTY;
        record_outcome(g);
    } else {
        g->turn = tt_opponent(g->turn);
    }
    return true;
}

static void pop_undo_once(TT_Game *g) {
    if (g->undo_len <= 0) return;
    if (g->phase != TT_PHASE_PLAYING) {
        unrecord_outcome(g);
    }
    TT_Snapshot *sn = &g->undo[--g->undo_len];
    memcpy(g->board, sn->board, sizeof(g->board));
    memcpy(g->queue, sn->queue, sizeof(g->queue));
    memcpy(g->qcount, sn->qcount, sizeof(g->qcount));
    g->turn = (TT_Mark)sn->turn;
    g->phase = (TT_Phase)sn->phase;
    g->winner = (TT_Mark)sn->winner;
    memcpy(g->win_line, sn->win_line, sizeof(g->win_line));
    g->moves = sn->moves;
    g->last_move = sn->last_move;
    g->last_vanished = sn->last_vanished;
    g->hint_cell = -1;
}

bool tt_game_undo(TT_Game *g) {
    if (!tt_game_can_undo(g)) return false;

    if (g->rival == TT_RIVAL_2P) {
        pop_undo_once(g);
        return true;
    }

    /* vs AI: rewind to the human's turn so the player can pick a different move */
    pop_undo_once(g);
    if (g->turn != g->human_mark && g->undo_len > 0) {
        pop_undo_once(g);
    }
    return true;
}

/* ---------- AI Simulation & Search ---------- */

typedef struct {
    uint8_t board[TT_CELLS];
    uint8_t queue[2][TT_INF_MAX_Q];
    uint8_t qcount[2];
    TT_Mark turn;
    TT_Mode mode;
} TT_Sim;

static void sim_from_game(TT_Sim *s, const TT_Game *g) {
    memcpy(s->board, g->board, sizeof(s->board));
    memcpy(s->queue, g->queue, sizeof(s->queue));
    memcpy(s->qcount, g->qcount, sizeof(s->qcount));
    s->turn = g->turn;
    s->mode = g->mode;
}

static void sim_apply(const TT_Sim *in, int cell, TT_Sim *out) {
    *out = *in;
    if (out->mode == TT_MODE_INFINITE) {
        int p = (out->turn == TT_X) ? 0 : 1;
        if (out->qcount[p] >= TT_INF_MAX_Q) {
            uint8_t old = out->queue[p][0];
            out->board[old] = TT_EMPTY;
            for (int i = 0; i < TT_INF_MAX_Q - 1; i++) {
                out->queue[p][i] = out->queue[p][i + 1];
            }
            out->qcount[p] = TT_INF_MAX_Q - 1;
        }
        out->queue[p][out->qcount[p]++] = (uint8_t)cell;
    }
    out->board[cell] = (uint8_t)out->turn;
    out->turn = tt_opponent(out->turn);
}

static int sim_next_vanish(const TT_Sim *s, TT_Mark p) {
    if (s->mode != TT_MODE_INFINITE) return -1;
    int idx = (p == TT_X) ? 0 : 1;
    return (s->qcount[idx] >= TT_INF_MAX_Q) ? (int)s->queue[idx][0] : -1;
}

static int get_legal_moves(const uint8_t board[TT_CELLS], int moves[TT_CELLS]) {
    int n = 0;
    /* Preferred order for pruning: center, corners, edges */
    static const int ORDER[TT_CELLS] = { 4, 0, 2, 6, 8, 1, 3, 5, 7 };
    for (int i = 0; i < TT_CELLS; i++) {
        int c = ORDER[i];
        if (board[c] == TT_EMPTY) moves[n++] = c;
    }
    return n;
}

static int find_immediate_win(const TT_Sim *s, TT_Mark who) {
    TT_Sim tmp = *s;
    tmp.turn = who;
    int moves[TT_CELLS];
    int n = get_legal_moves(s->board, moves);
    for (int i = 0; i < n; i++) {
        TT_Sim next;
        sim_apply(&tmp, moves[i], &next);
        if (tt_game_check_win(next.board, NULL) == (int)who) {
            return moves[i];
        }
    }
    return -1;
}

static int pick_random_from(const int *arr, int n, TT_Rng *rng) {
    if (n <= 0) return -1;
    if (n == 1) return arr[0];
    return arr[tt_rng_next(rng) % (uint32_t)n];
}

/* ---- Normal Mode Exact Minimax (Alpha-Beta) ---- */

static int minimax_normal(uint8_t board[TT_CELLS], TT_Mark turn, TT_Mark root_player,
                          int ply, int alpha, int beta) {
    int w = tt_game_check_win(board, NULL);
    if (w != TT_EMPTY) {
        return (w == (int)root_player) ? (100 - ply) : (-100 + ply);
    }
    if (board_is_full(board)) return 0;

    int moves[TT_CELLS];
    int n = get_legal_moves(board, moves);

    if (turn == root_player) {
        int best = -1000;
        for (int i = 0; i < n; i++) {
            int c = moves[i];
            board[c] = (uint8_t)turn;
            int sc = minimax_normal(board, tt_opponent(turn), root_player, ply + 1, alpha, beta);
            board[c] = TT_EMPTY;
            if (sc > best) best = sc;
            if (sc > alpha) alpha = sc;
            if (beta <= alpha) break;
        }
        return best;
    } else {
        int best = 1000;
        for (int i = 0; i < n; i++) {
            int c = moves[i];
            board[c] = (uint8_t)turn;
            int sc = minimax_normal(board, tt_opponent(turn), root_player, ply + 1, alpha, beta);
            board[c] = TT_EMPTY;
            if (sc < best) best = sc;
            if (sc < beta) beta = sc;
            if (beta <= alpha) break;
        }
        return best;
    }
}

/* ---- Infinite Mode Evaluation + Alpha-Beta with Cycle Detection ---- */

static int eval_infinite(const TT_Sim *s, TT_Mark root_player) {
    TT_Mark opp = tt_opponent(root_player);
    int v_root = sim_next_vanish(s, root_player);
    int v_opp  = sim_next_vanish(s, opp);

    int score = 0;
    for (int i = 0; i < 8; i++) {
        int a = WIN_LINES[i][0], b = WIN_LINES[i][1], c = WIN_LINES[i][2];
        int rc = 0, oc = 0, ec = 0;
        int cells[3] = { a, b, c };
        for (int k = 0; k < 3; k++) {
            int cell = cells[k];
            uint8_t m = s->board[cell];
            if (m == (uint8_t)root_player) {
                /* A mark about to vanish cannot be relied on for future 3-in-a-row */
                if (cell != v_root) rc++;
            } else if (m == (uint8_t)opp) {
                if (cell != v_opp) oc++;
            } else {
                ec++;
            }
        }
        if (rc == 2 && oc == 0 && ec == 1) score += (s->turn == root_player) ? 45 : 22;
        if (oc == 2 && rc == 0 && ec == 1) score -= (s->turn == opp) ? 45 : 22;
        if (rc == 1 && oc == 0 && ec == 2) score += 3;
        if (oc == 1 && rc == 0 && ec == 2) score -= 3;
    }

    if (s->board[4] == (uint8_t)root_player && v_root != 4) score += 8;
    if (s->board[4] == (uint8_t)opp && v_opp != 4) score -= 8;

    static const int CORNERS[4] = { 0, 2, 6, 8 };
    for (int i = 0; i < 4; i++) {
        int c = CORNERS[i];
        if (s->board[c] == (uint8_t)root_player && v_root != c) score += 3;
        if (s->board[c] == (uint8_t)opp && v_opp != c) score -= 3;
    }
    return score;
}

#define INF_MAX_PATH 16

static int order_inf_moves(const TT_Sim *s, int out_moves[TT_CELLS]) {
    int base[TT_CELLS];
    int n = get_legal_moves(s->board, base);
    int win_m = find_immediate_win(s, s->turn);
    int blk_m = find_immediate_win(s, tt_opponent(s->turn));

    int idx = 0;
    if (win_m >= 0) out_moves[idx++] = win_m;
    if (blk_m >= 0 && blk_m != win_m) out_moves[idx++] = blk_m;
    for (int i = 0; i < n; i++) {
        if (base[i] != win_m && base[i] != blk_m) out_moves[idx++] = base[i];
    }
    return idx;
}

static int minimax_infinite(const TT_Sim *s, TT_Mark root_player, int ply, int max_depth,
                            int alpha, int beta, uint32_t path[INF_MAX_PATH], int path_len) {
    int w = tt_game_check_win(s->board, NULL);
    if (w != TT_EMPTY) {
        return (w == (int)root_player) ? (1000 - ply * 10) : (-1000 + ply * 10);
    }
    if (ply >= max_depth) {
        return eval_infinite(s, root_player);
    }

    uint32_t key = tt_inf_encode_key(s->queue, s->qcount, s->turn);
    for (int i = 0; i < path_len; i++) {
        if (path[i] == key) return 0; /* Cycle = repetition draw */
    }
    if (path_len < INF_MAX_PATH) path[path_len++] = key;

    int moves[TT_CELLS];
    int n = order_inf_moves(s, moves);

    if (s->turn == root_player) {
        int best = -2000;
        for (int i = 0; i < n; i++) {
            TT_Sim next;
            sim_apply(s, moves[i], &next);
            int sc = minimax_infinite(&next, root_player, ply + 1, max_depth, alpha, beta, path, path_len);
            if (sc > best) best = sc;
            if (sc > alpha) alpha = sc;
            if (beta <= alpha) break;
        }
        return best;
    } else {
        int best = 2000;
        for (int i = 0; i < n; i++) {
            TT_Sim next;
            sim_apply(s, moves[i], &next);
            int sc = minimax_infinite(&next, root_player, ply + 1, max_depth, alpha, beta, path, path_len);
            if (sc < best) best = sc;
            if (sc < beta) beta = sc;
            if (beta <= alpha) break;
        }
        return best;
    }
}

static int score_all_moves(const TT_Sim *s, int max_depth,
                           int out_moves[TT_CELLS], int out_scores[TT_CELLS]) {
    int n = (s->mode == TT_MODE_INFINITE)
            ? order_inf_moves(s, out_moves)
            : get_legal_moves(s->board, out_moves);

    TT_Mark root = s->turn;
    uint32_t root_key = tt_inf_encode_key(s->queue, s->qcount, s->turn);

    for (int i = 0; i < n; i++) {
        TT_Sim next;
        sim_apply(s, out_moves[i], &next);
        if (s->mode == TT_MODE_NORMAL) {
            out_scores[i] = minimax_normal(next.board, next.turn, root, 1, -1000, 1000);
        } else {
            uint32_t path[INF_MAX_PATH];
            path[0] = root_key;
            out_scores[i] = minimax_infinite(&next, root, 1, max_depth, -2000, 2000, path, 1);
        }
    }
    return n;
}

static int pick_best_move(const int moves[TT_CELLS], const int scores[TT_CELLS], int n, TT_Rng *rng) {
    if (n <= 0) return -1;
    int best = scores[0];
    for (int i = 1; i < n; i++) {
        if (scores[i] > best) best = scores[i];
    }
    int tied[TT_CELLS];
    int tc = 0;
    for (int i = 0; i < n; i++) {
        if (scores[i] == best) tied[tc++] = moves[i];
    }
    return pick_random_from(tied, tc, rng);
}

static int choose_easy(const TT_Sim *s, TT_Rng *rng) {
    if ((tt_rng_next(rng) % 100u) < 20u) {
        int wm = find_immediate_win(s, s->turn);
        if (wm >= 0) return wm;
    }
    int moves[TT_CELLS];
    int n = get_legal_moves(s->board, moves);
    return pick_random_from(moves, n, rng);
}

static int choose_normal(const TT_Sim *s, TT_Rng *rng) {
    int wm = find_immediate_win(s, s->turn);
    if (wm >= 0) return wm;

    if ((tt_rng_next(rng) % 100u) < 75u) {
        int bm = find_immediate_win(s, tt_opponent(s->turn));
        if (bm >= 0) return bm;
    }

    int moves[TT_CELLS];
    int n = get_legal_moves(s->board, moves);
    if (s->board[4] == TT_EMPTY && (tt_rng_next(rng) % 100u) < 55u) {
        return 4;
    }
    return pick_random_from(moves, n, rng);
}

static int choose_hard(const TT_Sim *s, TT_Rng *rng) {
    int wm = find_immediate_win(s, s->turn);
    if (wm >= 0) return wm;
    int bm = find_immediate_win(s, tt_opponent(s->turn));
    if (bm >= 0) return bm;

    int moves[TT_CELLS], scores[TT_CELLS];
    int depth = (s->mode == TT_MODE_INFINITE) ? 5 : 9;
    int n = score_all_moves(s, depth, moves, scores);
    if (n <= 0) return -1;

    /* ~80% optimal move, ~20% random non-blunder alternative for variety */
    if (n >= 2 && (tt_rng_next(rng) % 100u) >= 80u) {
        int best = scores[0];
        for (int i = 1; i < n; i++) if (scores[i] > best) best = scores[i];
        int alts[TT_CELLS], ac = 0;
        for (int i = 0; i < n; i++) {
            if (scores[i] < best && scores[i] > -80) alts[ac++] = moves[i];
        }
        if (ac > 0) return pick_random_from(alts, ac, rng);
    }
    return pick_best_move(moves, scores, n, rng);
}

static int choose_extreme(const TT_Sim *s, TT_Rng *rng) {
    int wm = find_immediate_win(s, s->turn);
    if (wm >= 0) return wm;

    int moves[TT_CELLS], scores[TT_CELLS];
    int depth = (s->mode == TT_MODE_INFINITE) ? 9 : 9;
    int n = score_all_moves(s, depth, moves, scores);
    return pick_best_move(moves, scores, n, rng);
}

int tt_game_ai_choose(const TT_Game *g, TT_Diff diff, TT_Rng *rng) {
    if (!g || g->phase != TT_PHASE_PLAYING) return -1;
    TT_Sim s;
    sim_from_game(&s, g);

    switch (diff) {
        case TT_DIFF_EASY:    return choose_easy(&s, rng);
        case TT_DIFF_NORMAL:  return choose_normal(&s, rng);
        case TT_DIFF_HARD:    return choose_hard(&s, rng);
        case TT_DIFF_EXTREME: return choose_extreme(&s, rng);
        default:              return choose_normal(&s, rng);
    }
}

int tt_game_hint(TT_Game *g, TT_Rng *rng) {
    if (!g || g->phase != TT_PHASE_PLAYING) return -1;
    int cell = tt_game_ai_choose(g, TT_DIFF_EXTREME, rng);
    g->hint_cell = cell;
    return cell;
}
