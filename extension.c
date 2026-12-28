/*
 * extension.c
 * 猜数字游戏全功能扩展模块（AI 辅助完成）。
 *
 * 说明：
 * 1. base.c 是学生独立完成并保持原样的基础三项代码。
 * 2. 本文件实现扩展部分：输入校验、位置反馈、历史记录、生命条、
 *    提示道具、重复检测、排除法笔记、难度选择、闯关、双人、多维评分、
 *    段位成就、命令行兼容界面和文件排行榜。
 * 3. 全屏 TUI 通过 game.h 复用这里的游戏规则。使用 build.ps1 编译。
 */

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "game.h"
#include "storage.h"
#include "classic_bridge.h"
#include "tui_app.h"
#include "tui_sound.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define SAVE_VERSION 2

const char HEX_POOL[] = "0123456789ABCDEF";

static int g_test_checks = 0;
static int g_test_failures = 0;
static void (*data_reporter)(const char *);

void game_set_reporter(void (*reporter)(const char *))
{
    data_reporter = reporter;
}

void report_data_error(const char *format, const char *path)
{
    char message[LINE_LEN];
    snprintf(message, sizeof(message), format, path);
    if (data_reporter) { data_reporter(message); }
    else { puts(message); }
}

/* ------------------------------------------------------------------------- */
/* 通用输入、字符串和文件路径辅助函数                                         */
/* ------------------------------------------------------------------------- */

/*
 * 读取一行输入。
 * 返回值：1 正常，0 输入结束，-1 输入超长（已清空该行剩余内容）。
 */
static int read_input_line(const char *prompt, char *out, int out_size)
{
    size_t len;
    int result = 1;

    if (prompt != NULL) {
        fputs(prompt, stdout);
        fflush(stdout);
    }

    if (fgets(out, out_size, stdin) == NULL) {
        out[0] = '\0';
        return 0;
    }

    len = strlen(out);
    if (len > 0 && out[len - 1] != '\n') {
        int ch;
        int extra = 0;
        while ((ch = getchar()) != '\n' && ch != EOF) {
            extra = 1;
        }
        if (extra) {
            result = -1;
        }
    }

    while (len > 0 && (out[len - 1] == '\n' || out[len - 1] == '\r')) {
        out[len - 1] = '\0';
        len--;
    }
    return result;
}

static void discard_rest_of_line(void)
{
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF) {
        /* discard any remainder left in stdin by the base functions */
    }
}

void trim_inplace(char *text)
{
    char *start = text;
    size_t len;

    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }
    if (start != text) {
        memmove(text, start, strlen(start) + 1);
    }

    len = strlen(text);
    while (len > 0 && isspace((unsigned char)text[len - 1])) {
        text[len - 1] = '\0';
        len--;
    }
}

static void uppercase_inplace(char *text)
{
    size_t i;
    for (i = 0; text[i] != '\0'; i++) {
        text[i] = (char)toupper((unsigned char)text[i]);
    }
}

int string_equal_ignore_case(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

void copy_clean_name(const char *input, char *output, size_t cap, const char *fallback)
{
    char temp[LINE_LEN];
    size_t i;
    size_t out_len = 0;

    snprintf(temp, sizeof(temp), "%s", input == NULL ? "" : input);
    trim_inplace(temp);

    for (i = 0; temp[i] != '\0' && out_len + 1 < cap;) {
        unsigned char ch = (unsigned char)temp[i];
        size_t length = 1;
        size_t j;
        if (ch == '|' || ch < 32 || ch == 127) { i++; continue; }
        if (ch >= 0x80) {
            if (ch >= 0xc2 && ch <= 0xdf) { length = 2; }
            else if (ch >= 0xe0 && ch <= 0xef) { length = 3; }
            else if (ch >= 0xf0 && ch <= 0xf4) { length = 4; }
            else { i++; continue; }
            for (j = 1; j < length; j++) {
                if (((unsigned char)temp[i + j] & 0xc0) != 0x80) { break; }
            }
            if (j < length) { i++; continue; }
            /* Reject overlong encodings, UTF-16 surrogates and out-of-range code points. */
            unsigned char second = (unsigned char)temp[i + 1];
            if ((ch == 0xe0 && second < 0xa0) || (ch == 0xed && second >= 0xa0) ||
                (ch == 0xf0 && second < 0x90) || (ch == 0xf4 && second >= 0x90) ||
                (ch == 0xc2 && second < 0xa0) ||
                (ch == 0xe2 && ((second == 0x80 && (unsigned char)temp[i + 2] >= 0xa8 &&
                                 (unsigned char)temp[i + 2] <= 0xae) ||
                                (second == 0x81 && (unsigned char)temp[i + 2] >= 0xa6 &&
                                 (unsigned char)temp[i + 2] <= 0xa9)))) {
                i += length;
                continue;
            }
        }
        if (length >= cap - out_len) { break; }
        memcpy(output + out_len, temp + i, length);
        out_len += length;
        i += length;
    }

    output[out_len] = '\0';
    trim_inplace(output);

    if (output[0] == '\0') {
        snprintf(output, cap, "%s", fallback);
    }
}

static int ask_yes_no(const char *prompt)
{
    char line[LINE_LEN];
    for (;;) {
        int status = read_input_line(prompt, line, sizeof(line));
        if (status <= 0) {
            return 0;
        }
        trim_inplace(line);
        if (line[0] == '\0' || string_equal_ignore_case(line, "N") ||
            string_equal_ignore_case(line, "NO") || strcmp(line, "否") == 0) {
            return 0;
        }
        if (string_equal_ignore_case(line, "Y") || string_equal_ignore_case(line, "YES") ||
            strcmp(line, "是") == 0) {
            return 1;
        }
        printf("请输入 Y 或 N。\n");
    }
}

static void print_rule_line(void)
{
    printf("  +====================================================================+\n");
}

static void print_section(const char *label)
{
    printf("\n[ %s ]\n", label);
}

static void print_footer(const char *text)
{
    printf("  %s\n", text);
}

static void print_meter(const char *label, int value, int maximum)
{
    char meter[25];
    int filled;
    int i;

    if (maximum <= 0) {
        maximum = 1;
    }
    if (value < 0) {
        value = 0;
    }
    if (value > maximum) {
        value = maximum;
    }
    filled = value * 20 / maximum;
    meter[0] = '[';
    for (i = 0; i < 20; i++) {
        meter[i + 1] = i < filled ? '#' : '.';
    }
    meter[21] = ']';
    meter[22] = '\0';
    printf("  %-8s %s %d/%d\n", label, meter, value, maximum);
}

static void print_title(const char *title)
{
    printf("\n=== %s ===\n", title);
}

static int prompt_difficulty(Difficulty *difficulty_out)
{
    char line[LINE_LEN];

    for (;;) {
        int status;
        print_title("选择难度");
        print_section("DIFFICULTY SELECT");
        printf("  [01] EASY   :: 8 次机会 / 2 次提示 / 适合熟悉规则\n");
        printf("  [02] HARD   :: 5 次机会 / 无提示   / 只靠推理\n");
        printf("  [..] MENU   :: 返回主菜单\n");
        print_rule_line();
        printf("  1. 简单模式：每局 8 次有效机会，2 次提示\n");
        printf("  2. 困难模式：每局 5 次有效机会，不提供提示\n");
        status = read_input_line("请选择难度 (1/2，直接回车默认简单，输入 MENU 取消): ",
                                 line, sizeof(line));
        if (status == 0) {
            printf("输入结束，已取消。\n");
            return 0;
        }
        if (status < 0) {
            printf("输入过长，请输入 1（简单）或 2（困难）。\n");
            continue;
        }

        trim_inplace(line);
        if (line[0] == '\0' || strcmp(line, "1") == 0 ||
            string_equal_ignore_case(line, "EASY") || strcmp(line, "简单") == 0) {
            *difficulty_out = DIFFICULTY_EASY;
            printf("已选择：简单模式（8 次机会，2 次提示）。\n");
            return 1;
        }
        if (strcmp(line, "2") == 0 ||
            string_equal_ignore_case(line, "HARD") || strcmp(line, "困难") == 0) {
            *difficulty_out = DIFFICULTY_HARD;
            printf("已选择：困难模式（5 次机会，不提供提示）。\n");
            return 1;
        }
        if (string_equal_ignore_case(line, "MENU")) {
            printf("已取消难度选择，返回主菜单。\n");
            return 0;
        }
        printf("无效的难度选择，请输入 1（简单）或 2（困难），或输入 MENU 取消。\n");
    }
}

int hex_value(char ch)
{
    ch = (char)toupper((unsigned char)ch);
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    return -1;
}

static char hex_char(int value)
{
    return HEX_POOL[value & 15];
}

const char *difficulty_name(Difficulty difficulty)
{
    return difficulty == DIFFICULTY_HARD ? "困难模式" : "简单模式";
}

const char *difficulty_short_name(Difficulty difficulty)
{
    return difficulty == DIFFICULTY_HARD ? "困难" : "简单";
}

int difficulty_max_attempts(Difficulty difficulty)
{
    return difficulty == DIFFICULTY_HARD ? HARD_MODE_ATTEMPTS : MAX_ATTEMPTS;
}

int difficulty_max_hints(Difficulty difficulty)
{
    return difficulty == DIFFICULTY_HARD ? 0 : HINTS_PER_GAME;
}

void format_mode_label(char out[MODE_LEN], const char *base, Difficulty difficulty)
{
    snprintf(out, MODE_LEN, "%s·%s", base, difficulty_short_name(difficulty));
}

/* ------------------------------------------------------------------------- */
/* 密码生成、输入校验、比较与提示                                            */
/* ------------------------------------------------------------------------- */

void generate_secret(char out[4])
{
    int used[16];
    int count = 0;
    int i;

    for (i = 0; i < 16; i++) {
        used[i] = 0;
    }

    while (count < 3) {
        int index = rand() % 16;
        if (!used[index]) {
            used[index] = 1;
            out[count++] = HEX_POOL[index];
        }
    }
    out[3] = '\0';
}

void game_state_init(GameState *state, Difficulty difficulty)
{
    memset(state, 0, sizeof(*state));
    state->difficulty = difficulty;
    state->max_attempts = difficulty_max_attempts(difficulty);
    state->max_hints = difficulty_max_hints(difficulty);
    state->hints_left = state->max_hints;
    state->start_time = time(NULL);
}

ValidateResult validate_guess(const char *raw, char normalized[4])
{
    size_t len;
    int i;
    int j;

    len = strlen(raw);
    if (len != 3) {
        normalized[0] = '\0';
        return VALID_LENGTH;
    }

    for (i = 0; i < 3; i++) {
        int value = hex_value(raw[i]);
        if (value < 0) {
            normalized[0] = '\0';
            return VALID_CHAR;
        }
        normalized[i] = hex_char(value);
    }
    normalized[3] = '\0';

    for (i = 0; i < 3; i++) {
        for (j = i + 1; j < 3; j++) {
            if (normalized[i] == normalized[j]) {
                return VALID_DUPLICATE;
            }
        }
    }
    return VALID_OK;
}

/*
 * 先标记位置和字符都正确的字符，再在尚未使用的密码字符中匹配
 * 字符正确但位置错误的字符，避免同一个密码字符被重复计数。
 * 标记含义：'+' 位置正确，'o' 字符正确但位置错误，'-' 不在密码中。
 */
static void evaluate_guess(const char *secret, const char *guess,
                           char marks[4], int *exact_out, int *partial_out)
{
    int used_secret[3];
    int exact = 0;
    int partial = 0;
    int i;
    int j;

    for (i = 0; i < 3; i++) {
        used_secret[i] = 0;
        marks[i] = '-';
    }

    for (i = 0; i < 3; i++) {
        if (guess[i] == secret[i]) {
            marks[i] = '+';
            used_secret[i] = 1;
            exact++;
        }
    }

    for (i = 0; i < 3; i++) {
        if (marks[i] == '+') {
            continue;
        }
        for (j = 0; j < 3; j++) {
            if (!used_secret[j] && guess[i] == secret[j]) {
                marks[i] = 'o';
                used_secret[j] = 1;
                partial++;
                break;
            }
        }
    }

    marks[3] = '\0';
    *exact_out = exact;
    *partial_out = partial;
}

static void update_exclusions(GameState *state, const char *guess, const char *marks)
{
    int i;
    for (i = 0; i < 3; i++) {
        if (marks[i] == '-') {
            int value = hex_value(guess[i]);
            if (value >= 0) {
                state->excluded[value] = 1;
            }
        }
    }
}

static int history_contains(const GameState *state, const char *guess)
{
    int i;
    for (i = 0; i < state->history_count; i++) {
        if (strcmp(state->history[i], guess) == 0) {
            return 1;
        }
    }
    return 0;
}

static ReplayStep *spend_attempt(GameState *state)
{
    int index = state->attempts_used++;
    int elapsed = (int)difftime(time(NULL), state->start_time);
    int previous = index ? state->steps[index - 1].seconds : 0;
    ReplayStep *step = &state->steps[index];
    step->seconds = elapsed < previous ? previous : elapsed;
    return step;
}

GuessFeedback game_submit_guess(GameState *state, const char *raw)
{
    GuessFeedback feedback;
    ReplayStep *step;
    memset(&feedback, 0, sizeof(feedback));
    feedback.validation = validate_guess(raw, feedback.guess);
    if (feedback.validation != VALID_OK || state->attempts_used >= state->max_attempts) {
        return feedback;
    }

    feedback.duplicate = history_contains(state, feedback.guess);
    evaluate_guess(state->secret, feedback.guess, feedback.marks, &feedback.exact, &feedback.partial);
    step = spend_attempt(state);
    memcpy(step->guess, feedback.guess, sizeof(step->guess));
    memcpy(step->marks, feedback.marks, sizeof(step->marks));
    step->duplicate = feedback.duplicate;
    if (feedback.duplicate) {
        state->duplicate_count++;
    } else if (state->history_count < HISTORY_MAX) {
        int index = state->history_count++;
        memcpy(state->history[index], feedback.guess, sizeof(feedback.guess));
        memcpy(state->history_marks[index], feedback.marks, sizeof(feedback.marks));
        state->history_exact[index] = feedback.exact;
        state->history_partial[index] = feedback.partial;
        state->history_attempt_no[index] = state->attempts_used;
    }
    update_exclusions(state, feedback.guess, feedback.marks);
    feedback.won = feedback.exact == 3 && !feedback.duplicate;
    return feedback;
}

int game_known_positions(const GameState *state, int steps, char known[4])
{
    int i, pos, count = 0;
    memcpy(known, "___", 4);
    for (i = 0; i < steps && i < state->attempts_used; ++i) {
        const ReplayStep *s = &state->steps[i];
        for (pos = 0; pos < 3; ++pos) {
            if (s->hint_position == pos + 1) { known[pos] = state->secret[pos]; }
            else if (s->marks[pos] == '+') { known[pos] = s->guess[pos]; }
        }
    }
    for (pos = 0; pos < 3; ++pos) { count += known[pos] != '_'; }
    return count;
}

/* Replay the actual choice, including hints wasted under the old rules. */
int game_record_hint(GameState *state, int position)
{
    if (position < 0 || position >= 3 || state->hint_revealed[position] ||
        state->hints_left <= 0 || state->attempts_used >= state->max_attempts) {
        return 0;
    }
    state->hint_revealed[position] = 1;
    state->hints_left--;
    state->hints_used++;
    spend_attempt(state)->hint_position = position + 1;
    return 1;
}

int reveal_next_hint(GameState *state, int *position_out, char *character_out)
{
    char known[4];
    int pos;
    game_known_positions(state, state->attempts_used, known);
    for (pos = 0; pos < 3 && known[pos] != '_'; ++pos) { }
    if (!game_record_hint(state, pos)) { return 0; }
    if (position_out) { *position_out = pos; }
    if (character_out) { *character_out = state->secret[pos]; }
    return 1;
}

static void format_secret_pattern(const GameState *state, char out[16])
{
    char known[4];
    game_known_positions(state, state->attempts_used, known);
    snprintf(out, 16, "[%c] [%c] [%c]", known[0], known[1], known[2]);
}

static void format_life_bar(const GameState *state, char *out, size_t out_size)
{
    int max_attempts = state->max_attempts;
    int remaining;
    char bar[MAX_ATTEMPTS + 1];
    int i;

    if (max_attempts <= 0 || max_attempts > MAX_ATTEMPTS) {
        max_attempts = MAX_ATTEMPTS;
    }
    remaining = max_attempts - state->attempts_used;
    if (remaining < 0) {
        remaining = 0;
    }
    for (i = 0; i < max_attempts; i++) {
        bar[i] = (i < remaining) ? '#' : '.';
    }
    bar[max_attempts] = '\0';
    snprintf(out, out_size, "[%s] %d/%d", bar, remaining, max_attempts);
}

/* ------------------------------------------------------------------------- */
/* 评分、段位和界面展示                                                       */
/* ------------------------------------------------------------------------- */

RoundResult calculate_round_result(const GameState *state, int won,
                                          int abandoned, int seconds)
{
    RoundResult result;
    int remaining;
    int base;
    int speed;
    int chance;
    int penalties;
    int total;

    memset(&result, 0, sizeof(result));
    result.abandoned = abandoned;
    result.won = won;
    result.attempts_used = state->attempts_used;
    result.hints_used = state->hints_used;
    result.duplicates = state->duplicate_count;
    result.seconds = seconds < 0 ? 0 : seconds;
    if (state->attempts_used > 0 && result.seconds < state->steps[state->attempts_used - 1].seconds) {
        result.seconds = state->steps[state->attempts_used - 1].seconds;
    }
    result.max_attempts = state->max_attempts;
    result.difficulty = state->difficulty;

    if (!won || abandoned) {
        result.score = 0;
        return result;
    }

    base = 100 - (state->attempts_used - 1) * 10;
    if (base < 30) {
        base = 30;
    }

    speed = 20 - (result.seconds / 10);
    if (speed < 0) {
        speed = 0;
    }

    remaining = state->max_attempts - state->attempts_used;
    if (remaining < 0) {
        remaining = 0;
    }
    chance = remaining * 5;
    penalties = state->hints_used * 5 + state->duplicate_count * 3;

    total = base + speed + chance - penalties;
    if (total < 0) {
        total = 0;
    }

    result.base_score = base;
    result.speed_bonus = speed;
    result.chance_bonus = chance;
    result.penalties = penalties;
    result.score = total;
    return result;
}

const char *rank_for_score(int score)
{
    if (score >= 140) {
        return "钻石";
    }
    if (score >= 120) {
        return "铂金";
    }
    if (score >= 100) {
        return "黄金";
    }
    if (score >= 80) {
        return "白银";
    }
    return "青铜";
}

static void print_hex_table(void)
{
    int i;
    print_title("十六进制 / 十进制 / 二进制对照表");
    print_section("HEX LOOKUP MATRIX");
    printf("  [0-9] 数字节点       [A-F] 扩展节点       [BIN] 四位状态码\n");
    print_rule_line();
    printf("+-----+-----+------+\n");
    printf("| HEX | DEC | BIN  |\n");
    printf("+-----+-----+------+\n");
    for (i = 0; i < 16; i++) {
        printf("|  %c  | %3d | %d%d%d%d |\n", hex_char(i), i,
               (i >> 3) & 1, (i >> 2) & 1, (i >> 1) & 1, i & 1);
    }
    printf("+-----+-----+------+\n");
    print_footer("TABLE READY  /  输入 TABLE 可随时打开  /  输入 MENU 返回");
}

static void print_main_help(void)
{
    print_title("帮助与规则");
    print_section("COMMAND DECK");
    printf("  HELP  规则说明     TABLE  HEX 对照     STATUS  当前档案\n");
    printf("  MENU  返回主菜单   S  三局两胜   R  对局回放\n");
    print_rule_line();
    puts("  D 每日挑战   T 限时连胜   L 新手教学   C 续玩   P 切换玩家");
    puts("  每日仅首次完成计分，限时 60 秒内连胜加分。单局和三关输入 SAVE 保存并离开。");
    print_section("RULE MAP");
    printf("一、基础功能\n");
    printf("  1. 0-9 猜数：电脑生成 0-9，猜错时提示太大或太小，直到猜中。\n");
    printf("  9. 基础十六进制模式：直接运行 base.c 中独立完成的基础功能（2）-（3）。\n");
    printf("二、全功能十六进制模式\n");
    printf("  密码由 3 个不重复的十六进制字符组成。\n");
    printf("  难度选择：简单模式每局 8 次有效机会、2 次提示；\n");
    printf("            困难模式每局 5 次有效机会、不提供提示。\n");
    printf("  闯关模式和双人对战在进入时同样选择难度，同一轮闯关或对战使用同一难度。\n");
    printf("  猜测必须为 3 位，只能含 0-9、A-F（不区分大小写），且三位互不重复。\n");
    printf("  非法输入不消耗机会，也不写入历史记录。\n");
    printf("  反馈包含：位置和字符都正确的数量，以及字符正确但位置错误的数量。\n");
    printf("  历史标记：+ 位置正确，o 字符正确但位置错误，- 字符不在密码中。\n");
    printf("三、对局内指令\n");
    printf("  HINT   消耗 1 次机会，揭示从左数第一个未知位，自动跳过已经猜对的位置。\n");
    printf("         简单模式每局 2 次提示；困难模式不提供提示，输入 HINT 不消耗机会。\n");
    printf("  HELP   查看游戏内指令说明，不改变状态。\n");
    printf("  TABLE  查看十六进制对照表，不改变状态。\n");
    printf("  STATUS 查看当前状态，不改变状态。\n");
    printf("  RESTART 放弃当前进度并立即重开同一难度的一局，不计入统计。\n");
    printf("          闯关模式重开当前关且不消耗复活币；双人对战只重开当前玩家回合。\n");
    printf("  MENU   结束当前对局并返回主菜单。\n");
    printf("四、重复猜测与排除法\n");
    printf("  有效格式的重复猜测会消耗 1 次机会并扣 3 分，但不重复写入历史。\n");
    printf("  每轮后根据 '-' 标记更新已确认排除的字符。\n");
    printf("五、评分规则\n");
    printf("  基础分 = max(30, 100 - (有效次数 - 1) * 10)，失败为 0。\n");
    printf("  速度分 = max(0, 20 - 用时秒数 / 10)。\n");
    printf("  机会分 = (当前难度最大机会数 - 已用机会) * 5。\n");
    printf("  提示每次扣 5 分；重复猜测每次扣 3 分。\n");
    printf("  综合分 = max(0, 基础分 + 速度分 + 机会分 - 扣分)。\n");
    puts("  输入 4 进行单场对战，输入 S 进行三局两胜。每局交换先手，平局不计胜场。");
    puts("  两人完成后才结算本局。中途退出保留此前已完成的局，冠军按整场比赛判定。");
    puts("  输入 5 查看分模式、分难度的排行榜，输入 R 逐步查看最近 20 个完整回合。");
    printf("六、段位与成就\n");
    printf("  段位：青铜（低于 80）、白银（80 起）、黄金（100 起）、铂金（120 起）、钻石（140 起）。\n");
    printf("  成就：初次破译、极速专家、独立推理、密码大师、闯关英雄、对战冠军。\n");
}

static void print_game_help(const GameState *state)
{
    print_title("对局帮助 / COMMAND DECK");
    print_section("LIVE COMMANDS");
    printf("当前难度：%s（每局 %d 次有效机会，%s）\n",
           difficulty_name(state->difficulty), state->max_attempts,
           state->max_hints > 0 ? "可使用提示" : "不提供提示");
    printf("对局指令：HINT（%s） | HELP（帮助） | TABLE（对照表）\n",
           state->max_hints > 0 ? "提示，消耗1次机会" : "困难模式不可用");
    printf("          STATUS（状态） | RESTART（重新开始当前局） | MENU（返回主菜单）\n");
    puts("单局和三关输入 SAVE 保存并退出。每日和限时不能重开，限时输入 END 提前结算。");
    printf("反馈标记：+ 位置正确 | o 字符正确但位置错误 | - 字符不在密码中\n");
    print_footer("COMMANDS ONLINE  /  输入密码或指令继续当前对局");
}

static void print_life_and_pattern(const GameState *state)
{
    char bar[64];
    char pattern[16];
    char excluded[32];
    int excluded_count = 0;
    int i;

    format_life_bar(state, bar, sizeof(bar));
    format_secret_pattern(state, pattern);
    for (i = 0; i < 16; i++) {
        if (state->excluded[i]) {
            excluded[excluded_count++] = hex_char(i);
        }
    }
    excluded[excluded_count] = '\0';
    print_section("LIVE CORE");
    print_meter("ATTEMPTS", state->attempts_used, state->max_attempts);
    if (state->max_hints == 0) {
        printf("生命条: %s    当前难度: %s（不提供提示）\n", bar, difficulty_name(state->difficulty));
    } else {
        printf("生命条: %s    已知位置: %s    剩余提示: %d\n",
               bar, pattern, state->hints_left);
    }
    printf("  CODE MASK: [%s]    EXCLUDED: %s\n", pattern,
           excluded_count == 0 ? "NONE" : excluded);
}

static void print_excluded_chars(const GameState *state)
{
    char buffer[32];
    int count = 0;
    int i;

    for (i = 0; i < 16; i++) {
        if (state->excluded[i]) {
            buffer[count++] = hex_char(i);
        }
    }
    buffer[count] = '\0';
    printf("已排除字符: %s\n", count == 0 ? "无" : buffer);
}

static void print_history_table(const GameState *state)
{
    int i;
    if (state->history_count == 0) {
        print_section("GUESS HISTORY");
        printf("历史记录: 暂无有效猜测。\n");
        return;
    }

    print_section("GUESS HISTORY");
    printf("+------+--------+----------+----------+-------+\n");
    printf("| No.  | Guess  | Exact    | Misplaced| Marks |\n");
    printf("+------+--------+----------+----------+-------+\n");
    for (i = 0; i < state->history_count; i++) {
        printf("| %4d |  %-3s   |    %d     |    %d     | %-3s   |\n",
               state->history_attempt_no[i], state->history[i],
               state->history_exact[i], state->history_partial[i],
               state->history_marks[i]);
    }
    printf("+------+--------+----------+----------+-------+\n");
}

static void print_game_status(const GameState *state)
{
    long elapsed = (long)(time(NULL) - state->start_time);
    char bar[64];
    char pattern[16];

    if (elapsed < 0) {
        elapsed = 0;
    }
    format_life_bar(state, bar, sizeof(bar));
    format_secret_pattern(state, pattern);

    print_title("当前对局状态 / LIVE STATUS");
    print_section("SYSTEM TELEMETRY");
    printf("当前状态\n");
    printf("  当前难度: %s\n", difficulty_name(state->difficulty));
    printf("  已用机会: %d/%d    生命条: %s\n",
           state->attempts_used, state->max_attempts, bar);
    if (state->max_hints == 0) {
        printf("  提示: 当前为困难模式，不提供提示\n");
    } else {
        printf("  剩余提示: %d        已用提示: %d\n", state->hints_left, state->hints_used);
    }
    printf("  重复猜测: %d 次     已用时: %ld 秒\n", state->duplicate_count, elapsed);
    printf("  已知位置: %s\n", pattern);
    print_excluded_chars(state);
    print_history_table(state);
    print_footer("STATUS LOCKED  /  状态页不会改变对局进度");
}

static void print_round_summary(const RoundResult *result, const char *secret)
{
    print_title(result->won ? "本局结果：破译成功" : "本局结果：挑战失败");
    print_section(result->won ? "DECRYPTION COMPLETE" : "DECRYPTION FAILED");
    printf("正确密码: %s\n", secret);
    printf("难度: %s    有效机会: %d/%d    猜中/用尽前用时: %d 秒\n",
           difficulty_name(result->difficulty), result->attempts_used,
           result->max_attempts, result->seconds);
    printf("提示次数: %d        重复猜测: %d 次\n",
           result->hints_used, result->duplicates);
    print_meter("USED", result->attempts_used, result->max_attempts);

    if (result->won) {
        print_section("SCORE BREAKDOWN");
        printf("评分明细\n");
        printf("  基础分      : %d\n", result->base_score);
        printf("  速度分      : %d\n", result->speed_bonus);
        printf("  剩余机会分  : %d\n", result->chance_bonus);
        printf("  提示/重复扣分: -%d\n", result->penalties);
        printf("  最终综合分  : %d（段位：%s）\n", result->score, rank_for_score(result->score));
    } else {
        printf("最终得分: 0\n");
        printf("提示：可以输入 HELP 查看规则，下一局继续尝试。\n");
    }
    print_footer(result->won ? "ROUND COMPLETE  /  本回合已破译"
                                 : "ROUND CLOSED  /  可以重新挑战当前难度");
}
/* ------------------------------------------------------------------------- */
/* 个人统计、段位与成就                                                       */
/* ------------------------------------------------------------------------- */

static void profile_init(Profile *profile)
{
    memset(profile, 0, sizeof(*profile));
    profile->slot = 1;
    snprintf(profile->name, sizeof(profile->name), "Player");
}

int parse_nonnegative_int(const char *text, int *value_out)
{
    char *end = NULL;
    long value;
    errno = 0;
    value = strtol(text, &end, 10);
    if (errno != 0 || end == text) {
        return 0;
    }
    while (*end != '\0' && isspace((unsigned char)*end)) {
        end++;
    }
    if (*end != '\0' || value < 0 || value > 1000000000L) {
        return 0;
    }
    *value_out = (int)value;
    return 1;
}

int profile_read(Profile *profile, int slot)
{
    char line[LINE_LEN];
    FILE *file;

    char path[STORAGE_NAME];
    profile_init(profile);
    profile->slot = slot;
    if (slot == 0) { strcpy(profile->name, "访客"); return 1; }
    storage_name(path, slot, PROFILE_FILE);
    file = storage_read(path);
    if (file == NULL) {
        return 0;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        char *equals;
        int value;
        trim_inplace(line);
        if (line[0] == '\0' || line[0] == '#') {
            continue;
        }
        equals = strchr(line, '=');
        if (equals == NULL) {
            continue;
        }
        *equals = '\0';
        trim_inplace(line);
        trim_inplace(equals + 1);

        if (strcmp(line, "name") == 0) {
            copy_clean_name(equals + 1, profile->name, sizeof(profile->name), "Player");
        } else if (strcmp(line, "games") == 0 && parse_nonnegative_int(equals + 1, &value)) {
            profile->games = value;
        } else if (strcmp(line, "wins") == 0 && parse_nonnegative_int(equals + 1, &value)) {
            profile->wins = value;
        } else if (strcmp(line, "total_score") == 0 && parse_nonnegative_int(equals + 1, &value)) {
            profile->total_score = value;
        } else if (strcmp(line, "best_score") == 0 && parse_nonnegative_int(equals + 1, &value)) {
            profile->best_score = value;
        } else if (strcmp(line, "achievements") == 0 && parse_nonnegative_int(equals + 1, &value)) {
            profile->achievements = value;
        } else if (parse_nonnegative_int(equals + 1, &value)) {
            if (!strcmp(line, "daily_date") && daily_valid(value)) { profile->daily_date = value; }
            if (!strcmp(line, "daily_streak") && value <= 3660000) { profile->daily_streak = value; }
            if (!strcmp(line, "daily_score") && value <= 155) { profile->daily_score = value; }
            if (!strcmp(line, "daily_won") && value <= 1) { profile->daily_won = value; }
            if (!strcmp(line, "sprint_best")) { profile->sprint_best = value; }
            if (!strcmp(line, "best_chain")) { profile->best_chain = value; }
        }
    }
    fclose(file);

    if (profile->wins > profile->games) {
        profile->wins = profile->games;
    }
    profile->achievements &= (1 << ACH_COUNT) - 1;
    return 1;
}

int profile_name_available(int slot, const char *name)
{
    Profile other;
    int i;
    for (i = 1; i <= PLAYER_SLOTS; i++) {
        if (i != slot && profile_read(&other, i) && string_equal_ignore_case(name, other.name)) {
            return 0;
        }
    }
    return 1;
}

int profile_save(const Profile *profile)
{
    char path[STORAGE_NAME];
    FILE *file;
    if (!profile->slot) { return 1; }
    storage_name(path, profile->slot, PROFILE_FILE);
    file = storage_stage(path);
    if (file) {
        int ok = fprintf(file, "version=%d\nname=%s\ngames=%d\nwins=%d\n"
                        "total_score=%d\nbest_score=%d\nachievements=%d\n"
                        "daily_date=%d\ndaily_streak=%d\ndaily_score=%d\ndaily_won=%d\n"
                        "sprint_best=%d\nbest_chain=%d\n",
                        SAVE_VERSION, profile->name, profile->games, profile->wins,
                        profile->total_score, profile->best_score, profile->achievements,
                        profile->daily_date, profile->daily_streak, profile->daily_score,
                        profile->daily_won, profile->sprint_best, profile->best_chain) >= 0;
        if (storage_commit(path, file, ok)) { return 1; }
    }
    report_data_error("无法写入个人统计文件 %s，已保留原档案。", path);
    return 0;
}

static void print_profile_screen(const Profile *profile)
{
    int losses = profile->games - profile->wins;
    int win_rate = profile->games > 0 ? ((int)((long long)profile->wins * 100 / profile->games)) : 0;
    int average = profile->games > 0 ? (profile->total_score / profile->games) : 0;
    int i;

    print_title("个人统计与成就");
    print_section("PLAYER PROFILE");
    printf("玩家名称: %s\n", profile->name);
    printf("总局数  : %d\n", profile->games);
    printf("胜局    : %d    负局: %d    胜率: %d%%\n", profile->wins, losses, win_rate);
    printf("累计得分: %d    平均分: %d    最高分: %d\n",
           profile->total_score, average, profile->best_score);
    if (profile->games > 0) {
        printf("当前段位: %s\n", rank_for_score(profile->best_score));
        print_meter("WIN RATE", profile->wins, profile->games);
    } else {
        printf("当前段位: 暂无（完成一局后评定）\n");
        print_meter("WIN RATE", 0, 1);
    }

    printf("每日挑战连续完成 %d 天    限时最高 %d 分    最长连胜 %d 局\n",
           daily_streak(profile, daily_today()), profile->sprint_best, profile->best_chain);
    if (profile->daily_date == daily_today()) { printf("今日首次成绩 %d 分\n", profile->daily_score); }
    print_section("ACHIEVEMENT GRID");
    printf("\n成就列表:\n");
    for (i = 0; i < ACH_COUNT; i++) {
        int unlocked = (profile->achievements & (1 << i)) != 0;
        const char *name = "未知";
        switch (i) {
            case 0: name = "初次破译：首次猜中三位十六进制密码"; break;
            case 1: name = "极速专家：3 次有效机会内猜中"; break;
            case 2: name = "独立推理：不使用提示完成破译"; break;
            case 3: name = "密码大师：综合分达到 130 分"; break;
            case 4: name = "闯关英雄：连续完成 3 关闯关模式"; break;
            case 5: name = "对战冠军：在双人对战中获得胜利"; break;
            default: break;
        }
        printf("  [%s] %s\n", unlocked ? "已解锁" : "未解锁", name);
    }
    print_footer(profile->slot ? "P  切换本地玩家" : "访客模式 · 离开后不保留任何数据");
}

int grant_achievement(Profile *profile, int bit)
{
    int newly = bit & ~profile->achievements;
    profile->achievements |= bit;
    return newly;
}

static void print_new_achievements(int newly)
{
    int i;
    if (newly == 0) {
        return;
    }
    print_section("ACHIEVEMENT UNLOCKED");
    printf("\n新成就解锁:\n");
    for (i = 0; i < ACH_COUNT; i++) {
        if (newly & (1 << i)) {
            switch (i) {
                case 0: printf("  - 初次破译\n"); break;
                case 1: printf("  - 极速专家\n"); break;
                case 2: printf("  - 独立推理\n"); break;
                case 3: printf("  - 密码大师\n"); break;
                case 4: printf("  - 闯关英雄\n"); break;
                case 5: printf("  - 对战冠军\n"); break;
                default: break;
            }
        }
    }
}

int apply_round_to_profile(Profile *profile, const RoundResult *result, int duel_win)
{
    int earned = 0;
    int newly;

    if (profile->games < 1000000000) { profile->games++; }
    if (result->won) {
        if (profile->wins < profile->games) { profile->wins++; }
        profile->total_score = profile->total_score > 1000000000 - result->score ?
                               1000000000 : profile->total_score + result->score;
        if (result->score > profile->best_score) {
            profile->best_score = result->score;
        }
        earned |= ACH_FIRST_WIN;
        if (result->attempts_used <= 3) {
            earned |= ACH_SPEED;
        }
        if (result->hints_used == 0) {
            earned |= ACH_NO_HINT;
        }
        if (result->score >= 130) {
            earned |= ACH_MASTER;
        }
    }
    if (duel_win) {
        earned |= ACH_DUEL;
    }
    newly = earned & ~profile->achievements;
    profile->achievements |= earned;
    return newly;
}

static int ensure_profile_name(Profile *profile, int *profile_loaded)
{
    char line[LINE_LEN];
    int status;

    if (*profile_loaded && profile->name[0] != '\0') {
        return 1;
    }

    print_title("玩家档案初始化");
    print_section("OPERATOR ID");
    status = read_input_line("首次使用全功能模式，请输入玩家名称（直接回车使用 Player，输入 MENU 取消）:",
                             line, sizeof(line));
    if (status <= 0) {
        return 0;
    }
    trim_inplace(line);
    if (string_equal_ignore_case(line, "MENU")) {
        printf("已取消进入游戏。\n");
        return 0;
    }
    copy_clean_name(line, profile->name, sizeof(profile->name), "Player");
    if (!profile_name_available(profile->slot, profile->name)) {
        puts("已有同名玩家，请按 P 切换或使用其他昵称。");
        profile_init(profile);
        return 0;
    }
    *profile_loaded = 1;
    profile_save(profile);
    printf("欢迎你，%s。\n", profile->name);
    return 1;
}

/* ------------------------------------------------------------------------- */
/* 文件排行榜                                                                 */
/* ------------------------------------------------------------------------- */

static void leaderboard_show(void)
{
    Leaderboard board;
    int g, i, shown = 0;
    print_title("分类排行榜 TOP 5");
    if (!leaderboard_load(&board)) { return; }
    puts("每组独立排名，依次比较得分、较少的机会和较短的用时。");
    for (g = 0; g < BOARD_COUNT; g++) {
        const ScoreBoard *group = &board.groups[g];
        if (!group->count) { continue; }
        shown++;
        print_section(board_title(g));
        printf("| Rank | Player               | Mode         | Score | Used |  Time  |\n");
        for (i = 0; i < group->count; i++) {
            const ScoreEntry *e = &group->entries[i];
            printf("| %4d | %-20s | %-12s | %5d | %4d | %4ds |\n",
                   i + 1, e->name, e->mode, e->score, e->attempts, e->seconds);
        }
    }
    if (!shown) { puts("暂无成绩记录。成功破译一局或完成三关后即可上榜。"); }
    print_footer("R  查看最近的对局回放");
}

static void replay_show(void)
{
    Replay archive[REPLAY_LIMIT];
    int total = replay_load(archive);
    char line[LINE_LEN], label[64], action[64];
    if (total < 0) { return; }
    if (!total) { puts("暂无回放。完成一局扩展玩法后再来看看。"); return; }
    for (;;) {
        int i, choice, step = 0;
        const Replay *r;
        print_title("对局回放 · 最近 20 个回合");
        for (i = 0; i < total; i++) {
            r = &archive[i];
            replay_label(r, label, sizeof(label));
            printf("%2d. %s  %s  %s  %s  %d 分\n", i + 1, r->stamp, r->name, label,
                   r->result.won ? "成功" : "失败", r->result.score);
        }
        if (read_input_line("输入回放编号，0 返回大厅 > ", line, sizeof(line)) <= 0) { return; }
        trim_inplace(line);
        if (!strcmp(line, "0") || string_equal_ignore_case(line, "MENU")) { return; }
        if (!parse_nonnegative_int(line, &choice) || choice < 1 || choice > total) {
            puts("无效的回放编号。");
            continue;
        }
        r = &archive[choice - 1];
        for (;;) {
            replay_step_text(r, step, action, sizeof(action));
            printf("第 %d/%d 步  %d 秒  %s\n", step + 1, r->game.attempts_used,
                   r->game.steps[step].seconds, action);
            if (step + 1 == r->game.attempts_used) {
                printf("回放结束  答案 %s  得分 %d  用时 %d 秒\n",
                       r->game.secret, r->result.score, r->result.seconds);
            }
            if (read_input_line("回车继续  P 上一步  B 列表  0 大厅 > ", line, sizeof(line)) <= 0) { return; }
            trim_inplace(line);
            if (!strcmp(line, "0") || string_equal_ignore_case(line, "MENU")) { return; }
            if (string_equal_ignore_case(line, "B")) { break; }
            if (string_equal_ignore_case(line, "P")) { if (step) { step--; } }
            else if (!line[0] && ++step == r->game.attempts_used) { break; }
        }
    }
}

/* ------------------------------------------------------------------------- */
/* 单局全功能对局                                                             */
/* ------------------------------------------------------------------------- */

typedef struct {
    Profile *owner;
    Route *route;
    const Checkpoint *resume;
    Sprint *sprint;
} PlainRun;

static RoundResult play_expert_round(const char *player_name, const char *title,
                                     Difficulty difficulty, PlayKind kind, int number, Replay *turn, PlainRun run)
{
    GameState state;
    RoundResult result;
    char line[LINE_LEN];
    char token[LINE_LEN];
    int solved = 0;
    int abandoned = 0;
    int restart_requested = 0;
    int status;
    int seconds;
    time_t end_time;

    int practice = kind == PLAY_DAILY && number <= run.owner->daily_date;
    if (run.resume) {
        state = run.resume->round.game;
        state.start_time = time(NULL) - run.resume->round.result.seconds;
        printf("已恢复存档，接续用时 %d 秒。\n", run.resume->round.result.seconds);
        print_game_status(&state);
    } else {
        game_state_init(&state, difficulty);
        if (kind == PLAY_DAILY) { daily_secret(number, state.secret); }
        else { generate_secret(state.secret); }
    }

    print_title(title);
    print_section("ROUND LOADOUT");
    printf("玩家: %s\n", player_name);
    printf("难度: %s    目标：猜出 3 位且互不重复的十六进制密码，共 %d 次有效机会。\n",
           difficulty_name(difficulty), state.max_attempts);
    if (difficulty == DIFFICULTY_HARD) {
        printf("规则：困难模式不提供提示，HINT 不可用且不消耗机会。\n");
    } else {
        printf("规则：简单模式每局可使用 %d 次提示，每次提示消耗 1 次机会。\n",
               state.max_hints);
    }
    puts("指令：HINT / HELP / TABLE / STATUS / MENU");
    if (kind == PLAY_SOLO || kind == PLAY_ROUTE) {
        puts(run.owner->slot ? "RESTART 重开 · SAVE 保存并返回大厅（覆盖本玩法旧存档）" : "RESTART 重开 · 访客不存档");
    } else if (kind == PLAY_DUEL || kind == PLAY_SERIES) { puts("RESTART 重开本回合"); }
    else if (run.sprint) { puts("END 提前结算 · 计时期间无法存档或重开"); }
    print_life_and_pattern(&state);

    for (;;) {
        if (state.attempts_used >= state.max_attempts) {
            break;
        }

        if (kind == PLAY_DAILY && !practice && run.owner->slot && state.attempts_used) {
            checkpoint_store(run.owner, kind, number, NULL, &state, "");
        }
        if (state.hints_left && state.attempts_used == state.max_attempts - 1) {
            char known[4];
            if (game_known_positions(&state, state.attempts_used, known) < 3) {
                puts("最后一次机会，使用提示会结束本局。");
            }
        }
        printf("\n[第 %d 次有效机会] 输入三位密码或指令: ", state.attempts_used + 1);
        if (run.sprint) {
            putchar('\n');
            fflush(stdout);
            status = sprint_input(run.sprint, line);
        } else { status = read_input_line(NULL, line, sizeof(line)); }
        if (status == 0) {
            if (run.sprint) { puts("\n本轮停止输入。"); }
            else { printf("\n输入结束，本局中止。\n"); }
            abandoned = 1;
            break;
        }
        if (status < 0) {
            printf("输入过长。请输入 3 位密码，或输入 HELP 查看指令。\n");
            continue;
        }

        trim_inplace(line);
        if (line[0] == '\0') {
            printf("输入不能为空，本次不消耗机会。\n");
            continue;
        }

        snprintf(token, sizeof(token), "%s", line);
        uppercase_inplace(token);

        if (strcmp(token, "HELP") == 0) {
            print_game_help(&state);
            continue;
        }
        if (strcmp(token, "TABLE") == 0) {
            print_hex_table();
            continue;
        }
        if (strcmp(token, "STATUS") == 0) {
            print_game_status(&state);
            continue;
        }
        if (!strcmp(token, "SAVE")) {
            if (kind != PLAY_SOLO && kind != PLAY_ROUTE) { puts("本玩法不支持手动存档。"); continue; }
            if (!run.owner->slot) { puts("访客不存档。"); continue; }
            if (!checkpoint_store(run.owner, kind, 0, run.route, &state, "")) { continue; }
            puts("进度已保存，回大厅输入 C 继续。");
            abandoned = 1;
            break;
        }
        if (run.sprint && !strcmp(token, "END")) { abandoned = 1; break; }
        if (strcmp(token, "MENU") == 0) {
            printf("已结束当前对局并返回主菜单。\n");
            abandoned = 1;
            break;
        }
        if (strcmp(token, "RESTART") == 0) {
            if (kind == PLAY_DAILY || run.sprint) { puts("挑战中不能重开，机会不变。"); continue; }
            printf("已放弃当前进度，重新开始本局（本次尝试不计入统计）。\n");
            restart_requested = 1;
            abandoned = 1;
            break;
        }
        if (strcmp(token, "HINT") == 0) {
            int position = -1;
            char character = '?';
            if (reveal_next_hint(&state, &position, &character)) {
                printf("提示：第 %d 位密码是 '%c'。\n", position + 1, character);
                printf("本次提示消耗 1 次机会，剩余提示 %d 次。\n", state.hints_left);
                print_excluded_chars(&state);
                print_life_and_pattern(&state);
                if (state.attempts_used >= state.max_attempts) {
                    printf("提示已消耗最后一次机会，本局结束。\n");
                }
            } else if (state.max_hints == 0) {
                printf("困难模式不提供提示，本次操作不消耗机会。\n");
            } else if (state.hints_left) {
                puts("三位均已知，请提交完整密码。本次操作不消耗机会。");
            } else {
                printf("提示次数已用完，本次操作不消耗机会。\n");
            }
            continue;
        }

        {
            GuessFeedback feedback = game_submit_guess(&state, line);
            if (feedback.validation != VALID_OK) {
                if (feedback.validation == VALID_LENGTH) {
                    printf("格式错误：密码必须恰好为 3 个字符。\n");
                } else if (feedback.validation == VALID_CHAR) {
                    printf("格式错误：只允许 0-9、A-F（不区分大小写）。\n");
                } else {
                    printf("格式错误：三个字符不能重复。\n");
                }
                printf("非法输入不消耗机会，也不写入历史记录。\n");
                continue;
            }
            if (feedback.duplicate) {
                printf("重复猜测警告：%s 已在历史中出现。\n", feedback.guess);
                printf("本次消耗 1 次机会并扣 3 分，不重复写入历史记录。\n");
            }

            print_section("FEEDBACK PACKET");
            printf("反馈：位置正确 %d 个，字符正确但位置错误 %d 个。\n", feedback.exact, feedback.partial);
            printf("位置标记：%s（+ 位置正确 / o 位置错误 / - 不在密码中）\n", feedback.marks);
            print_history_table(&state);
            print_excluded_chars(&state);

            if (feedback.won) {
                solved = 1;
                printf("\n三个位置全部匹配，密码破译成功！\n");
                break;
            }

            print_life_and_pattern(&state);
            if (state.attempts_used >= state.max_attempts) {
                break;
            }
        }
    }

    end_time = time(NULL);
    seconds = (int)(end_time - state.start_time);
    if (seconds < 0) {
        seconds = 0;
    }
    result = calculate_round_result(&state, solved, abandoned, seconds);
    result.restart_requested = restart_requested;

    if (!abandoned && !restart_requested) {
        Replay saved;
        replay_capture(turn ? turn : &saved, &state, &result, player_name, kind, number);
        if (!turn) {
            print_round_summary(&result, state.secret);
            if (run.owner->slot && !practice) { replay_store(&saved, 1); }
        }
    }
    return result;
}

static void update_local_profile(Profile *profile, int *profile_loaded,
                                 const RoundResult *result, int duel_win)
{
    int newly;
    *profile_loaded = 1;
    newly = apply_round_to_profile(profile, result, duel_win);
    profile_save(profile);
    print_new_achievements(newly);
}

/* ------------------------------------------------------------------------- */
/* 闯关模式                                                                   */
/* ------------------------------------------------------------------------- */

static void play_solo(Profile *profile, int *loaded, const Checkpoint *save)
{
    Difficulty difficulty;
    if (save) { difficulty = save->round.game.difficulty; }
    else if (!prompt_difficulty(&difficulty) || !ensure_profile_name(profile, loaded)) { return; }
    for (;;) {
        RoundResult result = play_expert_round(profile->name, "三位十六进制密码 - 全功能模式",
                                   difficulty, PLAY_SOLO, 1, NULL, (PlainRun){ profile, NULL, save, NULL });
        save = NULL;
        if (result.restart_requested) { continue; }
        if (!result.abandoned) {
            update_local_profile(profile, loaded, &result, 0);
            if (profile->slot) { leaderboard_add_round(profile->name, &result, difficulty_name(difficulty)); }
        }
        break;
    }
}

static void play_challenge_mode(Profile *profile, int *profile_loaded, const Checkpoint *save)
{
    Difficulty difficulty;
    Route route = { .level = 1, .revives = 1 };
    int ranked, newly;
    char mode_label[MODE_LEN];

    if (save) {
        difficulty = save->round.game.difficulty;
        route = save->route;
    } else if (!prompt_difficulty(&difficulty) || !ensure_profile_name(profile, profile_loaded)) { return; }

    print_title("闯关模式：连续 3 关");
    print_section("CHALLENGE ROUTE");
    printf("  [1] DECODE   [2] DECODE   [3] DECODE   [REVIVE] x1\n");
    printf("规则：当前难度 %s，每关最多 %d 次有效机会，%s。\n",
           difficulty_name(difficulty), difficulty_max_attempts(difficulty),
           difficulty == DIFFICULTY_HARD ? "不提供提示" : "每关 2 次提示");
    printf("三关累计得分，全程拥有 1 枚复活币。\n");
    if (save) { printf("存档进度 第 %d 关，累计 %d 分，剩余复活币 %d 枚。\n", route.level, route.score, route.revives); }
    printf("失败时可使用复活币重新挑战当前关；放弃或复活币用完后闯关结束。\n");
    printf("复活重试会保留此前已用机会与时间记录，但只有成功关卡计入累计得分。\n");
    print_meter("LEVEL", 0, 3);

    while (route.level <= 3) {
        char title[96];
        RoundResult result;
        int newly;

        snprintf(title, sizeof(title), "闯关模式 - 第 %d/3 关", route.level);
        print_section(route.level == 1 ? "NODE 01 / START" :
                          route.level == 2 ? "NODE 02 / CONTINUE" :
                                       "NODE 03 / FINAL");
        print_meter("LEVEL", route.level - 1, 3);
        result = play_expert_round(profile->name, title, difficulty, PLAY_ROUTE, route.level, NULL,
                                   (PlainRun){ profile, &route, save, NULL });
        save = NULL;
        if (result.restart_requested) {
            printf("第 %d 关重新开始，本次尝试不计入统计，复活币仍为 %d 枚。\n",
                   route.level, route.revives);
            continue;
        }
        if (result.abandoned) {
            printf("已退出闯关模式，本次闯关不写入排行榜。\n");
            return;
        }

        route_add(&route, &result);

        newly = apply_round_to_profile(profile, &result, 0);
        profile_save(profile);
        print_new_achievements(newly);

        if (result.won) {
            printf("\n第 %d 关通过！本关 %d 分，闯关累计 %d 分。\n",
                   route.level, result.score, route.score);
            route.level++;
            continue;
        }

        printf("\n第 %d 关失败，当前累计得分：%d 分。\n", route.level, route.score);
        if (route.revives > 0 &&
            ask_yes_no("是否使用唯一的复活币重新挑战本关？(Y/N): ")) {
            route.revives--;
            printf("复活币已使用，重新挑战第 %d 关。\n", route.level);
            continue;
        }

        printf("\n闯关结束：未完成 3 关，累计得分 %d 分。\n", route.score);
        return;
    }

    newly = grant_achievement(profile, ACH_CHALLENGE);
    profile_save(profile);
    print_new_achievements(newly);

    {
        ScoreEntry entry;
        memset(&entry, 0, sizeof(entry));
        copy_clean_name(profile->name, entry.name, sizeof(entry.name), "玩家");
        entry.score = route.score;
        entry.attempts = route.attempts;
        entry.seconds = route.seconds;
        entry.hints = route.hints;
        entry.duplicates = route.duplicates;
        format_mode_label(mode_label, "闯关三关", difficulty);
        snprintf(entry.mode, sizeof(entry.mode), "%s", mode_label);
        ranked = profile->slot && leaderboard_add(&entry);
    }

    print_title("闯关成功：三关全部完成");
    printf("玩家: %s\n", profile->name);
    printf("难度: %s\n", difficulty_name(difficulty));
    printf("累计得分: %d    总有效机会: %d    总用时: %d 秒\n",
           route.score, route.attempts, route.seconds);
    printf("总提示次数: %d    总重复猜测: %d 次    剩余复活币: %d\n",
           route.hints, route.duplicates, route.revives);
    if (ranked) { puts("成绩已写入排行榜。"); }
}

/* ------------------------------------------------------------------------- */
/* 双人对战                                                                   */
/* ------------------------------------------------------------------------- */

static void clear_console_for_player_handoff(void)
{
#ifdef _WIN32
    HANDLE console;
    CONSOLE_SCREEN_BUFFER_INFO info;
    COORD home;
    DWORD console_mode;
    DWORD cell_count;
    DWORD written;

    console = GetStdHandle(STD_OUTPUT_HANDLE);
    if (console == NULL || console == INVALID_HANDLE_VALUE ||
        !GetConsoleMode(console, &console_mode) ||
        !GetConsoleScreenBufferInfo(console, &info)) {
        return;
    }

    fflush(stdout);
    home.X = 0;
    home.Y = 0;
    cell_count = (DWORD)info.dwSize.X * (DWORD)info.dwSize.Y;
    FillConsoleOutputCharacterA(console, ' ', cell_count, home, &written);
    FillConsoleOutputAttribute(console, info.wAttributes, cell_count, home, &written);
    SetConsoleCursorPosition(console, home);
#endif
}

static int prompt_player_name(const char *prompt, const char *fallback, char out[NAME_LEN])
{
    char line[LINE_LEN];
    int status = read_input_line(prompt, line, sizeof(line));
    if (status <= 0) {
        return 0;
    }
    trim_inplace(line);
    if (string_equal_ignore_case(line, "MENU")) {
        printf("已取消双人对战，返回主菜单。\n");
        return 0;
    }
    copy_clean_name(line, out, NAME_LEN, fallback);
    return 1;
}

static int wait_for_continue(const char *message)
{
    char line[LINE_LEN];
    int status = read_input_line(message, line, sizeof(line));
    if (status <= 0) {
        return 0;
    }
    trim_inplace(line);
    if (string_equal_ignore_case(line, "MENU")) {
        return 0;
    }
    return 1;
}

int duel_winner(const RoundResult *result1, const RoundResult *result2)
{
    if (!result1->won && !result2->won) {
        return 0;
    }
    if (result1->won != result2->won) {
        return result1->won ? 1 : 2;
    }
    if (result1->score != result2->score) {
        return result1->score > result2->score ? 1 : 2;
    }
    if (result1->attempts_used != result2->attempts_used) {
        return result1->attempts_used < result2->attempts_used ? 1 : 2;
    }
    if (result1->seconds != result2->seconds) {
        return result1->seconds < result2->seconds ? 1 : 2;
    }
    return 0;
}

static void play_duel_mode(Profile *profile, int *profile_loaded, int series)
{
    Difficulty difficulty;
    DuelMatch match;
    char names[2][NAME_LEN], title[96];
    int i;

    if (!prompt_difficulty(&difficulty) || !ensure_profile_name(profile, profile_loaded)) { return; }
    duel_begin(&match, series);
    print_title(series ? "双人对战 · 三局两胜" : "双人对战 · 单场");
    printf("本场难度：%s（每位玩家每局 %d 次有效机会，%s）。\n",
           difficulty_name(difficulty), difficulty_max_attempts(difficulty),
           difficulty == DIFFICULTY_HARD ? "不提供提示" : "2 次提示");
    puts("先比较破译结果，再比较得分、已用机会数和用时。两人完成后才记录本局。");
    if (series) { puts("每局交换先手，平局不计胜场，先赢两局获得冠军。"); }
    printf("玩家 1 回车默认使用当前档案 %s，同名时累计个人成绩。\n", profile->name);
    if (!prompt_player_name("请输入玩家 1 名称（输入 MENU 取消）: ",
                            profile->name, names[0])) { return; }
    const char *guest = duel_guest_name(names[0]);
    printf("玩家 2 回车默认使用 %s。\n", guest);
    for (;;) {
        if (!prompt_player_name("请输入玩家 2 名称（不能与玩家1同名）: ",
                                guest, names[1])) { return; }
        if (!string_equal_ignore_case(names[0], names[1])) { break; }
        puts("两位玩家名称不能相同，请重新输入玩家 2 名称。");
    }

    while (!duel_complete(&match)) {
        int first = duel_first(&match);
        if (series) {
            printf("第 %d 局 · 玩家 %d 先手 · 比分 %d : %d\n",
                   match.completed + 1, first + 1, match.wins[0], match.wins[1]);
        }
        for (i = 0; i < 2; i++) {
            int player = i ? 1 - first : first;
            RoundResult result;
            if (i) {
                clear_console_for_player_handoff();
                print_title("双人对战 · 交接操作权");
                printf("玩家 %d 回合已完成。请交给玩家 %d，双方完成后揭晓答案。\n", first + 1, player + 1);
                if (!wait_for_continue("按回车开始，输入 MENU 取消 > ")) {
                    puts("已取消双人对战，本局未保存。");
                    return;
                }
                clear_console_for_player_handoff();
            }
            snprintf(title, sizeof(title), "双人对战 - 玩家 %d 回合", player + 1);
            do {
                result = play_expert_round(names[player], title, difficulty, series ? PLAY_SERIES : PLAY_DUEL,
                                           match.completed + 1, &match.turns[player], (PlainRun){ .owner = profile });
            } while (result.restart_requested);
            if (result.abandoned) {
                printf("玩家 %d 中止对局，本局未保存。\n", player + 1);
                return;
            }
        }

        int newly = duel_finish_pair(&match, profile);
        print_title("双人对战结果");
        for (i = 0; i < 2; i++) {
            printf("玩家 %d 回合结算  %s\n", i + 1, names[i]);
            print_round_summary(&match.turns[i].result, match.turns[i].game.secret);
        }
        if (match.last_winner) {
            printf("%s胜者：%s\n", series ? "本局" : "本场双人对战", names[match.last_winner - 1]);
        } else if (series) { puts("本局平局，不计胜场。"); }
        else if (!match.turns[0].result.won) { puts("双方均未能破译，本场平局。"); }
        else { puts("本场双人对战平局。"); }
        print_new_achievements(newly);
        if (series) {
            printf("系列赛比分  %s %d : %d %s\n", names[0], match.wins[0], match.wins[1], names[1]);
            if (match.champion) { printf("系列赛冠军：%s\n", names[match.champion - 1]); }
            else if (!wait_for_continue("回车交换先手继续，输入 MENU 结束系列赛 > ")) {
                puts("系列赛已结束，保留已完成的对局。");
                return;
            }
        }
    }
}

/* ------------------------------------------------------------------------- */
/* 内置自检                                                                   */
/* ------------------------------------------------------------------------- */

static void check_condition(int condition, const char *description)
{
    g_test_checks++;
    if (!condition) {
        g_test_failures++;
        printf("[FAIL] %s\n", description);
    }
}

static int run_selftest(void)
{
    char normalized[4];
    char marks[4];
    char bar[64];
    char pattern[16];
    int exact = 0;
    int partial = 0;
    int i;

    printf("Running extension selftest...\n");

    {
        Profile player = { .daily_date = 20231231, .daily_streak = 4 };
        RoundResult win = { .won = 1, .score = 155, .max_attempts = 8, .attempts_used = 1 };
        RoundResult loss = { .attempts_used = 8, .max_attempts = 8 };
        Sprint sprint = { .deadline = 61000 };
        int achievements;
        char one[4], two[4];
        check_condition(daily_valid(20000229) && !daily_valid(19000229) &&
                        !daily_valid(20261301) && !daily_valid(20260431), "calendar rejects invalid dates");
        daily_secret(20260228, one);
        daily_secret(20260228, two);
        check_condition(!strcmp(one, two) && validate_guess(one, normalized) == VALID_OK,
                        "daily seed gives a stable, valid secret");
        check_condition(daily_finish(&player, 20240101, &win, &achievements) && player.daily_streak == 5,
                        "daily streak crosses a year boundary");
        check_condition(!daily_finish(&player, 20240101, &loss, &achievements) &&
                        !daily_finish(&player, 20231231, &loss, &achievements) && player.games == 1 &&
                        player.daily_score == 155, "practice and clock rollback preserve the first result");
        check_condition(daily_finish(&player, 20240229, &loss, &achievements) && player.daily_streak == 1 &&
                        daily_finish(&player, 20240301, &win, &achievements) && player.daily_streak == 2,
                        "skipped days reset attendance and leap day loss counts");
        check_condition(sprint_remaining(&sprint, 1000) == 60 && sprint_remaining(&sprint, 60999) == 1 &&
                        !sprint_remaining(&sprint, 61000), "sprint ends at exact deadline");
        for (i = 0; i < 7; ++i) { sprint_round(&sprint, &win); }
        check_condition(sprint.bonus == 200 && sprint.score == 1285 && sprint.longest == 7,
                        "sprint bonus caps at fifty");
        sprint_round(&sprint, &loss);
        check_condition(!sprint_round(&sprint, &win) && sprint.chain == 1 && sprint.longest == 7,
                        "loss resets active chain only");
        check_condition(lesson_accepts(0, "3bf") && !lesson_accepts(0, "HINT") &&
                        lesson_accepts(1, "hint") && lesson_accepts(2, "A3F") && !lesson_accepts(3, "A3F"),
                        "lesson accepts the guided steps in order");
    }

    check_condition(validate_guess("1f2", normalized) == VALID_OK &&
                    strcmp(normalized, "1F2") == 0,
                    "valid lowercase hex is normalized to uppercase");
    check_condition(validate_guess("12", normalized) == VALID_LENGTH,
                    "two-character guess is rejected");
    check_condition(validate_guess("1G2", normalized) == VALID_CHAR,
                    "non-hex character is rejected");
    check_condition(validate_guess("AAB", normalized) == VALID_DUPLICATE,
                    "duplicate hex character is rejected");

    evaluate_guess("1F2", "125", marks, &exact, &partial);
    check_condition(exact == 1 && partial == 1 && strcmp(marks, "+o-") == 0,
                    "feedback example 1F2 vs 125 gives 1 exact and 1 misplaced");
    evaluate_guess("A3F", "A3F", marks, &exact, &partial);
    check_condition(exact == 3 && partial == 0 && strcmp(marks, "+++") == 0,
                    "exact match produces three exact markers");
    evaluate_guess("A3F", "012", marks, &exact, &partial);
    check_condition(exact == 0 && partial == 0 && strcmp(marks, "---") == 0,
                    "unrelated guess produces no matches");

    {
        GameState state;
        game_state_init(&state, DIFFICULTY_EASY);
        snprintf(state.secret, sizeof(state.secret), "1F2");
        evaluate_guess(state.secret, "125", marks, &exact, &partial);
        update_exclusions(&state, "125", marks);
        check_condition(state.excluded[5] == 1 && state.excluded[1] == 0 &&
                        state.excluded[2] == 0,
                        "exclusion update marks only characters with '-' marker");
        snprintf(state.history[0], sizeof(state.history[0]), "125");
        state.history_count = 1;
        check_condition(history_contains(&state, "125") == 1 &&
                        history_contains(&state, "126") == 0,
                        "duplicate guess lookup works");
    }

    {
        int distinct_ok = 1;
        for (i = 0; i < 2000; i++) {
            char secret[4];
            generate_secret(secret);
            if (strlen(secret) != 3 || secret[0] == secret[1] ||
                secret[0] == secret[2] || secret[1] == secret[2]) {
                distinct_ok = 0;
                break;
            }
            if (hex_value(secret[0]) < 0 || hex_value(secret[1]) < 0 ||
                hex_value(secret[2]) < 0) {
                distinct_ok = 0;
                break;
            }
        }
        check_condition(distinct_ok, "generated secret is always 3 distinct hex characters");
    }

    {
        GameState state;
        int position = -1;
        char character = '?';
        game_state_init(&state, DIFFICULTY_EASY);
        snprintf(state.secret, sizeof(state.secret), "1F2");
        check_condition(reveal_next_hint(&state, &position, &character) == 1 &&
                        position == 0 && character == '1' && state.attempts_used == 1 &&
                        state.hints_left == 1,
                        "first hint reveals position 0 and consumes one attempt");
        check_condition(reveal_next_hint(&state, &position, &character) == 1 &&
                        position == 1 && character == 'F' && state.attempts_used == 2 &&
                        state.hints_left == 0,
                        "second hint reveals position 1 and consumes one attempt");
        check_condition(reveal_next_hint(&state, &position, &character) == 0 &&
                        state.attempts_used == 2 && state.hints_left == 0,
                        "hint beyond limit does not consume an attempt");
        format_secret_pattern(&state, pattern);
        check_condition(strcmp(pattern, "[1] [F] [_]") == 0,
                        "hinted positions appear in the known pattern");
        game_state_init(&state, DIFFICULTY_EASY);
        strcpy(state.secret, "1F2");
        game_submit_guess(&state, "125");
        check_condition(reveal_next_hint(&state, &position, &character) && position == 1 && character == 'F',
                        "skip the exact hit, a misplaced character does not lock a slot");
        game_submit_guess(&state, "AB2");
        check_condition(!reveal_next_hint(&state, NULL, NULL) && state.hints_left == 1 &&
                        state.attempts_used == 3 && state.hints_used == 1,
                        "all positions known, no charge and no automatic win");
        game_known_positions(&state, 1, pattern);
        check_condition(!strcmp(pattern, "1__"), "a replay cannot disclose future clues");
    }

    {
        GameState state;
        game_state_init(&state, DIFFICULTY_EASY);
        state.attempts_used = 2;
        format_life_bar(&state, bar, sizeof(bar));
        check_condition(strcmp(bar, "[######..] 6/8") == 0,
                        "life bar shows remaining attempts");
    }

    {
        GameState state;
        char hard_bar[64];
        char secret_pattern[16];
        int position = -1;
        char character = '?';
        RoundResult result;

        check_condition(difficulty_max_attempts(DIFFICULTY_EASY) == 8 &&
                        difficulty_max_hints(DIFFICULTY_EASY) == 2,
                        "easy difficulty provides 8 attempts and 2 hints");
        check_condition(difficulty_max_attempts(DIFFICULTY_HARD) == 5 &&
                        difficulty_max_hints(DIFFICULTY_HARD) == 0,
                        "hard difficulty provides 5 attempts and no hints");

        game_state_init(&state, DIFFICULTY_HARD);
        snprintf(state.secret, sizeof(state.secret), "1F2");
        check_condition(reveal_next_hint(&state, &position, &character) == 0 &&
                        state.attempts_used == 0 && state.hints_used == 0 &&
                        state.hints_left == 0,
                        "hard difficulty rejects hint without consuming an attempt");
        format_secret_pattern(&state, secret_pattern);
        check_condition(strcmp(secret_pattern, "[_] [_] [_]") == 0,
                        "hard difficulty keeps every secret position hidden");

        state.attempts_used = 1;
        format_life_bar(&state, hard_bar, sizeof(hard_bar));
        check_condition(strcmp(hard_bar, "[####.] 4/5") == 0,
                        "hard life bar shows remaining attempts out of five");

        game_state_init(&state, DIFFICULTY_HARD);
        state.attempts_used = 1;
        result = calculate_round_result(&state, 1, 0, 0);
        check_condition(result.score == 140 && result.max_attempts == 5 &&
                        result.difficulty == DIFFICULTY_HARD &&
                        result.chance_bonus == 20,
                        "hard quick solve uses five-attempt chance bonus");

        game_state_init(&state, DIFFICULTY_HARD);
        state.attempts_used = 5;
        result = calculate_round_result(&state, 1, 0, 100);
        check_condition(result.base_score == 60 && result.speed_bonus == 10 &&
                        result.chance_bonus == 0 && result.score == 70,
                        "hard fifth-attempt solve scores correctly");
    }

    {
        GameState state;
        RoundResult result;
        game_state_init(&state, DIFFICULTY_EASY);
        state.attempts_used = 1;
        result = calculate_round_result(&state, 1, 0, 0);
        check_condition(result.score == 155 && result.base_score == 100 &&
                        result.speed_bonus == 20 && result.chance_bonus == 35 &&
                        result.penalties == 0,
                        "perfect quick solve score breakdown is correct");

        game_state_init(&state, DIFFICULTY_EASY);
        state.attempts_used = 8;
        state.hints_used = 2;
        state.duplicate_count = 1;
        result = calculate_round_result(&state, 1, 0, 100);
        check_condition(result.base_score == 30 && result.speed_bonus == 10 &&
                        result.chance_bonus == 0 && result.penalties == 13 &&
                        result.score == 27,
                        "penalties and minimum base score are applied");

        result = calculate_round_result(&state, 0, 0, 100);
        check_condition(result.score == 0, "failed round scores zero");
    }

    check_condition(strcmp(rank_for_score(140), "钻石") == 0, "diamond rank at 140");
    check_condition(strcmp(rank_for_score(120), "铂金") == 0, "platinum rank at 120");
    check_condition(strcmp(rank_for_score(100), "黄金") == 0, "gold rank at 100");
    check_condition(strcmp(rank_for_score(80), "白银") == 0, "silver rank at 80");
    check_condition(strcmp(rank_for_score(79), "青铜") == 0, "bronze rank below 80");

    {
        ScoreEntry entries[3];
        memset(entries, 0, sizeof(entries));
        snprintf(entries[0].name, sizeof(entries[0].name), "Alpha");
        entries[0].score = 100;
        entries[0].attempts = 3;
        snprintf(entries[1].name, sizeof(entries[1].name), "Beta");
        entries[1].score = 100;
        entries[1].attempts = 2;
        snprintf(entries[2].name, sizeof(entries[2].name), "Gamma");
        entries[2].score = 120;
        entries[2].attempts = 8;
        Leaderboard board = { 0 };
        int i;
        for (i = 0; i < 3; i++) { leaderboard_insert(&board, &entries[i]); }
        check_condition(strcmp(board.groups[BOARD_LEGACY].entries[0].name, "Gamma") == 0 &&
                        strcmp(board.groups[BOARD_LEGACY].entries[1].name, "Beta") == 0,
                        "leaderboard sorts by score then fewer attempts");
    }

    {
        char line[] = "123|2|45|1|0|标准模式|测试玩家";
        ScoreEntry entry;
        check_condition(parse_leaderboard_line(line, &entry) == 1 &&
                        entry.score == 123 && entry.attempts == 2 &&
                        entry.seconds == 45 && entry.hints == 1 &&
                        entry.duplicates == 0 &&
                        strcmp(entry.mode, "标准模式") == 0 &&
                        strcmp(entry.name, "测试玩家") == 0,
                        "leaderboard line parsing preserves fields");
    }

    {
        Leaderboard board = { 0 };
        ScoreEntry entry = { 0 };
        ScoreBoard *easy = &board.groups[SOLO_EASY];
        strcpy(entry.mode, difficulty_name(DIFFICULTY_EASY));
        entry.attempts = 2;
        for (i = 1; i <= LEADERBOARD_MAX + 1; i++) {
            entry.score = i;
            leaderboard_insert(&board, &entry);
        }
        check_condition(easy->count == LEADERBOARD_MAX && easy->entries[0].score == LEADERBOARD_MAX + 1 &&
                        easy->entries[LEADERBOARD_MAX - 1].score == 2, "full group drops its lowest score");
        entry.score = 1;
        check_condition(!leaderboard_insert(&board, &entry), "low score cannot displace a full group");
        strcpy(entry.mode, difficulty_name(DIFFICULTY_HARD));
        check_condition(leaderboard_insert(&board, &entry) && board.groups[SOLO_HARD].count == 1 &&
                        easy->count == LEADERBOARD_MAX, "difficulty groups use independent limits");
        format_mode_label(entry.mode, "闯关三关", DIFFICULTY_HARD);
        check_condition(board_for_mode(entry.mode) == ROUTE_HARD, "challenge labels map to the correct group");
        format_mode_label(entry.mode, "双人对战", DIFFICULTY_EASY);
        check_condition(board_for_mode(entry.mode) == DUEL_EASY && board_for_mode("旧模式") == BOARD_LEGACY,
                        "duel and unrecognized legacy labels stay separate");
    }

    {
        GameState state;
        RoundResult result;
        Replay replay;
        char description[64];
        game_state_init(&state, DIFFICULTY_EASY);
        strcpy(state.secret, "1F2");
        game_submit_guess(&state, "xx");
        reveal_next_hint(&state, NULL, NULL);
        game_submit_guess(&state, "1a2");
        game_submit_guess(&state, "1A2");
        game_submit_guess(&state, state.secret);
        check_condition(state.attempts_used == 4 && state.history_count == 2 &&
                        state.steps[0].hint_position == 1 && state.steps[1].hint_position == 0,
                        "replay includes every spent attempt and ignores invalid input");
        check_condition(!strcmp(state.steps[1].guess, "1A2") && !strcmp(state.steps[2].marks, "+-+") &&
                        state.steps[2].duplicate, "repeated guesses retain their normalized feedback");
        state.steps[3].seconds = 25;
        result = calculate_round_result(&state, 1, 0, 5);
        check_condition(result.seconds == 25 && result.score == 100,
                        "moving the system clock backward never shortens a recorded round");
        replay_capture(&replay, &state, &result, " 回|放 ", PLAY_ROUTE, 2);
        game_state_init(&state, DIFFICULTY_HARD);
        replay_step_text(&replay, 0, description, sizeof(description));
        check_condition(!state.steps[0].hint_position && !strcmp(replay.name, "回放") &&
                        strstr(description, "第 1 位是 1") && replay.game.attempts_used == 4,
                        "a new round resets the live steps without changing the replay snapshot");
    }

    {
        DuelMatch match;
        duel_begin(&match, 1);
        check_condition(match.target == 2 && duel_first(&match) == 0 && !duel_complete(&match),
                        "a new series starts with player one and requires two victories");
        match.completed = 1;
        match.wins[0] = 1;
        check_condition(duel_first(&match) == 1 && !duel_complete(&match),
                        "player two starts the next game and a single win does not end the series");
        duel_begin(&match, 0);
        match.completed = 1;
        check_condition(match.target == 1 && !match.wins[0] && duel_complete(&match),
                        "a single match can finish in a draw");
    }

    {
        RoundResult player1;
        RoundResult player2;
        memset(&player1, 0, sizeof(player1));
        memset(&player2, 0, sizeof(player2));
        player1.seconds = 1;
        player2.seconds = 20;
        check_condition(duel_winner(&player1, &player2) == 0,
                        "two players who both fail draw regardless of elapsed time");
        player1.won = 1;
        check_condition(duel_winner(&player1, &player2) == 1,
                        "a successful player defeats an unsuccessful player");
        player2.won = 1;
        player1.score = 100;
        player2.score = 90;
        check_condition(duel_winner(&player1, &player2) == 1,
                        "duel winner prefers the higher score");
        player2.score = 100;
        player1.attempts_used = 2;
        player2.attempts_used = 1;
        check_condition(duel_winner(&player1, &player2) == 2,
                        "duel score tie prefers fewer attempts");
        player1.attempts_used = 1;
        player1.seconds = 2;
        player2.seconds = 3;
        check_condition(duel_winner(&player1, &player2) == 1,
                        "duel score and attempt tie prefers less time");
        player2.seconds = 2;
        check_condition(duel_winner(&player1, &player2) == 0,
                        "duel is a draw when all comparison fields tie");
    }

    {
        Profile profile;
        RoundResult result;
        int newly;
        memset(&result, 0, sizeof(result));
        result.won = 1;
        result.attempts_used = 2;
        result.hints_used = 0;
        result.score = 150;
        profile_init(&profile);
        newly = apply_round_to_profile(&profile, &result, 0);
        check_condition(profile.games == 1 && profile.wins == 1 &&
                        profile.best_score == 150 &&
                        (newly & ACH_FIRST_WIN) != 0 &&
                        (newly & ACH_SPEED) != 0 &&
                        (newly & ACH_NO_HINT) != 0 &&
                        (newly & ACH_MASTER) != 0,
                        "profile statistics and achievements update on win");
        newly = apply_round_to_profile(&profile, &result, 0);
        check_condition(newly == 0 && profile.games == 2 && profile.wins == 2,
                        "already unlocked achievements are not reported again");
    }

#ifdef _WIN32
    check_condition(sound_selftest(), "embedded audio, loop playback and mute");
#endif
    printf("Selftest summary: %d checks, %d failed.\n", g_test_checks, g_test_failures);
    return g_test_failures == 0 ? 0 : 1;
}

/* ------------------------------------------------------------------------- */
/* 主菜单与程序入口                                                           */
/* ------------------------------------------------------------------------- */

static void plain_players(Profile *p, int *loaded)
{
    Profile next;
    int i, slot, exists;
    char line[LINE_LEN], fallback[NAME_LEN];
    print_title("切换玩家");
    for (i = 1; i <= PLAYER_SLOTS; i++) {
        if (profile_read(&next, i)) { printf("%d. %s  最高 %d 分\n", i, next.name, next.best_score); }
        else { printf("%d. 新建档案\n", i); }
    }
    if (read_input_line("选择 1–4，G 访客，MENU 返回 > ", line, sizeof(line)) <= 0) { return; }
    trim_inplace(line);
    if (string_equal_ignore_case(line, "G")) { slot = 0; }
    else if (!parse_nonnegative_int(line, &slot) || slot < 1 || slot > PLAYER_SLOTS) { return; }
    if (*loaded && p->slot == slot) { return; }
    exists = profile_read(&next, slot);
    if (!exists) {
        snprintf(fallback, sizeof(fallback), slot == 1 ? "Player" : "Player%d", slot);
        if (read_input_line("请输入新玩家名称，MENU 取消 > ", line, sizeof(line)) <= 0) { return; }
        trim_inplace(line);
        if (string_equal_ignore_case(line, "MENU")) { return; }
        copy_clean_name(line, next.name, sizeof(next.name), fallback);
        if (!profile_name_available(slot, next.name)) { puts("已有同名玩家。"); return; }
        if (!profile_save(&next)) { return; }
    }
    *p = next;
    *loaded = 1;
    printf("已切换到 %s%s\n", p->name, slot ? "" : " · 访客不写入任何文件");
}

static void plain_resume(Profile *p, int *loaded)
{
    Checkpoint saves[2];
    int i, ok[2], choice;
    char line[LINE_LEN];
    if (!p->slot) { puts("访客没有续玩存档。"); return; }
    print_title("存档续玩");
    for (i = 0; i < 2; i++) {
        ok[i] = checkpoint_load(p, i ? PLAY_ROUTE : PLAY_SOLO, &saves[i]);
        printf("%d. %s  ", 2 + i, i ? "三关试炼" : "密码破译");
        if (ok[i] == 1) {
            Replay *r = &saves[i].round;
            printf("%s  %s  已用 %d/%d  用时 %d 秒\n", r->stamp, difficulty_short_name(r->game.difficulty),
                   r->game.attempts_used, r->game.max_attempts, r->result.seconds);
        } else { puts(ok[i] ? "存档损坏或无法读取" : "暂无存档"); }
    }
    if (ok[0] != 1 && ok[1] != 1) { return; }
    if (read_input_line("输入 2 或 3 取出存档继续，MENU 返回 > ", line, sizeof(line)) <= 0) { return; }
    trim_inplace(line);
    if (!parse_nonnegative_int(line, &choice) || choice < 2 || choice > 3 || ok[choice - 2] != 1) { return; }
    if (!checkpoint_clear(p, choice == 2 ? PLAY_SOLO : PLAY_ROUTE)) { return; }
    if (choice == 2) { play_solo(p, loaded, &saves[0]); }
    else { play_challenge_mode(p, loaded, &saves[1]); }
}

static void plain_lesson(void)
{
    GameState game;
    char line[LINE_LEN];
    game_state_init(&game, DIFFICULTY_EASY);
    strcpy(game.secret, "A3F");
    print_title("新手教学 · 不计成绩");
    while (game.attempts_used < 3) {
        int step = game.attempts_used;
        printf("第 %d/3 步  %s\n", step + 1, lesson_instruction(step));
        if (step == 1) { puts("输入 HINT 揭示首位，消耗一次机会并扣 5 分。"); }
        if (read_input_line("输入示例或 MENU 退出 > ", line, sizeof(line)) == 0) { return; }
        trim_inplace(line);
        if (string_equal_ignore_case(line, "MENU")) { return; }
        if (!lesson_accepts(step, line)) { puts("按示例再试一次，不消耗机会。"); continue; }
        if (step == 1) {
            char shown;
            reveal_next_hint(&game, NULL, &shown);
            printf("提示揭示首位 %c，剩余 %d 次机会。\n", shown, game.max_attempts - game.attempts_used);
        } else {
            GuessFeedback feedback = game_submit_guess(&game, line);
            printf("%s  %s\n", feedback.guess, feedback.marks);
        }
    }
    puts(lesson_instruction(3));
    puts("正式对局中，输入 2 可开始密码破译。");
}

static void plain_daily(Profile *p, int *loaded)
{
    int day = daily_today(), newly, found, practice;
    Checkpoint save;
    RoundResult result;
    PlainRun run = { .owner = p };
    if (!daily_valid(day)) { puts("无法读取本机日期。"); return; }
    if (!ensure_profile_name(p, loaded)) { return; }
    practice = day <= p->daily_date;
    printf("每日挑战 %04d-%02d-%02d  连续完成 %d 天\n",
           day / 10000, day / 100 % 100, day % 100, daily_streak(p, day));
    if (day == p->daily_date) { printf("今日首次成绩 %d 分\n", p->daily_score); }
    if (practice) { puts("练习局不改写成绩、统计或回放。"); }
    else {
        puts("当天首次完成计分，退出后可输入 D 继续。");
        found = checkpoint_load(p, PLAY_DAILY, &save);
        if (found < 0) { puts("每日进度损坏或无法读取，请检查存档。"); return; }
        if (found && save.round.number == day) { run.resume = &save; }
    }
    result = play_expert_round(p->name, "每日挑战", DIFFICULTY_EASY, PLAY_DAILY, day, NULL, run);
    if (daily_finish(p, day, &result, &newly)) {
        if (profile_save(p)) { checkpoint_clear(p, PLAY_DAILY); }
        print_new_achievements(newly);
        printf("今日首次成绩 %d 分  连续完成 %d 天\n", p->daily_score, p->daily_streak);
    }
}

static void plain_sprint(Profile *p, int *loaded)
{
    Sprint sprint = { 0 };
    if (!ensure_profile_name(p, loaded)) { return; }
    puts("限时连胜 · 60 秒内连续破译。第二连胜起每局多加 10 分，最多加 50 分，失败清零连胜。");
    if (!wait_for_continue("回车开始倒计时，MENU 返回 > ")) { return; }
    sprint.deadline = sprint_clock() + SPRINT_SECONDS * 1000u;
    while (sprint_remaining(&sprint, sprint_clock())) {
        int bonus;
        RoundResult result = play_expert_round(p->name, "限时连胜", DIFFICULTY_EASY, PLAY_SPRINT,
                                 sprint.rounds + 1, NULL, (PlainRun){ .owner = p, .sprint = &sprint });
        if (result.abandoned) { break; }
        bonus = sprint_round(&sprint, &result);
        update_local_profile(p, loaded, &result, 0);
        printf("连胜 %d 局  奖励 +%d  累计 %d 分\n", sprint.chain, bonus, sprint.score);
    }
    if (!sprint_remaining(&sprint, sprint_clock())) { puts("时间到！"); }
    print_title("限时结算");
    printf("破译 %d/%d 局  最长连胜 %d 局  奖励 %d 分  总分 %d\n",
           sprint.wins, sprint.rounds, sprint.longest, sprint.bonus, sprint.score);
    if (sprint_finish(p, &sprint)) { puts("已进入限时榜。"); }
}

static void print_main_menu(const Profile *profile)
{
    printf("\n  HEX GUESS - C 语言猜数字游戏（全功能版）\n");
    printf("  OPERATOR: %s    BEST SCORE: %d\n", profile->name, profile->best_score);
    print_rule_line();
    printf("  1. 0-9 猜数字（基础版，调用 base.c）\n");
    printf("  [02] HEX DECRYPT --------------------------------------------\n");
    printf("  2. 三位十六进制密码破译（全功能模式，可选难度）\n");
    printf("  3. 闯关模式（连续三关 + 1 枚复活币，可选难度）\n");
    printf("  4. 双人对战（单场）    S. 三局两胜（平局加赛）\n");
    printf("  [03] ARCHIVE / TOOLS ----------------------------------------\n");
    printf("  5. 分类排行榜 TOP 5    R. 对局回放\n");
    printf("  6. 查看十六进制对照表\n");
    printf("  7. 帮助与完整规则\n");
    printf("  8. 个人统计与成就\n");
    printf("  9. 基础十六进制模式（独立完成的基础版）\n");
    puts("  D. 每日挑战   T. 限时连胜   L. 新手教学   C. 续玩   P. 切换玩家");
    printf("  0. 退出游戏\n");
    print_rule_line();
    printf("  COMMANDS: HELP / TABLE / STATUS / MENU\n");
}

static int parse_menu_choice(const char *text, int *choice_out)
{
    char *end = NULL;
    long value;
    errno = 0;
    value = strtol(text, &end, 10);
    if (errno != 0 || end == text) {
        return 0;
    }
    while (*end != '\0' && isspace((unsigned char)*end)) {
        end++;
    }
    if (*end != '\0' || value < 0 || value > 9) {
        return 0;
    }
    *choice_out = (int)value;
    return 1;
}

#ifdef _WIN32
static UINT original_console_cp, original_console_output_cp;

static void restore_code_pages(void)
{
    if (original_console_cp) { SetConsoleCP(original_console_cp); }
    if (original_console_output_cp) { SetConsoleOutputCP(original_console_output_cp); }
}

static void plain_console_utf8(void)
{
    original_console_cp = GetConsoleCP();
    original_console_output_cp = GetConsoleOutputCP();
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
    atexit(restore_code_pages);
}
#endif

int main(int argc, char *argv[])
{
    unsigned int seed = (unsigned int)time(NULL);
    int selftest = 0;
    int i;
    char line[LINE_LEN];
    Profile profile;
    int profile_loaded;
    int plain = 0;
    unsigned tui_options = 0;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--selftest") == 0) {
            selftest = 1;
        } else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            seed = (unsigned int)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--plain") == 0) {
            plain = 1;
        } else if (strcmp(argv[i], "--mute") == 0) {
            tui_options |= TUI_MUTE;
        } else if (strcmp(argv[i], "--reduce-motion") == 0) {
            tui_options |= TUI_REDUCE_MOTION;
        } else if (strcmp(argv[i], "--no-intro") == 0) {
            tui_options |= TUI_NO_INTRO;
        } else {
            printf("用法: %s [--seed 数字] [--selftest] [--plain] [--mute] [--reduce-motion] [--no-intro]\n", argv[0]);
            return 2;
        }
    }

    srand(seed);
    if (selftest) {
#ifdef _WIN32
        plain_console_utf8();
#endif
        return run_selftest();
    }

    profile_loaded = profile_read(&profile, 1);
    if (!plain && tui_run(&profile, &profile_loaded, tui_options)) { return 0; }
#ifdef _WIN32
    plain_console_utf8();
#endif

    plain_prepare_input();
    for (;;) {
        char upper[LINE_LEN];
        int status;
        int choice = -1;

        print_main_menu(&profile);
        status = read_input_line("请选择功能 (0-9 / S R D T L C P): ", line, sizeof(line));
        if (status == 0) {
            printf("\n输入结束，退出游戏。\n");
            break;
        }
        if (status < 0) {
            printf("输入过长，请输入 0-9 的菜单编号。\n");
            continue;
        }
        trim_inplace(line);
        if (line[0] == '\0') {
            continue;
        }

        snprintf(upper, sizeof(upper), "%s", line);
        uppercase_inplace(upper);

        if (strcmp(upper, "MENU") == 0) {
            continue;
        }
        if (strcmp(upper, "HELP") == 0) {
            print_main_help();
            continue;
        }
        if (strcmp(upper, "TABLE") == 0) {
            print_hex_table();
            continue;
        }
        if (strcmp(upper, "STATUS") == 0) {
            print_profile_screen(&profile);
            continue;
        }
        if (!strcmp(upper, "L") || !strcmp(upper, "LEARN")) { plain_lesson(); continue; }
        if (!strcmp(upper, "D") || !strcmp(upper, "DAILY")) { plain_daily(&profile, &profile_loaded); continue; }
        if (!strcmp(upper, "T") || !strcmp(upper, "TIME")) { plain_sprint(&profile, &profile_loaded); continue; }
        if (!strcmp(upper, "C") || !strcmp(upper, "CONTINUE")) { plain_resume(&profile, &profile_loaded); continue; }
        if (!strcmp(upper, "P") || !strcmp(upper, "PLAYER")) { plain_players(&profile, &profile_loaded); continue; }
        if (!strcmp(upper, "R") || !strcmp(upper, "REPLAY")) {
            replay_show();
            continue;
        }
        if (!strcmp(upper, "S") || !strcmp(upper, "SERIES")) {
            play_duel_mode(&profile, &profile_loaded, 1);
            continue;
        }
        if (!parse_menu_choice(line, &choice)) {
            printf("无效菜单项，请输入 0-9 的编号或 S / R / D / T / L / C / P / HELP / TABLE / STATUS / MENU。\n");
            continue;
        }

        if (choice == 0) {
            printf("感谢游玩，再见！\n");
            return 0;
        }

        if (choice == 1) {
            print_title("0-9 猜数字（基础版）");
            print_section("CLASSIC DECODE / 0-9");
            printf("本模式直接调用 base.c 中独立完成的 guessSingleNumber 函数。\n");
            if (!classic_run(0, NULL, NULL)) { break; }
            discard_rest_of_line();
            print_footer("CLASSIC ROUND CLOSED  /  按任意菜单编号继续");
        } else if (choice == 2) {
            play_solo(&profile, &profile_loaded, NULL);
        } else if (choice == 3) {
            play_challenge_mode(&profile, &profile_loaded, NULL);
        } else if (choice == 4) {
            play_duel_mode(&profile, &profile_loaded, 0);
        } else if (choice == 5) {
            leaderboard_show();
        } else if (choice == 6) {
            print_hex_table();
        } else if (choice == 7) {
            print_main_help();
        } else if (choice == 8) {
            print_profile_screen(&profile);
        } else if (choice == 9) {
            print_title("三位十六进制密码（基础版）");
            print_section("HEX DECODE / BASE MODULE");
            printf("本模式直接调用 base.c 中独立完成的 guessHexNumber 函数。\n");
            if (!classic_run(1, NULL, NULL)) { break; }
            discard_rest_of_line();
            print_footer("HEX ROUND CLOSED  /  按任意菜单编号继续");
        } else {
            printf("无效菜单项，请重新输入。\n");
        }
    }

    /* Each completed round saves immediately. EOF after browsing is read-only. */
    return 0;
}
