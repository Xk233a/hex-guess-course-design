#ifndef HEXGUESS_GAME_H
#define HEXGUESS_GAME_H

#include <stddef.h>
#include <time.h>

#define MAX_ATTEMPTS 8
#define HARD_MODE_ATTEMPTS 5
#define HINTS_PER_GAME 2
#define HISTORY_MAX 8
#define LEADERBOARD_MAX 5
#define LEADERBOARD_CAPACITY 64
#define NAME_LEN 32
#define MODE_LEN 24
#define PATH_LEN 512
#define LINE_LEN 256
#define ACH_COUNT 6

extern const char HEX_POOL[];

typedef enum { VALID_OK, VALID_LENGTH, VALID_CHAR, VALID_DUPLICATE } ValidateResult;
typedef enum { DIFFICULTY_EASY, DIFFICULTY_HARD } Difficulty;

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
} Profile;

typedef struct {
    char name[NAME_LEN];
    int score, attempts, seconds, hints, duplicates;
    char mode[MODE_LEN];
} ScoreEntry;

/* Both frontends use these rules and the same save format. */
void game_set_reporter(void (*reporter)(const char *));
void build_data_path(char *out, size_t cap, const char *filename);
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
int reveal_next_hint(GameState *state, int *position, char *character);
RoundResult calculate_round_result(const GameState *state, int won, int abandoned, int seconds);
const char *rank_for_score(int score);
int profile_save(const Profile *profile);
int grant_achievement(Profile *profile, int bit);
int apply_round_to_profile(Profile *profile, const RoundResult *result, int duel_win);
int leaderboard_load(ScoreEntry entries[], int *count_out);
int leaderboard_add(const ScoreEntry *entry);
int leaderboard_add_round(const char *name, const RoundResult *result, const char *mode);
int duel_winner(const RoundResult *result1, const RoundResult *result2);

#endif
