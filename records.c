/* Local scoreboards and read-only replays shared by the console frontends. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "storage.h"

/* Discard a whole malformed line, including the tail of overlong records. */
static int read_record(FILE *file, char line[LINE_LEN], int strict)
{
    int ch, n = 0, invalid = 0;
    while ((ch = fgetc(file)) != EOF) {
        if (ch == '\n') {
            if (n && line[n - 1] == '\r') { n--; }
            if (!invalid && n) { line[n] = 0; return 1; }
            if (strict) { return 0; }
            n = invalid = 0;
        } else if (ch == 0 || n >= LINE_LEN - 1) { invalid = 1; }
        else { line[n++] = (char)ch; }
    }
    line[n] = 0;
    return !invalid && n > 0;
}

const char *board_title(int group)
{
    static const char *const titles[BOARD_COUNT] = {
        "单局 · 简单", "单局 · 困难", "三关 · 简单", "三关 · 困难",
        "对战 · 简单", "对战 · 困难", "限时 · 60 秒", "历史成绩"
    };
    return titles[group];
}

int board_for_mode(const char *mode)
{
    int i;
    /* These are the original seven-field file's labels. Untagged records keep
       a separate group so they never push a known difficulty off its board. */
    static const char *const modes[BOARD_LEGACY] = {
        "简单模式", "困难模式", "闯关三关·简单", "闯关三关·困难",
        "双人对战·简单", "双人对战·困难", "限时60秒"
    };
    for (i = 0; i < BOARD_LEGACY; i++) {
        if (strcmp(mode, modes[i]) == 0) { return i; }
    }
    return BOARD_LEGACY;
}

static int compare_score_entries(const ScoreEntry *a, const ScoreEntry *b)
{
    if (a->score != b->score) {
        return b->score - a->score;
    }
    if (a->attempts != b->attempts) {
        return a->attempts - b->attempts;
    }
    if (a->seconds != b->seconds) {
        return a->seconds - b->seconds;
    }
    return strcmp(a->name, b->name);
}

int parse_leaderboard_line(char *line, ScoreEntry *entry)
{
    char *fields[7];
    char *cursor = line;
    int i;
    int score;
    int attempts;
    int seconds;
    int hints;
    int duplicates;

    if (cursor[0] == '\0') {
        return 0;
    }

    for (i = 0; i < 6; i++) {
        char *separator = strchr(cursor, '|');
        if (separator == NULL) {
            return 0;
        }
        *separator = '\0';
        fields[i] = cursor;
        cursor = separator + 1;
    }
    fields[6] = cursor;
    if (strchr(cursor, '|')) { return 0; }

    for (i = 0; i < 7; i++) {
        trim_inplace(fields[i]);
    }
    if (!parse_nonnegative_int(fields[0], &score) ||
        !parse_nonnegative_int(fields[1], &attempts) ||
        !parse_nonnegative_int(fields[2], &seconds) ||
        !parse_nonnegative_int(fields[3], &hints) ||
        !parse_nonnegative_int(fields[4], &duplicates)) {
        return 0;
    }

    memset(entry, 0, sizeof(*entry));
    entry->score = score;
    entry->attempts = attempts;
    entry->seconds = seconds;
    entry->hints = hints;
    entry->duplicates = duplicates;
    copy_clean_name(fields[5], entry->mode, sizeof(entry->mode), "标准模式");
    copy_clean_name(fields[6], entry->name, sizeof(entry->name), "匿名玩家");
    return (!fields[5][0] || !strcmp(fields[5], entry->mode)) &&
           (!fields[6][0] || !strcmp(fields[6], entry->name));
}

/* Keep the best five in each group while reading. Even a long legacy file
   cannot crowd out a category that only appears near the end. */
int leaderboard_insert(Leaderboard *board, const ScoreEntry *entry)
{
    ScoreBoard *group = &board->groups[board_for_mode(entry->mode)];
    int pos = group->count;
    while (pos && compare_score_entries(entry, &group->entries[pos - 1]) < 0) { pos--; }
    if (pos >= LEADERBOARD_MAX) { return 0; }
    if (group->count < LEADERBOARD_MAX) { group->count++; }
    if (pos + 1 < group->count) {
        memmove(&group->entries[pos + 1], &group->entries[pos],
                (size_t)(group->count - pos - 1) * sizeof(*entry));
    }
    group->entries[pos] = *entry;
    return 1;
}

int leaderboard_load(Leaderboard *board)
{
    char line[LINE_LEN];
    FILE *file;
    ScoreEntry entry;
    int ok;
    memset(board, 0, sizeof(*board));
    file = storage_read(BOARD_FILE);
    if (!file) {
        if (errno == ENOENT) { return 1; }
    } else {
        while (read_record(file, line, 0)) {
            if (parse_leaderboard_line(line, &entry)) { leaderboard_insert(board, &entry); }
        }
        ok = !ferror(file);
        if (fclose(file) == 0 && ok) { return 1; }
    }
    report_data_error("无法读取排行榜文件 %s，已保留原文件。", BOARD_FILE);
    return 0;
}

static int leaderboard_save(const Leaderboard *board)
{
    FILE *file;
    int g, i, ok = 1;
    file = storage_stage(BOARD_FILE);
    if (file) {
        for (g = 0; g < BOARD_COUNT; g++) {
            const ScoreBoard *group = &board->groups[g];
            for (i = 0; i < group->count; i++) {
                const ScoreEntry *e = &group->entries[i];
                if (fprintf(file, "%d|%d|%d|%d|%d|%s|%s\n", e->score, e->attempts,
                            e->seconds, e->hints, e->duplicates, e->mode, e->name) < 0) { ok = 0; }
            }
        }
        if (storage_commit(BOARD_FILE, file, ok)) { return 1; }
    }
    report_data_error("无法写入排行榜文件 %s，本次成绩未保存。", BOARD_FILE);
    return 0;
}

int leaderboard_add(const ScoreEntry *entry)
{
    Leaderboard board;
    return leaderboard_load(&board) && leaderboard_insert(&board, entry) && leaderboard_save(&board);
}

static int add_result(Leaderboard *board, const char *name, const RoundResult *result, const char *mode)
{
    ScoreEntry entry = { 0 };
    if (result->abandoned || !result->won || result->score <= 0) { return 0; }
    copy_clean_name(name, entry.name, sizeof(entry.name), "匿名玩家");
    entry.score = result->score;
    entry.attempts = result->attempts_used;
    entry.seconds = result->seconds;
    entry.hints = result->hints_used;
    entry.duplicates = result->duplicates;
    copy_clean_name(mode, entry.mode, sizeof(entry.mode), "标准模式");
    return leaderboard_insert(board, &entry);
}

int leaderboard_add_round(const char *name, const RoundResult *result, const char *mode)
{
    Leaderboard board;
    return result->won && leaderboard_load(&board) && add_result(&board, name, result, mode) &&
           leaderboard_save(&board);
}

static void leaderboard_add_pair(const Replay turns[2])
{
    char label[MODE_LEN];
    Leaderboard board;
    int changed;
    if (!turns[0].result.won && !turns[1].result.won) { return; }
    if (!leaderboard_load(&board)) { return; }
    format_mode_label(label, "双人对战", turns[0].result.difficulty);
    changed = add_result(&board, turns[0].name, &turns[0].result, label);
    changed |= add_result(&board, turns[1].name, &turns[1].result, label);
    if (changed) { leaderboard_save(&board); }
}

void replay_capture(Replay *out, const GameState *game, const RoundResult *result,
                    const char *name, PlayKind kind, int number)
{
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    memset(out, 0, sizeof(*out));
    copy_clean_name(name, out->name, sizeof(out->name), "匿名玩家");
    if (!local || !strftime(out->stamp, sizeof(out->stamp), "%Y-%m-%d %H:%M", local)) {
        strcpy(out->stamp, "1970-01-01 00:00");
    }
    out->kind = kind;
    out->number = number;
    out->game = *game;
    out->result = *result;
}

void replay_label(const Replay *r, char *label, size_t size)
{
    const char *level = difficulty_short_name(r->game.difficulty);
    if (r->kind == PLAY_DAILY) { snprintf(label, size, "每日 %02d/%02d", r->number / 100 % 100, r->number % 100); }
    else if (r->kind == PLAY_SPRINT) { snprintf(label, size, "限时 · 第%d局", r->number); }
    else if (r->kind == PLAY_ROUTE) { snprintf(label, size, "第%d关 · %s", r->number, level); }
    else if (r->kind == PLAY_SERIES) { snprintf(label, size, "系列赛%d · %s", r->number, level); }
    else { snprintf(label, size, "%s · %s", r->kind == PLAY_DUEL ? "单场" : "单局", level); }
}

void replay_step_text(const Replay *r, int index, char *text, size_t size)
{
    const ReplayStep *s = &r->game.steps[index];
    if (s->hint_position) {
        snprintf(text, size, "提示  第 %d 位是 %c", s->hint_position, r->game.secret[s->hint_position - 1]);
    } else {
        snprintf(text, size, "%s   %s%s", s->guess, s->marks, s->duplicate ? "   重复" : "");
    }
}

/* R2|stamp|kind|level or round|difficulty|name|secret|seconds|count|sec:guess|sec:H2
   The name is the same sanitized UTF-8 used by profiles. A count makes a torn
   last record detectable. Feedback, duplicates and scores come from the rules. */
static int write_replay(FILE *file, const Replay *r)
{
    int i;
    if (fprintf(file, "R2|%s|%d|%d|%d|%s|%s|%d|%d", r->stamp, (int)r->kind, r->number,
                (int)r->game.difficulty, r->name, r->game.secret, r->result.seconds,
                r->game.attempts_used) < 0) { return 0; }
    for (i = 0; i < r->game.attempts_used; i++) {
        const ReplayStep *s = &r->game.steps[i];
        if (s->hint_position) {
            if (fprintf(file, "|%d:H%d", s->seconds, s->hint_position) < 0) { return 0; }
        } else if (fprintf(file, "|%d:%s", s->seconds, s->guess) < 0) { return 0; }
    }
    return fputc('\n', file) != EOF;
}

static int valid_stamp(const char *text)
{
    int i, year, month, day, hour, minute;
    static const int days[] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const char *format = "0000-00-00 00:00";
    if (strlen(text) != 16) { return 0; }
    for (i = 0; i < 16; i++) {
        if (format[i] == '0' ? (text[i] < '0' || text[i] > '9') : text[i] != format[i]) { return 0; }
    }
    if (sscanf(text, "%4d-%2d-%2d %2d:%2d", &year, &month, &day, &hour, &minute) != 5 ||
        year < 1 || month < 1 || month > 12 || hour > 23 || minute > 59) { return 0; }
    return day >= 1 && day <= days[month] +
           (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

static int read_number(const char *text, int *value)
{
    return *text && text[strspn(text, "0123456789")] == '\0' && parse_nonnegative_int(text, value);
}

static int parse_round(char *line, Replay *r, int unfinished)
{
    char *field[9 + MAX_ATTEMPTS], *next;
    int i, n = 0, kind, difficulty, seconds, count, previous = 0, won = 0;
    GameState *g = &r->game;
    do {
        if (n >= 9 + MAX_ATTEMPTS) { return 0; }
        field[n++] = line;
        next = strchr(line, '|');
        if (next) { *next = '\0'; line = next + 1; }
    } while (next);
    int legacy = !strcmp(field[0], "R1");
    if (n < 9 || (!legacy && strcmp(field[0], "R2")) || !valid_stamp(field[1]) ||
        !read_number(field[2], &kind) || kind > PLAY_SPRINT ||
        !read_number(field[3], &r->number) || r->number < 1 ||
        (kind == PLAY_ROUTE && r->number > 3) ||
        ((kind == PLAY_SOLO || kind == PLAY_DUEL) && r->number != 1) ||
        !read_number(field[4], &difficulty) || difficulty > DIFFICULTY_HARD ||
        (kind == PLAY_DAILY && !daily_valid(r->number)) ||
        ((kind == PLAY_DAILY || kind == PLAY_SPRINT) && difficulty != DIFFICULTY_EASY) ||
        !read_number(field[7], &seconds) || !read_number(field[8], &count) || n != 9 + count) {
        return 0;
    }
    r->kind = (PlayKind)kind;
    strcpy(r->stamp, field[1]);
    copy_clean_name(field[5], r->name, sizeof(r->name), "");
    if (!r->name[0] || strcmp(r->name, field[5])) { return 0; }
    game_state_init(g, (Difficulty)difficulty);
    if (count > g->max_attempts || validate_guess(field[6], g->secret) != VALID_OK) { return 0; }
    for (i = 0; i < count; i++) {
        int elapsed;
        char *action = strchr(field[9 + i], ':');
        if (won || !action) { return 0; }
        *action++ = '\0';
        if (!read_number(field[9 + i], &elapsed) || elapsed < previous || elapsed > seconds) { return 0; }
        if (action[0] == 'H') {
            /* R1 always spent its first hint on slot one, then slot two. */
            if (legacy ? action[1] != 0 : (action[1] < '1' || action[1] > '3' || action[2])) { return 0; }
            if (!game_record_hint(g, legacy ? g->hints_used : action[1] - '1')) { return 0; }
        } else {
            GuessFeedback feedback = game_submit_guess(g, action);
            if (feedback.validation != VALID_OK) { return 0; }
            won = feedback.won;
        }
        g->steps[i].seconds = elapsed;
        previous = elapsed;
    }
    if (unfinished ? (won || count >= g->max_attempts) : (!won && count != g->max_attempts)) { return 0; }
    if (kind == PLAY_DAILY) {
        char expected[4];
        daily_secret(r->number, expected);
        if (strcmp(expected, g->secret)) { return 0; }
    }
    r->result = calculate_round_result(g, won, 0, seconds);
    return 1;
}

int replay_load(Replay out[REPLAY_LIMIT])
{
    char line[LINE_LEN];
    int count = 0;
    FILE *file;
    file = storage_read(REPLAY_FILE);
    if (!file) {
        if (errno == ENOENT) { return 0; }
    } else {
        int ok;
        while (count < REPLAY_LIMIT && read_record(file, line, 0)) {
            if (parse_round(line, &out[count], 0)) { count++; }
        }
        ok = !ferror(file);
        if (fclose(file) == 0 && ok) { return count; }
    }
    report_data_error("无法读取回放文件 %s，已保留原文件。", REPLAY_FILE);
    return -1;
}

/* Append a complete game or a pair in play order, newest first on disk. */
int replay_store(const Replay *records, int count)
{
    Replay old[REPLAY_LIMIT];
    FILE *file;
    int i, total, ok = 1;
    if (count < 1 || count > REPLAY_LIMIT) { return 0; }
    for (i = 0; i < count; i++) {
        const RoundResult *r = &records[i].result;
        if (r->abandoned || r->restart_requested || r->attempts_used < 1 ||
            r->attempts_used > MAX_ATTEMPTS || records[i].game.attempts_used != r->attempts_used ||
            (!r->won && r->attempts_used != r->max_attempts)) { return 0; }
    }
    total = replay_load(old);
    if (total < 0) { return 0; }
    file = storage_stage(REPLAY_FILE);
    if (file) {
        for (i = count - 1; ok && i >= 0; i--) { ok = write_replay(file, &records[i]); }
        for (i = 0; ok && i < total && i + count < REPLAY_LIMIT; i++) { ok = write_replay(file, &old[i]); }
        if (storage_commit(REPLAY_FILE, file, ok)) { return 1; }
    }
    report_data_error("无法写入回放文件 %s，本次回放未保存。", REPLAY_FILE);
    return 0;
}

/* Save only the unfinished round and totals from earlier route rounds.
   The same parser replays guesses to reconstruct hints, history and exclusions.
   Separate files allow a solo round, a route and today's puzzle to coexist. */
static int checkpoint_name(char path[STORAGE_NAME], const Profile *p, PlayKind kind)
{
    if (!p->slot || (kind != PLAY_SOLO && kind != PLAY_ROUTE && kind != PLAY_DAILY)) { return 0; }
    storage_name(path, p->slot, kind == PLAY_SOLO ? "save-solo.txt" :
                 kind == PLAY_ROUTE ? "save-route.txt" : "save-daily.txt");
    return 1;
}

int checkpoint_clear(const Profile *p, PlayKind kind)
{
    char path[STORAGE_NAME];
    if (!checkpoint_name(path, p, kind) || storage_remove(path)) { return 1; }
    report_data_error("无法移除存档 %s，请检查文件权限。", path);
    return 0;
}

int checkpoint_store(const Profile *p, PlayKind kind, int day, const Route *route,
                     const GameState *game, const char *input)
{
    char path[STORAGE_NAME];
    int seconds = (int)difftime(time(NULL), game->start_time);
    RoundResult partial = calculate_round_result(game, 0, 0, seconds);
    Route meta = { 0 };
    Replay record;
    FILE *file;
    if (!checkpoint_name(path, p, kind)) { return 0; }
    if (kind == PLAY_ROUTE) { meta = *route; }
    replay_capture(&record, game, &partial, p->name, kind,
                   kind == PLAY_DAILY ? day : kind == PLAY_ROUTE ? route->level : 1);
    file = storage_stage(path);
    if (file) {
        const char *version = strchr(input, '_') ? "S2" : "S1";
        int ok = fprintf(file, "%s|%d|%d|%d|%d|%d|%d|%s\n", version, meta.revives, meta.score, meta.attempts,
                         meta.hints, meta.duplicates, meta.seconds, input) >= 0 && write_replay(file, &record);
        if (storage_commit(path, file, ok)) { return 1; }
    }
    report_data_error("无法写入存档 %s，已保留原进度。", path);
    return 0;
}

static int parse_progress(char *line, Checkpoint *save)
{
    Route *r = &save->route;
    int *values[] = { &r->revives, &r->score, &r->attempts, &r->hints, &r->duplicates, &r->seconds };
    int i, gaps = !strncmp(line, "S2|", 3);
    if (!gaps && strncmp(line, "S1|", 3)) { return 0; }
    line += 3;
    for (i = 0; i < 6; i++) {
        char *end = strchr(line, '|');
        if (!end) { return 0; }
        *end = 0;
        if (!read_number(line, values[i])) { return 0; }
        line = end + 1;
    }
    if (gaps) {
        if (strlen(line) != 3) { return 0; }
        for (i = 0; i < 3; i++) {
            if (line[i] != '_' && !strchr(HEX_POOL, line[i])) { return 0; }
        }
    } else if (strlen(line) > 3 || line[strspn(line, HEX_POOL)]) { return 0; }
    strcpy(save->input, line);
    return 1;
}

static int valid_progress(Checkpoint *save, const Profile *p, PlayKind kind)
{
    const Replay *r = &save->round;
    Route *route = &save->route;
    int rounds;
    if (r->kind != kind || strcmp(p->name, r->name)) { return 0; }
    if (kind != PLAY_ROUTE) {
        return !(route->revives || route->score || route->attempts || route->hints ||
                 route->duplicates || route->seconds);
    }
    route->level = r->number;
    rounds = route->level - route->revives;
    return route->revives <= 1 && route->score <= (route->level - 1) * 155 &&
           route->attempts >= (route->level - 1) + (1 - route->revives) * r->game.max_attempts &&
           route->attempts <= rounds * r->game.max_attempts && route->hints <= rounds * r->game.max_hints &&
           route->hints + route->duplicates <= route->attempts && (rounds || !route->seconds);
}

/* 1 valid, 0 absent, -1 unreadable or damaged. Never remove a damaged file. */
int checkpoint_load(const Profile *p, PlayKind kind, Checkpoint *save)
{
    char path[STORAGE_NAME], line[LINE_LEN];
    FILE *file;
    int ok;
    memset(save, 0, sizeof(*save));
    if (!checkpoint_name(path, p, kind)) { return 0; }
    file = storage_read(path);
    if (!file) { return errno == ENOENT ? 0 : -1; }
    ok = read_record(file, line, 1) && parse_progress(line, save) &&
         read_record(file, line, 1) && parse_round(line, &save->round, 1) &&
         valid_progress(save, p, kind) && fgetc(file) == EOF && !ferror(file);
    if (fclose(file) || !ok) { return -1; }
    save->round.game.start_time = time(NULL) - save->round.result.seconds;
    return 1;
}

const char *duel_guest_name(const char *first_player)
{
    return strcmp(first_player, "玩家2") == 0 ? "访客" : "玩家2";
}

void duel_begin(DuelMatch *match, int best_of_three)
{
    memset(match, 0, sizeof(*match));
    match->target = best_of_three ? 2 : 1;
}

int duel_first(const DuelMatch *match)
{
    return match->completed % 2;
}

int duel_complete(const DuelMatch *match)
{
    return match->champion || (match->target == 1 && match->completed > 0);
}

/* Turn slots stay indexed by player. Only a complete pair can affect any file.
   The local profile gets its own guesses, and the champion badge only at match end. */
int duel_finish_pair(DuelMatch *match, Profile *profile)
{
    int i, first = duel_first(match), newly = 0;
    Replay *turns = match->turns;
    if (duel_complete(match)) { return 0; }
    for (i = 0; i < 2; i++) {
        if (turns[i].number != match->completed + 1 || turns[i].result.abandoned ||
            turns[i].result.restart_requested || !turns[i].result.attempts_used) { return 0; }
    }
    match->last_winner = duel_winner(&turns[0].result, &turns[1].result);
    match->completed++;
    if (match->last_winner && ++match->wins[match->last_winner - 1] == match->target) {
        match->champion = match->last_winner;
    }
    if (profile->slot) {
        Replay ordered[] = { turns[first], turns[1 - first] };
        leaderboard_add_pair(turns);
        replay_store(ordered, 2);
    }
    for (i = 0; i < 2; i++) {
        if (string_equal_ignore_case(profile->name, turns[i].name)) {
            newly = apply_round_to_profile(profile, &turns[i].result, match->champion == i + 1);
            profile_save(profile);
            break;
        }
    }
    return newly;
}
