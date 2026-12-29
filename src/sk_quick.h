#ifndef SK_QUICK_H
#define SK_QUICK_H

#include <stdbool.h>
#include <stdint.h>
#include "sk_gfx.h"
#include "sk_platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Shared Kindle Pull-Down Quick Settings Overlay (Sudoku & Tic-Tac-Toe)
 * Opened via top-edge swipe-down gesture OR from each game's Settings screen.
 * Provides real hardware controls via LIPC (frontlight, amber warmth when
 * supported, airplane mode) plus real-time UI contrast LUT (Normal/Alto/Máximo).
 * ============================================================================ */

typedef enum {
    SK_QA_NONE = 0,
    SK_QA_OPENED,
    SK_QA_CLOSE,
    SK_QA_HW_CHANGED,
    SK_QA_CONTRAST,
    SK_QA_FORCE_CLEAR
} SK_QuickAction;

typedef struct {
    bool open;
    SK_HwState hw;
    uint8_t contrast_mode; /* 0=Claro, 1=Oscuro */
    bool probed;
    bool seen_press[SK_MAX_TOUCHES]; /* Ignores stale release from the tap that opened the panel */
} SK_QuickUI;

void sk_quick_init(SK_QuickUI *q, uint8_t contrast_mode);
void sk_quick_open(SK_QuickUI *q);
void sk_quick_close(SK_QuickUI *q);

/* Subtle top-edge pill handle hinting that users can swipe down */
void sk_quick_draw_handle(SK_Canvas *c, int w, int h);

/* Returns true if the input contains a top-edge pull-down swipe gesture */
bool sk_quick_detect_swipe(const SK_InputState *in, int w, int h);

/* Renders the pull-down overlay card at the top of the screen */
void sk_quick_render(SK_Canvas *c, const SK_QuickUI *q, int w, int h);

/* Handles touch/back input when the quick panel is open */
SK_QuickAction sk_quick_handle_input(SK_QuickUI *q, const SK_InputState *in, int w, int h);

#ifdef __cplusplus
}
#endif

#endif /* SK_QUICK_H */
