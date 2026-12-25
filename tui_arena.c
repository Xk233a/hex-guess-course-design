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
    int decimal = a->mode == MODE_DECIMAL;
    int max_attempts = classic ? (decimal ? 0 : 8) : a->game.max_attempts;
    int attempts = classic ? a->classic.used : a->game.attempts_used;
    int remaining = ui_max(0, max_attempts - attempts);
    int meter_width = r.w >= 60 ? 18 : 9;
    int x = r.x, y = r.y;
    int color = max_attempts && remaining <= 2 ? TC_DANGER : TC_CYAN;
    tc_line(x, y, r.w, ' ', TC_BLACK, TC_BLACK);
    if (max_attempts) {
        tc_printf(x, y, 10, TC_PAPER, TC_BLACK, "机会 %d/%d", remaining, max_attempts);
        tc_meter(x + 10, y, meter_width, remaining, max_attempts, color, TC_GLOW2, TC_BLACK);
    } else {
        tc_printf(x, y, 18, TC_PAPER, TC_BLACK, "已猜 %d 次", attempts);
        tc_text(x + 19, y, 16, TC_MUTED, TC_BLACK, "无限机会");
    }
    if (!classic) {
        int at = x + 11 + meter_width;
        if (a->game.max_hints) {
            tc_printf(at, y, 11, TC_LILAC, TC_BLACK, "提示 %d/%d", a->game.hints_left, a->game.max_hints);
        } else { tc_text(at, y, 11, TC_MUTED, TC_BLACK, "无提示"); }
        if (a->mode == MODE_SPRINT) {
            int remaining_time = sprint_remaining(&a->sprint, a->now);
            tc_printf(x + r.w - 7, y, 7, remaining_time <= 10 ? TC_DANGER : TC_MINT, TC_BLACK, "%02d 秒", remaining_time);
        } else {
            tc_printf(x + r.w - 7, y, 7, TC_MUTED, TC_BLACK, "%02d:%02d", ui_min(99, elapsed(a) / 60), elapsed(a) % 60);
        }
    }
}

static void slots(const TuiApp *a, TcRect r, int classic)
{
    int decimal = a->mode == MODE_DECIMAL;
    int n = decimal ? 1 : 3;
    int gap = r.w >= 44 ? 3 : 1;
    int w = ui_min(17, (r.w - gap * (n - 1)) / n);
    int x = r.x + (r.w - w * n - gap * (n - 1)) / 2;
    uint64_t age = a->impact_at ? a->now - a->impact_at : 10000;
    int i;
    for (i = 0; i < n; i++) {
        char mark = 0, digit = ' ';
        int lit = i < a->input_length;
        int editing = i == a->input_length && !a->reached_end && !a->command_open;
        int known = !classic && a->game.hint_revealed[i];
        int border, fg, bg;
        int draw_feedback = !classic && a->feedback_on && !a->input_length && !a->command_open;
        TcRect tile = { x + i * (w + gap), r.y, w, r.h };
        if (lit) { digit = a->input[i]; }
        if (draw_feedback) {
            digit = a->feedback.guess[i];
            if (a->reduced || !a->settings.flash || age >= (uint64_t)(125 + i * 54)) { mark = a->feedback.marks[i]; }
            editing = 0;
        } else if (classic && !a->input_length && a->classic.used > 0 && a->classic.entry[0]) {
            digit = a->classic.entry[i];
            editing = 0;
        }
        border = mark == '+' ? TC_MINT : mark == 'o' ? TC_LILAC : editing ? TC_CYAN : TC_EDGE;
        fg = mark ? mark_color(mark) : lit || digit != ' ' ? TC_WHITE : TC_MUTED;
        bg = mark == '+' ? TC_JADE : mark == 'o' || lit || editing ? TC_INDIGO : TC_COAL;
        if (known && a->hint_position == i && age < 600 && !a->reduced && a->settings.flash) { border = TC_LILAC; bg = TC_INDIGO; }
        tc_box(tile, border, bg);
        if (r.h >= 5 && !decimal && (!known || w >= 13)) {
            tc_printf(tile.x + 1, tile.y, w - 2, TC_SOFT, bg, " %02d ", i + 1);
        }
        if (known) {
            char text[12];
            snprintf(text, sizeof(text), "已知 %c", a->game.secret[i]);
            ui_tag(tile.x + ui_max(0, w - 7), tile.y, 6, text, TC_LILAC, bg);
        }
        art_digit((TcRect){ tile.x + 1, tile.y + 1, tile.w - 2, tile.h - 2 }, digit, fg, bg);
        if (mark) {
            tc_pixel(tile.x + tile.w - 2, tile.y + (tile.h - 1) / 2, (unsigned char)mark, mark_color(mark), bg);
        } else if (editing && (!a->reduced && a->settings.flash && (a->now / 500) % 2 == 0)) {
            tc_pixel(tile.x + tile.w / 2, tile.y + tile.h - 1, 0x2501, TC_LILAC, bg);
        }
        if (draw_feedback && !a->reduced && a->settings.flash && age < 270) {
            int start = ui_min(w - 2, 1 + (int)(age * (uint64_t)(w - 2) / 270));
            tc_pixel(tile.x + start, tile.y + tile.h - 1, 0x2582, TC_BRIGHT, bg);
        }
    }
}

static void keypad(TcRect r, int decimal)
{
    int row, col;
    int columns = decimal ? 5 : 8;
    int h = ui_max(1, r.h / 2);
    int gap = r.w >= 34 ? 1 : 0;
    int width = ui_min(8, (r.w - (columns - 1) * gap) / columns);
    int x = r.x + (r.w - columns * width - (columns - 1) * gap) / 2;
    for (row = 0; row < 2; row++) {
        for (col = 0; col < columns; col++) {
            int i = row * columns + col;
            char label[2] = { HEX_POOL[i], '\0' };
            ui_button((TcRect){ x + col * (width + gap), r.y + row * h, width, h },
                      A_DIGIT + i, label, BUTTON_PLAIN);
        }
    }
}

void ui_history(const TuiApp *a, TcRect r, int offset, int classic)
{
    int count = classic ? a->classic.count : a->game.history_count;
    int y = r.y;
    int i, j;
    if (r.h < 1 || r.w < 16) { return; }
    if (!count) {
        tc_text(r.x, y, r.w, TC_MUTED, TC_PANEL, "暂无猜测记录");
        return;
    }
    for (i = offset; i < count && y < r.y + r.h; i++, y++) {
        int bg = i % 2 ? TC_COAL : TC_PANEL;
        tc_line(r.x, y, r.w, ' ', TC_BLACK, bg);
        if (r.w < 18) {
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
            if (r.w >= 28) {
                tc_printf(r.x + r.w - 9, y, 8, TC_PAPER, bg, "%d / %d", g->history_exact[i], g->history_partial[i]);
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
        ui_tag(r.x, r.y, r.w, "", TC_LILAC, TC_INDIGO);
        tc_printf(r.x + 1, r.y, r.w - 2, TC_LILAC, TC_INDIGO, "> /%s%s", a->command,
                  a->reduced || !a->settings.flash || (a->now / 450) % 2 == 0 ? "_" : "");
    } else if (a->mode == MODE_LESSON) {
        tc_text(r.x, r.y, r.w, TC_BRIGHT, background, lesson_instruction(a->game.attempts_used));
    } else if (a->feedback_on && !a->reduced && a->settings.flash && a->impact_at && a->now - a->impact_at < 120) {
        tc_text(r.x, r.y, r.w, TC_CYAN, background, "▰ ▰ ▰  正在比对");
    } else if (a->signal[0]) {
        tc_text(r.x, r.y, r.w, a->signal_color, background, a->signal);
    } else {
        tc_text(r.x, r.y, r.w, TC_SOFT, background, classic && a->mode == MODE_DECIMAL ?
                "选择一个 0–9 的数字" : classic ? "输入三位十六进制字符" : "输入三位互不重复的字符");
    }
}

static void arena_tools(const TuiApp *a, Layout l, int classic)
{
    TcRect b = l.body;
    int expert[] = { A_HINT, A_TABLE, A_STATUS, A_COMMANDS, A_RESTART, A_BACK };
    const int basics[] = { A_HELP, A_TABLE, A_SETTINGS, A_BACK };
    const char *short_expert[] = { "提示", "对照", "记录", "指令", "重开", "返回" };
    const char *long_expert[] = { "F4 提示", "F2 对照", "F3 记录", "/ 指令", "F5 重开", "Esc 返回" };
    const char *const basic[] = { "F1 帮助", "F2 对照", "F10 设置", "返回" };
    TcRect row = { b.x, b.y + b.h - 1, b.w, 1 };
    if (tui_can_save(a)) {
        expert[3] = A_SAVE;
        short_expert[3] = "存档";
        long_expert[3] = "F6 存档";
    } else if (a->mode == MODE_DAILY || a->mode == MODE_SPRINT) {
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
    else { ui_buttons(row, expert, b.w < 60 ? short_expert : long_expert, 6, -1); }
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
    int figure = ui_min(r.w - label_width - 1, r.h * 2);
    int x = r.x + (r.w - figure - label_width - 1) / 2;
    int label_x = x + figure + 1;
    int cy = r.y + r.h / 2;
    tc_fill(r, ' ', TC_COAL, TC_COAL);
    if (figure < (r.h - 1) * 2) {
        char label[48];
        snprintf(label, sizeof(label), "搭档 · %s", tag);
        art_companion((TcRect){ r.x, r.y, r.w, r.h - 1 }, TC_COAL, mood);
        tc_center((TcRect){ r.x, r.y + r.h - 1, r.w, 1 }, color, TC_COAL, label);
        return;
    }
    art_companion((TcRect){ x, r.y, figure, r.h }, TC_COAL, mood);
    tc_center((TcRect){ label_x, cy - 1, label_width, 1 }, TC_MUTED, TC_COAL, "搭档");
    tc_center((TcRect){ label_x, cy, label_width, 1 }, color, TC_COAL, tag);
}

static void compact_exclusions(const TuiApp *a, TcRect r)
{
    int i;
    if (r.w < 22 || r.h < 1) { return; }
    tc_text(r.x, r.y, 6, TC_MUTED, TC_PANEL, "可用");
    for (i = 0; i < 16; ++i) {
        int gone = a->game.excluded[i];
        tc_pixel(r.x + 6 + i, r.y, gone ? 0x00b7 : (unsigned char)HEX_POOL[i],
                 gone ? TC_MUTED : TC_CYAN, TC_PANEL);
    }
}

void ui_arena(const TuiApp *a, Layout l)
{
    int classic = a->view == V_CLASSIC;
    int decimal = a->mode == MODE_DECIMAL;
    TcRect b = l.body;
    int wide = b.w >= 73 && b.h >= 16;
    int end = b.y + b.h - 1;
    const int actions[] = { A_ERASE, A_CLEAR, A_SUBMIT };
    const char *const labels[] = { "⌫  退格", "清空", "提交 ↵" };
    const char *const commands[] = { "⌫  退格", "清空", "执行 ↵" };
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
    ui_title(l, classic ? "0X" : a->mode == MODE_DAILY ? "D" : a->mode == MODE_SPRINT ? "T" :
             a->mode == MODE_LESSON ? "L" : a->mode == MODE_DUEL ? "04" : a->mode == MODE_ROUTE ? "03" : "02",
             tui_mode_name(a->mode), !classic && b.w < 52 ? NULL : meta);
    if ((l.compact || b.w < 52) && !classic) {
        int x = b.x + 7 + tc_text_width(tui_mode_name(a->mode)) + 1;
        tc_text(x, b.y, b.x + b.w - x, TC_MUTED, TC_BLACK, meta);
    }
    resource_bar(a, (TcRect){ b.x, b.y + 1, b.w, 1 }, classic);

    if (wide) {
        int left = ui_min(b.w - 34, (b.w - 2) * 58 / 100);
        int py = b.y + 3, ph = end - py - 1;
        int action_y = py + ph - 2;
        int slot_h = ph >= 13 ? 5 : 3;
        int signal_y = py + slot_h + 2;
        int keypad_y = signal_y + 2;
        int key_h = ui_min(4, action_y - keypad_y - 1);
        TcRect pit = { b.x, py, left, ph };
        TcRect log = { b.x + left + 2, py, b.w - left - 2, ph };
        int pulse = a->impact_at && !a->reduced && a->settings.flash && a->now - a->impact_at < 475;
        int log_top = classic ? 1 : 2;
        int available = ph - log_top - (classic ? 0 : 1);
        int actor_h = ui_min(available - 1, ui_min(20, ui_max(8, available - 5)));
        int history_cap = ui_min(HISTORY_MAX, available - actor_h);
        int history_count = classic ? a->classic.count : a->game.history_count;
        int history_offset = ui_max(0, history_count - history_cap);
        ui_panel(pit, " 录入面板 ", pulse ? a->signal_color : TC_EDGE);
        slots(a, (TcRect){ pit.x + 2, py + 1, pit.w - 4, slot_h }, classic);
        arena_signal(a, (TcRect){ pit.x + 3, signal_y, pit.w - 6, 1 }, TC_PANEL, classic);
        if (a->command_open && signal_y + 1 < action_y) {
            tc_text(pit.x + 3, signal_y + 1, pit.w - 6, TC_MUTED, TC_PANEL,
                    a->mode == MODE_SPRINT ? "HINT HELP TABLE STATUS END" :
                    a->mode == MODE_DAILY ? "HINT HELP TABLE STATUS MENU" :
                    tui_can_save(a) ? "HINT HELP TABLE STATUS SAVE" : "HINT HELP TABLE STATUS MENU");
        }
        if (key_h < 2) { keypad_y = action_y - 2; key_h = 2; }
        if (a->command_open) { keypad_y = signal_y + 2; }
        else { keypad((TcRect){ pit.x + 2, keypad_y, pit.w - 4, key_h }, classic && decimal); }
        if (ph >= 23) {
            int graph_y = a->command_open ? keypad_y + 2 : keypad_y + key_h + 1;
            int graph_h = ui_min(6, action_y - graph_y - 1);
            art_trace((TcRect){ pit.x + 4, graph_y, pit.w - 8, graph_h }, a->now, a->reduced);
        }
        ui_buttons((TcRect){ pit.x + 2, action_y, pit.w - 4, 1 }, actions, a->command_open ? commands : labels, 3, 2);

        ui_panel(log, classic ? " 猜测记录 " : " 猜测历史 ", TC_GLOW3);
        if (!classic) {
            tc_text(log.x + 2, log.y + 1, log.w - 4, TC_MUTED, TC_PANEL, "次数 猜测  反馈");
            tc_text(log.x + log.w - 11, log.y + 1, 8, TC_MUTED, TC_PANEL, "正/错");
        }
        ui_history(a, (TcRect){ log.x + 2, log.y + log_top, log.w - 4, history_cap }, history_offset, classic);
        if (!classic) { compact_exclusions(a, (TcRect){ log.x + 2, log.y + ph - actor_h - 1, log.w - 4, 1 }); }
        companion(a, (TcRect){ log.x + 2, log.y + ph - actor_h, log.w - 4, actor_h }, classic);
    } else {
        /* Even 40x16 has room for an eight-row column: last guess, 12px face, caption.
           The signal gets the full width below the tools on short/narrow consoles. */
        int top = b.y + 2, height = end - top;
        int right = ui_max(16, b.w * 2 / 5);
        int left = b.w - right - 1;
        int side_x = b.x + left + 1;
        int cap = ui_min(HISTORY_MAX, ui_min(height - 7, ui_max(1, height / 4)));
        int count = classic ? a->classic.count : a->game.history_count;
        int slot_h = height >= 10 ? 5 : 3;
        int key_h = height >= 13 ? 4 : 2;
        int kp_y = top + slot_h + ui_max(0, (height - slot_h - key_h - 1) / 2);
        const char *short_labels[] = { "退格", "清空", a->command_open ? "执行" : "提交" };
        slots(a, (TcRect){ b.x, top, left, slot_h }, classic);
        arena_signal(a, (TcRect){ b.x, end + 1, b.w, 1 }, TC_BLACK, classic);
        if (a->command_open) {
            tc_text(b.x, kp_y, left, TC_SOFT, TC_BLACK, "HINT HELP TABLE");
            tc_text(b.x, kp_y + 1, left, TC_SOFT, TC_BLACK, a->mode == MODE_SPRINT ? "STATUS END MENU" :
                    a->mode == MODE_DAILY ? "STATUS MENU" : tui_can_save(a) ? "STATUS SAVE RESTART" : "STATUS RESTART MENU");
        } else { keypad((TcRect){ b.x, kp_y, left, key_h }, classic && decimal); }
        ui_buttons((TcRect){ b.x, end - 1, left, 1 }, actions, short_labels, 3, 2);
        ui_history(a, (TcRect){ side_x, top, right, cap }, ui_max(0, count - cap), classic);
        companion(a, (TcRect){ side_x, top + cap, right, height - cap }, classic);
    }
    arena_tools(a, l, classic);
}

static void answer_tiles(TcRect r, const char *secret, uint64_t age, int won, int reduced)
{
    int i, count = (int)strlen(secret);
    int cell_width = r.h >= 5 ? 11 : 5;
    int empty = count * cell_width + (count - 1) * 2;
    int x = r.x + (r.w - empty) / 2;
    for (i = 0; i < count; i++) {
        int show = reduced || age >= (uint64_t)(350 + i * 105);
        int color = show ? won ? TC_LILAC : TC_PAPER : TC_MUTED;
        char ch = show ? secret[i] : HEX_POOL[(age / 44 + i * 3) % 16];
        TcRect tile = { x, r.y, cell_width, r.h };
        if (r.h >= 3) { tc_box(tile, won ? TC_CYAN : TC_EDGE, TC_PANEL); }
        else { tc_fill(tile, ' ', TC_INDIGO, TC_INDIGO); }
        art_digit((TcRect){ tile.x + 1, tile.y + (r.h >= 3), tile.w - 2, r.h - (r.h >= 3 ? 2 : 0) }, ch, color,
                  r.h >= 3 ? TC_PANEL : TC_INDIGO);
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
    x = row.x + tc_text(row.x, row.y, row.w, TC_CYAN, TC_BLACK, "✦ 新成就  ");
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
    TcRect b = l.body;
    int classic = a->view == V_CLASSIC_END;
    int won = classic ? a->classic.won : a->result.won;
    const char *secret = classic ? a->classic.secret : a->game.secret;
    int score = classic ? a->classic.score : a->result.score;
    int used = classic ? a->classic.used : a->result.attempts_used;
    int max_attempts = classic && a->mode == MODE_DECIMAL ? 0 : classic ? 8 : a->result.max_attempts;
    int big = b.h >= 18 && b.w >= 54;
    uint64_t age = a->now - a->opened_at;
    int quiet = a->reduced || !a->settings.flash;
    int show_secret = quiet || age >= 560;
    uint64_t count_at = a->reduced ? 1500u : age;
    int base = score_part(a->result.base_score, count_at, 150);
    int speed = score_part(a->result.speed_bonus, count_at, 360);
    int chance = score_part(a->result.chance_bonus, count_at, 570);
    int penalties = score_part(a->result.penalties, count_at, 780);
    int display_score = classic || !won ? score : ui_max(0, base + speed + chance - penalties);
    int lesson = a->mode == MODE_LESSON;
    int daily = a->mode == MODE_DAILY;
    int middle_width = ui_min(74, b.w);
    int summary_width = middle_width;
    int x = b.x + (b.w - middle_width) / 2;
    int h = b.h;
    int y = b.y;
    char line[180];

    ui_title(l, classic ? "0X" : lesson ? "L" : daily ? "D" : a->mode == MODE_SOLO ? "02" : "03",
             lesson ? "教学完成" : daily ? "每日挑战" : "回合结算",
             b.w < 46 ? NULL : classic ? tui_mode_name(a->mode) : difficulty_name(a->difficulty));
    if (big && b.w >= 74) {
        int wings = (b.w - 42) / 2;
        art_lock((TcRect){ b.x, y + 4, wings, 6 }, won, won ? TC_CYAN : TC_MUTED, TC_BLACK);
        int portrait_w = ui_max(16, wings);
        art_companion((TcRect){ b.x + b.w - portrait_w, y + 3, portrait_w, ui_min(12, h - 8) }, TC_BLACK,
                      won ? HEROINE_WIN : HEROINE_MISS);
    } else {
        int portrait_w = big ? 16 : 12;
        if (b.w < 2 * portrait_w + (big ? 39 : 25)) { summary_width -= portrait_w + 1; }
        art_companion((TcRect){ b.x + b.w - portrait_w, y + (big ? 2 : 0), portrait_w, portrait_w / 2 },
                      TC_BLACK, won ? HEROINE_WIN : HEROINE_MISS);
    }
    TcRect hero = { x, y + (big ? 2 : 1), summary_width, 1 };
    tc_center(hero, won ? TC_LILAC : TC_DANGER, TC_BLACK, won ? "✦  破译成功  ✦" : "◇  机会耗尽  ◇");
    tc_center((TcRect){ x, hero.y + 1, summary_width, 1 }, TC_MUTED, TC_BLACK, lesson ? "示例局 · 不计战绩" :
              !classic && a->new_record ? "◆  个人新纪录  ◆" : won ? "S U C C E S S" : "R O U N D   C L O S E D");
    answer_tiles((TcRect){ x, hero.y + (big ? 3 : 2), summary_width, big ? 5 : 1 }, secret, age, won, quiet);
    int sy = hero.y + (big ? 9 : 3);
    if (show_secret && secret[0]) {
        snprintf(line, sizeof(line), "正确答案  %s", secret);
        tc_center((TcRect){ x, sy, summary_width, 1 }, TC_SOFT, TC_BLACK, line);
    }
    if (classic && a->mode == MODE_DECIMAL) { snprintf(line, sizeof(line), "猜测次数  %d", used); }
    else if (!classic && won && count_at >= 990) { snprintf(line, sizeof(line), "%03d  分    /    ◆ %s", display_score, rank_for_score(score)); }
    else { snprintf(line, sizeof(line), "%03d  分", display_score); }
    tc_center((TcRect){ x, sy + 1, summary_width, 1 }, won ? TC_WHITE : TC_DANGER, TC_BLACK, line);
    if (max_attempts) {
        if (classic) { snprintf(line, sizeof(line), "已用机会  %d/%d", used, max_attempts); }
        else { snprintf(line, sizeof(line), middle_width < 52 ? "已用 %d/%d  %d 秒  提示 %d  重复 %d" :
                        "已用 %d/%d  ·  用时 %d 秒  ·  提示 %d  ·  重复 %d", used, max_attempts,
                        a->result.seconds, a->result.hints_used, a->result.duplicates); }
        tc_center((TcRect){ x, sy + 2, middle_width, 1 }, TC_PAPER, TC_BLACK, line);
    }
    if (!classic && won) {
        snprintf(line, sizeof(line), middle_width < 52 ? "基础%d + 速度%d + 机会%d − 扣分%d" :
                 "基础 %d  +  速度 %d  +  机会 %d  −  扣分 %d", base, speed, chance, penalties);
        tc_center((TcRect){ x, sy + 3, middle_width, 1 }, TC_SOFT, TC_BLACK, line);
    }
    if (!classic && a->new_achievements && sy + 4 < y + h - 1) {
        badges((TcRect){ x + 1, sy + 4, middle_width - 2, 1 }, a->new_achievements);
    }
    if (daily || lesson) {
        const int ids[] = { A_MENU, lesson ? A_LESSON : A_DAILY, A_ARCHIVE };
        const char *labels[] = { "回到大厅", lesson ? "再学一次" : "今日挑战", "R 回放" };
        if (lesson) { snprintf(line, sizeof(line), "提示消耗 1 次并扣 5 分 · 重复扣 3 分"); }
        else { snprintf(line, sizeof(line), "%s   连续完成 %d 天", a->practice ? "练习不计分" : "首次成绩", daily_streak(a->profile, a->day)); }
        tc_center((TcRect){ x, sy + 5, middle_width, 1 }, TC_LILAC, TC_BLACK, line);
        ui_buttons((TcRect){ x, y + h - 1, middle_width, 1 }, ids, labels, lesson || !a->profile->slot ? 2 : 3, 0);
        return;
    }
    if (a->mode == MODE_ROUTE && !classic && sy + 5 < y + h - 1) {
        tc_printf(x + 1, sy + 5, middle_width - 2, TC_SOFT, TC_BLACK, "关卡 %d/3    累计 %d 分    复活币 ×%d",
                  a->route.level, a->route.score, a->route.revives);
    }
    if (a->mode == MODE_ROUTE && !classic) {
        const int ids[] = { won ? A_ADVANCE : a->route.revives ? A_REVIVE : A_MENU, A_ARCHIVE, A_MENU };
        const char *const labels[] = { won ? a->route.level == 3 ? "完成试炼" : "下一关" :
                                       a->route.revives ? "使用复活币" : "结算试炼", "R 回放", "结束试炼" };
        ui_buttons((TcRect){ x, y + h - 1, middle_width, 1 }, ids, labels, won || a->route.revives ? 3 : 2, 0);
    } else {
        const int ids[] = { A_REPLAY, A_MENU, A_ARCHIVE };
        const char *const labels[] = { "再来一局", "回到大厅", "R 回放" };
        ui_buttons((TcRect){ x, y + h - 1, middle_width, 1 }, ids, labels, classic ? 2 : 3, 0);
    }
}

#else
typedef int arena_requires_windows;
#endif
