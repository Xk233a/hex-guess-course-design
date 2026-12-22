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
#include "classic_bridge.h"
#include "tui_app.h"
#include "tui_sound.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define SAVE_VERSION 1

const char HEX_POOL[] = "0123456789ABCDEF";

static int g_test_checks = 0;
static int g_test_failures = 0;
static void (*data_reporter)(const char *);

void game_set_reporter(void (*reporter)(const char *))
{
    data_reporter = reporter;
}

static void report_data_error(const char *format, const char *path)
{
    char message[PATH_LEN + 128];
    snprintf(message, sizeof(message), format, path);
    if (data_reporter) { data_reporter(message); }
    else { puts(message); }
}

/* ------------------------------------------------------------------------- */
/* 通用输入、字符串和文件路径辅助函数                                         */
/* ------------------------------------------------------------------------- */

void build_data_path(char *out, size_t out_size, const char *filename)
{
    const char *dir = getenv("HEXGUESS_DATA_DIR");
    size_t dir_len;

    if (dir == NULL || *dir == '\0') {
        snprintf(out, out_size, "%s", filename);
        return;
    }

    dir_len = strlen(dir);
    if (dir[dir_len - 1] == '/' || dir[dir_len - 1] == '\\') {
        snprintf(out, out_size, "%s%s", dir, filename);
    } else {
        snprintf(out, out_size, "%s/%s", dir, filename);
    }
}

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

static void trim_inplace(char *text)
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
        }
        if (length >= cap - out_len) { break; }
        memcpy(output + out_len, temp + i, length);
        out_len += length;
        i += length;
    }

    output[out_len] = '\0';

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

static ValidateResult validate_guess(const char *raw, char normalized[4])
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

GuessFeedback game_submit_guess(GameState *state, const char *raw)
{
    GuessFeedback feedback;
    memset(&feedback, 0, sizeof(feedback));
    feedback.validation = validate_guess(raw, feedback.guess);
    if (feedback.validation != VALID_OK || state->attempts_used >= state->max_attempts) {
        return feedback;
    }

    feedback.duplicate = history_contains(state, feedback.guess);
    evaluate_guess(state->secret, feedback.guess, feedback.marks, &feedback.exact, &feedback.partial);
    state->attempts_used++;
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

int reveal_next_hint(GameState *state, int *position_out, char *character_out)
{
    int i;
    if (state->hints_left <= 0 || state->attempts_used >= state->max_attempts) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        if (!state->hint_revealed[i]) {
            state->hint_revealed[i] = 1;
            state->hints_left--;
            state->hints_used++;
            state->attempts_used++;
            if (position_out != NULL) {
                *position_out = i;
            }
            if (character_out != NULL) {
                *character_out = state->secret[i];
            }
            return 1;
        }
    }
    state->hints_left = 0;
    return 0;
}

static void format_secret_pattern(const GameState *state, char out[16])
{
    char a = state->hint_revealed[0] ? state->secret[0] : '_';
    char b = state->hint_revealed[1] ? state->secret[1] : '_';
    char c = state->hint_revealed[2] ? state->secret[2] : '_';
    snprintf(out, 16, "[%c] [%c] [%c]", a, b, c);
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
    printf("  MENU  返回主菜单   方向键/鼠标  主菜单导航\n");
    print_rule_line();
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
    printf("  HINT   消耗 1 次机会，揭示一个尚未揭示的密码位。\n");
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
    printf("RESTART 放弃当前进度并立即重开同一难度的一局，不计入统计，也不消耗复活币。\n");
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
        printf("生命条: %s    提示位置: %s    剩余提示: %d\n",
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
    printf("  提示位置: %s\n", pattern);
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
    print_footer(result->won ? "ROUND COMPLETE  /  成绩可以写入档案与排行榜"
                                 : "ROUND CLOSED  /  可以重新挑战当前难度");
}
/* ------------------------------------------------------------------------- */
/* 个人统计、段位与成就                                                       */
/* ------------------------------------------------------------------------- */

static void profile_init(Profile *profile)
{
    memset(profile, 0, sizeof(*profile));
    snprintf(profile->name, sizeof(profile->name), "Player");
}

static int parse_nonnegative_int(const char *text, int *value_out)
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

static int profile_load(Profile *profile)
{
    char path[PATH_LEN];
    char line[LINE_LEN];
    FILE *file;

    profile_init(profile);
    build_data_path(path, sizeof(path), "profile.txt");
    file = fopen(path, "r");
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
        }
    }
    fclose(file);

    if (profile->wins > profile->games) {
        profile->wins = profile->games;
    }
    profile->achievements &= (1 << ACH_COUNT) - 1;
    return 1;
}

int profile_save(const Profile *profile)
{
    char path[PATH_LEN];
    FILE *file;
    int failed;

    build_data_path(path, sizeof(path), "profile.txt");
    file = fopen(path, "w");
    if (file == NULL) {
        report_data_error("警告: 无法写入个人统计文件 %s。", path);
        return 0;
    }

    fprintf(file, "version=%d\n", SAVE_VERSION);
    fprintf(file, "name=%s\n", profile->name);
    fprintf(file, "games=%d\n", profile->games);
    fprintf(file, "wins=%d\n", profile->wins);
    fprintf(file, "total_score=%d\n", profile->total_score);
    fprintf(file, "best_score=%d\n", profile->best_score);
    fprintf(file, "achievements=%d\n", profile->achievements);
    failed = ferror(file);
    if (fclose(file) != 0) {
        failed = 1;
    }
    if (failed) {
        report_data_error("警告: 写入个人统计文件 %s 时发生错误。", path);
        return 0;
    }
    return 1;
}

static void print_profile_screen(const Profile *profile)
{
    int losses = profile->games - profile->wins;
    int win_rate = profile->games > 0 ? (profile->wins * 100 / profile->games) : 0;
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
    print_footer("PROFILE SYNCED  /  统计文件会在退出时保存");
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

    profile->games++;
    if (result->won) {
        profile->wins++;
        profile->total_score += result->score;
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
    *profile_loaded = 1;
    profile_save(profile);
    printf("欢迎你，%s。\n", profile->name);
    return 1;
}

/* ------------------------------------------------------------------------- */
/* 文件排行榜                                                                 */
/* ------------------------------------------------------------------------- */

static int compare_score_entries(const void *left, const void *right)
{
    const ScoreEntry *a = (const ScoreEntry *)left;
    const ScoreEntry *b = (const ScoreEntry *)right;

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

static int parse_leaderboard_line(char *line, ScoreEntry *entry)
{
    char *fields[7];
    char *cursor = line;
    int i;
    int score;
    int attempts;
    int seconds;
    int hints;
    int duplicates;

    trim_inplace(cursor);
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
    return 1;
}

int leaderboard_load(ScoreEntry entries[], int *count_out)
{
    char path[PATH_LEN];
    char line[LINE_LEN];
    FILE *file;
    int count = 0;
    int saw_nonempty = 0;

    *count_out = 0;
    build_data_path(path, sizeof(path), "leaderboard.txt");
    file = fopen(path, "r");
    if (file == NULL) {
        if (errno != ENOENT) {
            report_data_error("提示: 排行榜文件 %s 当前不可读取，已按空排行榜处理。", path);
        }
        return 0;
    }

    while (fgets(line, sizeof(line), file) != NULL && count < LEADERBOARD_CAPACITY) {
        trim_inplace(line);
        if (line[0] == '\0') {
            continue;
        }
        saw_nonempty = 1;
        if (parse_leaderboard_line(line, &entries[count])) {
            count++;
        }
    }
    fclose(file);

    if (!saw_nonempty) {
        *count_out = 0;
        return 0;
    }

    qsort(entries, (size_t)count, sizeof(ScoreEntry), compare_score_entries);
    *count_out = count;
    return count;
}

static int leaderboard_save(const ScoreEntry entries[], int count)
{
    char path[PATH_LEN];
    FILE *file;
    int i;
    int failed = 0;

    build_data_path(path, sizeof(path), "leaderboard.txt");
    file = fopen(path, "w");
    if (file == NULL) {
        report_data_error("警告: 无法写入排行榜文件 %s，本次成绩未能保存。", path);
        return 0;
    }

    for (i = 0; i < count; i++) {
        if (fprintf(file, "%d|%d|%d|%d|%d|%s|%s\n",
                    entries[i].score, entries[i].attempts, entries[i].seconds,
                    entries[i].hints, entries[i].duplicates,
                    entries[i].mode, entries[i].name) < 0) {
            failed = 1;
            break;
        }
    }
    if (ferror(file)) {
        failed = 1;
    }
    if (fclose(file) != 0) {
        failed = 1;
    }
    if (failed) {
        report_data_error("警告: 写入排行榜文件 %s 时发生错误。", path);
        return 0;
    }
    return 1;
}

int leaderboard_add(const ScoreEntry *entry)
{
    ScoreEntry entries[LEADERBOARD_CAPACITY + 1];
    int count = 0;
    int i;

    leaderboard_load(entries, &count);
    if (count >= LEADERBOARD_CAPACITY) {
        count = LEADERBOARD_CAPACITY - 1;
    }
    entries[count] = *entry;
    count++;
    qsort(entries, (size_t)count, sizeof(ScoreEntry), compare_score_entries);
    if (count > LEADERBOARD_MAX) {
        count = LEADERBOARD_MAX;
    }
    for (i = 0; i < count; i++) {
        if (strlen(entries[i].mode) == 0) {
            snprintf(entries[i].mode, sizeof(entries[i].mode), "标准模式");
        }
    }
    return leaderboard_save(entries, count);
}

int leaderboard_add_round(const char *name, const RoundResult *result, const char *mode)
{
    ScoreEntry entry;
    if (result->abandoned || !result->won || result->score <= 0) {
        return 0;
    }
    memset(&entry, 0, sizeof(entry));
    copy_clean_name(name, entry.name, sizeof(entry.name), "匿名玩家");
    entry.score = result->score;
    entry.attempts = result->attempts_used;
    entry.seconds = result->seconds;
    entry.hints = result->hints_used;
    entry.duplicates = result->duplicates;
    copy_clean_name(mode, entry.mode, sizeof(entry.mode), "标准模式");
    return leaderboard_add(&entry);
}

static void leaderboard_show(void)
{
    ScoreEntry entries[LEADERBOARD_CAPACITY];
    int count = 0;
    int i;

    leaderboard_load(entries, &count);
    print_title("文件排行榜 TOP 5");
    print_section("RANKING CORE");
    printf("  SCORE DESC  /  ATTEMPTS ASC  /  TIME ASC\n");
    print_rule_line();
    if (count == 0) {
        printf("暂无成绩记录。完成一局全功能模式或闯关模式后会自动记录。\n");
        print_footer("LEADERBOARD EMPTY  /  完成一局后自动生成记录");
        return;
    }

    printf("+------+----------------------+------------+-------+------+--------+\n");
    printf("| Rank | Player               | Mode       | Score | Used |  Time  |\n");
    printf("+------+----------------------+------------+-------+------+--------+\n");
    for (i = 0; i < count && i < LEADERBOARD_MAX; i++) {
        printf("| %4d | %-20s | %-10s | %5d | %4d | %4ds |\n",
               i + 1, entries[i].name, entries[i].mode,
               entries[i].score, entries[i].attempts, entries[i].seconds);
    }
    printf("+------+----------------------+------------+-------+------+--------+\n");
    printf("排序规则：得分降序，其次有效机会升序，再其次用时升序。\n");
    print_footer("LEADERBOARD SYNCED  /  TOP 5 RESULTS");
}
/* ------------------------------------------------------------------------- */
/* 单局全功能对局                                                             */
/* ------------------------------------------------------------------------- */

static RoundResult play_expert_round(const char *player_name, const char *title,
                                     Difficulty difficulty, char secret_out[4])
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

    game_state_init(&state, difficulty);
    generate_secret(state.secret);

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
    printf("输入任意指令可查看更多功能：HINT / HELP / TABLE / STATUS / RESTART / MENU。\n");
    print_life_and_pattern(&state);

    for (;;) {
        if (state.attempts_used >= state.max_attempts) {
            break;
        }

        printf("\n[第 %d 次有效机会] 输入三位密码或指令: ", state.attempts_used + 1);
        status = read_input_line(NULL, line, sizeof(line));
        if (status == 0) {
            printf("\n输入结束，本局中止。\n");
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
        if (strcmp(token, "MENU") == 0) {
            printf("已结束当前对局并返回主菜单。\n");
            abandoned = 1;
            break;
        }
        if (strcmp(token, "RESTART") == 0) {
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

    if (secret_out != NULL) {
        memcpy(secret_out, state.secret, sizeof(state.secret));
    }
    if (!abandoned && secret_out == NULL) {
        print_round_summary(&result, state.secret);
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

static void play_challenge_mode(Profile *profile, int *profile_loaded)
{
    Difficulty difficulty;
    int level = 1;
    int revivals_left = 1;
    int total_score = 0;
    int total_attempts = 0;
    int total_hints = 0;
    int total_duplicates = 0;
    int total_seconds = 0;
    int newly;
    char mode_label[MODE_LEN];

    if (!prompt_difficulty(&difficulty)) {
        return;
    }
    if (!ensure_profile_name(profile, profile_loaded)) {
        return;
    }

    print_title("闯关模式：连续 3 关");
    print_section("CHALLENGE ROUTE");
    printf("  [1] DECODE   [2] DECODE   [3] DECODE   [REVIVE] x1\n");
    printf("规则：当前难度 %s，每关最多 %d 次有效机会，%s。\n",
           difficulty_name(difficulty), difficulty_max_attempts(difficulty),
           difficulty == DIFFICULTY_HARD ? "不提供提示" : "每关 2 次提示");
    printf("三关累计得分，全程拥有 1 枚复活币。\n");
    printf("失败时可使用复活币重新挑战当前关；放弃或复活币用完后闯关结束。\n");
    printf("复活重试会保留此前已用机会与时间记录，但只有成功关卡计入累计得分。\n");
    print_meter("LEVEL", 0, 3);

    while (level <= 3) {
        char title[96];
        RoundResult result;
        int newly;

        snprintf(title, sizeof(title), "闯关模式 - 第 %d/3 关", level);
        print_section(level == 1 ? "NODE 01 / START" :
                          level == 2 ? "NODE 02 / CONTINUE" :
                                       "NODE 03 / FINAL");
        print_meter("LEVEL", level - 1, 3);
        result = play_expert_round(profile->name, title, difficulty, NULL);
        if (result.restart_requested) {
            printf("第 %d 关重新开始，本次尝试不计入统计，复活币仍为 %d 枚。\n",
                   level, revivals_left);
            continue;
        }
        if (result.abandoned) {
            printf("已退出闯关模式，本次闯关不写入排行榜。\n");
            return;
        }

        total_attempts += result.attempts_used;
        total_hints += result.hints_used;
        total_duplicates += result.duplicates;
        total_seconds += result.seconds;

        newly = apply_round_to_profile(profile, &result, 0);
        profile_save(profile);
        print_new_achievements(newly);

        if (result.won) {
            total_score += result.score;
            printf("\n第 %d 关通过！本关 %d 分，闯关累计 %d 分。\n",
                   level, result.score, total_score);
            level++;
            continue;
        }

        printf("\n第 %d 关失败，当前累计得分：%d 分。\n", level, total_score);
        if (revivals_left > 0 &&
            ask_yes_no("是否使用唯一的复活币重新挑战本关？(Y/N): ")) {
            revivals_left--;
            printf("复活币已使用，重新挑战第 %d 关。\n", level);
            continue;
        }

        printf("\n闯关结束：未完成 3 关，累计得分 %d 分。\n", total_score);
        return;
    }

    newly = grant_achievement(profile, ACH_CHALLENGE);
    profile_save(profile);
    print_new_achievements(newly);

    {
        ScoreEntry entry;
        memset(&entry, 0, sizeof(entry));
        copy_clean_name(profile->name, entry.name, sizeof(entry.name), "玩家");
        entry.score = total_score;
        entry.attempts = total_attempts;
        entry.seconds = total_seconds;
        entry.hints = total_hints;
        entry.duplicates = total_duplicates;
        format_mode_label(mode_label, "闯关三关", difficulty);
        snprintf(entry.mode, sizeof(entry.mode), "%s", mode_label);
        leaderboard_add(&entry);
    }

    print_title("闯关成功：三关全部完成");
    printf("玩家: %s\n", profile->name);
    printf("难度: %s\n", difficulty_name(difficulty));
    printf("累计得分: %d    总有效机会: %d    总用时: %d 秒\n",
           total_score, total_attempts, total_seconds);
    printf("总提示次数: %d    总重复猜测: %d 次    剩余复活币: %d\n",
           total_hints, total_duplicates, revivals_left);
    printf("成绩已写入排行榜。\n");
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

static void play_duel_mode(Profile *profile, int *profile_loaded)
{
    Difficulty difficulty;
    char player1[NAME_LEN];
    char player2[NAME_LEN];
    char mode_label[MODE_LEN];
    char secret1[4];
    char secret2[4];
    RoundResult result1;
    RoundResult result2;
    int winner = 0;
    int newly;

    if (!prompt_difficulty(&difficulty)) {
        return;
    }
    if (!ensure_profile_name(profile, profile_loaded)) {
        return;
    }

    print_title("双人对战：两位玩家各进行一局");
    print_section("DUEL ARENA");
    printf("  [PLAYER 1]  >>>  SECRET CHANNEL A  <<<\n");
    printf("  [PLAYER 2]  >>>  SECRET CHANNEL B  <<<\n");
    printf("本场难度：%s（每位玩家每局 %d 次有效机会，%s）。\n",
           difficulty_name(difficulty), difficulty_max_attempts(difficulty),
           difficulty == DIFFICULTY_HARD ? "不提供提示" : "2 次提示");
    printf("先比较得分，得分相同则比较已用机会数，仍相同则比较用时。\n");
    if (!prompt_player_name("请输入玩家 1 名称（回车默认 玩家1，输入 MENU 取消）: ",
                            "玩家1", player1)) {
        return;
    }

    for (;;) {
        if (!prompt_player_name("请输入玩家 2 名称（回车默认 玩家2，不能与玩家1同名）: ",
                                "玩家2", player2)) {
            return;
        }
        if (!string_equal_ignore_case(player1, player2)) {
            break;
        }
        printf("两位玩家名称不能相同，请重新输入玩家 2 名称。\n");
    }

    for (;;) {
        result1 = play_expert_round(player1, "双人对战 - 玩家 1 回合",
                                    difficulty, secret1);
        if (result1.restart_requested) {
            printf("玩家 1 重新开始本回合，请重新输入。\n");
            continue;
        }
        break;
    }
    if (result1.abandoned) {
        printf("玩家 1 中止对局，双人对战结束。\n");
        return;
    }
    format_mode_label(mode_label, "双人对战", difficulty);
    leaderboard_add_round(player1, &result1, mode_label);
    if (string_equal_ignore_case(player1, profile->name)) {
        update_local_profile(profile, profile_loaded, &result1, 0);
    }

    clear_console_for_player_handoff();
    print_title("双人对战：交接操作权");
    print_section("HANDOFF PROTOCOL");
    printf("  PLAYER 1  [LOCKED]  --->  PLAYER 2  [READY]\n");
    printf("玩家 1 回合已完成。为保护密码，详细结果将在本场结束后显示。\n");
    if (!wait_for_continue("请将操作权交给玩家 2，准备好后按回车开始（输入 MENU 取消）: ")) {
        puts("玩家 1 回合结算");
        print_round_summary(&result1, secret1);
        printf("已取消双人对战。\n");
        return;
    }
    clear_console_for_player_handoff();

    for (;;) {
        result2 = play_expert_round(player2, "双人对战 - 玩家 2 回合",
                                    difficulty, secret2);
        if (result2.restart_requested) {
            printf("玩家 2 重新开始本回合，请重新输入。\n");
            continue;
        }
        break;
    }
    if (result2.abandoned) {
        puts("玩家 1 回合结算");
        print_round_summary(&result1, secret1);
        printf("玩家 2 中止对局，双人对战结束。\n");
        return;
    }
    leaderboard_add_round(player2, &result2, mode_label);
    if (string_equal_ignore_case(player2, profile->name)) {
        update_local_profile(profile, profile_loaded, &result2, 0);
    }

    print_title("双人对战：赛后结算");
    print_section("POST-MATCH DEBRIEF");
    puts("玩家 1 回合结算");
    print_round_summary(&result1, secret1);
    puts("玩家 2 回合结算");
    print_round_summary(&result2, secret2);

    winner = duel_winner(&result1, &result2);

    print_title("双人对战结果");
    print_section("DUEL SCOREBOARD");
    printf("  MATCH STATUS  ::  RESULTS VERIFIED  ::  ARCHIVE READY\n");
    printf("+--------------+--------+----------+----------+-------+\n");
    printf("| Player       | Score  | Used     | Time     | Win   |\n");
    printf("+--------------+--------+----------+----------+-------+\n");
    printf("| %-12s | %6d | %4d/%d   | %4ds    | %-5s |\n",
           player1, result1.score, result1.attempts_used, result1.max_attempts, result1.seconds,
           winner == 1 ? "WIN" : " ");
    printf("| %-12s | %6d | %4d/%d   | %4ds    | %-5s |\n",
           player2, result2.score, result2.attempts_used, result2.max_attempts, result2.seconds,
           winner == 2 ? "WIN" : " ");
    printf("+--------------+--------+----------+----------+-------+\n");

    if (winner == 0) {
        if (!result1.won && !result2.won) {
            printf("双方均未能破译，本场平局。\n");
        } else {
            printf("本场双人对战平局。\n");
        }
        return;
    }

    printf("本场双人对战胜者：%s\n", winner == 1 ? player1 : player2);
    if (string_equal_ignore_case(winner == 1 ? player1 : player2, profile->name)) {
        *profile_loaded = 1;
        newly = grant_achievement(profile, ACH_DUEL);
        profile_save(profile);
        print_new_achievements(newly);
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
                        "secret pattern reveals only hinted positions");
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
        qsort(entries, 3, sizeof(ScoreEntry), compare_score_entries);
        check_condition(strcmp(entries[0].name, "Gamma") == 0 &&
                        strcmp(entries[1].name, "Beta") == 0 &&
                        strcmp(entries[2].name, "Alpha") == 0,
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

static void print_main_menu(const Profile *profile)
{
    printf("\n  HEX GUESS - C 语言猜数字游戏（全功能版）\n");
    printf("  OPERATOR: %s    BEST SCORE: %d\n", profile->name, profile->best_score);
    print_rule_line();
    printf("  1. 0-9 猜数字（基础版，调用 base.c）\n");
    printf("  [02] HEX DECRYPT --------------------------------------------\n");
    printf("  2. 三位十六进制密码破译（全功能模式，可选难度）\n");
    printf("  3. 闯关模式（连续三关 + 1 枚复活币，可选难度）\n");
    printf("  4. 双人对战（可选难度）\n");
    printf("  [03] ARCHIVE / TOOLS ----------------------------------------\n");
    printf("  5. 查看排行榜 TOP 5\n");
    printf("  6. 查看十六进制对照表\n");
    printf("  7. 帮助与完整规则\n");
    printf("  8. 个人统计与成就\n");
    printf("  9. 基础十六进制模式（独立完成的基础版）\n");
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

    profile_loaded = profile_load(&profile);
    if (!plain && tui_run(&profile, &profile_loaded, tui_options)) { return 0; }
#ifdef _WIN32
    plain_console_utf8();
#endif

    for (;;) {
        char upper[LINE_LEN];
        int status;
        int choice = -1;

        print_main_menu(&profile);
        status = read_input_line("请选择功能 (0-9): ", line, sizeof(line));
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
        if (!parse_menu_choice(line, &choice)) {
            printf("无效菜单项，请输入 0-9 的编号或 HELP / TABLE / STATUS / MENU。\n");
            continue;
        }

        if (choice == 0) {
            if (profile_loaded) {
                profile_save(&profile);
            }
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
            Difficulty difficulty;
            RoundResult result;
            if (!prompt_difficulty(&difficulty)) {
                continue;
            }
            if (!ensure_profile_name(&profile, &profile_loaded)) {
                continue;
            }
            for (;;) {
                result = play_expert_round(profile.name,
                                           "三位十六进制密码 - 全功能模式",
                                           difficulty, NULL);
                if (result.restart_requested) {
                    continue;
                }
                if (!result.abandoned) {
                    update_local_profile(&profile, &profile_loaded, &result, 0);
                    leaderboard_add_round(profile.name, &result,
                                          difficulty_name(difficulty));
                }
                break;
            }
        } else if (choice == 3) {
            play_challenge_mode(&profile, &profile_loaded);
        } else if (choice == 4) {
            play_duel_mode(&profile, &profile_loaded);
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

    if (profile_loaded) {
        profile_save(&profile);
    }
    return 0;
}
