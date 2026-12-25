#ifndef HEXGUESS_TUI_ART_H
#define HEXGUESS_TUI_ART_H

#include "tui_terminal.h"

enum CharacterMood { HEROINE_IDLE, HEROINE_SCAN, HEROINE_WIN, HEROINE_WORRY, HEROINE_GREET, HEROINE_MISS };

void art_fireworks(TcRect area, uint64_t age);
void art_impact(TcRect area, uint64_t age, int clue, int loss);
int art_wordmark(TcRect area, uint64_t now, int reduced);
void art_scene(TcRect area, int left, int reveal, enum CharacterMood mood, uint64_t now, int reduced);
void art_companion(TcRect area, int background, enum CharacterMood mood);
void art_peaks(TcRect area, int hard, int active);
void art_lock(TcRect area, int open, int color, int background);
void art_digit(TcRect area, char digit, int foreground, int background);
int art_pulse(int phase);

#endif
