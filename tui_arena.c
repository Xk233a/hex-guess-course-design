#ifdef _WIN32
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "tui_views.h"

static int mark_color(char mark)
{
    return mark == '+' ? TC_MINT : mark == 'o' ? TC_LILAC : TC_MUTED;
}

static int elapsed(const TuiApp *a)
{
    int s = (int)difftime(time(NULL), a->game.start_time);
    if (a->reached_end) { return a->result.seconds; }
    return ui_max(0, s);
}

static void resource_bar(const TuiApp *a, TcRect r, int classic)
{
    int max_attempts = classic ? (a->mode == MODE_DECIMAL ? 0 : 8) : a->game.max_attempts;
    int attempts = classic ? a->classic.used : a->game.attempts_used;
    int remaining = ui_max(0, max_attempts - attempts);
    int x = r.x, y = r.y, i;
    int step = r.w >= 68 ? 3 : r.w >= 49 ? 2 : 1;

    if (!max_attempts) {
        tc_printf(x, y, r.w, TC_PAPER, TC_BLACK, "已猜 %d 次", attempts);
        tc_text(x + r.w - 8, y, 8, TC_MUTED, TC_BLACK, "无限机会");
        return;
    }
    tc_printf(x, y, 10, remaining <= 2 ? TC_DANGER : TC_PAPER, TC_BLACK,
              "机会 %d/%d", remaining, max_attempts);
    x += 10;
    for (i = 0; i < max_attempts; i++) {
        int color = i >= remaining ? TC_GLOW1 : remaining <= 2 ? TC_DANGER : tc_gradient(i, max_attempts);
        tc_line(x, y, ui_max(1, step - 1), step == 1 ? 0x25aa : 0x2501, color, TC_BLACK);
        x += step;
    }
    if (classic) { return; }
    x += step == 1 ? 1 : 2;
    if (a->game.max_hints) {
        tc_printf(x, y, 10, TC_LILAC, TC_BLACK, "提示 %d/%d", a->game.hints_left, a->game.max_hints);
    } else { tc_text(x, y, 10, TC_MUTED, TC_BLACK, "无提示"); }
    if (a->mode == MODE_SPRINT) {
        int left = sprint_remaining(&a->sprint, a->now);
        tc_printf(r.x + r.w - 6, y, 6, left <= 10 ? TC_DANGER : TC_MINT, TC_BLACK, "%02d 秒", left);
    } else {
        int time = elapsed(a);
        tc_printf(r.x + r.w - 5, y, 5, TC_SOFT, TC_BLACK, "%02d:%02d", ui_min(99, time / 60), time % 60);
    }
}

static void slots(const TuiApp *a, TcRect r, int classic)
{
    int n = a->mode == MODE_DECIMAL ? 1 : 3;
    int gap = r.w >= 38 ? 2 : 1;
    int w = ui_min(19, (r.w - gap * (n - 1)) / n);
    int x = r.x + (r.w - w * n - gap * (n - 1)) / 2;
    uint64_t age = a->impact_at ? a->now - a->impact_at : 10000;
    int motion = !a->reduced && a->settings.flash;
    int previous = !classic && a->feedback_on && !a->input_length && !a->command_open;
    int i;
    for (i = 0; i < n; i++) {
        char mark = 0, digit = ' ';
        int lit = i < a->input_length;
        int editing = i == a->input_length && !a->reached_end && !a->command_open;
        int known = !classic && a->game.hint_revealed[i];
        int fg, bg, line;
        TcRect tile = { x + i * (w + gap), r.y, w, r.h };
        int bottom = tile.y + tile.h - 1;
        if (lit) { digit = a->input[i]; }
        if (previous) {
            digit = a->feedback.guess[i];
            if (!motion || age >= (uint64_t)(125 + i * 54)) { mark = a->feedback.marks[i]; }
            editing = 0;
        } else if (classic && !a->input_length && a->classic.used > 0 && a->classic.entry[0]) {
            digit = a->classic.entry[i];
            editing = 0;
        }
        fg = mark ? mark_color(mark) : digit != ' ' ? TC_WHITE : editing ? TC_CYAN : TC_MUTED;
        bg = mark == '+' ? TC_JADE : mark == 'o' || editing ? TC_INDIGO : TC_RAISED;
        line = editing ? TC_CYAN : lit ? TC_FLARE : TC_EDGE;
        if (known && a->hint_position == i && age < 600 && motion) { line = TC_LILAC; bg = TC_INDIGO; }
        tc_fill(tile, ' ', bg, bg);
        if (known) {
            char text[12];
            snprintf(text, sizeof(text), "已知 %c", a->game.secret[i]);
            tc_center((TcRect){ tile.x, tile.y, w, 1 }, TC_LILAC, bg, text);
        }
        art_digit((TcRect){ tile.x + 1, tile.y + 1, tile.w - 2, tile.h - 2 }, digit, fg, bg);
        if (mark) {
            const char *caption = mark == '+' ? "+ 正确" : mark == 'o' ? "o 错位" : "- 排除";
            if (w >= 9) { tc_center((TcRect){ tile.x, bottom, w, 1 }, fg, bg, caption); }
            else { tc_pixel(tile.x + w / 2, bottom, (unsigned char)mark, fg, bg); }
        } else {
            tc_line(tile.x + 1, bottom, w - 2, 0x2501, line, bg);
            if (previous && motion && age < 270) {
                int start = ui_min(w - 2, 1 + (int)(age * (uint64_t)(w - 2) / 270));
                tc_pixel(tile.x + start, bottom, 0x2501, TC_BRIGHT, bg);
            }
        }
    }
}

/* Only clues already exposed to this player may tint a key. In particular the
   two classic games have no per-character feedback, even after submission. */
static enum ButtonStyle key_style(const TuiApp *a, int n)
{
    enum ButtonStyle style = BUTTON_KEY;
    const GameState *g = &a->game;
    int i, j;
    if (a->view == V_CLASSIC) { return style; }
    if (g->excluded[n]) { return BUTTON_EXCLUDED; }
    for (j = 0; j < 3; ++j) {
        if (g->hint_revealed[j] && g->secret[j] == HEX_POOL[n]) { return BUTTON_EXACT; }
    }
    for (i = 0; i < g->history_count; ++i) {
        for (j = 0; j < 3; ++j) {
            if (g->history[i][j] != HEX_POOL[n]) { continue; }
            if (g->history_marks[i][j] == '+') { return BUTTON_EXACT; }
            if (g->history_marks[i][j] == 'o') { style = BUTTON_PARTIAL; }
        }
    }
    return style;
}

static void command_keys(const TuiApp *a, TcRect r, int h)
{
    int ids[4], i, row, count;
    const char *labels[4];
    for (row = 0; row < 2; ++row) {
        int end = row ? CMD_COUNT : CMD_STATUS;
        int primary = -1;
        count = 0;
        for (i = row ? CMD_STATUS : CMD_HINT; i < end; ++i) {
            if ((i == CMD_SAVE && !tui_can_save(a)) ||
                (i == CMD_RESTART && (a->mode == MODE_DAILY || a->mode == MODE_SPRINT)) ||
                (i == CMD_END && a->mode != MODE_SPRINT) ||
                (i == CMD_MENU && a->mode == MODE_SPRINT)) { continue; }
            if (!strcmp(a->command, tui_commands[i])) { primary = count; }
            ids[count] = A_PICK_COMMAND + i;
            labels[count++] = tui_commands[i];
        }
        ui_buttons((TcRect){ r.x, r.y + row * (r.h - h), r.w, h }, ids, labels, count, primary);
    }
}

static void keypad(const TuiApp *a, TcRect r)
{
    int row, col;
    int columns = a->mode == MODE_DECIMAL ? 5 : 8;
    int h = r.h >= 6 ? 3 : 1;
    int available = r.w + 1;
    if (a->command_open) { command_keys(a, r, h); return; }
    for (row = 0; row < 2; row++) {
        for (col = 0; col < columns; col++) {
            int i = row * columns + col;
            int x = available * col / columns;
            int w = available * (col + 1) / columns - x - 1;
            char label[2] = { HEX_POOL[i], '\0' };
            ui_button((TcRect){ r.x + x, r.y + row * (r.h - h), w, h }, A_DIGIT + i, label, key_style(a, i));
        }
    }
}

void ui_history_head(TcRect r, int bg, int classic)
{
    tc_text(r.x, r.y, 4, TC_MUTED, bg, "次数");
    tc_text(r.x + (classic ? 6 : 5), r.y, 4, TC_MUTED, bg, "猜测");
    tc_text(r.x + 11, r.y, 4, TC_MUTED, bg, classic ? "结果" : "反馈");
    if (!classic && r.w >= 26) { tc_text(r.x + r.w - 9, r.y, 9, TC_MUTED, bg, "正确/错位"); }
}

void ui_history(const TuiApp *a, TcRect r, int offset, int classic)
{
    int count = classic ? a->classic.count : a->game.history_count;
    int y = r.y;
    int i, j;
    if (r.h < 1 || r.w < 16) { return; }
    if (!count) {
        tc_center(r, TC_MUTED, TC_PANEL, "暂无猜测记录");
        return;
    }
    for (i = offset; i < count && y < r.y + r.h; i++, y++) {
        int bg = i == count - 1 ? TC_RAISED : i % 2 ? TC_COAL : TC_PANEL;
        tc_line(r.x, y, r.w, ' ', TC_BLACK, bg);
        if (r.w < (classic ? 19 : 18)) {
            if (classic) {
                int info = a->classic.log_info[i];
                const char *hint = a->mode == MODE_DECIMAL ? (info < 0 ? "偏大" : "偏小") :
                                   info == 2 ? "2 位" : info == 1 ? "1 位" : "0 位";
                tc_printf(r.x, y, r.w, TC_SOFT, bg, "%02d  %s  %s", a->classic.used - count + i + 1,
                          a->classic.log[i], hint);
            } else {
                tc_printf(r.x, y, r.w, TC_SOFT, bg, "%02d  %s  %s", a->game.history_attempt_no[i],
                          a->game.history[i], a->game.history_marks[i]);
            }
        } else if (classic) {
            const ClassicRound *round = &a->classic;
            int info = round->log_info[i];
            int no = round->used - round->count + i + 1;
            int decimal = a->mode == MODE_DECIMAL;
            tc_printf(r.x, y, r.w, TC_SOFT, bg, "%02d    %s", no, round->log[i]);
            if (decimal) {
                tc_text(r.x + 11, y, r.w - 11, info == 3 ? TC_MINT : TC_LILAC, bg,
                        info == 3 ? "猜中" : info < 0 ? "偏大 ↓" : "偏小 ↑");
            } else {
                tc_printf(r.x + 11, y, r.w - 11, info == 3 ? TC_MINT : TC_LILAC, bg,
                          "%d 位正确", info);
            }
        } else {
            const GameState *g = &a->game;
            tc_printf(r.x, y, r.w, TC_SOFT, bg, "%02d   %s", g->history_attempt_no[i], g->history[i]);
            for (j = 0; j < 3; j++) {
                char mark = g->history_marks[i][j];
                tc_pixel(r.x + 11 + j * 2, y, (unsigned char)mark, mark_color(mark), bg);
            }
            if (r.w >= 26) {
                tc_printf(r.x + r.w - 7, y, 7, TC_PAPER, bg, "%d / %d", g->history_exact[i], g->history_partial[i]);
            }
        }
    }
}

void ui_exclusions(const TuiApp *a, TcRect r, int background)
{
    int n, cols = r.w >= 32 ? 16 : 8, step = r.w >= 32 ? 2 : 3;
    if (r.w < 22 || r.h < 1 || (r.h < 2 && cols == 8)) { return; }
    for (n = 0; n < 16; n++) {
        int x = r.x + (n % cols) * step;
        int y = r.y + n / cols;
        int gone = a->game.excluded[n];
        tc_pixel(x, y, gone ? 0x00b7 : (unsigned char)HEX_POOL[n], gone ? TC_MUTED : TC_CYAN, background);
    }
}

static void arena_signal(const TuiApp *a, TcRect r, int background, int classic)
{
    if (a->command_open) {
        char text[32];
        snprintf(text, sizeof(text), "%s/%s%s", a->command_length + 4 <= r.w ? "> " : "", a->command,
                 a->reduced || !a->settings.flash || (a->now / 450) % 2 == 0 ? "_" : "");
        tc_fill(r, ' ', TC_INDIGO, TC_INDIGO);
        tc_center(r, TC_BRIGHT, TC_INDIGO, text);
    } else if (a->mode == MODE_LESSON) {
        tc_center(r, TC_BRIGHT, background, lesson_instruction(a->game.attempts_used));
    } else if (a->feedback_on && !a->reduced && a->settings.flash && a->impact_at && a->now - a->impact_at < 120) {
        tc_center(r, TC_CYAN, background, "正在比对…");
    } else if (a->signal[0]) {
        tc_center(r, a->signal_color, background, a->signal);
    } else {
        tc_center(r, TC_SOFT, background, classic && a->mode == MODE_DECIMAL ?
                "选择一个 0–9 的数字" : classic ? "输入三位十六进制字符" : "输入三位互不重复的字符");
    }
}

static void arena_tools(const TuiApp *a, Layout l, int classic)
{
    TcRect b = l.body;
    int expert[] = { A_HINT, A_TABLE, A_STATUS, A_COMMANDS, A_RESTART, A_SAVE, A_BACK };
    const int basics[] = { A_HELP, A_TABLE, A_SETTINGS, A_BACK };
    const char *short_expert[] = { "提示", "对照", "记录", a->command_open ? "取消" : "指令", "重开", "存档", "返回" };
    const char *long_expert[] = { "F4 提示", "F2 对照", "F3 记录", a->command_open ? "/ 取消" : "/ 指令",
                                  "F5 重开", "F6 存档", "Esc 返回" };
    const char *const basic[] = { "F1 帮助", "F2 对照", "F10 设置", "返回" };
    TcRect row = { b.x, b.y + b.h - 1, b.w, 1 };
    int count = tui_can_save(a) ? 7 : 6;
    if (count == 6) {
        expert[5] = A_BACK;
        short_expert[5] = short_expert[6];
        long_expert[5] = long_expert[6];
    }
    if (a->mode == MODE_DAILY || a->mode == MODE_SPRINT) {
        expert[4] = A_HELP;
        short_expert[4] = "帮助";
        long_expert[4] = "F1 帮助";
        if (a->mode == MODE_SPRINT) {
            expert[5] = A_FINISH;
            short_expert[5] = "结算";
            long_expert[5] = "Esc 结算";
        }
    }
    if (classic) { ui_buttons(row, basics, basic, 4, -1); }
    else { ui_buttons(row, expert, b.w < 60 ? short_expert : long_expert, count, -1); }
}

static void companion(const TuiApp *a, TcRect r, int classic)
{
    enum CharacterMood mood = HEROINE_IDLE;
    const char *tag = "等你出招";
    int left = classic ? (a->mode == MODE_DECIMAL ? 8 : 8 - a->classic.used) :
               a->game.max_attempts - a->game.attempts_used;
    int pressure = left <= 2 || (a->mode == MODE_SPRINT && sprint_remaining(&a->sprint, a->now) <= 10);
    int color = TC_LILAC;
    switch (a->reaction) {
        case REACT_WIN: mood = HEROINE_WIN; tag = "漂亮！"; color = TC_MINT; break;
        case REACT_HINT: case REACT_CLUE:
            mood = HEROINE_GREET; tag = "找到线索"; color = TC_CYAN; break;
        case REACT_INVALID: case REACT_REPEAT:
            mood = HEROINE_WORRY; tag = a->reaction == REACT_REPEAT ? "猜过了哦" : "检查一下"; color = TC_DANGER; break;
        case REACT_LOSS: case REACT_MISS:
            mood = HEROINE_MISS; tag = a->reaction == REACT_LOSS ? "再来一局" : "再想一想"; color = TC_DANGER; break;
        case REACT_IDLE: break;
    }
    if (pressure && (a->reaction == REACT_IDLE ||
        (a->input_length && (a->reaction == REACT_CLUE || a->reaction == REACT_MISS)))) {
        mood = HEROINE_WORRY;
        tag = "稳住节奏";
        color = TC_LILAC;
    }
    int label_width = 8;
    int figure = ui_min(r.w - label_width - 3, r.h * 2);
    int x = r.x + (r.w - figure - label_width - 1) / 2;
    int label_x = x + figure + 1;
    int cy = r.y + r.h / 2;
    tc_fill(r, ' ', TC_COAL, TC_COAL);
    if (figure < (r.h - 1) * 2 || (r.h >= 13 && r.w < r.h * 2 + 13)) {
        int height = ui_min(r.h - 1, r.w / 2);
        int y = r.y + (r.h - height - 1) / 2;
        char label[48];
        snprintf(label, sizeof(label), "搭档 · %s", tag);
        art_companion((TcRect){ r.x, y, r.w, height }, TC_COAL, mood);
        tc_center((TcRect){ r.x, y + height, r.w, 1 }, color, TC_COAL, label);
        return;
    }
    art_companion((TcRect){ x, r.y, figure, r.h }, TC_COAL, mood);
    tc_center((TcRect){ label_x, cy - 1, label_width, 1 }, TC_MUTED, TC_COAL, "搭档");
    tc_center((TcRect){ label_x, cy, label_width, 1 }, color, TC_COAL, tag);
}

static void legend(const TuiApp *a, TcRect row, int classic)
{
    if (a->command_open) {
        tc_center(row, TC_MUTED, TC_KEEP_BG, "点击指令只填入，不会立即执行");
    } else if (classic) {
        tc_center(row, TC_MUTED, TC_KEEP_BG, a->mode == MODE_DECIMAL ? "根据大小提示缩小范围" : "只统计位置正确的字符");
    } else {
        int x = row.x + (row.w - 26) / 2;
        tc_text(x, row.y, 6, TC_MINT, TC_KEEP_BG, "+ 正确");
        tc_text(x + 10, row.y, 6, TC_LILAC, TC_KEEP_BG, "o 错位");
        tc_text(x + 20, row.y, 6, TC_MUTED, TC_KEEP_BG, "- 排除");
    }
}

static void play_panel(const TuiApp *a, TcRect pit, int classic, int wide)
{
    const int actions[] = { A_ERASE, A_CLEAR, A_SUBMIT };
    const char *labels[] = { "退格", "清空", a->command_open ? "执行" : "提交" };
    int h = pit.h;
    int pad = wide ? 2 : pit.w >= 28 ? 1 : 0;
    int x = pit.x + pad, w = pit.w - pad * 2;
    int top = wide ? h >= 20 ? 3 : h >= 16 ? 2 : 1 : h >= 14 ? 1 : 0;
    int slot_h = h >= 24 ? 7 : h >= (wide ? 13 : 10) ? 5 : 3;
    int key_h = h >= (wide ? 20 : 16) && w >= 31 ? 6 : h >= (wide ? 13 : 9) ? 3 : 2;
    int action_h = h >= (wide ? 22 : 17) ? 3 : 1;
    int foot = h >= 16;
    int explain = wide && h >= 18;
    int action_y = pit.y + h - foot - action_h;
    int slot_y = pit.y + top;
    int gap = action_y - slot_y - slot_h - wide - key_h - explain;
    int signal_y = slot_y + slot_h + gap / 3;
    int key_y = signal_y + wide + (gap + 1) / 3;
    tc_fill(pit, ' ', TC_COAL, TC_COAL);
    if (wide) {
        int y = pit.y + (top - 1) / 2;
        int previous = !a->input_length && (classic ? a->classic.used > 0 : a->feedback_on);
        tc_text(x, y, 10, TC_PAPER, TC_COAL, a->command_open ? "输入指令" : previous ? "上次猜测" : "当前猜测");
        if (!a->command_open) {
            tc_text(x + w - 9, y, 9, TC_MUTED, TC_COAL, a->mode == MODE_DECIMAL ? "      0–9" : "0–9 / A–F");
            arena_signal(a, (TcRect){ x, signal_y, w, 1 }, TC_COAL, classic);
        } else {
            tc_center((TcRect){ x, signal_y, w, 1 }, TC_SOFT, TC_COAL, "选择指令或直接输入");
        }
    }
    if (a->command_open) { arena_signal(a, (TcRect){ x, slot_y, w, slot_h }, TC_COAL, classic); }
    else { slots(a, (TcRect){ x, slot_y, w, slot_h }, classic); }
    keypad(a, (TcRect){ x, key_y, w, key_h });
    if (explain) { legend(a, (TcRect){ x, key_y + key_h + gap / 6, w, 1 }, classic); }
    if (w >= 36) { labels[2] = a->command_open ? "执行 ↵" : "提交 ↵"; }
    ui_buttons((TcRect){ x, action_y, w, action_h }, actions, labels, 3, 2);
}

static void history_panel(const TuiApp *a, TcRect r, int classic)
{
    int count = classic ? a->classic.count : a->game.history_count;
    int gap = r.h >= 12;
    int pad = r.w >= 32 ? 2 : r.w >= 20 ? 1 : 0;
    int head = r.h >= 19 ? 2 : r.h >= 10 ? 1 : 0;
    int table = r.h >= 13 && r.w >= 25;
    int rows = r.h - head - table - gap;
    int cap = ui_min(HISTORY_MAX, ui_max(1, ui_min(rows - 8, rows / 3)));
    int h = head + table + cap;
    int x = r.x + pad, w = r.w - 2 * pad;
    int top = r.y + head;
    tc_fill((TcRect){ r.x, r.y, r.w, h }, ' ', TC_PANEL, TC_PANEL);
    if (head) {
        tc_text(x, top - 1, w, TC_PAPER, TC_PANEL, classic ? "猜测记录" : "猜测历史");
        if (count && w >= 21) {
            tc_printf(x + w - 8, top - 1, 8, TC_MUTED, TC_PANEL, "共 %d 条", count);
        }
    }
    if (table) { ui_history_head((TcRect){ x, top, w, 1 }, TC_PANEL, classic); }
    ui_history(a, (TcRect){ x, top + table, w, cap }, ui_max(0, count - cap), classic);
    companion(a, (TcRect){ r.x, r.y + h + gap, r.w, r.h - h - gap }, classic);
}

void ui_arena(const TuiApp *a, Layout l)
{
    int classic = a->view == V_CLASSIC;
    int decimal = a->mode == MODE_DECIMAL;
    int wide = l.body.w >= 70 && l.body.h >= 16;
    l = ui_fit(l, 124, wide ? 35 : 30);
    TcRect b = l.body;
    int end = b.y + b.h - 1;
    int top = b.y + (wide ? 3 : 2);
    int ph = end - top - wide;
    int gap = wide ? 2 : 1;
    int right = ui_max(16, b.w * 2 / 5);
    int left = b.w - right - gap;
    char meta[128];

    if (classic) {
        snprintf(meta, sizeof(meta), "%s", decimal ? "0–9  /  基础任务 1" : "0–F  /  基础任务 2–3");
    } else if (a->mode == MODE_SPRINT) {
        snprintf(meta, sizeof(meta), "%d分  %d连胜  第%d局", a->sprint.score, a->sprint.chain, a->sprint.rounds + 1);
    } else if (a->mode == MODE_DAILY) {
        snprintf(meta, sizeof(meta), "%02d/%02d  %s", a->day / 100 % 100, a->day % 100, a->practice ? "练习局" : "首次挑战");
    } else if (a->mode == MODE_LESSON) {
        snprintf(meta, sizeof(meta), "第 %d/3 步  %s", ui_min(3, a->game.attempts_used + 1),
                 a->game.attempts_used == 1 ? "提示 -5" : "不计分");
    } else if (a->mode == MODE_ROUTE) {
        if (b.w < 52) {
            snprintf(meta, sizeof(meta), "%d/3 %s  复活币×%d", a->route.level, difficulty_short_name(a->difficulty), a->route.revives);
        } else {
            snprintf(meta, sizeof(meta), "第 %d/3 关   %s   复活币 ×%d", a->route.level, difficulty_name(a->difficulty), a->route.revives);
        }
    } else if (a->mode == MODE_DUEL) {
        if (a->match.target == 2 && b.w < 52) {
            snprintf(meta, sizeof(meta), "第%d局 %d:%d P%d %s", a->match.completed + 1,
                     a->match.wins[0], a->match.wins[1], a->duel_turn + 1, tui_player(a));
        } else if (a->match.target == 2) {
            snprintf(meta, sizeof(meta), "第%d局 %d:%d  P%d %s  %s", a->match.completed + 1,
                     a->match.wins[0], a->match.wins[1], a->duel_turn + 1,
                     difficulty_short_name(a->difficulty), tui_player(a));
        } else {
            snprintf(meta, sizeof(meta), "玩家 %d   %s   %s", a->duel_turn + 1, tui_player(a), difficulty_name(a->difficulty));
        }
    } else {
        snprintf(meta, sizeof(meta), "%s   %s", tui_player(a), difficulty_name(a->difficulty));
    }
    ui_title(l, classic ? (decimal ? "01" : "09") : a->mode == MODE_DAILY ? "D" : a->mode == MODE_SPRINT ? "T" :
             a->mode == MODE_LESSON ? "L" : a->mode == MODE_DUEL ? "04" : a->mode == MODE_ROUTE ? "03" : "02",
             tui_mode_name(a->mode), !classic && b.w < 52 ? NULL : meta);
    if ((l.compact || b.w < 52) && !classic) {
        int x = b.x + 7 + tc_text_width(tui_mode_name(a->mode)) + 1;
        tc_text(x, b.y, b.x + b.w - x, TC_MUTED, TC_BLACK, meta);
    }
    resource_bar(a, (TcRect){ b.x, b.y + 1, b.w, 1 }, classic);

    play_panel(a, (TcRect){ b.x, top, left, ph }, classic, wide);
    history_panel(a, (TcRect){ b.x + left + gap, top, right, ph }, classic);
    if (!wide && !a->command_open) { arena_signal(a, (TcRect){ b.x, end + 1, b.w, 1 }, TC_BLACK, classic); }
    arena_tools(a, l, classic);
}

static void answer_tiles(TcRect r, const char *secret, uint64_t age, int won, int reduced)
{
    int i, count = (int)strlen(secret);
    int cell_width = ui_min(r.h >= 5 ? 13 : r.h == 3 ? 9 : 5, (r.w - 4) / 3);
    int empty = count * cell_width + (count - 1) * 2;
    int x = r.x + (r.w - empty) / 2;
    for (i = 0; i < count; i++) {
        int show = reduced || age >= (uint64_t)(350 + i * 105);
        int color = show ? won ? tc_gradient(i, count) : TC_PAPER : TC_MUTED;
        char ch = show ? secret[i] : HEX_POOL[(age / 44 + i * 3) % 16];
        TcRect tile = { x, r.y, cell_width, r.h };
        int bg = won ? TC_INDIGO : TC_PANEL;
        tc_fill(tile, ' ', bg, bg);
        art_digit(tile, ch, color, bg);
        x += cell_width + 2;
    }
}

static void badges(TcRect row, int unlocked)
{
    int i, x, count = 0, needed = 10;
    for (i = 0; i < ACH_COUNT; i++) {
        if (unlocked & (1 << i)) {
            count++;
            needed += tc_text_width(ui_achievement[i]) + 2;
        }
    }
    if (needed - 2 > row.w) {
        char label[80];
        snprintf(label, sizeof(label), "✦ 解锁 %d 个成就 · 大厅按 8 查看", count);
        tc_center(row, TC_CYAN, TC_BLACK, label);
        return;
    }
    x = row.x + (row.w - needed + 2) / 2;
    x += tc_text(x, row.y, row.w, TC_CYAN, TC_BLACK, "✦ 新成就  ");
    for (i = 0; i < ACH_COUNT && x < row.x + row.w; i++) {
        if (unlocked & (1 << i)) {
            x += tc_printf(x, row.y, row.x + row.w - x, TC_PAPER, TC_BLACK, "%s  ", ui_achievement[i]);
        }
    }
}

static int score_part(int value, uint64_t age, unsigned start)
{
    if (age <= start) { return 0; }
    if (age >= start + 210u) { return value; }
    return (int)(value * (age - start) / 210u);
}

void ui_result(const TuiApp *a, Layout l)
{
    l = ui_fit(l, 86, 26);
    TcRect b = l.body;
    int classic = a->view == V_CLASSIC_END;
    int won = classic ? a->classic.won : a->result.won;
    const char *secret = classic ? a->classic.secret : a->game.secret;
    int score = classic ? a->classic.score : a->result.score;
    int used = classic ? a->classic.used : a->result.attempts_used;
    int max_attempts = classic && a->mode == MODE_DECIMAL ? 0 : classic ? 8 : a->result.max_attempts;
    uint64_t age = a->now - a->opened_at;
    int quiet = a->reduced || !a->settings.flash;
    int show_secret = quiet || age >= 560;
    uint64_t count_at = quiet ? 1500u : age;
    int base = score_part(a->result.base_score, count_at, 150);
    int speed = score_part(a->result.speed_bonus, count_at, 360);
    int chance = score_part(a->result.chance_bonus, count_at, 570);
    int penalties = score_part(a->result.penalties, count_at, 780);
    int display_score = classic || !won ? score : ui_max(0, base + speed + chance - penalties);
    int lesson = a->mode == MODE_LESSON;
    int daily = a->mode == MODE_DAILY;
    int middle_width = b.w, x = b.x;
    int top = b.y + (b.h >= 16 ? 2 : 1);
    int button_h = b.h >= 22 ? 3 : 1;
    TcRect buttons = { x, b.y + b.h - button_h, b.w, button_h };
    int gap = b.h >= 18;
    int hero_h = buttons.y - top - 4 - 2 * gap;
    int face_w = ui_min(b.w * 2 / 5, ui_max(12, hero_h * 2 + 3));
    int summary_width = b.w - face_w - 1;
    int tile_h = hero_h >= 9 ? 5 : hero_h >= 7 ? 3 : 1;
    int tile_y = top + (hero_h - tile_h) / 2;
    int sy = top + hero_h - 2 + gap;
    char line[180];
    const char *subtitle = lesson ? "示例局 · 不计战绩" : !classic && a->new_record ? "个人新纪录" :
                           won ? "解码完成" : "再试一次吧";
    ui_title(l, classic ? (a->mode == MODE_DECIMAL ? "01" : "09") : lesson ? "L" : daily ? "D" :
             a->mode == MODE_SOLO ? "02" : "03", lesson ? "教学完成" : daily ? "每日挑战" : "回合结算",
             hero_h < 6 ? NULL : classic ? tui_mode_name(a->mode) : difficulty_name(a->difficulty));
    art_companion((TcRect){ x + b.w - face_w, top + ui_min(0, hero_h - 6), face_w, ui_max(6, hero_h) },
                  TC_BLACK, won ? HEROINE_WIN : HEROINE_MISS);
    tc_center((TcRect){ x, top, summary_width, 1 }, won ? TC_MINT : TC_DANGER, TC_BLACK,
              won ? "✦  破译成功  ✦" : "◇  机会耗尽  ◇");
    tc_center((TcRect){ x, top + 1, summary_width, 1 }, TC_SOFT, TC_BLACK, subtitle);
    answer_tiles((TcRect){ x, tile_y, summary_width, tile_h }, secret, age, won, quiet);
    if (show_secret && secret[0]) {
        snprintf(line, sizeof(line), "正确答案  %s", secret);
        tc_center((TcRect){ x, sy - gap, summary_width, 1 }, TC_SOFT, TC_BLACK, line);
    }
    if (classic && a->mode == MODE_DECIMAL) { snprintf(line, sizeof(line), "猜测次数  %d", used); }
    else if (!classic && won && count_at >= 990) { snprintf(line, sizeof(line), "%03d  分    /    ◆ %s", display_score, rank_for_score(score)); }
    else { snprintf(line, sizeof(line), "%03d  分", display_score); }
    tc_center((TcRect){ x, sy + 1 - gap, summary_width, 1 }, won ? TC_WHITE : TC_DANGER, TC_BLACK, line);
    if (max_attempts) {
        if (classic) { snprintf(line, sizeof(line), "已用机会  %d/%d", used, max_attempts); }
        else { snprintf(line, sizeof(line), middle_width < 52 ? "已用 %d/%d  %d 秒  提示 %d  重复 %d" :
                        "已用 %d/%d  ·  用时 %d 秒  ·  提示 %d  ·  重复 %d", used, max_attempts,
                        a->result.seconds, a->result.hints_used, a->result.duplicates); }
        ui_tag(x, sy + 2, middle_width, line, TC_PAPER, TC_PANEL);
    }
    if (!classic && won) {
        snprintf(line, sizeof(line), middle_width < 52 ? "基础%d + 速度%d + 机会%d − 扣分%d" :
                 "基础 %d  +  速度 %d  +  机会 %d  −  扣分 %d", base, speed, chance, penalties);
        ui_tag(x, sy + 3, middle_width, line, TC_SOFT, TC_COAL);
    }
    if (!classic && a->new_achievements && sy + 4 < buttons.y) {
        badges((TcRect){ x + 1, sy + 4, middle_width - 2, 1 }, a->new_achievements);
    }
    if (daily || lesson) {
        const int ids[] = { A_MENU, lesson ? A_LESSON : A_DAILY, A_ARCHIVE };
        const char *labels[] = { "回到大厅", lesson ? "再学一次" : "今日挑战", "R 回放" };
        if (lesson) { snprintf(line, sizeof(line), "提示消耗 1 次并扣 5 分 · 重复扣 3 分"); }
        else { snprintf(line, sizeof(line), "%s   连续完成 %d 天", a->practice ? "练习不计分" : "首次成绩", daily_streak(a->profile, a->day)); }
        tc_center((TcRect){ x, sy + 5, middle_width, 1 }, TC_LILAC, TC_BLACK, line);
        ui_buttons(buttons, ids, labels, lesson || !a->profile->slot ? 2 : 3, 0);
        return;
    }
    if (a->mode == MODE_ROUTE && !classic && sy + 5 < buttons.y) {
        tc_printf(x + 1, sy + 5, middle_width - 2, TC_SOFT, TC_BLACK, "关卡 %d/3    累计 %d 分    复活币 ×%d",
                  a->route.level, a->route.score, a->route.revives);
    }
    if (a->mode == MODE_ROUTE && !classic) {
        const int ids[] = { won ? A_ADVANCE : a->route.revives ? A_REVIVE : A_MENU, A_ARCHIVE, A_MENU };
        const char *const labels[] = { won ? a->route.level == 3 ? "完成试炼" : "下一关" :
                                       a->route.revives ? "使用复活币" : "结算试炼", "R 回放", "结束试炼" };
        ui_buttons(buttons, ids, labels, won || a->route.revives ? 3 : 2, 0);
    } else {
        const int ids[] = { A_REPLAY, A_MENU, A_ARCHIVE };
        const char *const labels[] = { "再来一局", "回到大厅", "R 回放" };
        ui_buttons(buttons, ids, labels, classic ? 2 : 3, 0);
    }
}

#else
typedef int arena_requires_windows;
#endif
