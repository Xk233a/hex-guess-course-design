#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "classic_bridge.h"
#include "tui_app.h"
#include "tui_model.h"
#include "tui_terminal.h"
#include "tui_views.h"

#define INTRO_MS 1830u
#define END_BEAT 420u
#define EXIT_MS 460u

static TuiApp *report_app;

static void enter_view(TuiApp *a, View view, int focus)
{
    a->view = view;
    a->focus = focus;
    a->opened_at = a->now;
    a->dirty = 1;
    tc_clear_targets();
}

static void go_to(TuiApp *a, View view, int focus)
{
    a->depth = 0;
    a->scroll = 0;
    enter_view(a, view, focus);
}

static void pop_view(TuiApp *a)
{
    if (a->depth) {
        BackLink back = a->back[--a->depth];
        enter_view(a, back.view, back.focus);
        a->opened_at = back.opened_at;
        a->scroll = 0;
    }
}

static int overlay(TuiApp *a, View view, int focus)
{
    int i;
    if (a->view == view) { pop_view(a); return 1; }
    for (i = 0; i < a->depth; i++) {
        if (a->back[i].view == view) {
            while (a->view != view && a->depth) { pop_view(a); }
            return 1;
        }
    }
    if (a->depth >= (int)(sizeof(a->back) / sizeof(a->back[0]))) { return 0; }
    a->back[a->depth++] = (BackLink){ a->view, a->focus, a->opened_at };
    a->scroll = 0;
    enter_view(a, view, focus);
    return 1;
}

View tui_base_view(const TuiApp *a) { return a->depth ? a->back[0].view : a->view; }

const char *tui_mode_name(Mode mode)
{
    switch (mode) {
        case MODE_ROUTE: return "三关试炼";
        case MODE_DUEL: return "双人对战";
        case MODE_DECIMAL: return "经典猜数";
        case MODE_CLASSIC_HEX: return "经典十六进制";
        default: return "密码破译";
    }
}

const char *tui_player(const TuiApp *a)
{
    return a->mode == MODE_DUEL ? a->duel_name[a->duel_turn] : a->profile->name;
}

const char *tui_name_default(const TuiApp *a)
{
    return a->name_stage == NAME_PLAYER1 ? "玩家1" : a->name_stage == NAME_PLAYER2 ? "玩家2" : "Player";
}

static void notify(TuiApp *a, const char *text, int warning)
{
    snprintf(a->notice, sizeof(a->notice), "%s", text);
    a->notice_until = a->now + (warning ? 5500 : 2400);
    a->notice_warning = warning;
    a->dirty = 1;
}

static void report_io(const char *message)
{
    if (report_app) { notify(report_app, message, 1); }
}

static TuiSettings load_settings(void)
{
    TuiSettings settings = { 1, 1, 1, 70 };
    char path[PATH_LEN], line[80];
    FILE *file;
    build_data_path(path, sizeof(path), "tui-settings.txt");
    file = fopen(path, "r");
    if (file) {
        while (fgets(line, sizeof(line), file)) {
            char field[32], tail;
            int value;
            if (sscanf(line, "%31[a-z]=%3d %c", field, &value, &tail) != 2 || value < 0 || value > 100) { continue; }
            if (!strcmp(field, "volume")) { settings.volume = value; }
            else if (value <= 1 && !strcmp(field, "music")) { settings.music = value; }
            else if (value <= 1 && !strcmp(field, "effects")) { settings.effects = value; }
            else if (value <= 1 && !strcmp(field, "motion")) { settings.motion = value; }
        }
        fclose(file);
    }
    return settings;
}

static int save_settings(TuiApp *a)
{
    char path[PATH_LEN], temp[PATH_LEN + 8];
    FILE *file;
    int ok;
    build_data_path(path, sizeof(path), "tui-settings.txt");
    snprintf(temp, sizeof(temp), "%s.tmp", path);
    file = fopen(temp, "w");
    if (file) {
        ok = fprintf(file, "version=1\nmusic=%d\neffects=%d\nmotion=%d\nvolume=%d\n",
                     a->settings.music, a->settings.effects, a->settings.motion, a->settings.volume) >= 0;
        if (fclose(file) != 0) { ok = 0; }
        if (ok && MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING)) { return 1; }
        remove(temp);
    }
    notify(a, "设置文件无法写入，本次调整仍然有效。", 1);
    return 0;
}

static void change_settings(TuiApp *a, int action)
{
    const char *message;
    switch (action) {
        case A_MUSIC:
            if (!sound_has_music()) { notify(a, "当前版本未载入课堂配乐。", 1); return; }
            a->settings.music = a->music_on = !a->music_on;
            message = a->music_on ? "背景音乐已开启" : "背景音乐已关闭";
            break;
        case A_EFFECTS:
            a->settings.effects = a->effects_on = !a->effects_on;
            message = a->effects_on ? "游戏音效已开启" : "游戏音效已关闭";
            break;
        case A_MOTION:
            a->reduced = !a->reduced;
            a->settings.motion = !a->reduced;
            message = a->reduced ? "低动效模式" : "完整动效模式";
            break;
        default:
            a->settings.volume += action == A_VOL_DOWN ? -10 : 10;
            if (a->settings.volume < 0) { a->settings.volume = 0; }
            if (a->settings.volume > 100) { a->settings.volume = 100; }
            message = "音量已调整";
            break;
    }
    sound_configure(a->settings.volume, a->music_on, a->effects_on);
    if (save_settings(a)) { notify(a, message, 0); }
    sound_play(FX_SELECT);
}

static void go_home(TuiApp *a)
{
    a->reached_end = 0;
    a->cue_at = 0;
    a->command_open = 0;
    go_to(a, V_HOME, A_MENU_NUM + 2);
}

static void begin_round(TuiApp *a)
{
    game_state_init(&a->game, a->difficulty);
    generate_secret(a->game.secret);
    a->input[0] = a->command[0] = a->signal[0] = '\0';
    a->command_open = a->command_length = a->input_length = 0;
    a->feedback_on = a->reached_end = a->round_won = 0;
    a->feedback = (GuessFeedback){ 0 };
    a->hint_position = -1;
    a->impact_at = a->cue_at = 0;
    a->new_achievements = a->board_saved = 0;
    a->signal_color = TC_MUTED;
    go_to(a, V_ARENA, A_SUBMIT);
}

static void begin_classic(TuiApp *a, Mode mode)
{
    a->mode = mode;
    memset(&a->classic, 0, sizeof(a->classic));
    a->impact_at = 0;
    a->signal[0] = a->input[0] = '\0';
    a->input_length = 0;
    a->signal_color = TC_MUTED;
    a->start_classic = 1;
    go_to(a, V_CLASSIC, A_SUBMIT);
}

static void start_selected_mode(TuiApp *a)
{
    if (a->mode == MODE_DUEL) {
        a->name_stage = NAME_PLAYER1;
        a->name[0] = '\0';
        a->high_surrogate = 0;
        go_to(a, V_NAME, A_ADVANCE);
    } else if (a->mode == MODE_ROUTE) {
        a->level = 1;
        a->revives = 1;
        a->total_score = a->total_attempts = a->total_hints = a->total_duplicates = a->total_seconds = 0;
        a->new_achievements = a->board_saved = 0;
        a->route_stage = ROUTE_READY;
        go_to(a, V_ROUTE, A_ADVANCE);
    } else {
        begin_round(a);
    }
}

static void set_difficulty(TuiApp *a, Difficulty difficulty)
{
    a->difficulty = difficulty;
    sound_play(FX_SELECT);
    if (*a->profile_loaded && a->profile->name[0]) { start_selected_mode(a); }
    else {
        a->name_stage = NAME_PROFILE;
        a->name[0] = '\0';
        a->high_surrogate = 0;
        go_to(a, V_NAME, A_ADVANCE);
    }
}

static int name_control_char(unsigned code)
{
    return code < 32 || (code >= 127 && code <= 159) || code == '|' ||
           (code >= 0x202a && code <= 0x202e) || (code >= 0x2066 && code <= 0x2069);
}

static void edit_name(TuiApp *a, unsigned unit)
{
    WCHAR wide[2];
    char utf8[8];
    int count = 1;
    int bytes;
    size_t length = strlen(a->name);
    if (unit >= 0xd800 && unit <= 0xdbff) { a->high_surrogate = unit; return; }
    if (name_control_char(unit)) { a->high_surrogate = 0; return; }
    if (unit >= 0xdc00 && unit <= 0xdfff) {
        if (!a->high_surrogate) { return; }
        wide[0] = (WCHAR)a->high_surrogate;
        count = 2;
    }
    wide[count - 1] = (WCHAR)unit;
    a->high_surrogate = 0;
    bytes = WideCharToMultiByte(CP_UTF8, 0, wide, count, utf8, sizeof(utf8), NULL, NULL);
    if (!bytes) { return; }
    if (length + (size_t)bytes >= sizeof(a->name)) {
        notify(a, "名称已达到长度上限", 1);
        return;
    }
    memcpy(a->name + length, utf8, (size_t)bytes);
    a->name[length + (size_t)bytes] = '\0';
    a->focus = A_ADVANCE;
    sound_play(FX_KEY);
}

static void submit_name(TuiApp *a)
{
    char name[NAME_LEN];
    copy_clean_name(a->name, name, sizeof(name), tui_name_default(a));
    if (string_equal_ignore_case(name, "MENU")) { go_home(a); return; }
    if (a->name_stage == NAME_PLAYER2 && string_equal_ignore_case(a->duel_name[0], name)) {
        notify(a, "两位玩家的名字需要不同。", 1);
        a->name[0] = '\0';
        sound_play(FX_ERROR);
        return;
    }
    sound_play(FX_SELECT);
    if (a->name_stage == NAME_PROFILE) {
        snprintf(a->profile->name, sizeof(a->profile->name), "%s", name);
        *a->profile_loaded = 1;
        profile_save(a->profile);
        start_selected_mode(a);
    } else {
        int ix = a->name_stage == NAME_PLAYER1 ? 0 : 1;
        snprintf(a->duel_name[ix], sizeof(a->duel_name[ix]), "%s", name);
        a->name[0] = '\0';
        a->high_surrogate = 0;
        if (!ix) {
            a->name_stage = NAME_PLAYER2;
            enter_view(a, V_NAME, A_ADVANCE);
        } else {
            a->duel_turn = a->duel_cancelled = 0;
            go_to(a, V_DUEL_INTRO, A_ADVANCE);
        }
    }
}

static void route_finish(TuiApp *a)
{
    ScoreEntry entry;
    a->new_achievements = grant_achievement(a->profile, ACH_CHALLENGE);
    profile_save(a->profile);
    memset(&entry, 0, sizeof(entry));
    snprintf(entry.name, sizeof(entry.name), "%s", a->profile->name);
    format_mode_label(entry.mode, "闯关三关", a->difficulty);
    entry.score = a->total_score;
    entry.attempts = a->total_attempts;
    entry.hints = a->total_hints;
    entry.duplicates = a->total_duplicates;
    entry.seconds = a->total_seconds;
    a->board_saved = leaderboard_add(&entry);
    a->route_stage = ROUTE_CLEARED;
    a->impact_at = a->now;
    go_to(a, V_ROUTE, A_ADVANCE);
    sound_play(FX_WIN);
}

static void route_continue(TuiApp *a)
{
    if (a->route_stage == ROUTE_READY) { begin_round(a); }
    else { go_home(a); }
}

static void show_duel_result(TuiApp *a, int cancelled)
{
    a->duel_cancelled = cancelled;
    a->duel_won = cancelled ? 0 : duel_winner(&a->duel_result[0], &a->duel_result[1]);
    if (a->duel_won && string_equal_ignore_case(a->duel_name[a->duel_won - 1], a->profile->name)) {
        a->new_achievements |= grant_achievement(a->profile, ACH_DUEL);
        profile_save(a->profile);
    }
    a->impact_at = a->now;
    go_to(a, V_DUEL_END, cancelled ? A_MENU : A_REPLAY);
    if (!cancelled) { sound_play(a->duel_won ? FX_WIN : FX_SELECT); }
}

static void update_round_result(TuiApp *a)
{
    char mode_label[MODE_LEN];
    a->cue_at = 0;
    a->reached_end = 0;
    if (a->mode == MODE_DUEL) {
        int ix = a->duel_turn;
        a->duel_result[ix] = a->result;
        memcpy(a->duel_secret[ix], a->game.secret, sizeof(a->game.secret));
        format_mode_label(mode_label, "双人对战", a->difficulty);
        leaderboard_add_round(a->duel_name[ix], &a->result, mode_label);
        if (string_equal_ignore_case(a->duel_name[ix], a->profile->name)) {
            a->new_achievements = apply_round_to_profile(a->profile, &a->result, 0);
            profile_save(a->profile);
        }
        if (ix == 0) {
            /* No previous guesses, notices, selection, or pending input on the handoff. */
            a->notice_until = 0;
            a->input[0] = a->signal[0] = '\0';
            a->input_length = a->feedback_on = a->new_achievements = 0;
            a->impact_at = 0;
            a->feedback = (GuessFeedback){ 0 };
            memset(&a->game, 0, sizeof(a->game));
            tc_clear_private();
            go_to(a, V_HANDOFF, A_ADVANCE);
            sound_play(FX_HANDOFF);
        } else { show_duel_result(a, 0); }
        return;
    }

    a->new_achievements = apply_round_to_profile(a->profile, &a->result, 0);
    profile_save(a->profile);
    if (a->mode == MODE_SOLO) {
        a->board_saved = leaderboard_add_round(a->profile->name, &a->result, difficulty_name(a->difficulty));
    } else {
        a->total_attempts += a->result.attempts_used;
        a->total_hints += a->result.hints_used;
        a->total_duplicates += a->result.duplicates;
        a->total_seconds += a->result.seconds;
        a->total_score += a->result.score;
    }
    a->impact_at = a->now;
    go_to(a, V_ROUND, a->mode == MODE_SOLO ? A_REPLAY : a->result.won ? A_ADVANCE : a->revives ? A_REVIVE : A_MENU);
    sound_play(a->result.won ? FX_WIN : FX_LOSE);
}

static void mark_finished(TuiApp *a, int won)
{
    a->result = calculate_round_result(&a->game, won, 0, (int)difftime(time(NULL), a->game.start_time));
    a->reached_end = 1;
    a->round_won = won;
    a->finish_at = a->now + (a->reduced ? 0 : END_BEAT);
    if (a->reduced) { update_round_result(a); }
}

static void mark_signal(TuiApp *a, const char *text, int color)
{
    snprintf(a->signal, sizeof(a->signal), "%s", text);
    a->signal_color = color;
    a->impact_at = a->now;
}

static void give_hint(TuiApp *a)
{
    char shown, message[128];
    int position;
    if (a->reached_end) { return; }
    if (reveal_next_hint(&a->game, &position, &shown)) {
        a->hint_position = position;
        a->feedback_on = 0;
        snprintf(message, sizeof(message), "已揭示第 %d 位：%c   ·   消耗 1 次机会", position + 1, shown);
        mark_signal(a, message, TC_LILAC);
        sound_play(FX_HINT);
        if (a->game.attempts_used >= a->game.max_attempts) { mark_finished(a, 0); }
    } else {
        mark_signal(a, a->game.max_hints ? "提示已用完 · 机会不变" : "困难模式不提供提示 · 机会不变", TC_DANGER);
        sound_play(FX_ERROR);
    }
}

static void submit_expert(TuiApp *a)
{
    char message[128];
    if (a->reached_end) { update_round_result(a); return; }
    a->hint_position = -1;
    a->feedback = game_submit_guess(&a->game, a->input);
    if (a->feedback.validation != VALID_OK) {
        a->feedback_on = 0;
        if (a->feedback.validation == VALID_LENGTH) { mark_signal(a, "请输入完整的 3 位密码 · 机会不变", TC_DANGER); }
        else if (a->feedback.validation == VALID_DUPLICATE) { mark_signal(a, "三位字符必须互不相同 · 机会不变", TC_DANGER); }
        else { mark_signal(a, "请选择 0–9 或 A–F · 机会不变", TC_DANGER); }
        sound_play(FX_ERROR);
        return;
    }
    a->input_length = 0;
    a->input[0] = '\0';
    a->feedback_on = 1;
    if (a->feedback.duplicate) {
        snprintf(message, sizeof(message), "%s 已猜过 · 消耗 1 次机会，扣 3 分", a->feedback.guess);
    } else {
        snprintf(message, sizeof(message), "%d 位正确 · %d 位错位", a->feedback.exact, a->feedback.partial);
    }
    mark_signal(a, message, a->feedback.won ? TC_MINT : a->feedback.duplicate ? TC_DANGER : TC_LILAC);
    sound_play(FX_SEND);
    a->cue_at = a->now + 125;
    a->next_cue = a->feedback.duplicate ? FX_ERROR : (a->feedback.exact || a->feedback.partial) ? FX_MATCH : FX_MISS;
    if (a->feedback.won || a->game.attempts_used >= a->game.max_attempts) { mark_finished(a, a->feedback.won); }
}

static void enter_digit(TuiApp *a, int digit)
{
    int slots = a->view == V_CLASSIC && a->mode == MODE_DECIMAL ? 1 : 3;
    if (a->reached_end || digit < 0 || digit >= 16 || (slots == 1 && digit >= 10)) { return; }
    if (a->command_open) { a->command_open = 0; }
    if (a->input_length < slots) {
        a->input[a->input_length++] = HEX_POOL[digit];
        a->input[a->input_length] = '\0';
        a->focus = A_SUBMIT;
        sound_play(FX_KEY);
    } else {
        mark_signal(a, "输入已满，按回车提交或退格修改。", TC_CYAN);
        sound_play(FX_ERROR);
    }
}

static void confirm_screen(TuiApp *a, ConfirmType reason)
{
    a->confirm = reason;
    overlay(a, V_CONFIRM, A_CANCEL);
    sound_play(FX_SELECT);
}

static void abandon(TuiApp *a)
{
    if (tui_base_view(a) == V_CLASSIC) { a->classic.cancelled = 1; }
    if (a->mode == MODE_DUEL && a->duel_turn == 1) { show_duel_result(a, 1); }
    else { go_home(a); }
}

static void quit(TuiApp *a)
{
    if (a->reduced) { a->quitting = 1; return; }
    go_to(a, V_EXIT, A_NONE);
    sound_play(FX_EXIT);
}

static void back_action(TuiApp *a)
{
    if (a->depth) { pop_view(a); sound_play(FX_BACK); return; }
    if (a->view == V_HOME) { confirm_screen(a, CONFIRM_EXIT); return; }
    if (a->view == V_ARENA || a->view == V_CLASSIC) {
        if (a->reached_end) { update_round_result(a); return; }
        if (a->command_open) { a->command_open = 0; return; }
        confirm_screen(a, CONFIRM_ABANDON);
        return;
    }
    if (a->view == V_HANDOFF) { confirm_screen(a, CONFIRM_HANDOFF); return; }
    if (a->view == V_EXIT) { a->quitting = 1; return; }
    go_home(a);
    sound_play(FX_BACK);
}

static void scroll_page(TuiApp *a, int by)
{
    a->scroll += by;
    a->scroll = ui_min(ui_max_scroll(a), ui_max(0, a->scroll));
}

static void choose_menu(TuiApp *a, int choice)
{
    if (choice == 0) { quit(a); return; }
    sound_play(FX_SELECT);
    switch (choice) {
        case 1: begin_classic(a, MODE_DECIMAL); break;
        case 2: case 3: case 4:
            a->mode = choice == 2 ? MODE_SOLO : choice == 3 ? MODE_ROUTE : MODE_DUEL;
            go_to(a, V_DIFFICULTY, A_EASY);
            break;
        case 5:
            leaderboard_load(a->scores, &a->score_count);
            go_to(a, V_LEADERS, A_BACK);
            break;
        case 6: a->table_hex = 0; go_to(a, V_TABLE, A_BACK); break;
        case 7: a->help_tab = 0; go_to(a, V_HELP, A_TAB); break;
        case 8: go_to(a, V_PROFILE, A_BACK); break;
        case 9: begin_classic(a, MODE_CLASSIC_HEX); break;
        default: break;
    }
}

static void run_action(TuiApp *a, int action);

static void submit_command(TuiApp *a)
{
    a->command_open = 0;
    a->focus = A_SUBMIT;
    if (strcmp(a->command, "HINT") == 0) { give_hint(a); }
    else if (strcmp(a->command, "HELP") == 0) { run_action(a, A_HELP); }
    else if (strcmp(a->command, "TABLE") == 0) { run_action(a, A_TABLE); }
    else if (strcmp(a->command, "STATUS") == 0) { run_action(a, A_STATUS); }
    else if (strcmp(a->command, "RESTART") == 0) { begin_round(a); sound_play(FX_SELECT); }
    else if (strcmp(a->command, "MENU") == 0) { abandon(a); }
    else if (a->command_length) { mark_signal(a, "指令无效，F1 查看说明。", TC_DANGER); sound_play(FX_ERROR); }
}

static void primary_action(TuiApp *a)
{
    switch (a->view) {
        case V_NAME: submit_name(a); return;
        case V_ROUTE: route_continue(a); break;
        case V_DUEL_INTRO: a->duel_turn = 0; begin_round(a); break;
        case V_ROUND:
            if (a->mode == MODE_ROUTE && a->result.won) {
                if (a->level == 3) { route_finish(a); return; }
                a->level++;
                begin_round(a);
            } else { go_home(a); }
            break;
        case V_HANDOFF:
            tc_clear_private();
            a->duel_turn = 1;
            begin_round(a);
            sound_play(FX_HANDOFF);
            return;
        default: go_home(a); break;
    }
    sound_play(FX_SELECT);
}

static void run_action(TuiApp *a, int action)
{
    if (action >= A_MENU_NUM && action < A_MENU_NUM + 10 && a->view == V_HOME) {
        choose_menu(a, action - A_MENU_NUM);
        return;
    }
    if (action >= A_DIGIT && action < A_DIGIT + 16 && (a->view == V_ARENA || a->view == V_CLASSIC)) {
        enter_digit(a, action - A_DIGIT);
        return;
    }
    if (action >= A_TAB && action < A_TAB + 3 && a->view == V_HELP) {
        a->help_tab = action - A_TAB;
        a->scroll = 0;
        sound_play(FX_MOVE);
        return;
    }
    if (action >= A_TABLE_DIGIT && action < A_TABLE_DIGIT + 16 && a->view == V_TABLE) {
        a->table_hex = action - A_TABLE_DIGIT;
        sound_play(FX_MOVE);
        return;
    }
    switch (action) {
        case A_BACK: case A_CANCEL: back_action(a); break;
        case A_ADVANCE: primary_action(a); break;
        case A_MENU:
            if (a->view == V_ROUND && a->mode == MODE_ROUTE && !a->result.won) {
                a->route_stage = ROUTE_FAILED;
                go_to(a, V_ROUTE, A_ADVANCE);
            } else { go_home(a); }
            break;
        case A_QUIT: confirm_screen(a, CONFIRM_EXIT); break;
        case A_RESTART: confirm_screen(a, CONFIRM_RESTART); break;
        case A_REPLAY:
            if (a->view == V_CLASSIC_END) { begin_classic(a, a->mode); }
            else if (a->view == V_DUEL_END) { go_to(a, V_DUEL_INTRO, A_ADVANCE); }
            else if (a->view == V_ROUND) { begin_round(a); }
            sound_play(FX_SELECT);
            break;
        case A_REVIVE:
            if (a->view == V_ROUND && a->revives > 0) {
                a->revives--;
                begin_round(a);
                notify(a, "复活币已使用 · 重试当前关", 0);
                sound_play(FX_REVIVE);
            }
            break;
        case A_HELP: a->help_tab = 0; overlay(a, V_HELP, A_TAB); sound_play(FX_SELECT); break;
        case A_TABLE: overlay(a, V_TABLE, A_BACK); sound_play(FX_SELECT); break;
        case A_TABLE_INSERT:
            while (a->depth) { pop_view(a); }
            if (a->view == V_ARENA || a->view == V_CLASSIC) { enter_digit(a, a->table_hex); }
            break;
        case A_STATUS:
            if (tui_base_view(a) == V_ARENA) { overlay(a, V_STATUS, A_BACK); sound_play(FX_SELECT); }
            break;
        case A_SETTINGS: overlay(a, V_SETTINGS, A_MUSIC); sound_play(FX_SELECT); break;
        case A_MUSIC: case A_EFFECTS: case A_MOTION: case A_VOL_DOWN: case A_VOL_UP:
            change_settings(a, action);
            break;
        case A_CONFIRM:
            if (a->confirm == CONFIRM_EXIT) { quit(a); }
            else if (a->confirm == CONFIRM_RESTART) { begin_round(a); sound_play(FX_SELECT); }
            else if (a->confirm == CONFIRM_HANDOFF) { show_duel_result(a, 1); }
            else { abandon(a); }
            break;
        case A_GREET: a->greet_at = a->now; notify(a, "今天也一起破译吧！", 0); sound_play(FX_HINT); break;
        case A_EASY: set_difficulty(a, DIFFICULTY_EASY); break;
        case A_HARD: set_difficulty(a, DIFFICULTY_HARD); break;
        case A_SUBMIT:
            if (a->view == V_CLASSIC) {
                int required = a->mode == MODE_DECIMAL ? 1 : 3;
                if (a->input_length == required) { a->classic.ready = 1; sound_play(FX_SEND); }
                else { mark_signal(a, required == 1 ? "请选择一个数字" : "需要输入三位十六进制字符", TC_DANGER); sound_play(FX_ERROR); }
            } else if (a->view == V_ARENA) {
                if (a->command_open) { submit_command(a); }
                else { submit_expert(a); }
            }
            break;
        case A_ERASE:
            if (a->reached_end) { break; }
            if (a->command_open) {
                if (a->command_length > 0) { a->command[--a->command_length] = '\0'; }
                else { a->command_open = 0; }
            } else if (a->input_length > 0) { a->input[--a->input_length] = '\0'; }
            a->focus = A_SUBMIT;
            sound_play(FX_BACK);
            break;
        case A_CLEAR:
            if (a->reached_end) { break; }
            a->input_length = a->command_length = 0;
            a->input[0] = a->command[0] = '\0';
            a->focus = A_SUBMIT;
            sound_play(FX_BACK);
            break;
        case A_HINT: give_hint(a); break;
        case A_COMMANDS:
            if (a->reached_end) { break; }
            a->command_open = !a->command_open;
            a->command_length = 0;
            a->command[0] = '\0';
            a->focus = A_SUBMIT;
            break;
        case A_SCROLL_UP: scroll_page(a, -1); break;
        case A_SCROLL_DOWN: scroll_page(a, 1); break;
        default: break;
    }
}

static void keyboard(TuiApp *a, TcEvent event)
{
    unsigned key = event.key;
    unsigned ch = event.character;
    int focus;
    if (a->view == V_INTRO) { go_home(a); return; }
    if (a->view == V_EXIT) { a->quitting = 1; return; }
    switch (key) {
        case VK_F1: run_action(a, A_HELP); return;
        case VK_F2: run_action(a, A_TABLE); return;
        case VK_F3: run_action(a, A_STATUS); return;
        case VK_F4: if (a->view == V_ARENA) { run_action(a, A_HINT); } return;
        case VK_F5: if (a->view == V_ARENA && !a->reached_end) { run_action(a, A_RESTART); } return;
        case VK_F7: run_action(a, A_MOTION); return;
        case VK_F8: run_action(a, A_MUSIC); return;
        case VK_F9: run_action(a, A_EFFECTS); return;
        case VK_F10: run_action(a, A_SETTINGS); return;
        case VK_ESCAPE: back_action(a); return;
        default: break;
    }

    if (a->view == V_NAME) {
        if (key == VK_BACK) {
            size_t length = strlen(a->name);
            if (length) {
                do { length--; } while (length && ((unsigned char)a->name[length] & 0xc0) == 0x80);
                a->name[length] = '\0';
                sound_play(FX_BACK);
            }
            a->high_surrogate = 0;
            return;
        }
        if (key == VK_DELETE || (event.control && key == 'U')) { a->name[0] = '\0'; return; }
        if (ch >= 32 && !(event.control && !event.alt)) { edit_name(a, ch); return; }
    }

    if (a->view == V_HOME && ch >= '0' && ch <= '9') { choose_menu(a, (int)(ch - '0')); return; }
    if (a->view == V_DIFFICULTY && (ch == '1' || ch == '2')) {
        set_difficulty(a, ch == '1' ? DIFFICULTY_EASY : DIFFICULTY_HARD);
        return;
    }
    if (a->view == V_HELP && ch >= '1' && ch <= '3') {
        a->focus = A_TAB + (int)(ch - '1');
        run_action(a, a->focus);
        return;
    }
    if (a->view == V_TABLE && ch < 128 && hex_value((char)ch) >= 0) {
        a->table_hex = hex_value((char)ch);
        a->focus = A_TABLE_DIGIT + a->table_hex;
        sound_play(FX_MOVE);
        return;
    }
    if (a->view == V_SETTINGS && (ch == '+' || ch == '-' || ch == '=')) {
        run_action(a, ch == '-' ? A_VOL_DOWN : A_VOL_UP);
        return;
    }
    if (a->view == V_ARENA || a->view == V_CLASSIC) {
        if (a->reached_end) { if (key == VK_RETURN) { update_round_result(a); } return; }
        if (key == VK_BACK) { run_action(a, A_ERASE); return; }
        if (key == VK_DELETE || (event.control && key == 'U')) { run_action(a, A_CLEAR); return; }
        if (ch == '/' && a->view == V_ARENA) { run_action(a, A_COMMANDS); return; }
        if (ch > 32 && ch < 127) {
            int digit = hex_value((char)ch);
            char letter = (char)toupper((unsigned char)ch);
            if (a->view == V_ARENA && ((letter >= 'A' && letter <= 'Z' && a->command_open) ||
                (!a->input_length && !a->command_open && strchr("HTSRM", letter)))) {
                if (!a->command_open) { run_action(a, A_COMMANDS); }
                if (a->command_length + 1 < (int)sizeof(a->command)) {
                    a->command[a->command_length++] = letter;
                    a->command[a->command_length] = '\0';
                    sound_play(FX_KEY);
                }
                return;
            }
            if (digit >= 0 && !a->command_open && !(a->mode == MODE_DECIMAL && digit >= 10)) { enter_digit(a, digit); }
            else if (!a->command_open) { mark_signal(a, "不支持这个字符 · 机会不变", TC_DANGER); sound_play(FX_ERROR); }
            return;
        }
    }

    if (key == VK_RETURN || (ch == ' ' && a->view != V_CLASSIC && a->view != V_ARENA)) {
        run_action(a, a->focus);
        return;
    }
    if (key == VK_PRIOR || key == VK_NEXT) { scroll_page(a, key == VK_PRIOR ? -4 : 4); return; }
    focus = a->focus;
    if (key == VK_TAB) { focus = tc_focus_step(focus, 0, 0, event.shift ? -1 : 1); }
    else if (key == VK_LEFT) { focus = tc_focus_step(focus, -1, 0, 0); }
    else if (key == VK_RIGHT) { focus = tc_focus_step(focus, 1, 0, 0); }
    else if (key == VK_UP) { focus = tc_focus_step(focus, 0, -1, 0); }
    else if (key == VK_DOWN) { focus = tc_focus_step(focus, 0, 1, 0); }
    if (focus != a->focus) { a->focus = focus; sound_play(FX_MOVE); }
}

static void update_time(TuiApp *a)
{
    View base;
    SoundScene scene;
    if (a->view == V_INTRO && a->now - a->opened_at >= INTRO_MS) { go_home(a); }
    if (a->view == V_EXIT && a->now - a->opened_at >= EXIT_MS) { a->quitting = 1; }
    if (a->cue_at && a->now >= a->cue_at) {
        a->cue_at = 0;
        sound_play(a->next_cue);
    }
    if (a->reached_end && a->now >= a->finish_at) { update_round_result(a); }
    base = tui_base_view(a);
    switch (base) {
        case V_ARENA:
            scene = a->game.max_attempts - a->game.attempts_used <= 2 ? SOUND_ALERT : SOUND_ARENA;
            break;
        case V_CLASSIC: scene = a->classic.used >= 5 ? SOUND_ALERT : SOUND_ARENA; break;
        case V_ROUND: case V_DUEL_END: case V_CLASSIC_END: case V_EXIT: scene = SOUND_RESULT; break;
        case V_HANDOFF: scene = SOUND_HANDOFF; break;
        default: scene = SOUND_HALL; break;
    }
    if (a->scene != scene) { a->scene = scene; sound_scene(scene); }
}

static void app_step(TuiApp *a)
{
    TcEvent event;
    uint64_t delay;
    a->now = tc_now();
    update_time(a);
    if (a->quitting) { return; }
    if (a->dirty || a->now >= a->repaint_at) {
        if (!tc_begin(a->focus)) { a->quitting = 1; return; }
        a->scroll = ui_min(ui_max_scroll(a), a->scroll);
        tui_draw(a);
        tc_present();
        a->dirty = 0;
        a->repaint_at = a->now + (a->reduced ? 140 : 33);
    }
    a->now = tc_now();
    delay = a->now < a->repaint_at ? a->repaint_at - a->now : 0;
    if (a->reached_end && a->finish_at > a->now && a->finish_at - a->now < delay) { delay = a->finish_at - a->now; }
    event = tc_wait((unsigned)delay);
    a->now = tc_now();
    if (event.kind != TC_IDLE) { a->dirty = 1; }
    if (event.kind == TC_STOP) { a->quitting = 1; }
    else if (event.kind == TC_KEY) { keyboard(a, event); }
    else if (event.kind == TC_CLICK) {
        if (a->view == V_INTRO) { go_home(a); return; }
        if (a->view == V_EXIT) { a->quitting = 1; return; }
        if (a->reached_end && (event.target == A_SUBMIT || event.target == A_ADVANCE)) { update_round_result(a); return; }
        if (a->reached_end) { return; }
        a->focus = event.target;
        run_action(a, event.target);
    } else if (event.kind == TC_SCROLL) { scroll_page(a, event.scroll); }
}

static void classic_write(void *context, const char *line)
{
    TuiApp *a = (TuiApp *)context;
    ClassicRound *r = &a->classic;
    const char *p;
    int result;
    if ((p = strstr(line, "正确答案是: ")) != NULL) {
        snprintf(r->secret, sizeof(r->secret), "%.3s", p + strlen("正确答案是: "));
    }
    if ((p = strstr(line, "你的得分是: ")) != NULL) {
        if (sscanf(p, "你的得分是: %d", &result) == 1) { r->score = result; }
    }
    if (strstr(line, "猜对了！")) {
        r->won = 1;
        if (a->mode == MODE_DECIMAL) { snprintf(r->secret, sizeof(r->secret), "%s", r->entry); }
    } else if (strstr(line, "太大了！")) {
        r->previous = -1;
        mark_signal(a, "太大了 · 往小一点猜", TC_CYAN);
        sound_play(FX_MISS);
    } else if (strstr(line, "太小了！")) {
        r->previous = 1;
        mark_signal(a, "太小了 · 往大一点猜", TC_CYAN);
        sound_play(FX_MISS);
    } else if ((p = strstr(line, "你有 ")) && sscanf(p, "你有 %d", &result) == 1) {
        r->exact = result;
        snprintf(a->signal, sizeof(a->signal), "位置和值均正确：%d 位", result);
        a->impact_at = a->now;
        a->signal_color = result ? TC_LILAC : TC_MUTED;
        sound_play(result ? FX_MATCH : FX_MISS);
    }
    if (r->pending && (r->won || r->previous || r->exact >= 0)) {
        int index = r->count;
        if (index == HISTORY_MAX) {
            memmove(r->log, r->log + 1, (HISTORY_MAX - 1) * sizeof(r->log[0]));
            memmove(r->log_info, r->log_info + 1, (HISTORY_MAX - 1) * sizeof(r->log_info[0]));
            index--;
        } else { r->count++; }
        memcpy(r->log[index], r->entry, sizeof(r->entry));
        r->log_info[index] = r->won ? 3 : a->mode == MODE_DECIMAL ? r->previous : r->exact;
        r->pending = 0;
    }
}

static int classic_read(void *context, int is_hex, char guess[4])
{
    TuiApp *a = (TuiApp *)context;
    (void)is_hex;
    a->classic.ready = 0;
    a->dirty = 1;
    while (!a->classic.ready && !a->quitting && !a->classic.cancelled) { app_step(a); }
    if (a->quitting || a->classic.cancelled) { return 0; }
    memset(guess, 0, 4);
    memcpy(guess, a->input, (size_t)a->input_length);
    memcpy(a->classic.entry, guess, 4);
    a->classic.used++;
    a->classic.previous = 0;
    a->classic.exact = -1;
    a->classic.pending = 1;
    a->input_length = 0;
    a->input[0] = '\0';
    return 1;
}

int tui_run(Profile *profile, int *profile_loaded, unsigned options)
{
    static TuiApp a;
    static const ClassicIO classic_io = { classic_write, classic_read };
    if (!tc_open()) { return 0; }
    memset(&a, 0, sizeof(a));
    a.profile = profile;
    a.profile_loaded = profile_loaded;
    a.now = tc_now();
    a.settings = load_settings();
    a.music_on = a.settings.music && !(options & TUI_MUTE);
    a.effects_on = a.settings.effects && !(options & TUI_MUTE);
    a.reduced = !a.settings.motion || (options & TUI_REDUCE_MOTION);
    report_app = &a;
    game_set_reporter(report_io);
    sound_open(a.settings.volume, a.music_on, a.effects_on);
    if (!sound_available()) { a.music_on = a.effects_on = 0; }
    sound_play(FX_BOOT);
    a.now = tc_now();
    if (a.reduced || (options & TUI_NO_INTRO)) { go_home(&a); }
    else { go_to(&a, V_INTRO, A_ADVANCE); }

    while (!a.quitting) {
        if (a.start_classic) {
            a.start_classic = 0;
            if (classic_run(a.mode == MODE_CLASSIC_HEX, &classic_io, &a) && !a.quitting) {
                a.now = tc_now();
                a.impact_at = a.now;
                go_to(&a, V_CLASSIC_END, A_REPLAY);
                sound_play(a.classic.won ? FX_WIN : FX_LOSE);
            }
        } else { app_step(&a); }
    }
    game_set_reporter(NULL);
    report_app = NULL;
    sound_close();
    tc_close();
    return 1;
}
#else
#include "tui_app.h"
int tui_run(Profile *profile, int *profile_loaded, unsigned options)
{
    (void)profile; (void)profile_loaded; (void)options;
    return 0;
}
#endif
