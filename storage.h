#ifndef HEXGUESS_STORAGE_H
#define HEXGUESS_STORAGE_H

#include <stdio.h>

#define PROFILE_FILE "profile.txt"
#define BOARD_FILE "leaderboard.txt"
#define REPLAY_FILE "replays.txt"
#define SETTINGS_FILE "tui-settings.txt"

/* Names are the ASCII constants above. Data stays UTF-8 even on Windows. */
FILE *storage_read(const char *name);
FILE *storage_stage(const char *name);
/* Closes the stream in all cases. Replace the prior save only on success. */
int storage_commit(const char *name, FILE *file, int ok);

#endif
