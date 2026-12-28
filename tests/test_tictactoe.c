#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tt_game.h"
#include "tt_save.h"

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

static void test_normal_win_and_draw(void) {
    TT_Game g;
    tt_game_defaults(&g);
    tt_game_start(&g, TT_MODE_NORMAL, TT_RIVAL_2P, TT_DIFF_NORMAL, false);

    /* X wins top row: 0,1,2 */
    CHECK(tt_game_play(&g, 0)); /* X */
    CHECK(!tt_game_play(&g, 0)); /* occupied */
    CHECK(tt_game_play(&g, 3)); /* O */
    CHECK(tt_game_play(&g, 1)); /* X */
    CHECK(tt_game_play(&g, 4)); /* O */
    CHECK(tt_game_play(&g, 2)); /* X wins */
    CHECK(g.phase == TT_PHASE_WIN);
    CHECK(g.winner == TT_X);
    CHECK(g.win_line[0] == 0 && g.win_line[1] == 1 && g.win_line[2] == 2);
    CHECK(g.score_2p_normal.wins_p1 == 1);
    CHECK(g.score_2p_normal.wins_p2 == 0);
    CHECK(!tt_game_play(&g, 5)); /* game over */

    /* Draw game */
    tt_game_start(&g, TT_MODE_NORMAL, TT_RIVAL_2P, TT_DIFF_NORMAL, false);
    int seq[9] = { 0, 4, 8, 1, 7, 6, 2, 5, 3 };
    for (int i = 0; i < 9; i++) {
        CHECK(tt_game_play(&g, seq[i]));
    }
    CHECK(g.phase == TT_PHASE_DRAW);
    CHECK(g.winner == TT_EMPTY);
    CHECK(g.score_2p_normal.draws == 1);

    printf("[OK] test_normal_win_and_draw\n");
}

static void test_infinite_fifo_vanish(void) {
    TT_Game g;
    tt_game_defaults(&g);
    tt_game_start(&g, TT_MODE_INFINITE, TT_RIVAL_2P, TT_DIFF_NORMAL, false);

    CHECK(tt_game_play(&g, 0)); /* X1 */
    CHECK(tt_game_play(&g, 3)); /* O1 */
    CHECK(tt_game_play(&g, 1)); /* X2 */
    CHECK(tt_game_play(&g, 4)); /* O2 */
    CHECK(tt_game_play(&g, 8)); /* X3 -> X now has [0,1,8] */
    CHECK(tt_game_next_vanish(&g, TT_X) == 0);
    CHECK(tt_game_mark_age(&g, 0) == 1);
    CHECK(tt_game_mark_age(&g, 1) == 2);
    CHECK(tt_game_mark_age(&g, 8) == 3);

    CHECK(tt_game_play(&g, 6)); /* O3 -> O now has [3,4,6] */
    CHECK(tt_game_next_vanish(&g, TT_O) == 3);

    /* X places at 2: X1(0) MUST vanish BEFORE win check, so [1,2,8] is NOT a win! */
    CHECK(tt_game_play(&g, 2));
    CHECK(g.phase == TT_PHASE_PLAYING);
    CHECK(g.board[0] == TT_EMPTY);
    CHECK(g.last_vanished == 0);
    CHECK(g.qcount[0] == 3);
    CHECK(g.queue[0][0] == 1 && g.queue[0][1] == 8 && g.queue[0][2] == 2);
    CHECK(tt_game_mark_age(&g, 1) == 1);
    CHECK(tt_game_mark_age(&g, 8) == 2);
    CHECK(tt_game_mark_age(&g, 2) == 3);
    CHECK(tt_game_next_vanish(&g, TT_X) == 1);

    /* Verify unique bijection key */
    uint32_t k1 = tt_inf_encode_key(g.queue, g.qcount, TT_X);
    uint32_t k2 = tt_inf_encode_key(g.queue, g.qcount, TT_O);
    CHECK(k1 != k2);

    /* Undo must restore X1(0) and previous queues verbatim */
    CHECK(tt_game_undo(&g));
    CHECK(g.board[0] == TT_X);
    CHECK(g.board[2] == TT_EMPTY);
    CHECK(g.turn == TT_X);
    CHECK(g.qcount[0] == 3);
    CHECK(g.queue[0][0] == 0 && g.queue[0][1] == 1 && g.queue[0][2] == 8);
    CHECK(g.last_vanished == -1);

    printf("[OK] test_infinite_fifo_vanish\n");
}

static void test_undo_and_scores(void) {
    TT_Game g;
    tt_game_defaults(&g);
    g.opts.human_side = 0; /* X */
    tt_game_start(&g, TT_MODE_NORMAL, TT_RIVAL_AI, TT_DIFF_HARD, false);

    CHECK(tt_game_play(&g, 0)); /* X (human) */
    CHECK(tt_game_play(&g, 4)); /* O (AI) */
    CHECK(g.turn == TT_X);
    CHECK(tt_game_undo(&g)); /* Rewinds both moves back to human turn */
    CHECK(g.moves == 0);
    CHECK(g.turn == TT_X);
    CHECK(g.board[0] == TT_EMPTY && g.board[4] == TT_EMPTY);

    /* Test unrecording win on undo */
    tt_game_start(&g, TT_MODE_NORMAL, TT_RIVAL_2P, TT_DIFF_NORMAL, false);
    tt_game_play(&g, 0); tt_game_play(&g, 3);
    tt_game_play(&g, 1); tt_game_play(&g, 4);
    tt_game_play(&g, 2); /* X wins */
    CHECK(g.score_2p_normal.wins_p1 == 1);
    CHECK(tt_game_undo(&g));
    CHECK(g.phase == TT_PHASE_PLAYING);
    CHECK(g.score_2p_normal.wins_p1 == 0);

    printf("[OK] test_undo_and_scores\n");
}

static void test_normal_extreme_unbeatable(void) {
    TT_Rng rng;
    tt_rng_seed(&rng, 123456789ULL);

    /* 500 games vs random opponent (250 as X, 250 as O): EXTREMO must NEVER lose */
    for (int side = 0; side < 2; side++) {
        for (int game_i = 0; game_i < 250; game_i++) {
            TT_Game g;
            tt_game_defaults(&g);
            g.opts.human_side = (uint8_t)side; /* random acts as "human" */
            tt_game_start(&g, TT_MODE_NORMAL, TT_RIVAL_AI, TT_DIFF_EXTREME, false);

            while (g.phase == TT_PHASE_PLAYING) {
                if (tt_game_is_ai_turn(&g)) {
                    int m = tt_game_ai_choose(&g, TT_DIFF_EXTREME, &rng);
                    CHECK(m >= 0 && tt_game_play(&g, m));
                } else {
                    int empty[9], ec = 0;
                    for (int c = 0; c < 9; c++) if (g.board[c] == TT_EMPTY) empty[ec++] = c;
                    int pick = empty[tt_rng_next(&rng) % (uint32_t)ec];
                    CHECK(tt_game_play(&g, pick));
                }
            }
            if (g.phase == TT_PHASE_WIN) {
                CHECK(g.winner != g.human_mark); /* EXTREMO must never lose */
            }
        }
    }

    /* 20 games EXTREMO vs EXTREMO: must always draw */
    for (int game_i = 0; game_i < 20; game_i++) {
        TT_Game g;
        tt_game_defaults(&g);
        tt_game_start(&g, TT_MODE_NORMAL, TT_RIVAL_2P, TT_DIFF_EXTREME, false);
        while (g.phase == TT_PHASE_PLAYING) {
            int m = tt_game_ai_choose(&g, TT_DIFF_EXTREME, &rng);
            CHECK(m >= 0 && tt_game_play(&g, m));
        }
        CHECK(g.phase == TT_PHASE_DRAW);
    }

    printf("[OK] test_normal_extreme_unbeatable (500 vs random + 20 self-play)\n");
}

static void test_ai_difficulty_ordering(void) {
    TT_Rng rng;
    tt_rng_seed(&rng, 987654321ULL);
    int wins_against_random[4] = { 0, 0, 0, 0 };

    for (int d = 0; d < 4; d++) {
        for (int i = 0; i < 200; i++) {
            TT_Game g;
            tt_game_defaults(&g);
            g.opts.human_side = (uint8_t)(i % 2);
            tt_game_start(&g, TT_MODE_NORMAL, TT_RIVAL_AI, (TT_Diff)d, false);
            while (g.phase == TT_PHASE_PLAYING) {
                if (tt_game_is_ai_turn(&g)) {
                    int m = tt_game_ai_choose(&g, (TT_Diff)d, &rng);
                    CHECK(tt_game_play(&g, m));
                } else {
                    int empty[9], ec = 0;
                    for (int c = 0; c < 9; c++) if (g.board[c] == TT_EMPTY) empty[ec++] = c;
                    CHECK(tt_game_play(&g, empty[tt_rng_next(&rng) % (uint32_t)ec]));
                }
            }
            if (g.phase == TT_PHASE_WIN && g.winner != g.human_mark) {
                wins_against_random[d]++;
            }
        }
    }
    printf("[INFO] AI win counts vs random (/200): Easy=%d Normal=%d Hard=%d Extreme=%d\n",
           wins_against_random[0], wins_against_random[1],
           wins_against_random[2], wins_against_random[3]);
    CHECK(wins_against_random[0] < wins_against_random[1]);
    CHECK(wins_against_random[1] < wins_against_random[2]);
    CHECK(wins_against_random[2] <= wins_against_random[3]);
    printf("[OK] test_ai_difficulty_ordering\n");
}

static void test_infinite_ai_tactics(void) {
    TT_Rng rng;
    tt_rng_seed(&rng, 424242ULL);

    /* Case 1: Immediate winning move available without vanishing winning piece */
    TT_Game g;
    tt_game_defaults(&g);
    g.opts.human_side = 1; /* O is human, X is AI */
    tt_game_start(&g, TT_MODE_INFINITE, TT_RIVAL_AI, TT_DIFF_EXTREME, false);
    tt_game_play(&g, 0); /* X1 */
    tt_game_play(&g, 3); /* O1 */
    tt_game_play(&g, 1); /* X2 */
    tt_game_play(&g, 4); /* O2 */
    /* X only has 2 marks -> placing at 2 wins immediately! */
    CHECK(tt_game_ai_choose(&g, TT_DIFF_EXTREME, &rng) == 2);

    /* Case 2: Play 100 random-opponent games in Infinite mode against EXTREMO */
    int ai_wins = 0, ai_losses = 0, cycles = 0;
    for (int i = 0; i < 40; i++) {
        TT_Game ig;
        tt_game_defaults(&ig);
        ig.opts.human_side = (uint8_t)(i % 2);
        tt_game_start(&ig, TT_MODE_INFINITE, TT_RIVAL_AI, TT_DIFF_EXTREME, false);
        while (ig.phase == TT_PHASE_PLAYING && ig.moves < 60) {
            if (tt_game_is_ai_turn(&ig)) {
                int m = tt_game_ai_choose(&ig, TT_DIFF_EXTREME, &rng);
                CHECK(m >= 0 && tt_game_play(&ig, m));
            } else {
                int empty[9], ec = 0;
                for (int c = 0; c < 9; c++) if (ig.board[c] == TT_EMPTY) empty[ec++] = c;
                CHECK(tt_game_play(&ig, empty[tt_rng_next(&rng) % (uint32_t)ec]));
            }
        }
        if (ig.phase == TT_PHASE_WIN) {
            if (ig.winner != ig.human_mark) ai_wins++;
            else ai_losses++;
        } else {
            cycles++;
        }
    }
    printf("[INFO] Infinite EXTREMO vs random (40 games): wins=%d losses=%d capped=%d\n",
           ai_wins, ai_losses, cycles);
    CHECK(ai_wins > 30);
    CHECK(ai_losses == 0);
    printf("[OK] test_infinite_ai_tactics\n");
}

static void test_save_load_roundtrip(void) {
    const char *path = "build/test_tt_save.bin";
    TT_Game g1, g2;
    tt_game_defaults(&g1);
    tt_game_start(&g1, TT_MODE_INFINITE, TT_RIVAL_AI, TT_DIFF_EXTREME, false);
    tt_game_play(&g1, 4);
    tt_game_play(&g1, 0);
    tt_game_play(&g1, 2);
    tt_game_play(&g1, 6);
    tt_game_play(&g1, 1);
    tt_game_play(&g1, 7);
    tt_game_play(&g1, 8); /* triggers vanish of 4 */
    g1.opts.refresh_mode = 1;
    g1.opts.inf_label_mode = 1;
    g1.opts.flip_180 = 1;
    g1.score_ai_inf[TT_DIFF_EXTREME].wins_p1 = 7;
    g1.score_ai_inf[TT_DIFF_EXTREME].wins_p2 = 3;
    g1.score_2p_normal.draws = 5;

    CHECK(tt_save_game(&g1, path));

    tt_game_defaults(&g2);
    CHECK(tt_load_game(&g2, path));
    CHECK(g2.active == g1.active);
    CHECK(g2.mode == TT_MODE_INFINITE);
    CHECK(g2.rival == TT_RIVAL_AI);
    CHECK(g2.diff == TT_DIFF_EXTREME);
    CHECK(memcmp(g2.board, g1.board, sizeof(g1.board)) == 0);
    CHECK(memcmp(g2.queue, g1.queue, sizeof(g1.queue)) == 0);
    CHECK(memcmp(g2.qcount, g1.qcount, sizeof(g1.qcount)) == 0);
    CHECK(g2.last_move == g1.last_move);
    CHECK(g2.last_vanished == g1.last_vanished);
    CHECK(g2.opts.refresh_mode == 1);
    CHECK(g2.opts.inf_label_mode == 1);
    CHECK(g2.opts.flip_180 == 1);
    CHECK(g2.score_ai_inf[TT_DIFF_EXTREME].wins_p1 == 7);
    CHECK(g2.score_ai_inf[TT_DIFF_EXTREME].wins_p2 == 3);
    CHECK(g2.score_2p_normal.draws == 5);

    /* Corrupt file must be rejected */
    FILE *f = fopen(path, "wb");
    CHECK(f);
    fwrite("BAD!", 1, 4, f);
    fclose(f);
    CHECK(!tt_load_game(&g2, path));

    /* Corrupted queue index (>= 9) inside valid-sized save must be rejected */
    CHECK(tt_save_game(&g1, path));
    f = fopen(path, "r+b");
    CHECK(f);
    /* Offset of queue[0][0] in TT_SaveBlob: 4+4+6+9 = 23 */
    fseek(f, 23, SEEK_SET);
    unsigned char bad_cell = 99;
    fwrite(&bad_cell, 1, 1, f);
    fclose(f);
    CHECK(!tt_load_game(&g2, path));

    remove(path);

    printf("[OK] test_save_load_roundtrip\n");
}

int main(void) {
    test_normal_win_and_draw();
    test_infinite_fifo_vanish();
    test_undo_and_scores();
    test_normal_extreme_unbeatable();
    test_ai_difficulty_ordering();
    test_infinite_ai_tactics();
    test_save_load_roundtrip();
    printf("ALL TESTS PASSED!\n");
    return 0;
}
