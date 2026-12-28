#ifndef TT_SAVE_H
#define TT_SAVE_H

#include <stdbool.h>
#include "tt_game.h"

#ifdef __cplusplus
extern "C" {
#endif

bool tt_save_game(const TT_Game *g, const char *path);
bool tt_load_game(TT_Game *g, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* TT_SAVE_H */
