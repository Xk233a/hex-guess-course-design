#ifndef HEXGUESS_GAME_H
#define HEXGUESS_GAME_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define MAX_ATTEMPTS 8
#define HARD_MODE_ATTEMPTS 5
#define HINTS_PER_GAME 2
#define HISTORY_MAX 8
#define LEADERBOARD_MAX 5
#define REPLAY_LIMIT 20
#define NAME_LEN 32
#define MODE_LEN 24
#define LINE_LEN 256
#define ACH_COUNT 6
#define PLAYER_SLOTS 4
#define SPRINT_SECONDS 60

extern const char HEX_POOL[];

typedef enum { VALID_OK, VALID_LENGTH, VALID_CHAR, VALID_DUPLICATE } ValidateResult;
typedef enum { DIFFICULTY_EASY, DIFFICULTY_HARD } Difficulty;

/* Every spent attempt has a step, even if it is absent from the guess history. */
typedef struct {
    char guess[4], marks[4];
    int seconds, hint_position, duplicate;  /* hint_position is 1-based, 0 for guesses */
} ReplayStep;

typedef struct {
    int won, abandoned, restart_requested, score, attempts_used, hints_used;
    int duplicates, seconds, base_score, speed_bonus, chance_bonus, penalties, max_attempts;
    Difficulty difficulty;
} RoundResult;

typedef struct {
    char secret[4];
    char history[HISTORY_MAX][4];
    char history_marks[HISTORY_MAX][4];
    int history_exact[HISTORY_MAX];
    int history_partial[HISTORY_MAX];
    int history_attempt_no[HISTORY_MAX];
    int history_count, attempts_used;
    Difficulty difficulty;
    int max_attempts, max_hints, hints_left, hints_used;
    int hint_revealed[3];
    int duplicate_count;
    int excluded[16];
    time_t start_time;
    ReplayStep steps[MAX_ATTEMPTS];
} GameState;

typedef struct {
    ValidateResult validation;
    int exact, partial, duplicate, won;
    char guess[4], marks[4];
} GuessFeedback;

enum AchievementBits {
    ACH_FIRST_WIN = 1 << 0,
    ACH_SPEED = 1 << 1,
    ACH_NO_HINT = 1 << 2,
    ACH_MASTER = 1 << 3,
    ACH_CHALLENGE = 1 << 4,
    ACH_DUEL = 1 << 5
};

typedef struct {
    char name[NAME_LEN];
    int games, wins, total_score, best_score, achievements;
    int slot; /* 1 keeps the original files. 0 is an in-memory guest. */
    int daily_date, daily_score, daily_won, daily_streak;
    int sprint_best, best_chain;
} Profile;

typedef struct {
    char name[NAME_LEN];
    int score, attempts, seconds, hints, duplicates;
    char mode[MODE_LEN];
} ScoreEntry;

typedef enum {
    SOLO_EASY, SOLO_HARD, ROUTE_EASY, ROUTE_HARD, DUEL_EASY, DUEL_HARD,
    BOARD_SPRINT, BOARD_LEGACY, BOARD_COUNT
} BoardId;

typedef struct {
    ScoreEntry entries[LEADERBOARD_MAX];
    int count;
} ScoreBoard;

typedef struct {
    ScoreBoard groups[BOARD_COUNT];
} Leaderboard;

typedef enum { PLAY_SOLO, PLAY_ROUTE, PLAY_DUEL, PLAY_SERIES, PLAY_DAILY, PLAY_SPRINT } PlayKind;

typedef struct {
    char name[NAME_LEN], stamp[17]; /* YYYY-MM-DD HH:MM */
    PlayKind kind;
    int number;
    GameState game;
    RoundResult result;
} Replay;

typedef struct {
    int level, revives, score, attempts, hints, duplicates, seconds;
} Route;

typedef struct {
    Replay round;
    Route route;
    char input[4];
} Checkpoint;

typedef struct {
    uint64_t deadline;
    int rounds, wins, chain, longest, bonus, score;
    int attempts, hints, duplicates;
} Sprint;

typedef struct {
    int target, completed, wins[2], last_winner, champion;
    Replay turns[2];  /* indexed by player, not by play order */
} DuelMatch;

/* Both frontends use these rules and the same save format. */
void game_set_reporter(void (*reporter)(const char *));
void report_data_error(const char *format, const char *path);
int parse_nonnegative_int(const char *text, int *value_out);
void trim_inplace(char *text);
ValidateResult validate_guess(const char *raw, char normalized[4]);
void copy_clean_name(const char *input, char *output, size_t cap, const char *fallback);
int string_equal_ignore_case(const char *a, const char *b);
int hex_value(char ch);
const char *difficulty_name(Difficulty difficulty);
const char *difficulty_short_name(Difficulty difficulty);
int difficulty_max_attempts(Difficulty difficulty);
int difficulty_max_hints(Difficulty difficulty);
void format_mode_label(char out[MODE_LEN], const char *base, Difficulty difficulty);
void generate_secret(char out[4]);
void game_state_init(GameState *state, Difficulty difficulty);
GuessFeedback game_submit_guess(GameState *state, const char *raw);
/* Knowledge at a particular turn, using only feedback already shown. */
int game_known_positions(const GameState *state, int steps, char known[4]);
int game_record_hint(GameState *state, int position);
int reveal_next_hint(GameState *state, int *position, char *character);
RoundResult calculate_round_result(const GameState *state, int won, int abandoned, int seconds);
const char *rank_for_score(int score);
int profile_read(Profile *profile, int slot);
int profile_name_available(int slot, const char *name);
int profile_save(const Profile *profile);
int grant_achievement(Profile *profile, int bit);
int apply_round_to_profile(Profile *profile, const RoundResult *result, int duel_win);
const char *board_title(int group);
int board_for_mode(const char *mode);
int leaderboard_load(Leaderboard *board);
int leaderboard_add(const ScoreEntry *entry);
int leaderboard_add_round(const char *name, const RoundResult *result, const char *mode);
int leaderboard_insert(Leaderboard *board, const ScoreEntry *entry);
int parse_leaderboard_line(char *line, ScoreEntry *entry);
void replay_capture(Replay *out, const GameState *game, const RoundResult *result,
                    const char *name, PlayKind kind, int number);
void replay_label(const Replay *replay, char *label, size_t size);
void replay_step_text(const Replay *replay, int index, char *text, size_t size);
/* Newest first. -1 means an I/O error, 0 means no valid records. */
int replay_load(Replay out[REPLAY_LIMIT]);
int replay_store(const Replay *records, int count);
int checkpoint_load(const Profile *profile, PlayKind kind, Checkpoint *save);
int checkpoint_store(const Profile *profile, PlayKind kind, int day, const Route *route,
                     const GameState *game, const char *input);
int checkpoint_clear(const Profile *profile, PlayKind kind);
int daily_today(void);
int daily_valid(int day);
void daily_secret(int day, char secret[4]);
int daily_streak(const Profile *profile, int day);
int daily_finish(Profile *profile, int day, const RoundResult *result, int *achievements);
int sprint_remaining(const Sprint *sprint, uint64_t now);
uint64_t sprint_clock(void);
void plain_prepare_input(void);
int sprint_input(const Sprint *sprint, char out[LINE_LEN]);
int sprint_round(Sprint *sprint, const RoundResult *result);
int sprint_finish(Profile *profile, const Sprint *sprint);
const char *lesson_instruction(int step);
int lesson_accepts(int step, const char *input);
void route_add(Route *route, const RoundResult *result);
int duel_winner(const RoundResult *result1, const RoundResult *result2);
const char *duel_guest_name(const char *first_player);
void duel_begin(DuelMatch *match, int best_of_three);
int duel_first(const DuelMatch *match);
int duel_complete(const DuelMatch *match);
int duel_finish_pair(DuelMatch *match, Profile *profile);

#endif
