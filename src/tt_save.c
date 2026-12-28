#include "tt_save.h"

#include <stdio.h>
#include <string.h>

#define TT_SAVE_MAGIC   0x4B545431u /* "KTT1" */
#define TT_SAVE_VERSION 2u

typedef struct {
    uint8_t human_side;
    uint8_t p2_starter;
    uint8_t refresh_mode;
    uint8_t inf_label_mode;
    uint8_t highlight_last;
    uint8_t flip_180;
    uint8_t next_alt_human;
    uint8_t next_alt_p2;
} TT_OptionsV1;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint8_t active;
    uint8_t mode;
    uint8_t rival;
    uint8_t diff;
    uint8_t human_mark;
    uint8_t starter;
    uint8_t board[TT_CELLS];
    uint8_t queue[2][TT_INF_MAX_Q];
    uint8_t qcount[2];
    uint8_t turn;
    uint8_t phase;
    uint8_t winner;
    uint8_t win_line[3];
    int32_t moves;
    int32_t last_move;
    int32_t last_vanished;
    TT_OptionsV1 opts;
    TT_Score score_ai_normal[4];
    TT_Score score_ai_inf[4];
    TT_Score score_2p_normal;
    TT_Score score_2p_inf;
} TT_SaveBlobV1;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint8_t active;
    uint8_t mode;
    uint8_t rival;
    uint8_t diff;
    uint8_t human_mark;
    uint8_t starter;
    uint8_t board[TT_CELLS];
    uint8_t queue[2][TT_INF_MAX_Q];
    uint8_t qcount[2];
    uint8_t turn;
    uint8_t phase;
    uint8_t winner;
    uint8_t win_line[3];
    int32_t moves;
    int32_t last_move;
    int32_t last_vanished;
    TT_Options opts;
    TT_Score score_ai_normal[4];
    TT_Score score_ai_inf[4];
    TT_Score score_2p_normal;
    TT_Score score_2p_inf;
} TT_SaveBlob;

bool tt_save_game(const TT_Game *g, const char *path) {
    if (!g || !path || !path[0]) return false;

    TT_SaveBlob blob;
    memset(&blob, 0, sizeof(blob));
    blob.magic = TT_SAVE_MAGIC;
    blob.version = TT_SAVE_VERSION;
    blob.active = g->active ? 1u : 0u;
    blob.mode = (uint8_t)g->mode;
    blob.rival = (uint8_t)g->rival;
    blob.diff = (uint8_t)g->diff;
    blob.human_mark = (uint8_t)g->human_mark;
    blob.starter = (uint8_t)g->starter;
    memcpy(blob.board, g->board, sizeof(blob.board));
    memcpy(blob.queue, g->queue, sizeof(blob.queue));
    memcpy(blob.qcount, g->qcount, sizeof(blob.qcount));
    blob.turn = (uint8_t)g->turn;
    blob.phase = (uint8_t)g->phase;
    blob.winner = (uint8_t)g->winner;
    memcpy(blob.win_line, g->win_line, sizeof(blob.win_line));
    blob.moves = g->moves;
    blob.last_move = g->last_move;
    blob.last_vanished = g->last_vanished;
    blob.opts = g->opts;
    memcpy(blob.score_ai_normal, g->score_ai_normal, sizeof(blob.score_ai_normal));
    memcpy(blob.score_ai_inf, g->score_ai_inf, sizeof(blob.score_ai_inf));
    blob.score_2p_normal = g->score_2p_normal;
    blob.score_2p_inf = g->score_2p_inf;

    char tmp[520];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = (fwrite(&blob, 1, sizeof(blob), f) == sizeof(blob));
    if (fflush(f) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    if (!ok) {
        remove(tmp);
        return false;
    }
#ifdef _WIN32
    remove(path);
#endif
    return (rename(tmp, path) == 0);
}

bool tt_load_game(TT_Game *g, const char *path) {
    if (!g || !path || !path[0]) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;

    TT_SaveBlob blob;
    memset(&blob, 0, sizeof(blob));
    size_t rd = fread(&blob, 1, sizeof(blob), f);
    fclose(f);
    if (rd < sizeof(uint32_t) * 2 || blob.magic != TT_SAVE_MAGIC) return false;
    if (blob.version == 1u && rd == sizeof(TT_SaveBlobV1)) {
        TT_SaveBlobV1 v1;
        memcpy(&v1, &blob, sizeof(v1));
        memset(&blob, 0, sizeof(blob));
        blob.magic = v1.magic;
        blob.version = TT_SAVE_VERSION;
        blob.active = v1.active;
        blob.mode = v1.mode;
        blob.rival = v1.rival;
        blob.diff = v1.diff;
        blob.human_mark = v1.human_mark;
        blob.starter = v1.starter;
        memcpy(blob.board, v1.board, sizeof(blob.board));
        memcpy(blob.queue, v1.queue, sizeof(blob.queue));
        memcpy(blob.qcount, v1.qcount, sizeof(blob.qcount));
        blob.turn = v1.turn;
        blob.phase = v1.phase;
        blob.winner = v1.winner;
        memcpy(blob.win_line, v1.win_line, sizeof(blob.win_line));
        blob.moves = v1.moves;
        blob.last_move = v1.last_move;
        blob.last_vanished = v1.last_vanished;
        blob.opts.human_side = v1.opts.human_side;
        blob.opts.p2_starter = v1.opts.p2_starter;
        blob.opts.refresh_mode = v1.opts.refresh_mode;
        blob.opts.inf_label_mode = v1.opts.inf_label_mode;
        blob.opts.highlight_last = v1.opts.highlight_last;
        blob.opts.flip_180 = v1.opts.flip_180;
        blob.opts.next_alt_human = v1.opts.next_alt_human;
        blob.opts.next_alt_p2 = v1.opts.next_alt_p2;
        blob.opts.contrast_mode = 0;
        memcpy(blob.score_ai_normal, v1.score_ai_normal, sizeof(blob.score_ai_normal));
        memcpy(blob.score_ai_inf, v1.score_ai_inf, sizeof(blob.score_ai_inf));
        blob.score_2p_normal = v1.score_2p_normal;
        blob.score_2p_inf = v1.score_2p_inf;
    } else if (blob.version != TT_SAVE_VERSION || rd != sizeof(blob)) {
        return false;
    }

    for (int i = 0; i < TT_CELLS; i++) {
        if (blob.board[i] > TT_O) return false;
    }
    if (blob.phase > TT_PHASE_DRAW || blob.winner > TT_O) return false;
    if (blob.mode == TT_MODE_INFINITE) {
        bool seen[TT_CELLS] = { false };
        for (int p = 0; p < 2; p++) {
            if (blob.qcount[p] > TT_INF_MAX_Q) return false;
            uint8_t mark = (uint8_t)(p + 1);
            for (int i = 0; i < blob.qcount[p]; i++) {
                uint8_t c = blob.queue[p][i];
                if (c >= TT_CELLS || seen[c] || blob.board[c] != mark) return false;
                seen[c] = true;
            }
        }
    }
    for (int i = 0; i < 3; i++) {
        if (blob.win_line[i] >= TT_CELLS) return false;
    }

    g->active = (blob.active != 0);
    g->mode = (blob.mode <= TT_MODE_INFINITE) ? (TT_Mode)blob.mode : TT_MODE_NORMAL;
    g->rival = (blob.rival <= TT_RIVAL_2P) ? (TT_Rival)blob.rival : TT_RIVAL_AI;
    g->diff = (blob.diff <= TT_DIFF_EXTREME) ? (TT_Diff)blob.diff : TT_DIFF_NORMAL;
    g->human_mark = (blob.human_mark == TT_O) ? TT_O : TT_X;
    g->starter = (blob.starter == TT_O) ? TT_O : TT_X;
    memcpy(g->board, blob.board, sizeof(g->board));
    memcpy(g->queue, blob.queue, sizeof(g->queue));
    memcpy(g->qcount, blob.qcount, sizeof(g->qcount));
    g->turn = (blob.turn == TT_O) ? TT_O : TT_X;
    g->phase = (TT_Phase)blob.phase;
    g->winner = (TT_Mark)blob.winner;
    memcpy(g->win_line, blob.win_line, sizeof(g->win_line));
    g->moves = (blob.moves >= 0) ? blob.moves : 0;
    g->last_move = (blob.last_move >= 0 && blob.last_move < TT_CELLS) ? blob.last_move : -1;
    g->last_vanished = (blob.last_vanished >= 0 && blob.last_vanished < TT_CELLS) ? blob.last_vanished : -1;
    g->hint_cell = -1;
    g->moves_since_clean = 0;
    g->undo_len = 0;

    g->opts = blob.opts;
    if (g->opts.human_side > 2) g->opts.human_side = 0;
    if (g->opts.p2_starter > 2) g->opts.p2_starter = 2;
    if (g->opts.refresh_mode > 2) g->opts.refresh_mode = 2;
    if (g->opts.inf_label_mode > 1) g->opts.inf_label_mode = 0;
    if (g->opts.highlight_last > 1) g->opts.highlight_last = 1;
    if (g->opts.flip_180 > 1) g->opts.flip_180 = 0;
    if (g->opts.contrast_mode > 2) g->opts.contrast_mode = 0;
    if (g->opts.next_alt_human != TT_X && g->opts.next_alt_human != TT_O) g->opts.next_alt_human = TT_X;
    if (g->opts.next_alt_p2 != TT_X && g->opts.next_alt_p2 != TT_O) g->opts.next_alt_p2 = TT_X;

    memcpy(g->score_ai_normal, blob.score_ai_normal, sizeof(g->score_ai_normal));
    memcpy(g->score_ai_inf, blob.score_ai_inf, sizeof(g->score_ai_inf));
    g->score_2p_normal = blob.score_2p_normal;
    g->score_2p_inf = blob.score_2p_inf;
    return true;
}
