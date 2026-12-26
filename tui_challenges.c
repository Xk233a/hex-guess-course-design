#ifdef _WIN32
#include <stdio.h>
#include "tui_views.h"

static TcRect line_at(TcRect area, int offset)
{
    return (TcRect){ area.x, area.y + offset, area.w, 1 };
}

static void players_page(const TuiApp *a, Layout l, TcRect area)
{
    int i, step = area.h >= 17 ? 3 : area.h >= 14 ? 2 : 1;
    int first = 2;
    int wide = area.w >= 56;
    ui_menu_title(l, A_PLAYERS, "切换玩家", "LOCAL PLAYERS");
    for (i = 0; i < PLAYER_SLOTS; ++i) {
        const Profile *p = &a->players[i];
        int exists = a->players_loaded[i];
        TcRect r = line_at(area, first + i * step);
        int state, bg, y;
        r.h = step == 3 ? 3 : 1;
        state = tc_target(r, A_SLOT + i + 1);
        bg = state ? TC_INDIGO : TC_PANEL;
        y = r.y + r.h / 2;
        ui_surface(r, bg);
        tc_printf(r.x + 1, y, 4, TC_CYAN, bg, "%s %d", state ? "›" : " ", i + 1);
        tc_text(r.x + 6, y, r.w - (wide ? 34 : 18), exists ? TC_WHITE : TC_MUTED, bg,
                exists ? p->name : "新建档案");
        if (exists) {
            if (wide) {
                tc_printf(r.x + r.w - 27, y, 25, TC_SOFT, bg, "%d 胜 / %d 局   最高 %d", p->wins, p->games, p->best_score);
            } else { tc_printf(r.x + r.w - 11, y, 10, TC_SOFT, bg, "最高 %d", p->best_score); }
        }
        if (*a->profile_loaded && a->profile->slot == i + 1) { tc_pixel(r.x + r.w - 1, y, 0x25c6, TC_MINT, bg); }
    }
    ui_button(line_at(area, first + 4 * step), A_SLOT, "G   访客 · 本次游玩不保存", BUTTON_QUIET);
    if (first + 4 * step + 1 < area.h - 1) {
        tc_center(line_at(area, area.h - 2), TC_MUTED, TC_BLACK, "战绩与设置独立 · 榜单与回放共享");
    }
    ui_back(l);
}

static void resume_page(const TuiApp *a, Layout l, TcRect area)
{
    int i, tall = area.h >= 15, step = tall ? 6 : 3;
    ui_menu_title(l, A_RESUME, "存档续玩", "CONTINUE");
    for (i = 0; i < 2; ++i) {
        const Checkpoint *save = &a->saves[i];
        const GameState *g = &save->round.game;
        int valid = a->save_state[i] == 1;
        TcRect r = line_at(area, 2 + i * step);
        int selected, bg;
        r.h = step - 1;
        selected = valid && tc_target(r, i ? A_LOAD_ROUTE : A_LOAD_SOLO);
        bg = selected ? TC_INDIGO : TC_PANEL;
        tc_fill(r, ' ', bg, bg);
        r.y += tall;
        tc_printf(r.x + 1, r.y, 16, valid ? TC_CYAN : TC_MUTED, bg,
                  "%c %d  %s", selected ? '>' : ' ', i + 1, i ? "三关试炼" : "密码破译");
        if (!valid) {
            tc_text(r.x + 2, r.y + 1, r.w - 4, a->save_state[i] ? TC_DANGER : TC_MUTED, bg,
                    a->save_state[i] ? "存档损坏或无法读取" : "暂无存档");
            continue;
        }
        tc_text(r.x + r.w - 18, r.y, 17, TC_SOFT, bg, save->round.stamp);
        tc_printf(r.x + 2, r.y + 1, r.w - 4, TC_PAPER, bg, "%s  机会 %d/%d  提示 %d  %d 秒",
                  difficulty_short_name(g->difficulty), g->max_attempts - g->attempts_used,
                  g->max_attempts, g->hints_left, save->round.result.seconds);
        if (tall) {
            if (i) {
                tc_printf(r.x + 2, r.y + 2, r.w - 4, TC_LILAC, bg, "第 %d 关   累计 %d 分   复活币 ×%d",
                          save->route.level, save->route.score, save->route.revives);
            } else {
                tc_printf(r.x + 2, r.y + 2, r.w - 4, TC_LILAC, bg, "%d 条猜测   重复 %d 次",
                          g->history_count, g->duplicate_count);
            }
        }
    }
    tc_center(line_at(area, area.h - 2), TC_SOFT, TC_BLACK, "取出后存档清空 · F6 可再次保存");
    ui_back(l);
}

static void number_tile(TcRect box, int number, const char *label)
{
    int w = 9, x = box.x + (box.w - w * 2) / 2;
    tc_fill(box, ' ', TC_INDIGO, TC_INDIGO);
    art_digit((TcRect){ x, box.y + 1, w, 3 }, (char)('0' + number / 10), TC_LILAC, TC_INDIGO);
    art_digit((TcRect){ x + w, box.y + 1, w, 3 }, (char)('0' + number % 10), TC_CYAN, TC_INDIGO);
    tc_center(line_at(box, 5), TC_PAPER, TC_INDIGO, label);
}

static void daily_page(const TuiApp *a, Layout l, TcRect area)
{
    const Profile *p = a->profile;
    const int ids[] = { A_START, A_BACK };
    int done = p->daily_date == a->day;
    int resume = a->save_state[0] == 1 && a->saves[0].round.number == a->day;
    const char *labels[] = { p->daily_date >= a->day ? "练习一局" : resume ? "继续今日挑战" : "开始挑战", "返回" };
    int side = area.w >= 58 && area.h >= 16 ? 21 : 0;
    TcRect info = { area.x + side, area.y + 2, area.w - side, 7 };
    TcRect buttons = ui_actions(l);
    int y = info.y + info.h + 1, i;
    char title[120];
    ui_menu_title(l, A_DAILY, "每日挑战", "DAILY");
    if (side) { number_tile((TcRect){ area.x, info.y, side, info.h }, a->day % 100, "今日"); }
    tc_fill(info, ' ', TC_PANEL, TC_PANEL);
    snprintf(title, sizeof(title), "%04d · %02d · %02d    连续完成 %d 天", a->day / 10000, a->day / 100 % 100,
             a->day % 100, daily_streak(p, a->day));
    tc_center(line_at(info, 1), TC_CYAN, TC_PANEL, title);
    tc_center(line_at(info, 2), TC_PAPER, TC_PANEL, "每天同一题 · 8 次机会 · 2 次提示");
    if (done) {
        snprintf(title, sizeof(title), "今日首次成绩 %d 分   %s", p->daily_score, p->daily_won ? "已破译" : "未破译");
    } else if (p->daily_date > a->day) { snprintf(title, sizeof(title), "档案日期晚于今天 · 仅供练习"); }
    else if (resume) {
        const GameState *g = &a->saves[0].round.game;
        snprintf(title, sizeof(title), "今日进度   剩余 %d 次机会", g->max_attempts - g->attempts_used);
    } else { snprintf(title, sizeof(title), "首次完成计分，胜负都算完成"); }
    tc_center(line_at(info, 4), TC_LILAC, TC_PANEL, title);
    tc_center(line_at(info, 5), TC_SOFT, TC_PANEL,
              !p->slot ? "访客仅在本次游玩内记录" :
              done ? "再次练习不影响战绩" : "退出自动保存 · 当日按 D 继续");
    if (area.h >= 16) {
        if (area.h < 18) { buttons = line_at(area, area.h - 1); }
        tc_text(area.x + 1, y++, area.w - 2, TC_MUTED, TC_BLACK, "本机玩家  /  今日首次成绩");
        for (i = 0; i < PLAYER_SLOTS; i++) {
            const Profile *other = &a->players[i];
            if (!a->players_loaded[i]) { continue; }
            tc_line(area.x, y, area.w, ' ', TC_COAL, TC_COAL);
            tc_text(area.x + 2, y, area.w - 17, TC_PAPER, TC_COAL, other->name);
            if (other->daily_date == a->day) {
                tc_printf(area.x + area.w - 12, y, 11, TC_CYAN, TC_COAL, "%d 分", other->daily_score);
            } else { tc_text(area.x + area.w - 12, y, 11, TC_MUTED, TC_COAL, "未完成"); }
            y++;
        }
        if (y == info.y + info.h + 2) { tc_center((TcRect){ area.x, y, area.w, 1 }, TC_MUTED, TC_BLACK, "暂无玩家记录"); }
    }
    ui_buttons(buttons, ids, labels, 2, 0);
}

static void sprint_page(const TuiApp *a, Layout l, TcRect area)
{
    int start = a->view == V_SPRINT;
    const Sprint *s = &a->sprint;
    int ids[] = { start ? A_START : A_MENU, start ? A_BACK : A_SPRINT, A_ARCHIVE };
    const char *labels[] = { start ? "开始计时" : "回到大厅", start ? "返回" : "再来一场", "R 回放" };
    char text[100];
    int cy = (area.h - 7) / 2;
    ui_menu_title(l, A_SPRINT, start ? "限时连胜" : "限时结算", "TIME ATTACK");
    if (start && area.w >= 58 && area.h >= 16) {
        TcRect panel = { area.x + 21, area.y + cy - 1, area.w - 21, 7 };
        number_tile((TcRect){ area.x, panel.y, 21, 7 }, 60, "秒");
        tc_fill(panel, ' ', TC_PANEL, TC_PANEL);
        tc_center(line_at(panel, 1), TC_CYAN, TC_PANEL, "连续破译 · 猜中自动换题");
        tc_center(line_at(panel, 2), TC_PAPER, TC_PANEL, "8 次机会 · 2 次提示");
        tc_center(line_at(panel, 4), TC_SOFT, TC_PANEL, "每多连胜一局 +10，单局最高 +50");
        tc_center(line_at(panel, 5), TC_SOFT, TC_PANEL, "失败断连胜 · 打开菜单不停表");
        snprintf(text, sizeof(text), "个人最高 %d 分  /  最长连胜 %d 局", a->profile->sprint_best, a->profile->best_chain);
        tc_center(line_at(area, cy + 7), TC_LILAC, TC_BLACK, text);
        ui_buttons(ui_actions(l), ids, labels, 2, 0);
        return;
    }
    if (start) {
        snprintf(text, sizeof(text), "60 秒   /   连续破译");
        ui_tag(area.x, area.y + cy, area.w, text, TC_BRIGHT, TC_INDIGO);
        tc_center(line_at(area, cy + 1), TC_PAPER, TC_BLACK, "8 次机会 · 2 次提示 · 自动换题");
        tc_center(line_at(area, cy + 2), TC_PAPER, TC_BLACK, "每多连胜一局 +10，单局最高 +50");
        tc_center(line_at(area, cy + 3), TC_SOFT, TC_BLACK, "失败断连胜 · 打开菜单不停表");
        snprintf(text, sizeof(text), "个人最高 %d 分  /  最长连胜 %d 局", a->profile->sprint_best, a->profile->best_chain);
        tc_center(line_at(area, cy + 5), TC_LILAC, TC_BLACK, text);
    } else {
        snprintf(text, sizeof(text), "%s总分 %d", a->new_record ? "✦  个人新纪录   " : "", s->score);
        ui_tag(area.x, area.y + cy, area.w, text, TC_BRIGHT, TC_INDIGO);
        snprintf(text, sizeof(text), "破译 %d/%d 局    最长连胜 %d 局", s->wins, s->rounds, s->longest);
        tc_center(line_at(area, cy + 2), TC_WHITE, TC_BLACK, text);
        snprintf(text, sizeof(text), "回合分 %d  +  连胜奖励 %d", s->score - s->bonus, s->bonus);
        tc_center(line_at(area, cy + 3), TC_LILAC, TC_BLACK, text);
        tc_center(line_at(area, cy + 5), TC_SOFT, TC_BLACK, a->board_saved ? "已进入限时榜" : "只统计完整回合");
    }
    ui_buttons(ui_actions(l), ids, labels, start || !a->profile->slot ? 2 : 3, 0);
}

void ui_challenges(const TuiApp *a, Layout l)
{
    int height = a->view == V_PLAYERS || a->view == V_DAILY ? 19 : a->view == V_SPRINT_END ? 14 : 17;
    l = ui_fit(l, 68, height);
    TcRect area = l.body;
    switch (a->view) {
        case V_PLAYERS: players_page(a, l, area); break;
        case V_RESUME: resume_page(a, l, area); break;
        case V_DAILY: daily_page(a, l, area); break;
        case V_SPRINT: case V_SPRINT_END: sprint_page(a, l, area); break;
        default: break;
    }
}

#else
typedef int challenges_require_windows;
#endif
