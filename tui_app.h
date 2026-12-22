#ifndef HEXGUESS_TUI_APP_H
#define HEXGUESS_TUI_APP_H

#include "game.h"

enum TuiOptions {
    TUI_MUTE = 1,
    TUI_REDUCE_MOTION = 2,
    TUI_NO_INTRO = 4
};

/* Returns zero when stdio does not point to a usable interactive console. */
int tui_run(Profile *profile, int *profile_loaded, unsigned options);

#endif
