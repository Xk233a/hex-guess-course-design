#ifndef HEXGUESS_TUI_MODEL_H
#define HEXGUESS_TUI_MODEL_H

#include <stdint.h>

#include "game.h"
#include "tui_sound.h"

typedef enum {
    V_INTRO, V_HOME, V_SUBMENU, V_DIFFICULTY, V_NAME, V_ROUTE, V_DUEL_INTRO,
    V_ARENA, V_ROUND, V_HANDOFF, V_DUEL_END, V_CLASSIC, V_CLASSIC_END,
    V_LEADERS, V_ARCHIVE, V_PLAYBACK, V_PROFILE, V_HELP, V_TABLE, V_STATUS, V_SETTINGS, V_CONFIRM, V_EXIT,
    V_PLAYERS, V_RESUME, V_DAILY, V_SPRINT, V_SPRINT_END
} View;

typedef enum {
    MODE_SOLO, MODE_ROUTE, MODE_DUEL, MODE_DECIMAL, MODE_CLASSIC_HEX, MODE_DAILY, MODE_SPRINT, MODE_LESSON
} Mode;
typedef enum { ROUTE_READY, ROUTE_CLEARED, ROUTE_FAILED } RouteStage;
typedef enum { NAME_PROFILE, NAME_SLOT } NameStage;
typedef enum { CONFIRM_EXIT, CONFIRM_ABANDON, CONFIRM_RESTART, CONFIRM_HANDOFF, CONFIRM_SAVE } ConfirmType;
typedef enum {
    REACT_IDLE, REACT_INVALID, REACT_REPEAT, REACT_MISS, REACT_CLUE, REACT_HINT, REACT_WIN, REACT_LOSS
} ArenaReaction;

enum Action {
    A_NONE, A_BACK, A_ADVANCE, A_CANCEL, A_QUIT, A_MENU, A_RESTART, A_REPLAY,
    A_REVIVE, A_HELP, A_TABLE, A_STATUS, A_SETTINGS, A_CONFIRM, A_GREET,
    A_MUSIC, A_EFFECTS, A_MOTION, A_VOL_DOWN, A_VOL_UP, A_EASY, A_HARD,
    A_SUBMIT, A_ERASE, A_CLEAR, A_HINT, A_COMMANDS, A_SCROLL_UP, A_SCROLL_DOWN, A_TABLE_INSERT,
    A_SINGLE, A_SERIES, A_NEXT_PAIR, A_PREV_BOARD, A_NEXT_BOARD, A_ARCHIVE,
    A_PREV_STEP, A_NEXT_STEP, A_AUTOPLAY,
    A_DAILY, A_SPRINT, A_LESSON, A_PLAYERS, A_RESUME, A_SAVE, A_THEME, A_FLASH,
    A_LOAD_SOLO, A_LOAD_ROUTE, A_FINISH, A_START, A_PLAYER_LINK,
    A_THEME_BLUE, A_THEME_MINT, A_THEME_MONO, A_TOGGLE_LIGHT, A_NIGHT, A_DAY,
    A_MORE, A_STATS, A_GUIDE, A_EDIT_P1, A_EDIT_P2, A_DUEL_START,
    A_PLAY_DECIMAL, A_PLAY_SOLO, A_PLAY_DUEL, A_PLAY_ROUTE, A_PLAY_HEX, A_LEADERS, A_PROFILE, A_EXIT_NOW,
    A_RESTORE_DRAFT, A_HISTORY_OPEN,
    A_SLOT = 80,
    A_DIGIT = 100, A_TAB = 300, A_TABLE_DIGIT = 400, A_RECORD = 500, A_PICK_COMMAND = 600,
    A_CELL = 620, A_GUESS_ROW = 630
};

enum Command { CMD_HINT, CMD_HELP, CMD_TABLE, CMD_SAVE, CMD_STATUS, CMD_RESTART, CMD_MENU, CMD_END, CMD_COUNT };
extern const char *const tui_commands[CMD_COUNT];

typedef struct { int music, effects, motion, volume, theme, flash, light; } TuiSettings;

typedef struct {
    View view;
    int focus, scroll;
    uint64_t opened_at;
} BackLink;

typedef struct {
    int used, exact, won, score, ready, cancelled, previous, pending;
    int low, high;
    char entry[4], secret[4];
    char log[HISTORY_MAX][4];
    int log_info[HISTORY_MAX];
    int count;
} ClassicRound;

typedef struct {
    char cells[4]; /* One ASCII character per position, '_' for an empty cell. */
    int cursor;
} GuessDraft;

typedef struct {
    Profile *profile;
    int *profile_loaded;
    View view;
    Mode mode;
    Difficulty difficulty;
    int focus, depth, dirty, quitting, submenu;
    /* Lobby, group, leaderboard, archive and playback can each open overlays. */
    BackLink back[8];
    uint64_t now, opened_at, repaint_at, impact_at, finish_at, greet_at, notice_until, cue_at;
    SoundScene scene;
    SoundCue next_cue;
    TuiSettings settings;
    unsigned options;
    int music_on, effects_on, reduced;
    char notice[192];
    int notice_warning;

    GameState game;
    GuessFeedback feedback;
    ArenaReaction reaction;
    int feedback_on, hint_position, reached_end;
    GuessDraft draft, before_recall;
    int recalled_row; /* -1 until a history row is copied into the editor. */
    int command_open, command_length;
    char command[20], signal[128];
    int signal_color;
    RoundResult result;
    int new_achievements, board_saved, new_record;

    Route route;
    RouteStage route_stage;
    Sprint sprint;
    int day, practice, slot_choice, players_loaded[PLAYER_SLOTS];
    Profile players[PLAYER_SLOTS];
    Checkpoint saves[2];
    int save_state[2];
    DuelMatch match;
    int duel_turn, duel_series, duel_edit; /* 0 when idle, otherwise P1 or P2 */
    char duel_name[2][NAME_LEN];
    NameStage name_stage;
    char name[NAME_LEN];
    unsigned high_surrogate;

    Leaderboard scores;
    int board_id, help_tab, table_hex, scroll;
    Replay archive[REPLAY_LIMIT];
    int replay_count, replay_index, replay_step;
    uint64_t autoplay_at;
    ConfirmType confirm;
    ClassicRound classic;
    int start_classic;
} TuiApp;

void tui_draw(const TuiApp *app);
const char *tui_mode_name(Mode mode);
const char *tui_player(const TuiApp *app);
const char *tui_name_default(const TuiApp *app);
View tui_base_view(const TuiApp *app);
int tui_can_save(const TuiApp *app);
int tui_input_slots(const TuiApp *app);
int tui_draft_started(const TuiApp *app);
int tui_history_count(const TuiApp *app);
int tui_show_previous(const TuiApp *app);

#endif
