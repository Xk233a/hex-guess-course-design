#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "classic_bridge.h"
#include "storage.h"
#include "tui_app.h"
#include "tui_model.h"
#include "tui_terminal.h"
#include "tui_views.h"

#define INTRO_MS 2880u
#define END_BEAT 420u
#define EXIT_MS 460u
#define REPLAY_MS 1400u

static TuiApp *report_app;

static void enter_view(TuiApp *a, View view, int focus)
{
    if (a->view == V_PLAYBACK) { a->autoplay_at = 0; }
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
        a->scroll = back.scroll;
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
    /* Returning from a help/settings screen must not replay an old flash. */
    a->impact_at = 0;
    a->back[a->depth++] = (BackLink){ a->view, a->focus, a->scroll, a->opened_at };
    a->scroll = 0;
    enter_view(a, view, focus);
    return 1;
}

View tui_base_view(const TuiApp *a) { return a->depth ? a->back[0].view : a->view; }

const char *tui_mode_name(Mode mode)
{
    switch (mode) {
        case MODE_DAILY: return "每日挑战";
        case MODE_SPRINT: return "限时连胜";
        case MODE_LESSON: return "新手教学";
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
    if (a->name_stage == NAME_SLOT && a->slot_choice > 1) {
        static const char *const defaults[] = { "", "Player", "Player2", "Player3", "Player4" };
        return defaults[a->slot_choice];
    }
    return "Player";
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

static TuiSettings load_settings(int slot)
{
    TuiSettings settings = { 1, 1, 1, 70, 0, 1, 0 };
    char line[80], path[STORAGE_NAME];
    FILE *file;
    if (!slot) { return settings; }
    storage_name(path, slot, SETTINGS_FILE);
    file = storage_read(path);
    if (file) {
        while (fgets(line, sizeof(line), file)) {
            char field[32], tail;
            int value;
            if (sscanf(line, "%31[a-z]=%3d %c", field, &value, &tail) != 2 || value < 0 || value > 100) { continue; }
            if (!strcmp(field, "volume")) { settings.volume = value; }
            else if (value <= 2 && !strcmp(field, "theme")) { settings.theme = value; }
            else if (value <= 1 && !strcmp(field, "light")) { settings.light = value; }
            else if (value <= 1 && !strcmp(field, "flash")) { settings.flash = value; }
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
    char path[STORAGE_NAME];
    FILE *file;
    int ok;
    if (!a->profile->slot) { return 1; }
    storage_name(path, a->profile->slot, SETTINGS_FILE);
    file = storage_stage(path);
    if (file) {
        ok = fprintf(file, "version=3\nmusic=%d\neffects=%d\nmotion=%d\nvolume=%d\ntheme=%d\nflash=%d\nlight=%d\n",
                     a->settings.music, a->settings.effects, a->settings.motion, a->settings.volume,
                     a->settings.theme, a->settings.flash, a->settings.light) >= 0;
        if (storage_commit(path, file, ok)) { return 1; }
    }
    notify(a, "设置文件无法写入，本次调整仍然有效。", 1);
    return 0;
}

static void apply_preferences(TuiApp *a)
{
    a->settings = load_settings(a->profile->slot);
    a->music_on = a->settings.music && !(a->options & TUI_MUTE);
    a->effects_on = a->settings.effects && !(a->options & TUI_MUTE);
    a->reduced = !a->settings.motion || (a->options & TUI_REDUCE_MOTION);
    tc_theme(a->settings.theme, a->settings.light);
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
        case A_THEME: case A_THEME_BLUE: case A_THEME_MINT: case A_THEME_MONO:
            a->settings.theme = action == A_THEME ? (a->settings.theme + 1) % 3 : action - A_THEME_BLUE;
            tc_theme(a->settings.theme, a->settings.light);
            message = a->settings.theme == 1 ? "主题 · 青绿" : a->settings.theme ? "主题 · 黑白" : "主题 · 蓝紫";
            break;
        case A_TOGGLE_LIGHT: case A_NIGHT: case A_DAY:
            a->settings.light = action == A_TOGGLE_LIGHT ? !a->settings.light : action == A_DAY;
            tc_theme(a->settings.theme, a->settings.light);
            message = a->settings.light ? "已切换到白天模式" : "已切换到黑夜模式";
            break;
        case A_FLASH:
            a->settings.flash = !a->settings.flash;
            message = a->settings.flash ? "已允许闪烁" : "已关闭闪烁与粒子";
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

/* Keep the selected entry on the stack until play actually begins. */
static void menu_page(TuiApp *a, View view, int focus)
{
    if (a->view == view) { a->focus = focus; a->dirty = 1; }
    else if (a->view == V_HOME || a->view == V_SUBMENU || a->view == V_PROFILE) { overlay(a, view, focus); }
    else { go_to(a, view, focus); }
}

static void go_home(TuiApp *a)
{
    a->reached_end = 0;
    a->cue_at = 0;
    a->command_open = 0;
    go_to(a, V_HOME, A_PLAY_SOLO);
}

static int read_players(TuiApp *a)
{
    int i, others = 0;
    for (i = 0; i < PLAYER_SLOTS; ++i) {
        a->players_loaded[i] = profile_read(&a->players[i], i + 1);
        if (i && a->players_loaded[i]) { others++; }
    }
    return others;
}

static void startup(TuiApp *a)
{
    if (read_players(a)) {
        int i = 0;
        while (i < PLAYER_SLOTS - 1 && !a->players_loaded[i]) { i++; }
        go_to(a, V_PLAYERS, A_SLOT + i + 1);
    } else { go_home(a); }
}

static void switch_player(TuiApp *a, const Profile *player)
{
    *a->profile = *player;
    *a->profile_loaded = 1;
    apply_preferences(a);
    if (!sound_available()) { a->music_on = a->effects_on = 0; }
    sound_configure(a->settings.volume, a->music_on, a->effects_on);
    a->board_id = 0;
    go_home(a);
    notify(a, player->slot ? "已切换玩家与个人设置" : "访客模式 · 不写入任何文件", 0);
    sound_play(FX_SELECT);
}

static void select_slot(TuiApp *a, int slot)
{
    if (*a->profile_loaded && slot == a->profile->slot) { go_home(a); return; }
    if (!slot) {
        Profile guest;
        profile_read(&guest, 0);
        switch_player(a, &guest);
    } else if (a->players_loaded[slot - 1]) {
        switch_player(a, &a->players[slot - 1]);
    } else {
        a->slot_choice = slot;
        a->name_stage = NAME_SLOT;
        a->name[0] = 0;
        a->high_surrogate = 0;
        overlay(a, V_NAME, A_ADVANCE);
    }
}

int tui_can_save(const TuiApp *a)
{
    return a->profile->slot && (a->mode == MODE_SOLO || a->mode == MODE_ROUTE);
}

/* The face follows the last event. Only the accompanying light effect expires. */
static void react(TuiApp *a, ArenaReaction reaction)
{
    a->reaction = reaction;
    a->impact_at = reaction == REACT_IDLE || a->reduced || !a->settings.flash ? 0 : a->now;
}

int tui_input_slots(const TuiApp *a) { return a->mode == MODE_DECIMAL ? 1 : 3; }
int tui_draft_started(const TuiApp *a) { return strpbrk(a->draft.cells, HEX_POOL) != NULL; }
int tui_history_count(const TuiApp *a)
{
    return tui_base_view(a) == V_CLASSIC ? a->classic.count : a->game.history_count;
}

int tui_show_previous(const TuiApp *a)
{
    return a->feedback_on && !a->command_open && a->recalled_row < 0 && !tui_draft_started(a);
}

static void reset_draft(TuiApp *a)
{
    a->draft = (GuessDraft){ "___", 0 };
    a->before_recall = a->draft;
    a->recalled_row = -1;
}

static int draft_ready(const TuiApp *a)
{
    return strspn(a->draft.cells, HEX_POOL) >= (size_t)tui_input_slots(a);
}

static const char *checkpoint_draft(const TuiApp *a, char input[4])
{
    size_t length = strspn(a->draft.cells, HEX_POOL);
    strcpy(input, a->draft.cells);
    /* A contiguous draft fits the older format. Gaps need all three cells. */
    if (!strpbrk(input + length, HEX_POOL)) { input[length] = '\0'; }
    return input;
}

static void load_draft(TuiApp *a, const char *input)
{
    size_t length = strlen(input);
    const char *empty;
    memcpy(a->draft.cells, input, length);
    empty = strchr(a->draft.cells, '_');
    a->draft.cursor = empty ? (int)(empty - a->draft.cells) : tui_input_slots(a) - 1;
}

static void show_game(TuiApp *a, const Checkpoint *save)
{
    reset_draft(a);
    a->command[0] = a->signal[0] = '\0';
    a->command_open = a->command_length = 0;
    a->feedback_on = a->reached_end = 0;
    a->feedback = (GuessFeedback){ 0 };
    a->hint_position = -1;
    react(a, REACT_IDLE);
    a->cue_at = 0;
    a->new_achievements = a->board_saved = a->new_record = 0;
    a->signal_color = TC_MUTED;
    if (save) {
        a->game = save->round.game;
        a->difficulty = a->game.difficulty;
        a->game.start_time = time(NULL) - save->round.result.seconds;
        a->route = save->route;
        load_draft(a, save->input);
        if (a->game.attempts_used) {
            const ReplayStep *last = &a->game.steps[a->game.attempts_used - 1];
            /* Restore the expression with the saved marks, without a new effect or sound. */
            if (last->hint_position) {
                a->reaction = REACT_HINT;
            } else {
                memcpy(a->feedback.guess, last->guess, 4);
                memcpy(a->feedback.marks, last->marks, 4);
                a->feedback_on = 1;
                a->reaction = last->duplicate ? REACT_REPEAT :
                              strpbrk(last->marks, "+o") ? REACT_CLUE : REACT_MISS;
            }
        }
        snprintf(a->signal, sizeof(a->signal), "已恢复存档 · 已用 %d 秒 · F3 查看历史", save->round.result.seconds);
    }
    go_to(a, V_ARENA, A_SUBMIT);
}

static void begin_round(TuiApp *a)
{
    game_state_init(&a->game, a->difficulty);
    if (a->mode == MODE_DAILY) { daily_secret(a->day, a->game.secret); }
    else if (a->mode == MODE_LESSON) { strcpy(a->game.secret, "A3F"); }
    else { generate_secret(a->game.secret); }
    show_game(a, NULL);
}

static void open_saves(TuiApp *a)
{
    if (!a->profile->slot) { notify(a, "访客模式没有续玩存档。", 1); return; }
    a->save_state[0] = checkpoint_load(a->profile, PLAY_SOLO, &a->saves[0]);
    a->save_state[1] = checkpoint_load(a->profile, PLAY_ROUTE, &a->saves[1]);
    menu_page(a, V_RESUME, a->save_state[0] == 1 ? A_LOAD_SOLO : a->save_state[1] == 1 ? A_LOAD_ROUTE : A_BACK);
}

static void resume_saved(TuiApp *a, int route)
{
    PlayKind kind = route ? PLAY_ROUTE : PLAY_SOLO;
    Checkpoint save;
    if (checkpoint_load(a->profile, kind, &save) != 1) { open_saves(a); return; }
    if (!checkpoint_clear(a->profile, kind)) { return; }
    a->mode = route ? MODE_ROUTE : MODE_SOLO;
    a->route_stage = ROUTE_READY;
    show_game(a, &save);
    sound_play(FX_SELECT);
}

static void daily_checkpoint(TuiApp *a)
{
    if (a->mode == MODE_DAILY && !a->practice && a->profile->slot && a->game.attempts_used) {
        char input[4];
        checkpoint_store(a->profile, PLAY_DAILY, a->day, NULL, &a->game, checkpoint_draft(a, input));
    }
}

static void begin_daily(TuiApp *a)
{
    Checkpoint save;
    int found;
    a->day = daily_today();
    if (!daily_valid(a->day)) { notify(a, "无法读取系统日期。", 1); return; }
    a->practice = a->day <= a->profile->daily_date;
    if (!a->practice) {
        found = checkpoint_load(a->profile, PLAY_DAILY, &save);
        if (found < 0) { notify(a, "每日进度损坏或无法读取。", 1); return; }
        if (found && save.round.number == a->day) { show_game(a, &save); return; }
    }
    begin_round(a);
}

static void finish_sprint(TuiApp *a)
{
    a->new_record = a->sprint.score > a->profile->sprint_best;
    a->board_saved = sprint_finish(a->profile, &a->sprint);
    a->cue_at = a->reached_end = a->command_open = 0;
    reset_draft(a);
    react(a, a->sprint.wins ? REACT_WIN : REACT_LOSS);
    go_to(a, V_SPRINT_END, A_MENU);
    sound_play(a->sprint.wins ? FX_WIN : FX_LOSE);
}

static void begin_classic(TuiApp *a, Mode mode)
{
    a->mode = mode;
    memset(&a->classic, 0, sizeof(a->classic));
    a->classic.high = 9;
    react(a, REACT_IDLE);
    a->feedback_on = a->command_open = 0;
    a->cue_at = 0;
    a->signal[0] = '\0';
    reset_draft(a);
    a->signal_color = TC_MUTED;
    a->start_classic = 1;
    go_to(a, V_CLASSIC, A_SUBMIT);
}

static void start_selected_mode(TuiApp *a)
{
    if (a->mode == MODE_DUEL) {
        a->duel_edit = a->duel_series = 0;
        strcpy(a->duel_name[0], *a->profile_loaded ? a->profile->name : "玩家1");
        strcpy(a->duel_name[1], duel_guest_name(a->duel_name[0]));
        go_to(a, V_DUEL_INTRO, A_DUEL_START);
    } else if (a->mode == MODE_DAILY) {
        begin_daily(a);
    } else if (a->mode == MODE_SPRINT) {
        a->sprint = (Sprint){ .deadline = a->now + SPRINT_SECONDS * 1000u };
        begin_round(a);
    } else if (a->mode == MODE_ROUTE) {
        a->route = (Route){ .level = 1, .revives = 1 };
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
    if (a->mode == MODE_DUEL || (*a->profile_loaded && a->profile->name[0])) { start_selected_mode(a); }
    else {
        a->name_stage = NAME_PROFILE;
        a->name[0] = '\0';
        a->high_surrogate = 0;
        overlay(a, V_NAME, A_ADVANCE);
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
    if (a->view == V_NAME) { a->focus = A_ADVANCE; }
    else { a->notice_until = 0; }
    sound_play(FX_KEY);
}

/* The other card stays visible. An empty edit keeps the existing name. */
static void finish_edit(TuiApp *a, int save)
{
    if (a->duel_edit && save) {
        char *current = a->duel_name[a->duel_edit - 1];
        char clean[NAME_LEN];
        copy_clean_name(a->name, clean, sizeof(clean), current);
        strcpy(current, clean);
    }
    a->duel_edit = 0;
    a->notice_until = 0;
    a->high_surrogate = 0;
    a->name[0] = '\0';
    a->focus = A_DUEL_START;
}

static void edit_player(TuiApp *a, int player)
{
    if (a->duel_edit == player) { finish_edit(a, 1); sound_play(FX_SELECT); return; }
    finish_edit(a, 1);
    a->duel_edit = player;
    a->focus = player == 1 ? A_EDIT_P1 : A_EDIT_P2;
    sound_play(FX_MOVE);
}

static void start_duel(TuiApp *a)
{
    finish_edit(a, 1);
    if (string_equal_ignore_case(a->duel_name[0], a->duel_name[1])) {
        edit_player(a, 2);
        notify(a, "两位玩家的名字需要不同。", 1);
        sound_play(FX_ERROR);
        return;
    }
    /* Only a first visit can create an account. Renaming either card never
       renames an existing profile, and guest matches never create files. */
    if (!*a->profile_loaded && a->profile->slot) {
        Profile first = *a->profile;
        if (!profile_name_available(first.slot, a->duel_name[0])) {
            edit_player(a, 1);
            notify(a, "已有同名玩家，请更换 P1 的名字。", 1);
            return;
        }
        strcpy(first.name, a->duel_name[0]);
        if (!profile_save(&first)) { return; }
        *a->profile = first;
        *a->profile_loaded = 1;
    }
    duel_begin(&a->match, a->duel_series);
    a->duel_turn = duel_first(&a->match);
    begin_round(a);
    sound_play(FX_SELECT);
}

static void submit_name(TuiApp *a)
{
    char name[NAME_LEN];
    copy_clean_name(a->name, name, sizeof(name), tui_name_default(a));
    if (string_equal_ignore_case(name, "MENU")) { go_home(a); return; }
    sound_play(FX_SELECT);
    if (!profile_name_available(a->name_stage == NAME_SLOT ? a->slot_choice : a->profile->slot, name)) {
        notify(a, "已有同名玩家，请换一个名字。", 1);
        return;
    }
    if (a->name_stage == NAME_SLOT) {
        Profile next;
        if (profile_read(&next, a->slot_choice)) {
            notify(a, "该位置已有档案，请返回重新选择。", 1);
            return;
        }
        strcpy(next.name, name);
        if (profile_save(&next)) { switch_player(a, &next); }
    } else {
        snprintf(a->profile->name, sizeof(a->profile->name), "%s", name);
        *a->profile_loaded = 1;
        profile_save(a->profile);
        start_selected_mode(a);
    }
}

static void route_finish(TuiApp *a)
{
    ScoreEntry entry;
    a->new_achievements |= grant_achievement(a->profile, ACH_CHALLENGE);
    memset(&entry, 0, sizeof(entry));
    snprintf(entry.name, sizeof(entry.name), "%s", a->profile->name);
    format_mode_label(entry.mode, "闯关三关", a->difficulty);
    entry.score = a->route.score;
    entry.attempts = a->route.attempts;
    entry.hints = a->route.hints;
    entry.duplicates = a->route.duplicates;
    entry.seconds = a->route.seconds;
    a->board_saved = a->profile->slot && leaderboard_add(&entry);
    a->route_stage = ROUTE_CLEARED;
}

static void route_continue(TuiApp *a)
{
    if (a->route_stage == ROUTE_READY) { begin_round(a); }
    else { go_home(a); }
}

static void update_round_result(TuiApp *a)
{
    Replay saved;
    a->cue_at = 0;
    a->reached_end = 0;
    if (a->mode == MODE_DUEL) {
        int ix = a->duel_turn;
        DuelMatch *match = &a->match;
        replay_capture(&match->turns[ix], &a->game, &a->result, a->duel_name[ix],
                       match->target == 2 ? PLAY_SERIES : PLAY_DUEL, match->completed + 1);
        if (ix == duel_first(match)) {
            /* No previous guesses, notices, selection, or pending input on the handoff. */
            a->notice_until = 0;
            a->signal[0] = '\0';
            reset_draft(a);
            a->feedback_on = a->new_achievements = 0;
            react(a, REACT_IDLE);
            a->feedback = (GuessFeedback){ 0 };
            memset(&a->game, 0, sizeof(a->game));
            tc_clear_private();
            go_to(a, V_HANDOFF, A_ADVANCE);
            sound_play(FX_HANDOFF);
        } else {
            a->new_achievements = duel_finish_pair(match, a->profile);
            go_to(a, V_DUEL_END, duel_complete(match) ? A_REPLAY : A_NEXT_PAIR);
            sound_play(match->last_winner ? FX_WIN : FX_SELECT);
        }
        return;
    }

    a->new_record = a->result.score > a->profile->best_score;
    if (a->mode == MODE_LESSON) {
        a->new_record = 0;
        go_to(a, V_ROUND, A_MENU);
        sound_play(FX_WIN);
        return;
    }
    if (a->mode == MODE_DAILY) {
        if (daily_finish(a->profile, a->day, &a->result, &a->new_achievements)) {
            if (profile_save(a->profile)) { checkpoint_clear(a->profile, PLAY_DAILY); }
            replay_capture(&saved, &a->game, &a->result, a->profile->name, PLAY_DAILY, a->day);
            if (a->profile->slot) { replay_store(&saved, 1); }
        } else { a->new_record = 0; }
        go_to(a, V_ROUND, A_MENU);
        sound_play(a->result.won ? FX_WIN : FX_LOSE);
        return;
    }
    if (a->mode == MODE_SPRINT) {
        int bonus = sprint_round(&a->sprint, &a->result);
        replay_capture(&saved, &a->game, &a->result, a->profile->name, PLAY_SPRINT, a->sprint.rounds);
        apply_round_to_profile(a->profile, &a->result, 0);
        if (a->profile->slot) {
            profile_save(a->profile);
            replay_store(&saved, 1);
        }
        begin_round(a);
        react(a, saved.result.won ? REACT_WIN : REACT_LOSS);
        if (saved.result.won) {
            snprintf(a->signal, sizeof(a->signal), "破译 +%d  连胜 +%d  继续！", saved.result.score, bonus);
            a->signal_color = TC_MINT;
        } else {
            snprintf(a->signal, sizeof(a->signal), "上题 %s · 连胜中断，再试一题", saved.game.secret);
            a->signal_color = TC_DANGER;
        }
        sound_play(saved.result.won ? FX_MATCH : FX_MISS);
        return;
    }
    replay_capture(&saved, &a->game, &a->result, a->profile->name,
                   a->mode == MODE_ROUTE ? PLAY_ROUTE : PLAY_SOLO, a->mode == MODE_ROUTE ? a->route.level : 1);
    if (a->profile->slot) { replay_store(&saved, 1); }
    a->new_achievements = apply_round_to_profile(a->profile, &a->result, 0);
    if (a->mode == MODE_SOLO) {
        a->board_saved = a->profile->slot && leaderboard_add_round(a->profile->name, &a->result, difficulty_name(a->difficulty));
    } else {
        route_add(&a->route, &a->result);
        if (a->route.level == 3 && a->result.won) { route_finish(a); }
    }
    profile_save(a->profile);
    go_to(a, V_ROUND, a->mode == MODE_SOLO ? A_REPLAY : a->result.won ? A_ADVANCE : a->route.revives ? A_REVIVE : A_MENU);
    sound_play(a->result.won ? FX_WIN : FX_LOSE);
}

static void mark_finished(TuiApp *a, int won)
{
    a->result = calculate_round_result(&a->game, won, 0, (int)difftime(time(NULL), a->game.start_time));
    a->reached_end = 1;
    react(a, won ? REACT_WIN : REACT_LOSS);
    a->finish_at = a->now + (a->reduced ? 0 : END_BEAT);
    /* Clear the first player's screen immediately, even with animations on. */
    if (a->reduced || a->mode == MODE_SPRINT || (a->mode == MODE_DUEL && a->duel_turn == duel_first(&a->match))) {
        update_round_result(a);
    }
}

static void mark_signal(TuiApp *a, const char *text, int color, ArenaReaction reaction)
{
    snprintf(a->signal, sizeof(a->signal), "%s", text);
    a->signal_color = color;
    react(a, reaction);
}

static void reject_input(TuiApp *a, const char *text)
{
    a->cue_at = 0;
    a->hint_position = -1;
    a->feedback_on = 0;
    mark_signal(a, text, TC_DANGER, REACT_INVALID);
    if (a->mode == MODE_LESSON) { notify(a, text, 1); }
    sound_play(FX_ERROR);
}

static void give_hint(TuiApp *a)
{
    char shown, message[128];
    int position;
    if (a->reached_end) { return; }
    if (a->mode == MODE_LESSON && !lesson_accepts(a->game.attempts_used, "HINT")) {
        reject_input(a, "请先按教学提示输入示例。");
        return;
    }
    if (reveal_next_hint(&a->game, &position, &shown)) {
        a->cue_at = 0;
        if (a->mode == MODE_LESSON) { a->notice_until = 0; }
        a->hint_position = position;
        a->feedback_on = 0;
        snprintf(message, sizeof(message), "已揭示第 %d 位：%c   ·   消耗 1 次机会", position + 1, shown);
        mark_signal(a, message, TC_LILAC, REACT_HINT);
        sound_play(FX_HINT);
        if (a->game.attempts_used >= a->game.max_attempts) { mark_finished(a, 0); }
        else { daily_checkpoint(a); }
    } else if (a->game.hints_left) {
        reject_input(a, "三位均已知 · 请提交完整密码 · 机会不变");
    } else {
        reject_input(a, a->game.max_hints ? "提示已用完 · 机会不变" : "困难模式不提供提示 · 机会不变");
    }
}

static void submit_expert(TuiApp *a)
{
    char message[128];
    ArenaReaction reaction;
    if (a->reached_end) { update_round_result(a); return; }
    if (a->mode == MODE_LESSON && !lesson_accepts(a->game.attempts_used, a->draft.cells)) {
        reset_draft(a);
        reject_input(a, "按示例再试一次，不消耗机会。");
        return;
    }
    if (!draft_ready(a)) {
        reject_input(a, "请输入完整的 3 位密码 · 机会不变");
        return;
    }
    a->hint_position = -1;
    a->feedback = game_submit_guess(&a->game, a->draft.cells);
    if (a->feedback.validation != VALID_OK) {
        if (a->feedback.validation == VALID_LENGTH) { reject_input(a, "请输入完整的 3 位密码 · 机会不变"); }
        else if (a->feedback.validation == VALID_DUPLICATE) { reject_input(a, "三位字符必须互不相同 · 机会不变"); }
        else { reject_input(a, "请选择 0–9 或 A–F · 机会不变"); }
        return;
    }
    reset_draft(a);
    a->scroll = 0;
    a->feedback_on = 1;
    if (a->feedback.duplicate) {
        snprintf(message, sizeof(message), "%s 已猜过 · 用 1 次机会，扣 3 分", a->feedback.guess);
    } else {
        snprintf(message, sizeof(message), "%d 位正确 · %d 位错位", a->feedback.exact, a->feedback.partial);
    }
    if (a->mode == MODE_LESSON) { a->notice_until = 0; }
    reaction = a->feedback.won ? REACT_WIN : a->feedback.duplicate ? REACT_REPEAT :
               (a->feedback.exact || a->feedback.partial) ? REACT_CLUE : REACT_MISS;
    mark_signal(a, message, reaction == REACT_WIN ? TC_MINT : reaction == REACT_CLUE ? TC_LILAC : TC_DANGER, reaction);
    sound_play(FX_SEND);
    a->cue_at = a->now + 125;
    a->next_cue = reaction == REACT_REPEAT ? FX_ERROR : reaction == REACT_MISS ? FX_MISS : FX_MATCH;
    if (a->feedback.won || a->game.attempts_used >= a->game.max_attempts) { mark_finished(a, a->feedback.won); }
    else { daily_checkpoint(a); }
}

static void enter_digit(TuiApp *a, int digit)
{
    int slots = tui_input_slots(a), i;
    if (a->reached_end || digit < 0 || digit >= 16 || (slots == 1 && digit >= 10)) { return; }
    a->command_open = 0;
    a->draft.cells[a->draft.cursor] = HEX_POOL[digit];
    /* Advance to the next vacant cell. With a full draft, editing is deliberate. */
    for (i = 1; i < slots; i++) {
        int next = (a->draft.cursor + i) % slots;
        if (a->draft.cells[next] == '_') { a->draft.cursor = next; break; }
    }
    a->focus = A_SUBMIT;
    sound_play(FX_KEY);
}

static void restore_draft(TuiApp *a)
{
    if (a->recalled_row < 0 || a->command_open || a->reached_end) { return; }
    a->draft = a->before_recall;
    a->recalled_row = -1;
    a->scroll = 0;
    a->focus = A_SUBMIT;
    sound_play(FX_BACK);
}

/* The F3 list counts from the top, the live panel counts back from the
   latest turn. Fit the same absolute history index into either viewport. */
static void keep_guess_visible(TuiApp *a, int index)
{
    int limit = ui_max_scroll(a);
    int count = tui_history_count(a);
    int first = a->view == V_STATUS ? a->scroll : limit - a->scroll;
    int capacity = count - limit;
    first = ui_max(index + 1 - capacity, ui_min(first, index));
    a->scroll = a->view == V_STATUS ? first : limit - first;
}

static void recall_guess(TuiApp *a, int index)
{
    int classic = tui_base_view(a) == V_CLASSIC;
    int count = tui_history_count(a);
    const char *guess;
    if (index < 0 || index >= count || a->reached_end || (a->command_open && a->view != V_STATUS)) { return; }
    guess = classic ? a->classic.log[index] : a->game.history[index];
    /* F3 can be opened through a stack of help, settings and table pages. */
    while (a->depth) { pop_view(a); }
    a->command_open = 0;
    if (a->recalled_row < 0) { a->before_recall = a->draft; }
    a->recalled_row = index;
    a->draft = (GuessDraft){ "___", 0 };
    memcpy(a->draft.cells, guess, (size_t)tui_input_slots(a));
    a->draft.cursor = tui_input_slots(a) - 1;
    keep_guess_visible(a, index);
    a->focus = A_SUBMIT;
    sound_play(FX_KEY);
}

static void select_cell(TuiApp *a, int position)
{
    if (a->command_open || a->reached_end) { return; }
    position = ui_min(tui_input_slots(a) - 1, ui_max(0, position));
    /* The large tiles can show the last result. Selecting a tile in that
       preview keeps its neighbours, while typing starts a fresh guess. */
    if (tui_show_previous(a)) {
        int index = tui_history_count(a) - 1;
        /* Repeated guesses are shown in the tiles but have no new history row. */
        if (a->view == V_ARENA) {
            while (index >= 0 && strcmp(a->game.history[index], a->feedback.guess)) { --index; }
        }
        recall_guess(a, index);
    }
    else if (position != a->draft.cursor) { sound_play(FX_MOVE); }
    a->draft.cursor = position;
    a->focus = A_SUBMIT;
}

static void erase_cell(TuiApp *a)
{
    int i = a->draft.cursor, slots = tui_input_slots(a);
    if (!tui_draft_started(a)) { a->feedback_on = 0; return; }
    /* Entry wraps when the user starts at the last tile, so backspace must too. */
    while (a->draft.cells[i] == '_') { i = (i + slots - 1) % slots; }
    a->draft.cells[i] = '_';
    a->draft.cursor = i;
    a->feedback_on = 0;
}

static void confirm_screen(TuiApp *a, ConfirmType reason)
{
    a->confirm = reason;
    overlay(a, V_CONFIRM, A_CANCEL);
    sound_play(FX_SELECT);
}

static void abandon(TuiApp *a)
{
    if (a->mode == MODE_SPRINT) { finish_sprint(a); return; }
    daily_checkpoint(a);
    if (tui_base_view(a) == V_CLASSIC) { a->classic.cancelled = 1; }
    if (a->mode == MODE_DUEL) {
        memset(&a->match, 0, sizeof(a->match));
        tc_clear_private();
        notify(a, "本局未保存，已完成的对局仍保留。", 0);
    }
    go_home(a);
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
        if (a->command_open) { a->command_open = 0; a->focus = A_SUBMIT; return; }
        confirm_screen(a, CONFIRM_ABANDON);
        return;
    }
    if (a->view == V_HANDOFF) { confirm_screen(a, CONFIRM_HANDOFF); return; }
    if (a->view == V_EXIT) { a->quitting = 1; return; }
    go_home(a);
    sound_play(FX_BACK);
}

static void select_record(TuiApp *a, int index)
{
    if (!a->replay_count) { return; }
    int capacity = a->replay_count - ui_max_scroll(a);
    index = ui_min(a->replay_count - 1, ui_max(0, index));
    a->focus = A_RECORD + index;
    if (index < a->scroll) { a->scroll = index; }
    if (index >= a->scroll + capacity) { a->scroll = index - capacity + 1; }
}

static void set_replay_step(TuiApp *a, int step)
{
    int last = a->archive[a->replay_index].game.attempts_used - 1;
    a->replay_step = ui_min(last, ui_max(0, step));
    if (a->replay_step == last) {
        a->autoplay_at = 0;
        if (a->focus == A_NEXT_STEP || a->focus == A_AUTOPLAY) { a->focus = A_BACK; }
    } else if (a->focus == A_BACK || (!a->replay_step && a->focus == A_PREV_STEP)) {
        a->focus = A_NEXT_STEP;
    }
    a->dirty = 1;
    sound_play(FX_MOVE);
}

static void scroll_page(TuiApp *a, int by)
{
    if (a->view == V_ARCHIVE && a->replay_count) {
        int index = a->focus >= A_RECORD ? a->focus - A_RECORD : a->scroll;
        int limit = ui_max_scroll(a);
        /* The wheel and scroll buttons move the viewport as well as the cursor. */
        a->scroll = ui_min(limit, ui_max(0, a->scroll + by));
        select_record(a, index + by);
        return;
    }
    if (a->view == V_PLAYBACK) {
        a->autoplay_at = 0;
        set_replay_step(a, a->replay_step + by);
        return;
    }
    /* In the arena the bottom (latest guess) is the default viewport. */
    a->scroll += a->view == V_ARENA || a->view == V_CLASSIC ? -by : by;
    a->scroll = ui_min(ui_max_scroll(a), ui_max(0, a->scroll));
    if (a->focus >= A_GUESS_ROW && a->focus < A_GUESS_ROW + HISTORY_MAX) {
        a->focus = a->view == V_STATUS ? A_BACK : A_SUBMIT;
    }
}

static void open_leaders(TuiApp *a)
{
    leaderboard_load(&a->scores);
    if (!a->scores.groups[a->board_id].count) {
        int i;
        a->board_id = SOLO_EASY;
        for (i = 0; i < BOARD_COUNT; i++) {
            if (a->scores.groups[i].count) { a->board_id = i; break; }
        }
    }
    menu_page(a, V_LEADERS, A_ARCHIVE);
}

static void open_daily(TuiApp *a)
{
    a->mode = MODE_DAILY;
    a->day = daily_today();
    read_players(a);
    a->save_state[0] = checkpoint_load(a->profile, PLAY_DAILY, &a->saves[0]);
    menu_page(a, V_DAILY, A_START);
}

static void save_round(TuiApp *a, int allow_replace)
{
    PlayKind kind = a->mode == MODE_ROUTE ? PLAY_ROUTE : PLAY_SOLO;
    Checkpoint old;
    char input[4];
    if (!tui_can_save(a) || a->reached_end) {
        notify(a, "仅本地玩家的单局和三关支持存档。", 1);
        return;
    }
    if (!allow_replace && checkpoint_load(a->profile, kind, &old)) {
        if (a->view == V_CONFIRM) { pop_view(a); }
        confirm_screen(a, CONFIRM_SAVE);
        return;
    }
    if (!checkpoint_store(a->profile, kind, 0, &a->route, &a->game, checkpoint_draft(a, input))) { return; }
    go_home(a);
    notify(a, "进度已保存 · 按 C 续玩", 0);
    sound_play(FX_SELECT);
}

static void restart_round(TuiApp *a, int ask)
{
    if (a->mode == MODE_DAILY || a->mode == MODE_SPRINT) {
        notify(a, "挑战中不能重开，机会不变。", 1);
    } else if (ask) { confirm_screen(a, CONFIRM_RESTART); }
    else { begin_round(a); sound_play(FX_SELECT); }
}

static void run_action(TuiApp *a, int action);

const char *const tui_commands[CMD_COUNT] = {
    "HINT", "HELP", "TABLE", "SAVE", "STATUS", "RESTART", "MENU", "END"
};

static void submit_command(TuiApp *a)
{
    a->command_open = 0;
    a->focus = A_SUBMIT;
    if (strcmp(a->command, tui_commands[CMD_HINT]) == 0) { give_hint(a); }
    else if (strcmp(a->command, tui_commands[CMD_HELP]) == 0) { run_action(a, A_HELP); }
    else if (strcmp(a->command, tui_commands[CMD_TABLE]) == 0) { run_action(a, A_TABLE); }
    else if (strcmp(a->command, tui_commands[CMD_STATUS]) == 0) { run_action(a, A_STATUS); }
    else if (strcmp(a->command, tui_commands[CMD_RESTART]) == 0) { restart_round(a, 0); }
    else if (strcmp(a->command, tui_commands[CMD_SAVE]) == 0) { save_round(a, 0); }
    else if (a->mode == MODE_SPRINT && !strcmp(a->command, tui_commands[CMD_END])) { finish_sprint(a); }
    else if (strcmp(a->command, tui_commands[CMD_MENU]) == 0) { abandon(a); }
    else if (a->command_length) { reject_input(a, "指令无效，F1 查看说明。"); }
}

static void primary_action(TuiApp *a)
{
    switch (a->view) {
        case V_NAME: submit_name(a); return;
        case V_ROUTE: route_continue(a); break;
        case V_ROUND:
            if (a->mode == MODE_ROUTE && a->result.won) {
                if (a->route.level == 3) { go_to(a, V_ROUTE, A_ADVANCE); break; }
                a->route.level++;
                begin_round(a);
            } else { go_home(a); }
            break;
        case V_HANDOFF:
            tc_clear_private();
            a->duel_turn = 1 - duel_first(&a->match);
            begin_round(a);
            sound_play(FX_HANDOFF);
            return;
        default: go_home(a); break;
    }
    sound_play(FX_SELECT);
}

static void run_action(TuiApp *a, int action)
{
    if (a->view == V_ARENA && a->command_open && action >= A_PICK_COMMAND && action < A_PICK_COMMAND + CMD_COUNT) {
        /* Picking a command only edits the field. MENU and RESTART still need confirmation. */
        const char *value = tui_commands[action - A_PICK_COMMAND];
        a->command_length = snprintf(a->command, sizeof(a->command), "%s", value);
        a->focus = A_SUBMIT;
        sound_play(FX_KEY);
        return;
    }
    if (action >= A_DIGIT && action < A_DIGIT + 16 && (a->view == V_ARENA || a->view == V_CLASSIC)) {
        enter_digit(a, action - A_DIGIT);
        return;
    }
    if (action >= A_CELL && action < A_CELL + tui_input_slots(a) &&
        (a->view == V_ARENA || a->view == V_CLASSIC)) {
        select_cell(a, action - A_CELL);
        return;
    }
    if (action >= A_GUESS_ROW && action < A_GUESS_ROW + HISTORY_MAX &&
        (a->view == V_ARENA || a->view == V_CLASSIC || a->view == V_STATUS)) {
        recall_guess(a, action - A_GUESS_ROW);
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
    if (a->view == V_ARCHIVE && action >= A_RECORD && action < A_RECORD + a->replay_count) {
        a->replay_index = action - A_RECORD;
        a->replay_step = 0;
        a->autoplay_at = 0;
        overlay(a, V_PLAYBACK, a->archive[a->replay_index].game.attempts_used > 1 ? A_NEXT_STEP : A_BACK);
        sound_play(FX_SELECT);
        return;
    }
    if (a->view == V_PLAYERS && action >= A_SLOT && action <= A_SLOT + PLAYER_SLOTS) {
        select_slot(a, action - A_SLOT);
        return;
    }
    switch (action) {
        case A_EXIT_NOW: quit(a); break;
        case A_PLAY_DECIMAL: case A_PLAY_HEX:
            sound_play(FX_SELECT);
            begin_classic(a, action == A_PLAY_DECIMAL ? MODE_DECIMAL : MODE_CLASSIC_HEX);
            break;
        case A_PLAY_SOLO: case A_PLAY_ROUTE: case A_PLAY_DUEL:
            a->mode = action == A_PLAY_SOLO ? MODE_SOLO : action == A_PLAY_ROUTE ? MODE_ROUTE : MODE_DUEL;
            menu_page(a, V_DIFFICULTY, A_EASY);
            sound_play(FX_SELECT);
            break;
        case A_LEADERS: open_leaders(a); sound_play(FX_SELECT); break;
        case A_PROFILE: menu_page(a, V_PROFILE, A_BACK); sound_play(FX_SELECT); break;
        case A_MORE: case A_STATS: case A_GUIDE:
            a->submenu = action;
            overlay(a, V_SUBMENU, ui_menu_key(action, '1'));
            sound_play(FX_SELECT);
            break;
        case A_PLAYER_LINK: case A_PLAYERS:
            read_players(a);
            menu_page(a, V_PLAYERS, A_SLOT + a->profile->slot);
            break;
        case A_RESUME: open_saves(a); break;
        case A_LOAD_SOLO: case A_LOAD_ROUTE:
            if (a->view == V_RESUME) { resume_saved(a, action == A_LOAD_ROUTE); }
            break;
        case A_DAILY: open_daily(a); break;
        case A_SPRINT: a->mode = MODE_SPRINT; menu_page(a, V_SPRINT, A_START); break;
        case A_START: set_difficulty(a, DIFFICULTY_EASY); break;
        case A_LESSON:
            a->mode = MODE_LESSON;
            a->difficulty = DIFFICULTY_EASY;
            begin_round(a);
            break;
        case A_SAVE: save_round(a, 0); break;
        case A_FINISH: confirm_screen(a, CONFIRM_ABANDON); break;
        case A_EDIT_P1: case A_EDIT_P2: edit_player(a, action == A_EDIT_P1 ? 1 : 2); break;
        case A_DUEL_START: start_duel(a); break;
        case A_SINGLE: case A_SERIES:
            finish_edit(a, 1);
            a->duel_series = action == A_SERIES;
            sound_play(FX_SELECT);
            break;
        case A_NEXT_PAIR:
            a->duel_turn = duel_first(&a->match);
            tc_clear_private();
            begin_round(a);
            sound_play(FX_HANDOFF);
            break;
        case A_PREV_BOARD: case A_NEXT_BOARD: {
            int groups = a->scores.groups[BOARD_LEGACY].count ? BOARD_COUNT : BOARD_LEGACY;
            a->board_id = (a->board_id + groups + (action == A_NEXT_BOARD ? 1 : -1)) % groups;
            a->scroll = 0;
            sound_play(FX_MOVE);
            break;
        }
        case A_ARCHIVE:
            a->replay_count = ui_max(0, replay_load(a->archive));
            overlay(a, V_ARCHIVE, a->replay_count ? A_RECORD : A_BACK);
            sound_play(FX_SELECT);
            break;
        case A_PREV_STEP: case A_NEXT_STEP:
            scroll_page(a, action == A_NEXT_STEP ? 1 : -1);
            break;
        case A_AUTOPLAY:
            if (a->autoplay_at) { a->autoplay_at = 0; }
            else if (a->archive[a->replay_index].game.attempts_used > 1) {
                if (a->replay_step + 1 == a->archive[a->replay_index].game.attempts_used) {
                    set_replay_step(a, 0);
                }
                a->autoplay_at = a->now + REPLAY_MS;
                a->focus = A_AUTOPLAY;
            }
            break;
        case A_BACK: case A_CANCEL: back_action(a); break;
        case A_ADVANCE: primary_action(a); break;
        case A_MENU:
            if (a->view == V_ROUND && a->mode == MODE_ROUTE && !a->result.won) {
                a->route_stage = ROUTE_FAILED;
                go_to(a, V_ROUTE, A_ADVANCE);
            } else { go_home(a); }
            break;
        case A_QUIT: confirm_screen(a, CONFIRM_EXIT); break;
        case A_RESTART: restart_round(a, 1); break;
        case A_REPLAY:
            if (a->view == V_CLASSIC_END) { begin_classic(a, a->mode); }
            else if (a->view == V_DUEL_END) { go_to(a, V_DUEL_INTRO, A_DUEL_START); }
            else if (a->view == V_ROUND) { begin_round(a); }
            sound_play(FX_SELECT);
            break;
        case A_REVIVE:
            if (a->view == V_ROUND && a->route.revives > 0) {
                a->route.revives--;
                begin_round(a);
                notify(a, "复活币已使用 · 重试当前关", 0);
                sound_play(FX_REVIVE);
            }
            break;
        case A_HELP: a->help_tab = 0; overlay(a, V_HELP, A_TAB); sound_play(FX_SELECT); break;
        case A_TABLE:
            if (a->view == V_SUBMENU) { a->table_hex = 0; }
            overlay(a, V_TABLE, A_BACK);
            sound_play(FX_SELECT);
            break;
        case A_TABLE_INSERT:
            while (a->depth) { pop_view(a); }
            if (a->view == V_ARENA || a->view == V_CLASSIC) { enter_digit(a, a->table_hex); }
            break;
        case A_STATUS: case A_HISTORY_OPEN:
            if (tui_base_view(a) == V_ARENA || tui_base_view(a) == V_CLASSIC) {
                if (overlay(a, V_STATUS, A_BACK) && a->view == V_STATUS) {
                    a->scroll = ui_max_scroll(a);
                }
                sound_play(FX_SELECT);
            }
            break;
        case A_SETTINGS: overlay(a, V_SETTINGS, A_MUSIC); sound_play(FX_SELECT); break;
        case A_MUSIC: case A_EFFECTS: case A_MOTION: case A_VOL_DOWN: case A_VOL_UP: case A_FLASH:
        case A_TOGGLE_LIGHT: case A_NIGHT: case A_DAY:
        case A_THEME: case A_THEME_BLUE: case A_THEME_MINT: case A_THEME_MONO:
            change_settings(a, action);
            break;
        case A_CONFIRM:
            if (a->confirm == CONFIRM_EXIT) { quit(a); }
            else if (a->confirm == CONFIRM_RESTART) { restart_round(a, 0); }
            else if (a->confirm == CONFIRM_SAVE) { save_round(a, 1); }
            else { abandon(a); }
            break;
        case A_GREET: a->greet_at = a->now; notify(a, "今天也一起破译吧！", 0); sound_play(FX_HINT); break;
        case A_EASY: set_difficulty(a, DIFFICULTY_EASY); break;
        case A_HARD: set_difficulty(a, DIFFICULTY_HARD); break;
        case A_SUBMIT:
            if (a->view == V_CLASSIC) {
                int required = a->mode == MODE_DECIMAL ? 1 : 3;
                if (draft_ready(a)) { a->classic.ready = 1; sound_play(FX_SEND); }
                else { reject_input(a, required == 1 ? "请选择一个数字" : "需要输入三位十六进制字符"); }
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
            } else { erase_cell(a); }
            a->focus = A_SUBMIT;
            sound_play(FX_BACK);
            break;
        case A_CLEAR:
            if (a->reached_end) { break; }
            if (a->command_open) {
                a->command_length = 0;
                a->command[0] = '\0';
            } else {
                reset_draft(a);
                a->feedback_on = 0;
            }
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
        case A_RESTORE_DRAFT: restore_draft(a); break;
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
    if (a->view == V_INTRO) { startup(a); return; }
    if (a->view == V_EXIT) { a->quitting = 1; return; }
    switch (key) {
        case VK_F1: run_action(a, A_HELP); return;
        case VK_F2: run_action(a, A_TABLE); return;
        case VK_F3: run_action(a, A_STATUS); return;
        case VK_F4: if (a->view == V_ARENA) { run_action(a, A_HINT); } return;
        case VK_F5: if (a->view == V_ARENA && !a->reached_end) { run_action(a, A_RESTART); } return;
        case VK_F6: if (a->view == V_ARENA && !a->reached_end) { run_action(a, A_SAVE); } return;
        case VK_F7: run_action(a, A_MOTION); return;
        case VK_F8: run_action(a, A_MUSIC); return;
        case VK_F9: run_action(a, A_EFFECTS); return;
        case VK_F10: run_action(a, A_SETTINGS); return;
        case VK_ESCAPE:
            if (a->view == V_DUEL_INTRO && a->duel_edit) { finish_edit(a, 0); sound_play(FX_BACK); }
            else { back_action(a); }
            return;
        default: break;
    }

    if (a->view == V_DUEL_INTRO && key == VK_TAB) {
        edit_player(a, a->duel_edit ? 3 - a->duel_edit : event.shift ? 2 : 1);
        return;
    }
    if (a->view == V_NAME || (a->view == V_DUEL_INTRO && a->duel_edit)) {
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
        if (key == VK_DELETE || (event.control && key == 'U')) { a->name[0] = 0; a->high_surrogate = 0; return; }
        if (ch >= 32 && !(event.control && !event.alt)) { edit_name(a, ch); return; }
    }

    if (a->view == V_DUEL_INTRO && a->duel_edit) {
        if (key == VK_RETURN) { finish_edit(a, 1); sound_play(FX_SELECT); }
        return;
    }
    if (a->view == V_HOME || a->view == V_SUBMENU) {
        int action = ui_menu_key(a->view == V_SUBMENU ? a->submenu : 0, ch);
        if (action) {
            if (a->view == V_SUBMENU || (ch >= '1' && ch <= '9')) { a->focus = action; }
            run_action(a, action);
            return;
        }
    }
    if (a->view == V_PROFILE && (ch == 'p' || ch == 'P')) { run_action(a, A_PLAYERS); return; }
    if (a->view == V_PLAYERS) {
        if (ch >= '1' && ch <= '0' + PLAYER_SLOTS) { select_slot(a, (int)ch - '0'); return; }
        if (ch == 'g' || ch == 'G') { select_slot(a, 0); return; }
    }
    if (a->view == V_RESUME && (ch == '1' || ch == '2')) {
        resume_saved(a, ch == '2');
        return;
    }
    if ((a->view == V_HOME || a->view == V_SUBMENU || a->view == V_SETTINGS) && (ch == 'm' || ch == 'M')) {
        run_action(a, A_TOGGLE_LIGHT);
        return;
    }
    if (a->view == V_SETTINGS) {
        if (ch == 't' || ch == 'T') { run_action(a, A_THEME); return; }
        if (ch == 'f' || ch == 'F') { run_action(a, A_FLASH); return; }
    }
    if ((a->view == V_LEADERS || a->view == V_ROUND || a->view == V_DUEL_END || a->view == V_SPRINT_END) &&
        (ch == 'R' || ch == 'r')) { run_action(a, A_ARCHIVE); return; }
    if (a->view == V_DUEL_INTRO && (ch == '1' || ch == '2')) {
        run_action(a, ch == '1' ? A_SINGLE : A_SERIES);
        return;
    }
    if (a->view == V_LEADERS && (key == VK_LEFT || key == VK_RIGHT)) {
        run_action(a, key == VK_LEFT ? A_PREV_BOARD : A_NEXT_BOARD);
        return;
    }
    if (a->view == V_STATUS && (key == VK_UP || key == VK_DOWN || key == VK_HOME || key == VK_END)) {
        int count = tui_history_count(a);
        int row = a->focus - A_GUESS_ROW;
        if (!count) { return; }
        if (key == VK_HOME || key == VK_END) { row = key == VK_HOME ? 0 : count - 1; }
        else if (row < 0 || row >= count) { row = key == VK_UP ? count - 1 : 0; }
        else { row = ui_max(0, ui_min(count - 1, row + (key == VK_UP ? -1 : 1))); }
        if (a->focus != A_GUESS_ROW + row) { sound_play(FX_MOVE); }
        a->focus = A_GUESS_ROW + row;
        keep_guess_visible(a, row);
        return;
    }
    if (a->view == V_ARCHIVE && (key == VK_UP || key == VK_DOWN)) {
        int index = a->focus >= A_RECORD ? a->focus - A_RECORD : a->scroll;
        select_record(a, index + (key == VK_UP ? -1 : 1));
        return;
    }
    if (a->view == V_ARCHIVE || a->view == V_PLAYBACK) {
        if (key == VK_UP || key == VK_DOWN) { scroll_page(a, key == VK_UP ? -1 : 1); return; }
        if (key == VK_HOME || key == VK_END) { scroll_page(a, key == VK_HOME ? -REPLAY_LIMIT : REPLAY_LIMIT); return; }
    }
    if (a->view == V_PLAYBACK) {
        if (ch == ' ') { run_action(a, A_AUTOPLAY); return; }
        if (key == VK_LEFT || key == VK_RIGHT) { scroll_page(a, key == VK_LEFT ? -1 : 1); return; }
    }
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
    if (a->view == V_TABLE && key == VK_RETURN && a->focus == A_TABLE_DIGIT + a->table_hex &&
        (tui_base_view(a) == V_ARENA || (tui_base_view(a) == V_CLASSIC && (a->mode != MODE_DECIMAL || a->table_hex < 10)))) {
        run_action(a, A_TABLE_INSERT);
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
        if (!a->command_open) {
            if (event.control && key == 'Z') { restore_draft(a); return; }
            if (a->focus == A_SUBMIT) {
                if (key == VK_LEFT || key == VK_RIGHT || key == VK_HOME || key == VK_END) {
                    int next = key == VK_HOME ? 0 : key == VK_END ? tui_input_slots(a) - 1 :
                               a->draft.cursor + (key == VK_LEFT ? -1 : 1);
                    select_cell(a, next);
                    return;
                }
                if (key == VK_UP || key == VK_DOWN) {
                    int count = tui_history_count(a);
                    if (a->recalled_row < 0) {
                        if (key == VK_UP) { recall_guess(a, count - 1); }
                    } else if (key == VK_DOWN && a->recalled_row == count - 1) {
                        restore_draft(a);
                    } else {
                        recall_guess(a, a->recalled_row + (key == VK_UP ? -1 : 1));
                    }
                    return;
                }
            }
        }
        if (ch > 32 && ch < 127) {
            int digit = hex_value((char)ch);
            char letter = (char)toupper((unsigned char)ch);
            if (a->view == V_ARENA && ((letter >= 'A' && letter <= 'Z' && a->command_open) ||
                (!tui_draft_started(a) && !a->command_open && strchr("HTSRM", letter)))) {
                if (!a->command_open) { run_action(a, A_COMMANDS); }
                if (a->command_length + 1 < (int)sizeof(a->command)) {
                    a->command[a->command_length++] = letter;
                    a->command[a->command_length] = '\0';
                    a->focus = A_SUBMIT;
                    sound_play(FX_KEY);
                }
                return;
            }
            if (digit >= 0 && !a->command_open && !(a->mode == MODE_DECIMAL && digit >= 10)) { enter_digit(a, digit); }
            else if (!a->command_open) { reject_input(a, "不支持这个字符 · 机会不变"); }
            return;
        }
    }

    if (key == VK_RETURN || (ch == ' ' && a->view != V_CLASSIC && a->view != V_ARENA)) {
        run_action(a, a->focus);
        return;
    }
    if (key == VK_PRIOR || key == VK_NEXT) {
        int page = a->view == V_ARENA || a->view == V_CLASSIC || a->view == V_STATUS ?
                   ui_max(1, tui_history_count(a) - ui_max_scroll(a)) : 4;
        scroll_page(a, key == VK_PRIOR ? -page : page);
        return;
    }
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
    if (a->mode == MODE_SPRINT && tui_base_view(a) == V_ARENA && a->now >= a->sprint.deadline) {
        finish_sprint(a);
    }
    if (a->view == V_INTRO && a->now - a->opened_at >= INTRO_MS) { startup(a); }
    if (a->view == V_EXIT && a->now - a->opened_at >= EXIT_MS) { a->quitting = 1; }
    if (a->cue_at && a->now >= a->cue_at) {
        a->cue_at = 0;
        sound_play(a->next_cue);
    }
    if (a->reached_end && a->now >= a->finish_at) { update_round_result(a); }
    if (a->view == V_PLAYBACK && a->autoplay_at && a->now >= a->autoplay_at) {
        a->autoplay_at = a->now + REPLAY_MS;
        set_replay_step(a, a->replay_step + 1);
    }
    base = tui_base_view(a);
    switch (base) {
        case V_ARENA:
            scene = a->game.max_attempts - a->game.attempts_used <= 2 ? SOUND_ALERT : SOUND_ARENA;
            break;
        case V_CLASSIC: scene = a->mode == MODE_CLASSIC_HEX && a->classic.used >= 5 ? SOUND_ALERT : SOUND_ARENA; break;
        case V_ROUND: case V_DUEL_END: case V_CLASSIC_END: case V_SPRINT_END: case V_EXIT: scene = SOUND_RESULT; break;
        case V_HANDOFF: scene = SOUND_HANDOFF; break;
        default: scene = SOUND_HALL; break;
    }
    if (a->scene != scene) { a->scene = scene; sound_scene(scene); }
}

/* Toolbar clicks leave the selection in the page below them. */
static int toolbar_action(int action)
{
    return action == A_TOGGLE_LIGHT || action == A_SETTINGS || action == A_PLAYER_LINK ||
           action == A_MUSIC || action == A_EFFECTS;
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
        if (a->view == V_ARCHIVE && a->focus >= A_RECORD) { select_record(a, a->focus - A_RECORD); }
        if (a->focus >= A_GUESS_ROW && a->focus < A_GUESS_ROW + HISTORY_MAX) {
            keep_guess_visible(a, a->focus - A_GUESS_ROW);
        }
        tui_draw(a);
        tc_present();
        a->dirty = 0;
        a->repaint_at = a->now + (a->reduced ? 140 : 33);
    }
    a->now = tc_now();
    delay = a->now < a->repaint_at ? a->repaint_at - a->now : 0;
    if (a->mode == MODE_SPRINT && tui_base_view(a) == V_ARENA) {
        uint64_t remaining = a->now < a->sprint.deadline ? a->sprint.deadline - a->now : 0;
        if (remaining < delay) { delay = remaining; }
    }
    if (a->reached_end && a->finish_at > a->now && a->finish_at - a->now < delay) { delay = a->finish_at - a->now; }
    event = tc_wait((unsigned)delay);
    a->now = tc_now();
    if (a->mode == MODE_SPRINT && tui_base_view(a) == V_ARENA && a->now >= a->sprint.deadline) {
        finish_sprint(a);
        return;
    }
    if (event.kind != TC_IDLE) { a->dirty = 1; }
    if (event.kind == TC_STOP) { a->quitting = 1; return; }
    /* A resize notice must not accept invisible guesses or menu selections. */
    if (!ui_has_room()) { return; }
    if (event.kind == TC_KEY) { keyboard(a, event); }
    else if (event.kind == TC_CLICK) {
        if (a->view == V_INTRO) { startup(a); return; }
        if (a->view == V_EXIT) { a->quitting = 1; return; }
        if (a->reached_end && (event.target == A_SUBMIT || event.target == A_ADVANCE)) { update_round_result(a); return; }
        if (a->reached_end) { return; }
        /* A mouse shortcut must not turn the next Enter into another hint or
           reopen an overlay instead of submitting the pending guess. */
        if (a->view == V_ARENA || a->view == V_CLASSIC) {
            a->focus = A_SUBMIT;
        } else if (a->view != V_DUEL_INTRO && event.target != A_GREET &&
                   (a->view == V_SETTINGS || !toolbar_action(event.target)) &&
                   (a->view != V_ARCHIVE || (event.target != A_SCROLL_UP && event.target != A_SCROLL_DOWN))) {
            a->focus = event.target;
        }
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
        if (a->mode == MODE_DECIMAL) {
            snprintf(r->secret, sizeof(r->secret), "%s", r->entry);
            r->low = r->high = r->entry[0] - '0';
        }
    } else if (strstr(line, "太大了！")) {
        r->previous = -1;
        r->high = ui_min(r->high, r->entry[0] - '0' - 1);
        mark_signal(a, "太大了 · 往小一点猜", TC_DANGER, REACT_MISS);
        sound_play(FX_MISS);
    } else if (strstr(line, "太小了！")) {
        r->previous = 1;
        r->low = ui_max(r->low, r->entry[0] - '0' + 1);
        mark_signal(a, "太小了 · 往大一点猜", TC_DANGER, REACT_MISS);
        sound_play(FX_MISS);
    } else if ((p = strstr(line, "你有 ")) && sscanf(p, "你有 %d", &result) == 1) {
        r->exact = result;
        snprintf(a->signal, sizeof(a->signal), "位置和值均正确：%d 位", result);
        react(a, result ? REACT_CLUE : REACT_MISS);
        a->signal_color = result ? TC_LILAC : TC_DANGER;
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
        a->feedback_on = 1;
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
    memcpy(guess, a->draft.cells, (size_t)tui_input_slots(a));
    memcpy(a->classic.entry, guess, 4);
    a->classic.used++;
    a->classic.previous = 0;
    a->classic.exact = -1;
    a->classic.pending = 1;
    reset_draft(a);
    a->scroll = 0;
    return 1;
}

int tui_run(Profile *profile, int *profile_loaded, unsigned options)
{
    static TuiApp a;
    static const ClassicIO classic_io = { classic_write, classic_read };
    if (!tc_open()) { return 0; }
    memset(&a, 0, sizeof(a));
    reset_draft(&a);
    a.profile = profile;
    a.profile_loaded = profile_loaded;
    a.now = tc_now();
    a.options = options;
    apply_preferences(&a);
    report_app = &a;
    game_set_reporter(report_io);
    sound_open(a.settings.volume, a.music_on, a.effects_on);
    if (!sound_available()) { a.music_on = a.effects_on = 0; }
    sound_play(FX_BOOT);
    a.now = tc_now();
    if (a.reduced || (options & TUI_NO_INTRO)) { startup(&a); }
    else { go_to(&a, V_INTRO, A_ADVANCE); }

    while (!a.quitting) {
        if (a.start_classic) {
            a.start_classic = 0;
            if (classic_run(a.mode == MODE_CLASSIC_HEX, &classic_io, &a) && !a.quitting) {
                a.now = tc_now();
                react(&a, a.classic.won ? REACT_WIN : REACT_LOSS);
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
