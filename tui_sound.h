#ifndef HEXGUESS_TUI_SOUND_H
#define HEXGUESS_TUI_SOUND_H

typedef enum { SOUND_HALL, SOUND_ARENA, SOUND_ALERT, SOUND_RESULT, SOUND_HANDOFF } SoundScene;
typedef enum {
    FX_BOOT, FX_MOVE, FX_SELECT, FX_BACK, FX_KEY, FX_SEND, FX_MATCH, FX_MISS,
    FX_ERROR, FX_HINT, FX_WIN, FX_LOSE, FX_HANDOFF, FX_UNLOCK, FX_REVIVE, FX_EXIT, FX_COUNT
} SoundCue;

int sound_open(int volume, int music, int effects);
int sound_available(void);
int sound_has_music(void);
void sound_configure(int volume, int music, int effects);
void sound_scene(SoundScene scene);
void sound_play(SoundCue cue);
void sound_close(void);
int sound_selftest(void);

#endif
