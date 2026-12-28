#ifdef _WIN32
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "tui_views.h"

const char *const ui_achievement[ACH_COUNT] = {
    "初次破译", "极速专家", "独立推理", "密码大师", "闯关英雄", "对战冠军"
};

static const char *const achievement_note[ACH_COUNT] = {
    "首次解开密码", "3 次机会内成功", "全程未用提示", "单局达到 130 分", "连续通过三关", "赢得双人对战"
};

static TcRect bottom(Layout l, int wanted_width)
{
    TcRect b = l.body;
    int width = ui_min(wanted_width, b.w);
    return (TcRect){ b.x + (b.w - width) / 2, b.y + b.h - 1, width, 1 };
}

static void difficulty_option(TcRect r, int hard)
{
    int state = tc_target(r, hard ? A_HARD : A_EASY);
    int bg = state ? TC_INDIGO : TC_PANEL;
    int tall = r.h >= 12;
    int art = r.h - (tall ? 5 : 3);
    int y = r.y + art + tall;
    tc_fill(r, ' ', bg, bg);
    art_landscape((TcRect){ r.x, r.y, r.w, art }, hard);
    tc_center((TcRect){ r.x, y, r.w, 1 }, state ? TC_WHITE : TC_SOFT, bg,
              hard ? "2  困难" : "1  简单");
    tc_center((TcRect){ r.x, y + 1 + tall, r.w, 1 }, state ? TC_BRIGHT : TC_SOFT, bg,
              r.w >= 24 ? (hard ? "5 次机会  ·  无提示" : "8 次机会  ·  2 次提示") :
                          (hard ? "5 次机会  无提示" : "8 次机会  2 次提示"));
    if (state) {
        tc_pixel(r.x + 1, y, 0x203a, TC_CYAN, bg);
        ui_surface((TcRect){ r.x, r.y + r.h - 1, r.w, 1 }, state == 3 ? TC_WHITE : TC_FOCUS);
    }
}

static void difficulty_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int gap = b.w >= 62 ? 3 : 1;
    int w = (b.w - gap) / 2;
    int offset = b.h >= 21 ? 3 : 2;
    int h = b.h - offset - (b.h >= 15 ? 2 : 1);
    ui_menu_title(l, ui_mode_action(a->mode), "选择难度", tui_mode_name(a->mode));
    difficulty_option((TcRect){ b.x, b.y + offset, w, h }, 0);
    difficulty_option((TcRect){ b.x + w + gap, b.y + offset, b.w - w - gap, h }, 1);
    ui_back(l);
}

static void name_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    TcRect row = ui_actions(l);
    int y = b.y + 2;
    int h = row.y - y - 1;
    int inset = h >= 8;
    int field = y + 3 + inset;
    const char *prompt = "创建玩家档案";
    const int ids[] = { A_ADVANCE, A_BACK };
    const char *const labels[] = { "确认名称", "取消" };
    int written;
    ui_title(l, "ID", "输入名称", "PLAYER NAME");
    ui_panel((TcRect){ b.x, y, b.w, h }, NULL, TC_CYAN);
    tc_text(b.x + 2, y + inset, b.w - 4, TC_CYAN, TC_PANEL, prompt);
    tc_printf(b.x + 2, y + 1 + inset, b.w - 4, TC_SOFT, TC_PANEL, "直接回车使用 %s", tui_name_default(a));
    ui_surface((TcRect){ b.x + 1, field - inset, b.w - 2, 1 + 2 * inset }, TC_INDIGO);
    tc_text(b.x + 2, field, 2, TC_CYAN, TC_INDIGO, "›");
    written = tc_text(b.x + 4, field, b.w - 7, TC_WHITE, TC_INDIGO, a->name);
    if (a->reduced || !a->settings.flash || (a->now / 490) % 2 == 0) {
        tc_pixel(b.x + 4 + written, field, 0x258f, TC_CYAN, TC_INDIGO);
    }
    tc_text(b.x + 2, y + h - 2, b.w - 4, TC_MUTED, TC_PANEL,
            "支持中文 · 最多 31 字节");
    ui_buttons(row, ids, labels, 2, 0);
}

static void route_nodes(const TuiApp *a, TcRect row)
{
    int gap = (row.w >= 58) ? 3 : 1;
    int width = (row.w - 2 * gap) / 3;
    int i;
    for (i = 0; i < 3; i++) {
        int passed = i + 1 < a->route.level || a->route_stage == ROUTE_CLEARED;
        int active = i + 1 == a->route.level && a->route_stage == ROUTE_READY;
        const char *label = passed ? "已通过" : active ? "当前" : "待挑战";
        TcRect c = { row.x + i * (width + gap), row.y, width, row.h };
        char name[20];
        snprintf(name, sizeof(name), "%02d  %s", i + 1, label);
        int bg = passed ? TC_JADE : active ? TC_INDIGO : TC_PANEL;
        int fg = passed ? TC_MINT : active ? TC_BRIGHT : TC_MUTED;
        tc_fill(c, ' ', bg, bg);
        if (row.h >= 6) {
            art_digit((TcRect){ c.x, c.y + 1, c.w, 3 }, (char)('1' + i), fg, bg);
            tc_center((TcRect){ c.x, c.y + c.h - 2, c.w, 1 }, fg, bg, label);
        } else { tc_center(c, fg, bg, name); }
    }
}

static void route_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = b.w, x = b.x;
    int y = b.y + 2;
    int tall = b.h >= 16;
    int graph_h = tall ? 6 : 3;
    int sy = y + graph_h + 1;
    char line[128];
    int passed = a->route_stage == ROUTE_CLEARED;
    int waiting = a->route_stage == ROUTE_READY;
    const int ids[] = { A_ADVANCE, A_MENU };
    const char *const labels[] = { waiting ? "开始第 1 关" : "回到大厅", "取消" };
    ui_menu_title(l, A_PLAY_ROUTE, waiting ? "三关试炼" : passed ? "三关全部通过" : "本次试炼结束", "CHALLENGE");
    route_nodes(a, (TcRect){ x, y, width, graph_h });
    snprintf(line, sizeof(line), "%s    复活币 ×%d", difficulty_name(a->difficulty), a->route.revives);
    tc_center((TcRect){ x, sy, width, 1 }, TC_LILAC, TC_BLACK, line);
    if (waiting) {
        tc_center((TcRect){ x, sy + 1, width, 1 }, TC_SOFT, TC_BLACK, "每关生成新密码，得分累计。");
        tc_center((TcRect){ x, sy + 2, width, 1 }, TC_SOFT, TC_BLACK, "用复活币可重试失败的关卡。");
    } else {
        snprintf(line, sizeof(line), "累计 %d 分   ·   用时 %d 秒", a->route.score, a->route.seconds);
        tc_center((TcRect){ x, sy + 1, width, 1 }, TC_PAPER, TC_BLACK, line);
        if (tall) {
            snprintf(line, sizeof(line), "共用机会 %d  ·  提示 %d  ·  重复 %d",
                     a->route.attempts, a->route.hints, a->route.duplicates);
            tc_center((TcRect){ x, sy + 2, width, 1 }, TC_SOFT, TC_BLACK, line);
        }
        tc_center((TcRect){ x, sy + (tall ? 3 : 2), width, 1 }, TC_CYAN, TC_BLACK,
                  passed ? (a->new_achievements & ACH_CHALLENGE) ? "✦ 新成就 · 闯关英雄" :
                           a->board_saved ? "已进入本组前五" : "本次未上榜" : "未完成三关，本次试炼未上榜");
    }
    ui_buttons(ui_actions(l), ids, labels, waiting ? 2 : 1, 0);
}

static void duel_card(const TuiApp *a, TcRect r, int index, const char *status, int active)
{
    char heading[36];
    int edge = active ? TC_CYAN : TC_EDGE;
    snprintf(heading, sizeof(heading), " 玩家 %d ", index + 1);
    ui_panel(r, heading, edge);
    tc_line(r.x + 1, r.y + 1, r.w - 2, ' ', TC_PANEL, TC_PANEL);
    tc_center((TcRect){ r.x + 1, r.y + 1, r.w - 2, 1 }, TC_WHITE, TC_PANEL, a->duel_name[index]);
    tc_center((TcRect){ r.x + 1, r.y + r.h - 2, r.w - 2, 1 }, active ? TC_LILAC : TC_SOFT, TC_PANEL, status);
    if (r.h >= 8) {
        art_lock((TcRect){ r.x + 1, r.y + 2, r.w - 2, r.h - 4 }, active, active ? TC_CYAN : TC_MUTED, TC_PANEL);
    }
}

/* Keep the input caret visible even when a 31-byte name is wider than one
   half of the minimum terminal. Skip complete UTF-8 characters only. */
static const char *visible_name(const char *s, int width)
{
    while (*s && tc_text_width(s) > width) {
        do { ++s; } while (((unsigned char)*s & 0xc0) == 0x80);
    }
    return s;
}

static void player_card(const TuiApp *a, TcRect r, int side)
{
    int state = tc_target(r, side ? A_EDIT_P2 : A_EDIT_P1);
    int edit = a->duel_edit == side + 1;
    int color = side ? TC_DANGER : TC_MINT;
    int base = side ? TC_P2 : TC_P1;
    int inset = r.h >= 13 ? (r.h - 9) / 2 : r.h >= 8;
    int first = r.y + inset, last = r.y + r.h - inset - 1;
    const char *name = edit && a->name[0] ? a->name : a->duel_name[side];
    int y, w = r.w - 6;
    char line[NAME_LEN + 16];
    for (y = 0; y < r.h; y++) {
        int edge = ui_min(y, r.h - 1 - y);
        int corner = r.h < 8 ? 0 : ui_max(0, 2 - edge);
        int bg = base + 7 * y / (r.h - 1);
        tc_line(r.x + corner, r.y + y, r.w - 2 * corner, ' ', bg, bg);
    }
    if (edit) {
        int length;
        ui_surface((TcRect){ r.x + 1, first, r.w - 2, 1 }, TC_RAISED);
        tc_text(r.x + 2, first, 2, color, TC_KEEP_BG, side ? "P2" : "P1");
        length = tc_text(r.x + 5 + !a->name[0], first, w - 2, a->name[0] ? TC_WHITE : TC_MUTED,
                         TC_KEEP_BG, visible_name(name, w - 2));
        tc_pixel(r.x + 5 + (a->name[0] ? length : 0), first, 0x258f, color, TC_KEEP_BG);
    } else {
        if (tc_text_width(name) > w) {
            snprintf(line, sizeof(line), "P%d  …%s", side + 1, visible_name(name, w - 1));
        } else { snprintf(line, sizeof(line), "P%d  %s", side + 1, name); }
        tc_center((TcRect){ r.x + 1, first, r.w - 2, 1 }, color, TC_KEEP_BG, line);
    }
    art_mascot((TcRect){ r.x, first + 1, r.w, last - first - 1 }, side);
    w = ui_min(r.w - 2, 16);
    snprintf(line, sizeof(line), "P%d %s", side + 1, edit ? "保存" : "改名");
    ui_tag(r.x + (r.w - w) / 2, last, w, line, state || edit ? TC_BLACK : TC_PAPER,
           state || edit ? color : TC_RAISED);
}

static void duel_setup(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int tall = b.h >= 21, space = b.h >= 16;
    int head = tall ? 5 : space ? 4 : b.h >= 13 ? 3 : 2;
    int pad = b.w >= 72 ? 3 : 1, gap = b.w >= 56 ? 6 : 4;
    int span = (b.w - pad * 2 - gap) / 2;
    int top = b.y + head + space;
    int actions = b.y + b.h - (tall ? 4 : 1);
    int rules = actions - (space && !tall ? 1 : 2);
    int height = rules - top - space;
    int gamepad = head >= 4 && b.w >= 72;
    int tx = b.x + (gamepad ? 18 : pad + 1);
    int box = ui_min(40, b.w - 2);
    int left = b.x + (b.w - box) / 2;
    const int ids[] = { A_DUEL_START, A_MENU };
    const char *const labels[] = { "开始对战", "返回主菜单" };
    if (b.x > 1 && b.w + 2 < l.width) {
        tc_fill((TcRect){ b.x + 1, b.y + 1, b.w, b.h }, ' ', TC_SHADOW, TC_SHADOW);
    }
    tc_fill(b, ' ', TC_SHEET, TC_SHEET);
    art_banner((TcRect){ b.x, b.y, b.w, head }, gamepad);
    tc_text(tx, b.y + (head >= 4), 8, TC_BANNER_INK, TC_KEEP_BG, "双人对战");
    tc_printf(tx, b.y + head - 1 - (head >= 4), 20, TC_BANNER_INK, TC_KEEP_BG,
              "%s · 每人 %d 次", difficulty_short_name(a->difficulty), difficulty_max_attempts(a->difficulty));
    player_card(a, (TcRect){ b.x + pad, top, span, height }, 0);
    player_card(a, (TcRect){ b.x + b.w - pad - span, top, span, height }, 1);
    tc_center((TcRect){ b.x + pad + span, top, b.w - 2 * (pad + span), height }, TC_LILAC, TC_SHEET, "VS");
    ui_button((TcRect){ left, rules, box / 2 - 1, 1 }, A_SINGLE, a->duel_series ? "◇ 1 单场" : "◆ 1 单场",
              a->duel_series ? BUTTON_QUIET : BUTTON_PRIMARY);
    ui_button((TcRect){ left + box / 2, rules, box - box / 2, 1 }, A_SERIES,
              a->duel_series ? "◆ 2 三局两胜" : "◇ 2 三局两胜", a->duel_series ? BUTTON_PRIMARY : BUTTON_QUIET);
    ui_buttons((TcRect){ left, actions, box, tall ? 3 : 1 }, ids, labels, 2, 0);
}

static void duel_handoff(const TuiApp *a, Layout l)
{
    int first = duel_first(&a->match);
    TcRect b = l.body;
    int span = (b.w - 3) / 2;
    int y = b.y + 2, h = b.h >= 18 ? 9 : b.h >= 15 ? 7 : 4;
    int ty = y + h + 1, i;
    char line[128];
    const int ids[] = { A_ADVANCE, A_BACK };
    const char *const labels[] = { first ? "玩家 1 已准备" : "玩家 2 已准备", "取消" };
    ui_menu_title(l, A_PLAY_DUEL, "交接操作权", "PRIVATE HANDOFF");
    for (i = 0; i < 2; i++) {
        TcRect r = { b.x + i * (span + 3), y, i ? b.w - span - 3 : span, h };
        duel_card(a, r, i, i == first ? "回合已封存" : "请接手", i != first);
    }
    snprintf(line, sizeof(line), "玩家 %d 回合已完成  ·  请交给玩家 %d", first + 1, 2 - first);
    tc_center((TcRect){ b.x, ty, b.w, 1 }, TC_LILAC, TC_BLACK, line);
    if (a->match.target == 2) {
        snprintf(line, sizeof(line), "第 %d 局  ·  %d : %d  ·  局末揭晓答案",
                 a->match.completed + 1, a->match.wins[0], a->match.wins[1]);
    } else { snprintf(line, sizeof(line), "两人完成后一起揭晓答案。"); }
    tc_center((TcRect){ b.x, ty + 1, b.w, 1 }, TC_SOFT, TC_BLACK, line);
    ui_buttons(ui_actions(l), ids, labels, 2, 0);
}

static void duel_result_card(const TuiApp *a, TcRect rect, int index)
{
    const RoundResult *r = &a->match.turns[index].result;
    int winner = a->match.last_winner == index + 1;
    int tall = rect.h >= 6;
    int fg = winner ? TC_LILAC : TC_PAPER;
    int bg = tall ? TC_PANEL : TC_COAL;
    char text[128];
    if (tall) { ui_panel(rect, index ? " 玩家 2 " : " 玩家 1 ", winner ? TC_LILAC : TC_EDGE); }
    else { tc_fill(rect, ' ', bg, bg); }
    int row = rect.y + (tall ? 2 : 0);
    snprintf(text, sizeof(text), "%s%s", tall ? "" : (index ? "P2  " : "P1  "), a->duel_name[index]);
    tc_text(rect.x + 2, row, rect.w - 12, fg, bg, text);
    tc_text(rect.x + rect.w - 8, row, 6, fg, bg, winner ? "◆ 胜者" : r->won ? "已破译" : "未破译");
    tc_printf(rect.x + 2, rect.y + (tall ? 3 : 1), rect.w - 4, TC_PAPER, bg, "答案 %s  ·  %d 分  ·  %d/%d 次",
              a->match.turns[index].game.secret, r->score, r->attempts_used, r->max_attempts);
    tc_printf(rect.x + 2, rect.y + (tall ? 4 : 2), rect.w - 4, TC_SOFT, bg, "用时 %d 秒  ·  提示 %d  ·  重复 %d",
              r->seconds, r->hints_used, r->duplicates);
}

static void duel_results(const TuiApp *a, Layout l)
{
    const DuelMatch *m = &a->match;
    TcRect b = l.body;
    int width = b.w, x = b.x;
    int y = b.y + (b.h >= 15 ? 4 : 3);
    int wide = width >= 70 && b.h >= 15;
    int done = duel_complete(m);
    int ids[] = { done ? A_REPLAY : A_NEXT_PAIR, A_ARCHIVE, A_MENU };
    const char *const labels[] = { done ? "再来一场" : duel_first(m) ? "下一局 P2" : "下一局 P1",
                                   "R 回放", done ? "回到大厅" : "结束比赛" };
    char title[132];
    if (m->target == 2) {
        snprintf(title, sizeof(title), "第 %d 局   P1  %d : %d  P2", m->completed, m->wins[0], m->wins[1]);
        ui_menu_title(l, A_PLAY_DUEL, title, "FIRST TO TWO");
    } else { ui_menu_title(l, A_PLAY_DUEL, "双人对战结果", "MATCH RESULT"); }
    if (m->last_winner) {
        snprintf(title, sizeof(title), "✦ %s  %s", m->target == 2 && done ? "系列赛冠军" : "本局胜者",
                 a->duel_name[m->last_winner - 1]);
    } else {
        snprintf(title, sizeof(title), "%s", !done ? "平局 · 交换先手加赛" :
                 m->turns[0].result.won ? "平局 · 得分、机会和用时相同" : "平局 · 双方均未破译");
    }
    tc_center((TcRect){ x, b.y + (b.h >= 15 ? 2 : 1), width, 1 }, TC_LILAC, TC_BLACK, title);
    if (wide) {
        int span = (width - 2) / 2;
        duel_result_card(a, (TcRect){ x, y, span, 7 }, 0);
        duel_result_card(a, (TcRect){ x + span + 2, y, width - span - 2, 7 }, 1);
    } else {
        duel_result_card(a, (TcRect){ x, y, width, 3 }, 0);
        duel_result_card(a, (TcRect){ x, y + (b.h >= 13 ? 4 : 3), width, 3 }, 1);
    }
    if ((a->new_achievements & ACH_DUEL) && b.h >= 13) {
        tc_center((TcRect){ x, ui_actions(l).y - 1, width, 1 }, TC_LILAC, TC_BLACK, "✦ 新成就 · 对战冠军");
    }
    ui_buttons(ui_actions(l), ids, labels, 3, 0);
}

static void leaderboard(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = b.w, x = b.x;
    int y = b.y + 1;
    int wide = width >= 68, step = b.h >= 15 ? 2 : 1;
    const ScoreBoard *group = &a->scores.groups[a->board_id];
    int groups = a->scores.groups[BOARD_LEGACY].count ? BOARD_COUNT : BOARD_LEGACY;
    int i;
    char text[80];
    ui_menu_title(l, A_LEADERS, "分类榜  TOP 5", "LOCAL RECORDS");
    ui_button((TcRect){ x, y, 5, 1 }, A_PREV_BOARD, "←", BUTTON_PLAIN);
    snprintf(text, sizeof(text), "%d/%d  %s", a->board_id + 1, groups, board_title(a->board_id));
    ui_tag(x + 5, y, width - 20, text, TC_LILAC, TC_INDIGO);
    ui_button((TcRect){ x + width - 15, y, 5, 1 }, A_NEXT_BOARD, "→", BUTTON_PLAIN);
    ui_button((TcRect){ x + width - 9, y, 9, 1 }, A_ARCHIVE, "R 回放", BUTTON_PRIMARY);
    if (!group->count) {
        int cy = b.y + b.h / 2;
        art_lock((TcRect){ x, cy - (b.h >= 16 ? 4 : 1), width, b.h >= 16 ? 5 : 1 }, 1, TC_EDGE, TC_BLACK);
        tc_center((TcRect){ x, cy + 1, width, 1 }, TC_LILAC, TC_BLACK, "本组暂无成绩");
        tc_center((TcRect){ x, cy + 2, width, 1 }, TC_SOFT, TC_BLACK,
                  a->board_id == ROUTE_EASY || a->board_id == ROUTE_HARD ? "完成三关后按总分排名" : "成功破译后按得分排名");
    } else {
        int score_x = x + width - (wide ? 39 : 19);
        y += b.h >= 18 ? 3 : 2;
        tc_text(x + 1, y - 1, 12, TC_MUTED, TC_BLACK, "名次  玩家");
        tc_text(score_x, y - 1, width - (score_x - x), TC_MUTED, TC_BLACK,
                wide ? "得分    机会    用时     提示    重复" : "得分  机会  用时");
        for (i = 0; i < group->count; i++, y += step) {
            const ScoreEntry *e = &group->entries[i];
            int bg = i == 0 ? TC_INDIGO : i % 2 ? TC_PANEL : TC_COAL;
            int color = i == 0 ? TC_LILAC : TC_PAPER;
            tc_line(x, y, width, ' ', bg, bg);
            tc_printf(x + 2, y, 3, color, bg, "%02d", i + 1);
            tc_text(x + 7, y, score_x - x - 8, color, bg, e->name);
            if (wide) {
                tc_printf(score_x, y, 25, color, bg, "%-7d %-7d %ds", e->score, e->attempts, e->seconds);
                tc_printf(score_x + 25, y, 14, color, bg, "%-7d %d", e->hints, e->duplicates);
            } else {
                tc_printf(score_x, y, 19, color, bg, "%-5d %-5d %ds", e->score, e->attempts, e->seconds);
            }
            if (a->board_id == BOARD_LEGACY && step == 2) {
                tc_text(x + 7, y + 1, width - 7, TC_MUTED, TC_BLACK, e->mode);
            }
        }
    }
    if (b.h >= 18) {
        tc_center((TcRect){ x, b.y + b.h - 3, width, 1 }, TC_MUTED, TC_BLACK, "同分时先比机会，再比用时。");
    }
    ui_back(l);
}

static int archive_capacity(int width, int height)
{
    return ui_max(1, (height - 4) / (width < 66 ? 2 : 1));
}

static void archive_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = b.w, x = b.x;
    int step = width < 66 ? 2 : 1;
    int capacity = archive_capacity(width, b.h);
    int i, y = b.y + 2;
    ui_menu_title(l, A_ARCHIVE, "对局回放", "最近 20 个回合  /  只读");
    if (!a->replay_count) {
        int cy = b.y + b.h / 2;
        art_lock((TcRect){ x, cy - (b.h >= 16 ? 4 : 1), width, b.h >= 16 ? 5 : 1 }, 0, TC_EDGE, TC_BLACK);
        tc_center((TcRect){ x, cy + 1, width, 1 }, TC_LILAC, TC_BLACK, "暂无回放");
        tc_center((TcRect){ x, cy + 2, width, 1 }, TC_SOFT, TC_BLACK, "完成单局、闯关或对战后自动记录");
    } else {
        tc_text(x, y - 1, width, TC_MUTED, TC_BLACK, "最新在前  ·  选择一条记录查看步骤");
        for (i = a->scroll; i < a->replay_count && i < a->scroll + capacity; i++, y += step) {
            const Replay *r = &a->archive[i];
            char label[64];
            int state = tc_target((TcRect){ x, y, width, step }, A_RECORD + i);
            int bg = state ? TC_INDIGO : i % 2 ? TC_PANEL : TC_COAL;
            int fg = state ? TC_WHITE : TC_PAPER;
            replay_label(r, label, sizeof(label));
            tc_fill((TcRect){ x, y, width, step }, ' ', bg, bg);
            tc_printf(x, y, 5, state ? TC_CYAN : TC_MUTED, bg, "%c%02d", state ? '>' : ' ', i + 1);
            if (step == 1) {
                tc_text(x + 5, y, 16, TC_SOFT, bg, r->stamp);
                tc_text(x + 23, y, width - 54, fg, bg, r->name);
                tc_text(x + width - 30, y, 17, TC_LILAC, bg, label);
            } else {
                tc_text(x + 5, y, width - 19, fg, bg, r->name);
                tc_text(x + 5, y + 1, 11, TC_SOFT, bg, r->stamp + 5);
                tc_text(x + 18, y + 1, width - 18, TC_LILAC, bg, label);
            }
            tc_printf(x + width - 12, y, 12, r->result.won ? TC_MINT : TC_DANGER, bg,
                      "%s %3d 分", r->result.won ? "成功" : "失败", r->result.score);
        }
        ui_scroll(bottom(l, width), a->scroll, a->replay_count, capacity);
    }
    ui_back(l);
}

static void playback_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = b.w, x = b.x;
    TcRect actions = ui_actions(l);
    int y = b.y, end = actions.y;
    const Replay *r = &a->archive[a->replay_index];
    int index = a->replay_step, count = r->game.attempts_used;
    int done = index + 1 == count;
    int ids[] = { index ? A_PREV_STEP : A_NONE, A_AUTOPLAY, done ? A_NONE : A_NEXT_STEP, A_BACK };
    const char *const labels[] = { "上一步", a->autoplay_at ? "暂停" : done ? "重播" : "播放", "下一步", "列表" };
    int i, first;
    char line[128], label[64], mask[4] = "___";
    replay_label(r, label, sizeof(label));
    ui_menu_title(l, A_ARCHIVE, "逐步回放", r->stamp);
    tc_text(x, y + 1, width - 19, TC_WHITE, TC_BLACK, r->name);
    tc_text(x + width - 18, y + 1, 18, TC_LILAC, TC_BLACK, label);
    game_known_positions(&r->game, index + 1, mask);
    tc_printf(x, y + 2, width, TC_CYAN, TC_BLACK, "第 %d/%d 步   已知 %s   %d 秒",
              index + 1, count, done ? r->game.secret : mask, r->game.steps[index].seconds);
    tc_meter(x, y + 3, width, index + 1, count, TC_CYAN, TC_GLOW1, TC_BLACK);
    y += 4;
    if (b.h >= 20) {
        const ReplayStep *s = &r->game.steps[index];
        for (i = 0; i < 3; i++) {
            char mark = s->marks[i];
            int fg = mark == '+' ? TC_MINT : mark == 'o' || s->hint_position == i + 1 ? TC_LILAC : TC_SOFT;
            int px = x + width / 2 - 15 + i * 11;
            char digit = s->hint_position ? mask[i] : s->guess[i];
            int bg = mark == '+' ? TC_JADE : mark == 'o' ? TC_INDIGO : TC_PANEL;
            tc_fill((TcRect){ px, y, 9, 5 }, ' ', bg, bg);
            if (digit != '_') { art_digit((TcRect){ px, y + 1, 9, 3 }, digit, fg, bg); }
            if (mark) { tc_pixel(px + 4, y + 4, mark, fg, bg); }
        }
        y += 6;
    }
    first = ui_max(0, index + 1 - (end - 2 - y));
    for (i = first; i <= index; i++, y++) {
        char action[64];
        int bg = i == index ? TC_INDIGO : i % 2 ? TC_PANEL : TC_COAL;
        replay_step_text(r, i, action, sizeof(action));
        tc_line(x, y, width, ' ', bg, bg);
        tc_printf(x + 1, y, width - 11, i == index ? TC_WHITE : TC_SOFT, bg,
                  "%c %02d   %s", i == index ? '>' : ' ', i + 1, action);
        tc_printf(x + width - 10, y, 10, TC_SOFT, bg, "%6ds", r->game.steps[i].seconds);
    }
    if (done) {
        snprintf(line, sizeof(line), "%s   答案 %s   %d 分   %d 秒", r->result.won ? "成功" : "失败",
                 r->game.secret, r->result.score, r->result.seconds);
    } else { snprintf(line, sizeof(line), "+ 正确    o 错位    - 排除"); }
    tc_center((TcRect){ x, end - 1, width, 1 }, done ? TC_LILAC : TC_MUTED, TC_BLACK, line);
    if (count == 1) { ui_button(actions, A_BACK, "返回列表", BUTTON_PRIMARY); }
    else { ui_buttons(actions, ids, labels, 4, done ? 3 : a->autoplay_at ? 1 : 2); }
}

static void profile_page(const TuiApp *a, Layout l)
{
    const Profile *p = a->profile;
    TcRect b = l.body;
    int rate = p->games ? (int)((int64_t)p->wins * 100 / p->games) : 0;
    int average = p->games ? p->total_score / p->games : 0;
    int y = b.y;
    int wide = b.w >= 80 && b.h >= 17;
    int cap = wide ? 6 : ui_max(1, b.h - 7);
    int i, x, w, first;
    ui_menu_title(l, A_PROFILE, "个人档案", "PLAYER PROFILE");
    if (wide) {
        int left = ui_min(54, b.w * 46 / 100);
        ui_panel((TcRect){ b.x, y + 2, left, b.h - 4 }, " 玩家统计 ", TC_CYAN);
        ui_panel((TcRect){ b.x + left + 2, y + 2, b.w - left - 2, b.h - 4 }, " 成就 ", TC_EDGE);
        tc_printf(b.x + 3, y + 4, left - 6, TC_LILAC, TC_PANEL, "%s  /  %s", p->name, p->games ? rank_for_score(p->best_score) : "未定级");
        tc_printf(b.x + 3, y + 6, left - 6, TC_WHITE, TC_PANEL, "最高 %d 分   累计 %d 分", p->best_score, p->total_score);
        tc_printf(b.x + 3, y + 8, left - 6, TC_PAPER, TC_PANEL, "%d 局   %d 胜   %d 负", p->games, p->wins, p->games - p->wins);
        tc_printf(b.x + 3, y + 9, left - 6, TC_SOFT, TC_PANEL, "胜率 %d%%   平均 %d 分", rate, average);
        tc_meter(b.x + 3, y + 10, left - 6, rate, 100, TC_CYAN, TC_GLOW1, TC_PANEL);
        tc_printf(b.x + 3, y + 12, left - 6, TC_LILAC, TC_PANEL, "每日连续完成 %d 天", daily_streak(p, daily_today()));
        tc_printf(b.x + 3, y + 13, left - 6, TC_SOFT, TC_PANEL, "限时 %d 分   连胜 %d 局", p->sprint_best, p->best_chain);
        x = b.x + left + 4;
        w = b.w - left - 6;
        first = y + 4;
    } else {
        tc_printf(b.x, y + 1, b.w, TC_LILAC, TC_BLACK, "%s  /  %s", p->name, p->games ? rank_for_score(p->best_score) : "未定级");
        tc_printf(b.x, y + 2, b.w, TC_PAPER, TC_BLACK, "%d 局 · %d 胜 · %d 负 · 胜率 %d%%", p->games, p->wins, p->games - p->wins, rate);
        tc_printf(b.x, y + 3, b.w, TC_SOFT, TC_BLACK, "最高 %d   累计 %d   平均 %d", p->best_score, p->total_score, average);
        tc_meter(b.x, y + 4, b.w, rate, 100, TC_CYAN, TC_GLOW2, TC_BLACK);
        x = b.x;
        w = b.w;
        first = y + 5;
    }
    for (i = a->scroll; i < ACH_COUNT && i < a->scroll + cap; i++) {
        int unlocked = (p->achievements & (1 << i)) != 0;
        int sy = first + (i - a->scroll) * (wide && b.h >= 21 ? 2 : 1);
        int bg = unlocked ? TC_JADE : TC_PANEL;
        tc_line(x, sy, w, ' ', bg, bg);
        tc_printf(x + 1, sy, w - 2, unlocked ? TC_MINT : TC_SOFT, bg, "%s %s", unlocked ? "◆" : "◇", ui_achievement[i]);
        tc_text(x + 14, sy, w - 15, TC_MUTED, bg, achievement_note[i]);
    }
    if (!wide) {
        tc_printf(b.x, y + b.h - 2, b.w, TC_LILAC, TC_BLACK,
                  "每日 %d 天  限时 %d 分  连胜 %d 局", daily_streak(p, daily_today()), p->sprint_best, p->best_chain);
    }
    ui_scroll(bottom(l, b.w), a->scroll, ACH_COUNT, cap);
    ui_back(l);
}

typedef struct { const char *label, *detail; } HelpLine;

static const HelpLine controls[] = {
    {"选择", "鼠标、方向键、Tab 都可导航。"},
    {"提交", "键入字符或点击面板，回车确认。"},
    {"选位", "点格子或按 ← →，Home / End 跳转。"},
    {"编辑", "Backspace 退格，Delete 清空。"},
    {"回填", "点猜测记录或按 ↑ ↓，不会提交。"},
    {"恢复", "Ctrl+Z 恢复回填前的草稿。"},
    {"翻页", "滚轮或 PgUp / PgDn 查看旧记录。"},
    {"回放", "← → 单步，空格自动播放。"},
    {"F1", "临时打开本页。"},
    {"F2", "打开十六进制表，可填入字符。"},
    {"F3", "查看本局记录，选中后回车回填。"},
    {"F4", "消耗一次机会获取提示。"},
    {"F5", "重开本局，每日和限时除外。"},
    {"F6", "单局和三关保存后返回大厅。"},
    {"大厅", "1 猜数  2 破译  3 对战  0 退出"},
    {"分组", "4 玩法  5 榜单  6 帮助"},
    {"编号", "每组从 1 开始，如 4 再按 1 闯关。"},
    {"返回", "子菜单按 0 或 Esc 返回大厅。"},
    {"直达", "D 每日  T 限时  L 教学"},
    {"", "C 续玩  P 玩家  R 回放"},
    {"指令", "按 / 后点击或键入，回车执行。"},
    {"", "HINT HELP TABLE STATUS"},
    {"", "RESTART MENU SAVE END"},
    {"音画", "F7 动效、F8 音乐、F9 音效。"},
    {"设置", "F10 设置，T 换主题，F 切换闪烁。"},
    {"昼夜", "菜单或设置按 M，或点顶部按钮。"}
};

static const HelpLine rules[] = {
    {"目标", "猜出三个互不重复的 HEX 字符。"},
    {"范围", "只使用 0–9 与 A–F。"},
    {" + ", "该字符和它的位置都正确。"},
    {" o ", "字符正确，位置不同。"},
    {" - ", "密码中没有这个字符。"},
    {"简单", "8 次机会、2 次提示。"},
    {"困难", "5 次机会、无提示。"},
    {"提示", "揭示首个未知位，消耗 1 次机会。"},
    {"已知", "猜对的位置也保留，三位已知免扣。"},
    {"最后", "用最后一次机会换提示将结束本局。"},
    {"重复", "消耗 1 次机会，额外扣 3 分。"},
    {"无效", "空输入和格式错误都不扣机会。"},
    {"经典", "经典 HEX 只反馈完全匹配数。"},
    {"闯关", "全程 1 枚复活币，累计三关分数。"},
    {"对战", "点击卡片或按 Tab 切换改名。"},
    {"赛制", "1 单场，2 三局两胜，回车开局。"},
    {"换手", "每局互换先手，平局加赛。"},
    {"交接", "双方完成才记录本局。"},
    {"档案", "同名记个人成绩，整场胜出获成就。"},
    {"每日", "本机每天同一题，首次完成计分。"},
    {"限时", "60 秒连胜，失败重新累积连胜。"},
    {"教学", "按示例操作，不写入成绩。"},
    {"访客", "不保存进度、榜单或回放。"},
    {"榜单", "每种玩法和难度各保留前五。"},
    {"回放", "大厅按 R 回看最近 20 个回合。"}
};

static const HelpLine scoring[] = {
    {"基本", "100 − (已用机会 − 1) × 10。"},
    {"下限", "基础分最低为 30 分。"},
    {"速度", "每 10 秒扣 1，20 起扣到 0。"},
    {"奖励", "每剩 1 次机会加 5 分。"},
    {"扣分", "提示每次 5 分，重复每次 3 分。"},
    {"合计", "基础＋速度＋机会−扣分，最低 0。"},
    {"落败", "未破译为 0 分，主动退出不计。"},
    {"段位", "白银 80 / 黄金 100 起。"},
    {"段位", "铂金 120 / 钻石 140 起。"},
    {"对战", "先比较谁成功，其次得分。"},
    {"同分", "机会用得少者优先，再看用时。"},
    {"平局", "同成绩或双方未破译即平局。"}
};

static int get_help(int tab, const HelpLine **lines)
{
    if (tab == 1) { *lines = rules; return (int)(sizeof(rules) / sizeof(rules[0])); }
    if (tab == 2) { *lines = scoring; return (int)(sizeof(scoring) / sizeof(scoring[0])); }
    *lines = controls;
    return (int)(sizeof(controls) / sizeof(controls[0]));
}

static void help_page(const TuiApp *a, Layout l)
{
    static const char *const tabs[] = { "1  操作", "2  规则", "3  计分" };
    TcRect b = l.body;
    int width = ui_min(100, b.w);
    int x = b.x + (b.w - width) / 2;
    int y = b.y;
    int cap = b.h - 5;
    const HelpLine *lines;
    int count = get_help(a->help_tab, &lines);
    int i;
    ui_menu_title(l, A_HELP, "玩法说明", "FIELD GUIDE");
    for (i = 0; i < 3; i++) {
        int w = (width - 2) / 3;
        ui_button((TcRect){ x + i * (w + 1), y + 2, w, 1 }, A_TAB + i, tabs[i], a->help_tab == i ? BUTTON_PRIMARY : BUTTON_PLAIN);
    }
    for (i = a->scroll; i < count && i < a->scroll + cap; i++) {
        int r = y + 4 + i - a->scroll;
        int bg = i % 2 ? TC_PANEL : TC_COAL;
        tc_line(x, r, width, ' ', bg, bg);
        tc_text(x + 1, r, 5, TC_CYAN, bg, lines[i].label);
        tc_text(x + 7, r, width - 7, TC_PAPER, bg, lines[i].detail);
    }
    ui_scroll(bottom(l, width), a->scroll, count, cap);
    ui_back(l);
}

static void hex_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int wide = b.w >= 68 && b.h >= 18;
    int x = b.x;
    int width = wide ? b.w * 55 / 100 : b.w;
    int y = b.y + 2;
    int n = a->table_hex;
    int cols = wide ? 4 : 8;
    int height = wide ? 3 : b.h >= 14 ? 2 : 1;
    int i;
    char bits[5];
    for (i = 0; i < 4; i++) { bits[i] = (char)('0' + ((n >> (3 - i)) & 1)); }
    bits[4] = '\0';
    ui_menu_title(l, A_TABLE, "十六进制对照", "HEX  /  DEC  /  BIN");
    for (i = 0; i < 16; i++) {
        char label[12];
        snprintf(label, sizeof(label), "%c", HEX_POOL[i]);
        int left = (i % cols) * (width + 1) / cols;
        int w = (i % cols + 1) * (width + 1) / cols - left - 1;
        ui_button((TcRect){ x + left, y + (i / cols) * height, w, height },
                  A_TABLE_DIGIT + i, label, n == i ? BUTTON_PRIMARY : BUTTON_PLAIN);
    }
    if (wide) {
        int ox = x + width + 2;
        int ow = b.x + b.w - ox;
        ui_panel((TcRect){ ox, y, ow, 12 }, "进制转换", TC_CYAN);
        art_digit((TcRect){ ox + 1, y + 2, ow - 2, 4 }, HEX_POOL[n], TC_LILAC, TC_PANEL);
        tc_printf(ox + 3, y + 7, ow - 6, TC_PAPER, TC_PANEL, "HEX  %c", HEX_POOL[n]);
        tc_printf(ox + 3, y + 8, ow - 6, TC_PAPER, TC_PANEL, "DEC  %d", n);
        tc_printf(ox + 3, y + 9, ow - 6, TC_PAPER, TC_PANEL, "BIN  %s", bits);
    } else {
        char text[80];
        snprintf(text, sizeof(text), "HEX %c   DEC %d   BIN %s", HEX_POOL[n], n, bits);
        tc_center((TcRect){ x, y + height * 2 + 1, width, 1 }, TC_LILAC, TC_BLACK, text);
        if (y + height * 2 + 2 < b.y + b.h - 1) {
            tc_center((TcRect){ x, y + height * 2 + 2, width, 1 }, TC_MUTED, TC_BLACK, "按字符键或点击查看对应数值");
        }
    }
    if (tui_base_view(a) == V_ARENA || (tui_base_view(a) == V_CLASSIC && (a->mode != MODE_DECIMAL || n < 10))) {
        char text[24];
        snprintf(text, sizeof(text), "填入  %c", HEX_POOL[n]);
        ui_button((TcRect){ b.x + b.w - 14, b.y + b.h - 1, 14, 1 }, A_TABLE_INSERT, text, BUTTON_PRIMARY);
    }
    ui_back(l);
}

static int status_padding(const TuiApp *a)
{
    return tui_base_view(a) == V_CLASSIC ? 6 : 8;
}

static void status_page(const TuiApp *a, Layout l)
{
    const GameState *s = &a->game;
    TcRect b = l.body;
    int classic = tui_base_view(a) == V_CLASSIC;
    int start = b.y + 4;
    int cap = ui_max(1, b.h - status_padding(a));
    int offset = a->scroll;
    TcRect detail = { b.x, b.y + b.h - 2, b.w, 1 };
    int hovered;
    ui_title(l, "F3", "本局记录", classic ? tui_mode_name(a->mode) : difficulty_name(a->difficulty));
    if (classic) {
        if (a->mode == MODE_DECIMAL) {
            tc_printf(b.x, b.y + 1, b.w, TC_LILAC, TC_BLACK, "已猜 %d 次  ·  最近 %d 条", a->classic.used, a->classic.count);
            ui_decimal_range(a, (TcRect){ b.x, b.y + 2, b.w, 1 }, TC_BLACK);
        } else {
            tc_printf(b.x, b.y + 1, b.w, TC_LILAC, TC_BLACK, "已用机会 %d/8  ·  经典 HEX", a->classic.used);
            tc_text(b.x, b.y + 2, b.w, TC_SOFT, TC_BLACK, "仅统计字符和位置都正确的位数");
        }
    } else {
        char pattern[4];
        int i;
        game_known_positions(s, s->attempts_used, pattern);
        for (i = 0; i < 3; i++) { if (pattern[i] == '_') { pattern[i] = '?'; } }
        tc_printf(b.x, b.y + 1, b.w, TC_LILAC, TC_BLACK, "已用机会 %d/%d  ·  提示 %d/%d",
                  s->attempts_used, s->max_attempts, s->hints_used, s->max_hints);
        tc_printf(b.x, b.y + 2, b.w, TC_SOFT, TC_BLACK, "已知 %s  ·  重复 %d  ·  用时 %d 秒", pattern, s->duplicate_count,
                  ui_max(0, (int)difftime(time(NULL), s->start_time)));
        tc_text(b.x, b.y + b.h - 4, b.w, TC_MUTED, TC_BLACK, "候选字符 · 点表示已排除");
        ui_exclusions(a, (TcRect){ b.x, b.y + b.h - 3, b.w, 1 }, TC_BLACK);
    }
    ui_history_head((TcRect){ b.x, b.y + 3, b.w, 1 }, TC_BLACK, classic);
    hovered = ui_history(a, (TcRect){ b.x, start, b.w, cap }, offset, classic);
    if (hovered >= 0) { ui_history_detail(a, detail, TC_BLACK, hovered, classic); }
    else { tc_center(detail, TC_SOFT, TC_BLACK, classic ? "选中一条记录，按回车回填" : "+ 位置正确    o 错位    - 排除"); }
    ui_scroll(bottom(l, b.w), offset, tui_history_count(a), cap);
    ui_back(l);
}

static void preference_row(TcRect r, const char *label, const char *const *names,
                           int count, int first, int selected)
{
    int i, indent = r.w >= 48 ? 12 : 8;
    tc_text(r.x, r.y + r.h / 2, indent, TC_SOFT, TC_BLACK, label);
    r.x += indent;
    r.w -= indent;
    for (i = 0; i < count; ++i) {
        int left = r.x + (r.w + 1) * i / count;
        int w = r.x + (r.w + 1) * (i + 1) / count - left - 1;
        char text[32];
        snprintf(text, sizeof(text), "%s %s", i == selected ? "◆" : "◇", names[i]);
        ui_button((TcRect){ left, r.y, w, r.h }, first + i, text, i == selected ? BUTTON_PRIMARY : BUTTON_PLAIN);
    }
}

static void settings_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int h = b.h >= 17 ? 3 : 1, option_h = b.h >= 15 ? 3 : 1;
    /* Title, volume and device lines, section gap and back row are fixed. */
    int spare = b.h - (5 + 2 * h + 2 * option_h);
    int y = b.y + 1 + (spare >= 2);
    int volume = y + h + (spare >= 1);
    int video = volume + 2 + (spare >= 3);
    int mode = video + h + 1;
    int theme = mode + option_h + (spare >= 4);
    const int audio_ids[] = { A_MUSIC, A_EFFECTS };
    const char *const audio_labels[] = { a->music_on ? "F8 音乐 开" : "F8 音乐 关", a->effects_on ? "F9 音效 开" : "F9 音效 关" };
    const int video_ids[] = { A_MOTION, A_FLASH };
    const char *const video_labels[] = { a->reduced ? "F7 动效 精简" : "F7 动效 完整", a->settings.flash ? "F 闪烁 开" : "F 闪烁 关" };
    static const char *const modes[] = { "黑夜模式", "白天模式" };
    static const char *const names[] = { "蓝紫", "青绿", "黑白" };
    ui_title(l, "F10", "外观、声音与动效", "PREFERENCES");
    ui_buttons((TcRect){ b.x, y, b.w, h }, audio_ids, audio_labels, 2, -1);
    ui_button((TcRect){ b.x, volume, 5, 1 }, A_VOL_DOWN, "−", BUTTON_PLAIN);
    ui_button((TcRect){ b.x + b.w - 5, volume, 5, 1 }, A_VOL_UP, "+", BUTTON_PLAIN);
    tc_printf(b.x + 7, volume, 12, TC_PAPER, TC_BLACK, "音量 %d%%", a->settings.volume);
    tc_meter(b.x + 18, volume, b.w - 25, a->settings.volume, 100, TC_CYAN, TC_GLOW2, TC_BLACK);
    tc_center((TcRect){ b.x, volume + 1, b.w, 1 }, sound_available() ? TC_MUTED : TC_DANGER, TC_BLACK,
              !sound_available() ? "未检测到可用音频设备" :
              sound_has_music() ? "双场景配乐与街机音效" : "仅音效，未载入课堂配乐");
    ui_buttons((TcRect){ b.x, video, b.w, h }, video_ids, video_labels, 2, -1);
    preference_row((TcRect){ b.x, mode, b.w, option_h }, "M  昼夜", modes, 2, A_NIGHT, a->settings.light);
    preference_row((TcRect){ b.x, theme, b.w, option_h }, "T  主题", names, 3, A_THEME_BLUE, a->settings.theme);
    tc_text(b.x + b.w - 20, b.y + b.h - 1, 20, TC_MUTED, TC_BLACK,
            !a->profile->slot ? "访客设置仅本次生效" : "设置跟随当前玩家保存");
    ui_back(l);
}

static void confirm_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = ui_min(68, b.w);
    int x = b.x + (b.w - width) / 2;
    int y = b.y + ui_max(1, (b.h - 9) / 2);
    int save = a->confirm == CONFIRM_ABANDON && tui_can_save(a);
    const char *title = "放弃当前回合？";
    const char *description = "当前回合不会写入成绩。";
    const int ids[] = { A_CANCEL, A_CONFIRM, A_SAVE };
    const char *labels[] = { "继续", "确认", "保存退出" };
    if (a->confirm == CONFIRM_EXIT) {
        title = "退出游戏？";
        description = a->profile->slot ? "已完成的成绩和设置已保存。" : "访客进度将在退出时清空。";
    } else if (a->confirm == CONFIRM_RESTART) {
        title = "重开当前回合？";
        description = "当前进度作废，难度保持不变。";
    } else if (a->confirm == CONFIRM_SAVE) {
        title = "覆盖原来的存档？";
        description = "只替换当前玩家的同玩法存档。";
        labels[1] = "覆盖并保存";
    } else if (a->mode == MODE_DUEL) {
        title = a->confirm == CONFIRM_HANDOFF ? "取消本场对战？" : title;
        description = "本局双方不计分，已完成的局保留。";
    } else if (a->mode == MODE_DAILY) {
        title = "离开每日挑战？";
        if (!a->practice && a->profile->slot) { description = "已提交的步骤会保留到今天结束。"; }
    } else if (a->mode == MODE_SPRINT) {
        title = "提前结算限时连胜？";
        description = "计时继续，只保留已完成的回合。";
        labels[1] = "结算";
    } else if (save) {
        title = "离开当前回合？";
        description = "选择保存退出可在大厅按 C 续玩。";
        labels[1] = "放弃";
    }
    ui_panel((TcRect){ x, y, width, 7 }, " ◇  确认 ", TC_CYAN);
    tc_center((TcRect){ x + 1, y + 2, width - 2, 1 }, TC_WHITE, TC_PANEL, title);
    tc_center((TcRect){ x + 1, y + 4, width - 2, 1 }, TC_SOFT, TC_PANEL, description);
    ui_buttons((TcRect){ x + 2, y + 5, width - 4, 1 }, ids, labels, save ? 3 : 2, 0);
}

/* Fit both visible content and scrolling to the same column widths. */
static Layout page_layout(const TuiApp *a, Layout l)
{
    switch (a->view) {
        case V_DIFFICULTY: return ui_fit(l, ui_min(116, l.body.h * 5), ui_min(31, l.body.w / 5 + 8));
        case V_NAME: return ui_fit(l, 58, 16);
        case V_ROUTE: return ui_fit(l, 78, 17);
        case V_DUEL_INTRO: return ui_fit(l, 100, 30);
        case V_HANDOFF: return ui_fit(l, 84, 19);
        case V_DUEL_END: return ui_fit(l, 86, 16);
        case V_LEADERS: return ui_fit(l, 88, 19);
        case V_ARCHIVE: {
            int step = l.body.w < 66 ? 2 : 1;
            return ui_fit(l, 94, ui_max(13, a->replay_count * step + 4));
        }
        case V_PLAYBACK: return ui_fit(l, 76, 23);
        case V_PROFILE: return ui_fit(l, 94, l.body.w >= 80 ? 21 : 15);
        case V_HELP: return ui_fit(l, 68, 27);
        case V_TABLE: return ui_fit(l, 78, l.body.w >= 68 ? 18 : 13);
        case V_STATUS: return ui_fit(l, 54, ui_max(12, tui_history_count(a) + status_padding(a)));
        case V_SETTINGS: return ui_fit(l, 68, 20);
        default: return l;
    }
}

int ui_max_scroll(const TuiApp *a)
{
    Layout l = ui_layout();
    if (a->view == V_ARENA || a->view == V_CLASSIC) { return ui_arena_max_scroll(a, l); }
    TcRect b = page_layout(a, l).body;
    int body_w = b.w, body_h = b.h;
    int count = 0, capacity = 0;
    if (a->view == V_HELP) {
        const HelpLine *lines;
        count = get_help(a->help_tab, &lines);
        capacity = body_h - 5;
    } else if (a->view == V_STATUS) {
        count = tui_history_count(a);
        capacity = body_h - status_padding(a);
    } else if (a->view == V_ARCHIVE) {
        count = a->replay_count;
        capacity = archive_capacity(body_w, body_h);
    } else if (a->view == V_PROFILE) {
        count = ACH_COUNT;
        capacity = body_w >= 80 && body_h >= 17 ? 6 : body_h - 7;
    }
    return ui_max(0, count - ui_max(1, capacity));
}

void ui_pages(const TuiApp *a, Layout l)
{
    l = page_layout(a, l);
    switch (a->view) {
        case V_DIFFICULTY: difficulty_page(a, l); break;
        case V_NAME: name_page(a, l); break;
        case V_ROUTE: route_page(a, l); break;
        case V_DUEL_INTRO: duel_setup(a, l); break;
        case V_HANDOFF: duel_handoff(a, l); break;
        case V_DUEL_END: duel_results(a, l); break;
        case V_LEADERS: leaderboard(a, l); break;
        case V_ARCHIVE: archive_page(a, l); break;
        case V_PLAYBACK: playback_page(a, l); break;
        case V_PROFILE: profile_page(a, l); break;
        case V_HELP: help_page(a, l); break;
        case V_TABLE: hex_page(a, l); break;
        case V_STATUS: status_page(a, l); break;
        case V_SETTINGS: settings_page(a, l); break;
        case V_CONFIRM: confirm_page(a, l); break;
        default: break;
    }
}

#else
typedef int pages_require_windows;
#endif
