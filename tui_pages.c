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

static void big_button(TcRect rect, int id, const char *title, const char *meta,
                       const char *note, int number, const TuiApp *a)
{
    int state = tc_target(rect, id);
    int bg = state ? TC_INDIGO : TC_PANEL;
    int fg = state ? TC_WHITE : TC_PAPER;
    int tall = rect.h >= 10;
    tc_box(rect, state ? TC_BRIGHT : TC_EDGE, bg);
    tc_center((TcRect){ rect.x + 1, rect.y + 1, rect.w - 2, 1 }, fg, bg, title);
    if (tall) {
        art_digit((TcRect){ rect.x + 1, rect.y + 3, rect.w - 2, 3 }, (char)('0' + number),
                  state ? TC_LILAC : TC_CYAN, bg);
    }
    tc_center((TcRect){ rect.x + 1, rect.y + (tall ? 7 : 2), rect.w - 2, 1 }, TC_LILAC, bg, meta);
    tc_center((TcRect){ rect.x + 1, rect.y + (tall ? 8 : 3), rect.w - 2, 1 }, TC_SOFT, bg, note);
    if (state) {
        int width = ui_min(rect.w - 4, 18);
        tc_line(rect.x + (rect.w - width) / 2, rect.y + rect.h - 1, width,
                0x2501, a->reduced ? TC_CYAN : art_pulse((int)((a->now / 105) % 9) + 4), bg);
    }
}

static void difficulty_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = ui_min(b.w, 100);
    int x = b.x + (b.w - width) / 2;
    int gap = b.w >= 62 ? 3 : 1;
    int w = (width - gap) / 2;
    int y = b.y + (b.h >= 18 ? 4 : 2);
    int h = ui_min(b.h - (y - b.y) - 2, 14);
    ui_title(l, "02", "选择难度", tui_mode_name(a->mode));
    if (!l.compact) {
        tc_center((TcRect){ x, b.y + 1, width, 1 }, TC_SOFT, TC_BLACK, "本场使用同一难度，下一场可以重新选择。");
    }
    big_button((TcRect){ x, y, w, h }, A_EASY, "1  简单", "8 次机会", "2 次提示", 8, a);
    big_button((TcRect){ x + w + gap, y, width - w - gap, h }, A_HARD, "2  困难", "5 次机会", "无提示", 5, a);
    ui_back(l);
}

static void name_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = ui_min(70, b.w);
    int x = b.x + (b.w - width) / 2;
    int y = b.y + (b.h >= 17 ? 5 : 2);
    int box_h = b.h >= 17 ? 8 : 6;
    int bg = TC_INDIGO;
    const char *prompt = a->name_stage == NAME_PROFILE ? "创建玩家档案" :
                         a->name_stage == NAME_PLAYER1 ? "玩家 1 · 登记" : "玩家 2 · 登记";
    const int ids[] = { A_ADVANCE, A_BACK };
    const char *const labels[] = { "确认名称", "取消" };
    ui_title(l, "02", "输入名称", "PLAYER NAME");
    ui_panel((TcRect){ x, y, width, box_h }, prompt, TC_CYAN);
    tc_printf(x + 2, y + 1, width - 4, TC_SOFT, TC_PANEL, "直接回车使用 %s", tui_name_default(a));
    tc_line(x + 2, y + 3, width - 4, ' ', bg, bg);
    tc_text(x + 3, y + 3, 2, TC_CYAN, bg, "›");
    int written = tc_text(x + 5, y + 3, width - 8, TC_WHITE, bg, a->name);
    if (a->reduced || (a->now / 490) % 2 == 0) { tc_pixel(x + 5 + written, y + 3, 0x258f, TC_CYAN, bg); }
    tc_text(x + 2, y + box_h - 2, width - 4, TC_MUTED, TC_PANEL,
            a->name_stage == NAME_PLAYER2 ? "两位玩家请使用不同的名字" : "支持中文 · 最多 31 字节");
    ui_buttons(bottom(l, width), ids, labels, 2, 0);
}

static void route_nodes(const TuiApp *a, TcRect row)
{
    int gap = (row.w >= 58) ? 3 : 1;
    int width = (row.w - 2 * gap) / 3;
    int i;
    for (i = 0; i < 3; i++) {
        int passed = i + 1 < a->level || a->route_stage == ROUTE_CLEARED;
        int active = i + 1 == a->level && a->route_stage == ROUTE_READY;
        const char *label = passed ? "已通过" : active ? "当前" : "待挑战";
        TcRect c = { row.x + i * (width + gap), row.y, width, row.h };
        char name[20];
        snprintf(name, sizeof(name), "%02d  %s", i + 1, label);
        tc_box(c, passed ? TC_LILAC : active ? TC_CYAN : TC_EDGE, passed ? TC_INDIGO : TC_PANEL);
        tc_center(c, passed || active ? TC_LILAC : TC_SOFT, passed ? TC_INDIGO : TC_PANEL, name);
        if (row.h >= 5) { tc_center((TcRect){ c.x + 1, c.y + row.h - 2, c.w - 2, 1 }, TC_SOFT,
                                 passed ? TC_INDIGO : TC_PANEL, passed ? "◆" : "◇"); }
    }
}

static void route_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = ui_min(96, b.w);
    int x = b.x + (b.w - width) / 2;
    int y = b.y + 2;
    int tall = b.h >= 18;
    int graph_h = tall ? 5 : 3;
    int sy = y + graph_h + 1;
    char line[128];
    int passed = a->route_stage == ROUTE_CLEARED;
    int waiting = a->route_stage == ROUTE_READY;
    const int ids[] = { A_ADVANCE, A_MENU };
    const char *const labels[] = { waiting ? "开始第 1 关" : "回到大厅", "取消" };
    ui_title(l, "03", waiting ? "三关试炼" : passed ? "三关全部通过" : "本次试炼结束", "CHALLENGE");
    route_nodes(a, (TcRect){ x, y, width, graph_h });
    snprintf(line, sizeof(line), "%s    复活币 ×%d", difficulty_name(a->difficulty), a->revives);
    tc_center((TcRect){ x, sy, width, 1 }, TC_LILAC, TC_BLACK, line);
    if (waiting) {
        tc_center((TcRect){ x, sy + 1, width, 1 }, TC_SOFT, TC_BLACK, "每关生成新密码，得分累计。");
        tc_center((TcRect){ x, sy + 2, width, 1 }, TC_SOFT, TC_BLACK, "用复活币可重试失败的关卡。");
    } else {
        snprintf(line, sizeof(line), "累计 %d 分   ·   用时 %d 秒", a->total_score, a->total_seconds);
        tc_center((TcRect){ x, sy + 1, width, 1 }, TC_PAPER, TC_BLACK, line);
        if (tall) {
            snprintf(line, sizeof(line), "共用机会 %d  ·  提示 %d  ·  重复 %d",
                     a->total_attempts, a->total_hints, a->total_duplicates);
            tc_center((TcRect){ x, sy + 2, width, 1 }, TC_SOFT, TC_BLACK, line);
        }
        tc_center((TcRect){ x, sy + (tall ? 3 : 2), width, 1 }, TC_CYAN, TC_BLACK,
                  passed ? (a->new_achievements & ACH_CHALLENGE) ? "✦ 新成就 · 闯关英雄" :
                           a->board_saved ? "成绩已写入排行榜" : "本次成绩未保存" : "未完成三关，本次试炼未上榜");
    }
    ui_buttons(bottom(l, width), ids, labels, waiting ? 2 : 1, 0);
}

static void duel_card(const TuiApp *a, TcRect r, int index, const char *status, int active)
{
    char heading[36];
    int edge = active ? TC_CYAN : TC_EDGE;
    snprintf(heading, sizeof(heading), " 玩家 %d ", index + 1);
    ui_panel(r, heading, edge);
    tc_center((TcRect){ r.x + 1, r.y + 1, r.w - 2, 1 }, TC_WHITE, TC_PANEL, a->duel_name[index]);
    tc_center((TcRect){ r.x + 1, r.y + r.h - 2, r.w - 2, 1 }, active ? TC_LILAC : TC_SOFT, TC_PANEL, status);
    if (r.h >= 8) {
        art_lock((TcRect){ r.x + 1, r.y + 2, r.w - 2, r.h - 4 }, active, active ? TC_CYAN : TC_MUTED, TC_PANEL);
    }
}

static void duel_setup(const TuiApp *a, Layout l)
{
    int handoff = a->view == V_HANDOFF;
    TcRect b = l.body;
    int width = ui_min(104, b.w);
    int x = b.x + (b.w - width) / 2;
    int span = (width - 3) / 2;
    int tall = b.h >= 18;
    int y = b.y + 2, h = tall ? 9 : 4;
    int ty = y + h + 1;
    const int ids[] = { A_ADVANCE, A_BACK };
    const char *const labels[] = { handoff ? "玩家 2 已准备" : "玩家 1 开始", "取消" };
    char line[128];
    ui_title(l, "04", handoff ? "交接操作权" : "双人对战", handoff ? "PRIVATE HANDOFF" : "LOCAL DUEL");
    duel_card(a, (TcRect){ x, y, span, h }, 0, handoff ? "回合已封存" : "先手", !handoff);
    duel_card(a, (TcRect){ x + span + 3, y, width - span - 3, h }, 1, handoff ? "请接手" : "后手", handoff);
    if (handoff) {
        tc_center((TcRect){ x, ty, width, 1 }, TC_LILAC, TC_BLACK, "玩家 1 回合已完成");
        tc_center((TcRect){ x, ty + 1, width, 1 }, TC_SOFT, TC_BLACK, "两位玩家的答案在赛后一起揭晓。");
    } else {
        snprintf(line, sizeof(line), "%s  ·  每人 %d 次机会", difficulty_name(a->difficulty), difficulty_max_attempts(a->difficulty));
        tc_center((TcRect){ x, ty, width, 1 }, TC_LILAC, TC_BLACK, line);
        tc_center((TcRect){ x, ty + 1, width, 1 }, TC_SOFT, TC_BLACK, "先比得分，再比机会和用时。");
    }
    ui_buttons(bottom(l, width), ids, labels, 2, 0);
}

static void duel_result_card(const TuiApp *a, TcRect rect, int index)
{
    const RoundResult *r = &a->duel_result[index];
    int winner = a->duel_won == index + 1;
    int tall = rect.h >= 6;
    int fg = winner ? TC_LILAC : TC_PAPER;
    int bg = tall ? TC_PANEL : TC_COAL;
    char text[128];
    if (tall) { ui_panel(rect, index ? " 玩家 2 " : " 玩家 1 ", winner ? TC_LILAC : TC_EDGE); }
    else { tc_fill(rect, ' ', bg, bg); }
    snprintf(text, sizeof(text), "%s   %s", a->duel_name[index], winner ? "◆ 胜者" : r->won ? "已破译" : "未破译");
    tc_text(rect.x + 2, rect.y + (tall ? 1 : 0), rect.w - 4, fg, bg, text);
    tc_printf(rect.x + 2, rect.y + (tall ? 3 : 1), rect.w - 4, TC_PAPER, bg, "答案 %s  ·  %d 分  ·  %d/%d 次",
              a->duel_secret[index], r->score, r->attempts_used, r->max_attempts);
    tc_printf(rect.x + 2, rect.y + (tall ? 4 : 2), rect.w - 4, TC_SOFT, bg, "用时 %d 秒  ·  提示 %d  ·  重复 %d",
              r->seconds, r->hints_used, r->duplicates);
}

static void duel_results(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = ui_min(106, b.w);
    int x = b.x + (b.w - width) / 2;
    int y = b.y + (b.h >= 15 ? 4 : 3);
    int wide = width >= 67 && b.h >= 15;
    int ids[] = { a->duel_cancelled ? A_MENU : A_REPLAY, A_MENU };
    const char *const labels[] = { a->duel_cancelled ? "回到大厅" : "再来一场", "回到大厅" };
    char title[132];
    ui_title(l, "04", "双人对战结果", "MATCH RESULT");
    if (a->duel_cancelled) { snprintf(title, sizeof(title), "对战已结束 · 仅展示玩家 1 的结算"); }
    else if (a->duel_won) { snprintf(title, sizeof(title), "✦ 胜者  %s", a->duel_name[a->duel_won - 1]); }
    else { snprintf(title, sizeof(title), "%s", a->duel_result[0].won ? "平局 · 得分、机会和用时相同" : "平局 · 双方均未破译"); }
    tc_center((TcRect){ x, b.y + (b.h >= 15 ? 2 : 1), width, 1 }, TC_LILAC, TC_BLACK, title);
    if (wide && !a->duel_cancelled) {
        int span = (width - 2) / 2;
        duel_result_card(a, (TcRect){ x, y, span, 7 }, 0);
        duel_result_card(a, (TcRect){ x + span + 2, y, width - span - 2, 7 }, 1);
    } else {
        duel_result_card(a, (TcRect){ x, y, width, 3 }, 0);
        if (!a->duel_cancelled) { duel_result_card(a, (TcRect){ x, y + (b.h >= 13 ? 4 : 3), width, 3 }, 1); }
    }
    if (!a->duel_cancelled && (a->new_achievements & ACH_DUEL) && b.h >= 13) {
        tc_center((TcRect){ x, b.y + b.h - 2, width, 1 }, TC_LILAC, TC_BLACK, "✦ 新成就 · 对战冠军");
    }
    ui_buttons(bottom(l, width), ids, labels, a->duel_cancelled ? 1 : 2, 0);
}

static void leaderboard(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int wide = b.w >= 72;
    int width = ui_min(b.w, 110);
    int x = b.x + (b.w - width) / 2;
    int y = b.y + 3;
    int count = ui_min(a->score_count, LEADERBOARD_MAX);
    int step = wide ? b.h >= 18 ? 2 : 1 : 2;
    int cap = ui_max(1, (b.h - 5) / step);
    int offset = a->scroll;
    int i;
    ui_title(l, "05", "排行榜  TOP 5", "LOCAL RECORDS");
    tc_text(x, b.y + 1, width, TC_SOFT, TC_BLACK, "得分优先 · 同分比较机会与用时");
    if (!count) {
        int cy = b.y + b.h / 2;
        art_lock((TcRect){ x, cy - (b.h >= 16 ? 4 : 2), width, b.h >= 16 ? 5 : 1 }, 1, TC_EDGE, TC_BLACK);
        tc_center((TcRect){ x, cy + 2, width, 1 }, TC_LILAC, TC_BLACK, "暂无成绩记录");
        tc_center((TcRect){ x, cy + 3, width, 1 }, TC_SOFT, TC_BLACK, "成功破译后，成绩会自动入榜。");
    } else {
        if (wide) { tc_text(x + 2, y - 1, width - 4, TC_MUTED, TC_BLACK, "排名   玩家                 模式                 得分      机会     用时"); }
        for (i = offset; i < count && i < offset + cap; i++, y += step) {
            const ScoreEntry *e = &a->scores[i];
            int bg = i == 0 ? TC_INDIGO : i % 2 ? TC_PANEL : TC_COAL;
            int color = i == 0 ? TC_LILAC : TC_PAPER;
            tc_fill((TcRect){ x, y, width, step }, ' ', bg, bg);
            ui_tag(x, y, 4, i == 0 ? "01" : i == 1 ? "02" : i == 2 ? "03" : i == 3 ? "04" : "05", color, bg);
            if (wide) {
                int base = x + width - 27;
                tc_text(x + 8, y, 18, color, bg, e->name);
                tc_text(x + 29, y, base - x - 31, TC_SOFT, bg, e->mode);
                tc_printf(base, y, 10, color, bg, "%5d", e->score);
                tc_printf(base + 11, y, 7, TC_SOFT, bg, "%4d", e->attempts);
                tc_printf(base + 19, y, 8, TC_SOFT, bg, "%4ds", e->seconds);
            } else {
                tc_text(x + 6, y, width - 16, color, bg, e->name);
                tc_printf(x + width - 9, y, 9, color, bg, "%d 分", e->score);
                tc_printf(x + 6, y + 1, width - 6, TC_SOFT, bg, "%s · %d 次 · %d 秒", e->mode, e->attempts, e->seconds);
            }
        }
        ui_scroll(bottom(l, width), offset, count, cap);
    }
    ui_back(l);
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
    ui_title(l, "08", "个人档案", "PLAYER PROFILE");
    if (wide) {
        int left = ui_min(54, b.w * 46 / 100);
        ui_panel((TcRect){ b.x, y + 2, left, b.h - 4 }, " 玩家统计 ", TC_CYAN);
        ui_panel((TcRect){ b.x + left + 2, y + 2, b.w - left - 2, b.h - 4 }, " 成就 ", TC_EDGE);
        tc_printf(b.x + 3, y + 4, left - 6, TC_LILAC, TC_PANEL, "%s  /  %s", p->name, p->games ? rank_for_score(p->best_score) : "未定级");
        tc_printf(b.x + 3, y + 6, left - 6, TC_WHITE, TC_PANEL, "最高 %d 分   累计 %d 分", p->best_score, p->total_score);
        tc_printf(b.x + 3, y + 8, left - 6, TC_PAPER, TC_PANEL, "%d 局   %d 胜   %d 负", p->games, p->wins, p->games - p->wins);
        tc_printf(b.x + 3, y + 9, left - 6, TC_SOFT, TC_PANEL, "胜率 %d%%   平均 %d 分", rate, average);
        tc_meter(b.x + 3, y + 10, left - 6, rate, 100, TC_CYAN, TC_GLOW1, TC_PANEL);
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
        int bg = unlocked ? TC_INDIGO : TC_PANEL;
        tc_line(x, sy, w, ' ', bg, bg);
        tc_printf(x + 1, sy, w - 2, unlocked ? TC_LILAC : TC_SOFT, bg, "%s %s", unlocked ? "◆" : "◇", ui_achievement[i]);
        tc_text(x + 14, sy, w - 15, TC_MUTED, bg, achievement_note[i]);
    }
    ui_scroll(bottom(l, b.w), a->scroll, ACH_COUNT, cap);
    ui_back(l);
}

typedef struct { const char *label, *detail; } HelpLine;

static const HelpLine controls[] = {
    {"选择", "鼠标、方向键、Tab 都可导航。"},
    {"提交", "键入字符或点击面板，回车确认。"},
    {"编辑", "Backspace 退格，Delete 清空。"},
    {"F1", "临时打开本页。"},
    {"F2", "打开十六进制表，可填入字符。"},
    {"F3", "查看本局状态和完整历史。"},
    {"F4", "消耗一次机会获取提示。"},
    {"F5", "确认后以同一难度重开本局。"},
    {"指令", "按 / 打开指令栏，再回车执行。"},
    {"", "HINT HELP TABLE STATUS"},
    {"", "RESTART MENU"},
    {"音画", "F7 动效、F8 音乐、F9 音效。"},
    {"设置", "F10 调整音量和音画偏好。"}
};

static const HelpLine rules[] = {
    {"目标", "猜出三个互不重复的 HEX 字符。"},
    {"范围", "只使用 0–9 与 A–F。"},
    {" + ", "该字符和它的位置都正确。"},
    {" o ", "字符正确，位置不同。"},
    {" - ", "密码中没有这个字符。"},
    {"简单", "8 次机会、2 次提示。"},
    {"困难", "5 次机会、无提示。"},
    {"提示", "揭示一位，并消耗 1 次机会。"},
    {"重复", "消耗 1 次机会，额外扣 3 分。"},
    {"无效", "空输入和格式错误都不扣机会。"},
    {"经典", "经典 HEX 只反馈完全匹配数。"},
    {"闯关", "全程 1 枚复活币，累计三关分数。"},
    {"对战", "各玩一局，交接时隐藏前局。"}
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
    ui_title(l, "07", "玩法说明", "FIELD GUIDE");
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
    int x = b.x + (wide ? 2 : 0);
    int width = wide ? b.w * 55 / 100 : b.w;
    int y = b.y + 2;
    int n = a->table_hex;
    int cols = wide ? 4 : 8;
    int height = wide ? 3 : b.h >= 14 ? 2 : 1;
    int col_w = (width - (cols - 1)) / cols;
    int i;
    char bits[5];
    for (i = 0; i < 4; i++) { bits[i] = (char)('0' + ((n >> (3 - i)) & 1)); }
    bits[4] = '\0';
    ui_title(l, "06", "十六进制对照", "HEX  /  DEC  /  BIN");
    for (i = 0; i < 16; i++) {
        char label[12];
        snprintf(label, sizeof(label), "%c", HEX_POOL[i]);
        ui_button((TcRect){ x + (i % cols) * (col_w + 1), y + (i / cols) * height, col_w, height },
                  A_TABLE_DIGIT + i, label, n == i ? BUTTON_PRIMARY : BUTTON_PLAIN);
    }
    if (wide) {
        int ox = x + width + 2;
        int ow = b.x + b.w - ox;
        ui_panel((TcRect){ ox, y, ow, 12 }, " 数值 ", TC_CYAN);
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

static void status_page(const TuiApp *a, Layout l)
{
    const GameState *s = &a->game;
    TcRect b = l.body;
    int start = b.y + 4;
    int cap = ui_max(1, b.h - 8);
    int offset = a->scroll;
    char pattern[4];
    int i;
    for (i = 0; i < 3; i++) { pattern[i] = s->hint_revealed[i] ? s->secret[i] : '?'; }
    pattern[3] = '\0';
    ui_title(l, "03", "本局记录", difficulty_name(a->difficulty));
    tc_printf(b.x, b.y + 1, b.w, TC_LILAC, TC_BLACK, "已用机会 %d/%d  ·  提示 %d/%d",
              s->attempts_used, s->max_attempts, s->hints_used, s->max_hints);
    tc_printf(b.x, b.y + 2, b.w, TC_SOFT, TC_BLACK, "已知 %s  ·  重复 %d  ·  用时 %d 秒", pattern, s->duplicate_count,
              ui_max(0, (int)difftime(time(NULL), s->start_time)));
    tc_text(b.x, b.y + 3, b.w, TC_MUTED, TC_BLACK, "次数  猜测    每位反馈    正确/错位");
    ui_history(a, (TcRect){ b.x, start, b.w, cap }, offset, 0);
    tc_text(b.x, b.y + b.h - 4, b.w, TC_MUTED, TC_BLACK, "候选字符 · 点表示已排除");
    ui_exclusions(a, (TcRect){ b.x, b.y + b.h - 3, b.w, 1 }, TC_BLACK);
    tc_text(b.x, b.y + b.h - 2, b.w, TC_SOFT, TC_BLACK, "+ 位置正确    o 错位    - 排除");
    ui_scroll(bottom(l, b.w), offset, s->history_count, cap);
    ui_back(l);
}

static void settings_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = ui_min(78, b.w);
    int x = b.x + (b.w - width) / 2;
    int y = b.y + 2;
    int tall = b.h >= 17;
    const int audio_ids[] = { A_MUSIC, A_EFFECTS };
    const char *const audio_labels[] = { a->music_on ? "F8 音乐 开" : "F8 音乐 关", a->effects_on ? "F9 音效 开" : "F9 音效 关" };
    ui_title(l, "10", "声音与动效", "PREFERENCES");
    ui_panel((TcRect){ x, y, width, tall ? 8 : 6 }, " 音频 ", TC_CYAN);
    ui_buttons((TcRect){ x + 2, y + 1, width - 4, tall ? 3 : 1 }, audio_ids, audio_labels, 2, -1);
    int vy = y + (tall ? 5 : 3);
    ui_button((TcRect){ x + 2, vy, 5, 1 }, A_VOL_DOWN, "−", BUTTON_PLAIN);
    ui_button((TcRect){ x + width - 7, vy, 5, 1 }, A_VOL_UP, "+", BUTTON_PLAIN);
    tc_printf(x + 8, vy, 12, TC_PAPER, TC_PANEL, "音量 %d%%", a->settings.volume);
    tc_meter(x + 20, vy, width - 28, a->settings.volume, 100, TC_CYAN, TC_GLOW2, TC_PANEL);
    tc_text(x + 2, vy + 1, width - 4, sound_available() ? TC_MUTED : TC_DANGER, TC_PANEL,
            !sound_available() ? "未检测到可用音频设备" :
            sound_has_music() ? "声场  /  双场景配乐与街机音效" : "声场  /  仅音效，未载入课堂配乐");
    int my = y + (tall ? 10 : 6);
    ui_button((TcRect){ x + 2, my, width - 4, 1 }, A_MOTION, a->reduced ? "F7 动效  精简" : "F7 动效  完整", BUTTON_PRIMARY);
    if (tall) {
        tc_center((TcRect){ x, my + 2, width, 1 }, TC_SOFT, TC_BLACK, "精简模式跳过开场并关闭持续粒子与扫光。");
        tc_center((TcRect){ x, my + 3, width, 1 }, TC_MUTED, TC_BLACK, "调整即时生效，并保存到本地。");
    }
    ui_back(l);
}

static void confirm_page(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int width = ui_min(68, b.w);
    int x = b.x + (b.w - width) / 2;
    int y = b.y + ui_max(1, (b.h - 9) / 2);
    const char *title = a->confirm == CONFIRM_EXIT ? "退出游戏？" : a->confirm == CONFIRM_RESTART ? "重开当前回合？" :
                        a->confirm == CONFIRM_HANDOFF ? "取消本场对战？" : "放弃当前回合？";
    const char *description = a->confirm == CONFIRM_EXIT ? "已完成的成绩和设置均保存在本地。" :
                              a->confirm == CONFIRM_RESTART ? "当前进度作废，难度保持不变。" :
                              a->confirm == CONFIRM_HANDOFF ? "取消后将展示玩家 1 的结算。" : "当前回合不会写入成绩。";
    const int ids[] = { A_CANCEL, A_CONFIRM };
    const char *const labels[] = { "继续留在这里", "确认" };
    ui_panel((TcRect){ x, y, width, 7 }, " ◇  确认 ", TC_CYAN);
    tc_center((TcRect){ x + 1, y + 2, width - 2, 1 }, TC_WHITE, TC_PANEL, title);
    tc_center((TcRect){ x + 1, y + 4, width - 2, 1 }, TC_SOFT, TC_PANEL, description);
    ui_buttons((TcRect){ x + 2, y + 5, width - 4, 1 }, ids, labels, 2, 0);
}

int ui_max_scroll(const TuiApp *a)
{
    int width = tc_width(), height = tc_height();
    int body_w = width - (width >= 78 ? 6 : 2);
    int body_h = height - (height < 22 ? 3 : 4) - 2;
    int count = 0, capacity = 0;
    if (a->view == V_HELP) {
        const HelpLine *lines;
        count = get_help(a->help_tab, &lines);
        capacity = body_h - 5;
    } else if (a->view == V_STATUS) {
        count = a->game.history_count;
        capacity = body_h - 8;
    } else if (a->view == V_LEADERS) {
        count = ui_min(a->score_count, LEADERBOARD_MAX);
        capacity = (body_h - 5) / (body_w >= 72 && body_h < 18 ? 1 : 2);
    } else if (a->view == V_PROFILE) {
        count = ACH_COUNT;
        capacity = body_w >= 80 && body_h >= 17 ? 6 : body_h - 7;
    }
    return ui_max(0, count - ui_max(1, capacity));
}

void ui_pages(const TuiApp *a, Layout l)
{
    switch (a->view) {
        case V_DIFFICULTY: difficulty_page(a, l); break;
        case V_NAME: name_page(a, l); break;
        case V_ROUTE: route_page(a, l); break;
        case V_DUEL_INTRO: case V_HANDOFF: duel_setup(a, l); break;
        case V_DUEL_END: duel_results(a, l); break;
        case V_LEADERS: leaderboard(a, l); break;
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
