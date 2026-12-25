#ifdef _WIN32
#include <stdio.h>
#include <string.h>

#include "tui_views.h"

int ui_min(int a, int b) { return a < b ? a : b; }
int ui_max(int a, int b) { return a > b ? a : b; }

void ui_tag(int x, int y, int w, const char *label, int fg, int bg)
{
    if (w < 1) { return; }
    tc_line(x, y, w, ' ', bg, bg);
    tc_center((TcRect){ x, y, w, 1 }, fg, bg, label);
}

void ui_panel(TcRect rect, const char *label, int edge)
{
    tc_fill(rect, ' ', TC_PANEL, TC_PANEL);
    if (label && rect.w > 4) {
        tc_text(rect.x + 1, rect.y, rect.w - 2, edge, TC_PANEL, label);
        if (rect.h > 2) { tc_line(rect.x + 1, rect.y + 1, rect.w - 2, 0x2500, TC_EDGE, TC_PANEL); }
    }
}

void ui_title(Layout l, const char *index, const char *title, const char *detail)
{
    TcRect b = l.body;
    int start;
    ui_tag(b.x, b.y, 5, index, TC_LILAC, TC_INDIGO);
    start = tc_text(b.x + 7, b.y, b.w - 7, TC_WHITE, TC_BLACK, title);
    if (detail && !l.compact && b.w - start >= 26) {
        tc_text(b.x + 9 + start, b.y, b.w - start - 9, TC_MUTED, TC_BLACK, detail);
    }
}

void ui_button(TcRect r, int id, const char *label, enum ButtonStyle style)
{
    int state = style == BUTTON_DISABLED ? 0 : tc_target(r, id);
    int bg = style == BUTTON_PRIMARY ? TC_INDIGO : TC_BLACK;
    int fg = TC_PAPER;
    int border = TC_GLOW2;
    if (style == BUTTON_PRIMARY) { fg = TC_LILAC; bg = TC_INDIGO; border = TC_CYAN; }
    if (style == BUTTON_DANGER) { fg = TC_DANGER; bg = TC_WINE; border = TC_DANGER; }
    if (style == BUTTON_DISABLED) { fg = TC_MUTED; border = TC_GLOW0; }
    if (state >= 2) { bg = TC_PANEL; fg = TC_WHITE; border = TC_BRIGHT; }
    if (state == 3) { bg = TC_INDIGO; fg = TC_LILAC; border = TC_LILAC; }
    if (state == 1) { fg = TC_LILAC; border = TC_CYAN; }
    if (r.w < 1 || r.h < 1) { return; }
    tc_fill(r, ' ', bg, bg);
    tc_center(r, fg, bg, label);
    if (state && r.w >= tc_text_width(label) + 3) {
        tc_pixel(r.x, r.y + (r.h - 1) / 2, '>', border, bg);
    }
}

void ui_buttons(TcRect row, const int *ids, const char *const *labels, int count, int primary)
{
    int i, total = 0, x = row.x, extra;
    int available = row.w - (count - 1);
    if (count <= 0) { return; }
    for (i = 0; i < count; i++) { total += tc_text_width(labels[i]) + 2; }
    extra = available - total;
    for (i = 0; i < count; i++) {
        int width = extra >= 0 ? tc_text_width(labels[i]) + 2 + extra / count + (i < extra % count) :
                    available / count + (i < available % count);
        enum ButtonStyle style = i == primary ? BUTTON_PRIMARY : ids[i] ? BUTTON_PLAIN : BUTTON_DISABLED;
        ui_button((TcRect){ x, row.y, width, row.h }, ids[i], labels[i], style);
        x += width + 1;
    }
}

void ui_back(Layout l)
{
    int width = l.compact ? 10 : 16;
    ui_button((TcRect){ l.body.x, l.body.y + l.body.h - 1, width, 1 }, A_BACK,
              l.compact ? "返回" : "Esc  返回", BUTTON_PLAIN);
}

void ui_scroll(TcRect row, int offset, int total, int capacity)
{
    int max_offset = ui_max(0, total - capacity);
    if (max_offset <= 0 || row.w < 22) { return; }
    tc_printf(row.x + row.w - 22, row.y, 11, TC_MUTED, TC_BLACK, "%02d–%02d/%02d",
              ui_min(offset + 1, total), ui_min(offset + capacity, total), total);
    ui_button((TcRect){ row.x + row.w - 10, row.y, 4, 1 }, offset ? A_SCROLL_UP : 0, "↑",
              offset ? BUTTON_PLAIN : BUTTON_DISABLED);
    ui_button((TcRect){ row.x + row.w - 5, row.y, 5, 1 }, offset < max_offset ? A_SCROLL_DOWN : 0, "↓",
              offset < max_offset ? BUTTON_PLAIN : BUTTON_DISABLED);
}

static void header(const TuiApp *a, Layout l)
{
    int y = l.compact ? 0 : 1;
    int x = l.body.x;
    int right = x + l.body.w;
    tc_line(0, y, l.width, ' ', TC_BLACK, TC_BLACK);
    if (a->view == V_HOME) {
        int space = l.body.w - (l.width >= 82 ? 42 : l.width >= 56 ? 30 : 13);
        tc_printf(x, y, space, TC_SOFT, TC_BLACK, "◆ BEST %03d  %s", a->profile->best_score, a->profile->name);
        tc_target((TcRect){ x, y, space, 1 }, A_PLAYERS);
    } else if (a->mode == MODE_SPRINT && tui_base_view(a) == V_ARENA) {
        int seconds = sprint_remaining(&a->sprint, a->now);
        tc_printf(x, y, 23, seconds <= 10 ? TC_DANGER : TC_CYAN, TC_BLACK, "◆ 剩余 %02d 秒", seconds);
    } else {
        tc_text(x, y, 18, TC_CYAN, TC_BLACK, "◆  HEX GUESS");
    }
    if (l.width >= 82) {
        ui_button((TcRect){ right - 41, y, 13, 1 }, A_MUSIC, a->music_on ? "F8 音乐 开" : "F8 音乐 关", BUTTON_PLAIN);
        ui_button((TcRect){ right - 27, y, 13, 1 }, A_EFFECTS, a->effects_on ? "F9 音效 开" : "F9 音效 关", BUTTON_PLAIN);
    } else if (l.width >= 56) {
        ui_button((TcRect){ right - 29, y, 7, 1 }, A_MUSIC, a->music_on ? "♫ 开" : "♫ 关", BUTTON_PLAIN);
        ui_button((TcRect){ right - 21, y, 7, 1 }, A_EFFECTS, a->effects_on ? "♪ 开" : "♪ 关", BUTTON_PLAIN);
    }
    ui_button((TcRect){ right - 12, y, 12, 1 }, A_SETTINGS, "F10 设置", BUTTON_PLAIN);
    y++;
    tc_line(x, y, l.body.w, 0x2500, TC_EDGE, TC_BLACK);
    {
        int i, n = ui_min(20, l.body.w / 3);
        for (i = 0; i < n; ++i) { tc_pixel(x+i, y, 0x2501, tc_gradient(i, n), TC_BLACK); }
    }
}

static void footer(const TuiApp *a, Layout l)
{
    int y = l.height - 2;
    const char *keys;
    tc_line(0, y + 1, l.width, ' ', TC_BLACK, TC_BLACK);
    if (a->notice_until > a->now) {
        tc_printf(l.body.x, y + 1, l.body.w, a->notice_warning ? TC_DANGER : TC_LILAC, TC_BLACK,
                  "%s  %s", a->notice_warning ? "!" : "◆", a->notice);
        return;
    }
    switch (a->view) {
        case V_HOME: keys = "方向键 / 鼠标   Enter 开始   R 回放"; break;
        case V_ARENA:
            keys = a->mode == MODE_LESSON ? "跟随示例   F4 提示   Esc 离开" :
                   a->mode == MODE_SPRINT ? "Enter 提交   /END 结算   Esc 结束" :
                   tui_can_save(a) ? "Enter 提交   F6 存档   Esc 返回" : "Enter 提交   / 指令   Esc 返回";
            break;
        case V_PLAYERS: keys = "1–4 选择   G 访客   Esc 返回"; break;
        case V_RESUME: keys = "2 单局   3 三关   Esc 返回"; break;
        case V_DAILY: case V_SPRINT: keys = "Enter 开始   Esc 返回"; break;
        case V_CLASSIC: keys = "Enter 提交   Backspace 退格"; break;
        case V_NAME: keys = "回车确认   Backspace 退格"; break;
        case V_SETTINGS: keys = "T 主题   F 闪烁   F7 动效   Esc 返回"; break;
        case V_LEADERS: keys = "← → 切换分组   R 回放   Esc 返回"; break;
        case V_ARCHIVE: keys = "↑ ↓ 选择   Enter 回放   Esc 返回"; break;
        case V_PLAYBACK: keys = "← → 单步   空格 播放/暂停   Esc 列表"; break;
        case V_DUEL_END: case V_ROUND: case V_SPRINT_END: keys = "Enter 确认   R 回放   Esc 大厅"; break;
        case V_PROFILE: keys = "P 切换玩家   滚轮翻页   Esc 返回"; break;
        case V_HELP: case V_STATUS:
            keys = "滚轮 / PgUp / PgDn 翻页   Esc 返回"; break;
        case V_TABLE: keys = "0–F 选择字符   Enter 确认   Esc 返回"; break;
        default: keys = "Enter 确认   Esc 返回"; break;
    }
    tc_text(l.body.x, y + 1, l.body.w, TC_SOFT, TC_BLACK, keys);
}

static void opening(const TuiApp *a, Layout l)
{
    uint64_t age = a->now - a->opened_at;
    int y = l.height >= 26 ? 2 : 1;
    int x = l.body.x;
    int width = l.body.w;
    int meter_width = ui_min(58, width - 8);
    int reduced = a->reduced || !a->settings.flash;
    int complete = ui_min(100, (int)(age * 100 / 2780));
    int cy = l.height / 2 + (l.height >= 26 ? 1 : 0);
    int phase = reduced ? 3 : age < 430 ? 0 : age < 1020 ? 1 : age < 1710 ? 2 : 3;
    int box = ui_min(width - 8, ui_min(48, l.height * 2 - 18));
    int box_x = (l.width - box) / 2;
    int box_y = cy - (l.height >= 26 ? 8 : 6);
    int i;
    tc_target((TcRect){ 0, 0, l.width, l.height }, A_ADVANCE);
    if (a->view == V_EXIT) {
        tc_center((TcRect){ x, l.height / 2 - 1, width, 1 }, TC_LILAC, TC_BLACK, "◆  感谢游玩");
        tc_center((TcRect){ x, l.height / 2 + 1, width, 1 }, TC_MUTED, TC_BLACK, "正在关闭解码终端");
        tc_meter((l.width - meter_width) / 2, l.height / 2 + 3, meter_width,
                 ui_max(0, 460 - (int)age), 460, TC_CYAN, TC_GLOW1, TC_BLACK);
        return;
    }
    if (!reduced) {
        int sweep = (int)((age / 24) % (uint64_t)(l.width + 28)) - 14;
        int reveal = ui_min(l.width, (int)(age * (uint64_t)l.width / 920));
        for (i = 0; i < l.width; ++i) {
            int dist = i - sweep;
            if (dist >= -2 && dist <= 2) {
                tc_pixel(i, (int)((age / 46 + (uint64_t)i * 3) % (uint64_t)(l.height - 5)) + 2,
                         dist ? 0x00b7 : 0x2588, dist ? TC_GLOW2 : TC_CYAN, TC_BLACK);
            } else if (i < reveal && ((i * 17 + (int)(age / 13)) % 23) < 3) {
                int py = 2 + (i * 7 + (int)(age / 31)) % (l.height - 6);
                tc_pixel(i, py, 0x00b7, TC_GLOW0, TC_BLACK);
            }
        }
        art_trace((TcRect){ x + 2, l.height - 11, width - 4, 5 }, age, 0);
    }
    if (l.height >= 16 && l.width >= 40) {
        int frame = phase == 0 ? ui_min(100, (int)(age * 100 / 430)) :
                    phase == 1 ? 100 : phase == 2 ? ui_min(100, (int)((age - 1020) * 100 / 690)) : 100;
        int gap = box >= 36 ? 3 : 2;
        int tile_w = (box - gap * 2 - 2) / 3;
        int tile_h = l.height >= 26 ? 8 : 6;
        const char *status = phase == 0 ? "载入加密字符..." : phase == 1 ? "正在解码..." :
                             phase == 2 ? "身份验证完成" : "PRESS ANY KEY";
        tc_center((TcRect){ x, cy - (l.height >= 26 ? 13 : 10), width, 1 },
                  TC_CYAN, TC_BLACK, "ARCADE SYSTEM  /  STARTUP");
        for (i = 0; i < 3; ++i) {
            int tx = box_x + 1 + i * (tile_w + gap);
            int digit_color = phase == 0 ? TC_GLOW2 : phase == 1 ? art_pulse((int)(age / 50) + i * 3) :
                              phase == 2 && frame < 42 ? TC_GLOW3 : i == 1 ? TC_BRIGHT : TC_CYAN;
            char digit = phase == 0 ? HEX_POOL[(age / 58 + (uint64_t)i * 5) % 16] :
                         phase == 1 ? HEX_POOL[(age / (i + 2) + (uint64_t)i * 7) % 16] :
                         phase == 2 && frame < 42 ? HEX_POOL[(age / 36 + (uint64_t)i * 4) % 16] :
                         "1F2"[i];
            tc_box((TcRect){ tx, box_y, tile_w, tile_h }, digit_color, TC_PANEL);
            art_digit((TcRect){ tx + 1, box_y + 1, tile_w - 2, tile_h - 2 },
                      digit, digit_color, TC_PANEL);
        }
        tc_line(box_x, box_y + tile_h + 1, box, 0x2500, TC_GLOW1, TC_BLACK);
        for (i = 0; i < 4; ++i) {
            int px = box_x + (int)((age / 8 + (uint64_t)i * 11) % (uint64_t)ui_max(1, box));
            tc_pixel(px, box_y + tile_h + 1, 0x2588, art_pulse((int)(age / 40) + i * 2), TC_BLACK);
        }
        tc_center((TcRect){ x, cy, width, 1 }, phase == 3 ? TC_WHITE : TC_LILAC,
                  TC_BLACK, status);
        if (phase >= 2) {
            int h = l.height >= 26 ? 8 : 5;
            int w = ui_min(20, ui_min(width / 4, h * 2));
            if (w >= 8) {
                int progress = phase == 2 ? (int)((age - 1020) * 100 / 690) : 100;
                if (progress < 32 && !reduced) { w = w * ui_max(32, progress) / 100; }
                art_companion((TcRect){ l.width - l.body.x - w, cy - h / 2 - 1, w, h },
                              TC_BLACK, phase == 3 ? HEROINE_IDLE : HEROINE_SCAN);
            }
        }
    } else {
        y += art_wordmark((TcRect){ x, y, width, 3 }, age, reduced);
        tc_center((TcRect){ x, y + 1, width, 1 }, TC_LILAC, TC_BLACK, "正在启动 HEX GUESS");
    }
    y += art_wordmark((TcRect){ x, l.height - 7, width, 3 }, age, reduced);
    tc_meter((l.width - meter_width) / 2, l.height - 4, meter_width, complete, 100, TC_CYAN, TC_GLOW1, TC_BLACK);
    tc_center((TcRect){ 0, l.height - 3, l.width, 1 }, TC_MUTED, TC_BLACK,
              phase >= 3 ? "DECRYPT COMPLETE  ·  欢迎回来" : "正在建立安全连接");
    ui_button((TcRect){ (l.width - 22) / 2, l.height - 2, 22, 1 }, A_ADVANCE,
              phase >= 3 ? "PRESS ANY KEY" : "ESC  SKIP INTRO", BUTTON_PLAIN);
}

static const char *const menu_name[10] = {
    "退出", "经典猜数", "密码破译", "三关试炼", "双人对战",
    "榜单与回放", "十六进制表", "玩法说明", "个人档案", "经典 HEX"
};

static void menu_chip(TcRect box, int item)
{
    int state = tc_target(box, A_MENU_NUM + item);
    int x = box.x, y = box.y + (box.h-1)/2;
    int pad = box.w >= 20 ? 2 : 1;
    if (state) {
        int i;
        for (i = 0; i < box.w; ++i) {
            int shade = TC_FOCUS + i * 15 / (box.w-1);
            tc_pixel(x+i, y, ' ', shade, shade);
        }
        tc_pixel(x, y, 0x258c, TC_CYAN, TC_KEEP_BG);
        if (box.w >= 19) { tc_pixel(x+box.w-2, y, '>', TC_BRIGHT, TC_KEEP_BG); }
    }
    tc_pixel(x+pad, y, '0' + item, state ? TC_BRIGHT : TC_GLOW5, TC_KEEP_BG);
    tc_text(x+pad+3, y, box.w-pad-3, state ? TC_WHITE : TC_PAPER, TC_KEEP_BG, menu_name[item]);
}

static void home(const TuiApp *a, Layout l)
{
    static const int grid[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    TcRect b = l.body;
    int portrait = b.w >= 52 ? ui_min(82, ui_min(b.w - 36, b.w * 48 / 100)) : 0;
    int free_w = b.w - (portrait ? portrait + 3 : 0);
    int menu_w = ui_min(free_w, 54);
    int x = b.x + (free_w - menu_w) / 2;
    int col_w = (menu_w - 3) / 2;
    int spacing = b.h >= 29 ? 3 : 2;
    int title_h = b.h >= 15 ? (menu_w >= 50 ? 4 : 3) : 1;
    int gap = b.h >= 22 ? 3 : b.h >= 17 ? 2 : 1;
    int content_h = title_h + gap + 4*spacing + 1;
    int y = b.y + (b.h - content_h) / 2;
    int i;
    art_wordmark((TcRect){ x, y, menu_w, title_h }, a->now, a->reduced || !a->settings.flash);
    y += title_h + gap;
    for (i = 0; i < 10; i++) {
        int row = y + (i%5)*spacing;
        menu_chip((TcRect){ x + (i/5)*(col_w+3), row, col_w, 1 }, grid[i]);
    }
    {
        const int ids[] = { A_DAILY, A_SPRINT, A_LESSON, A_RESUME, A_PLAYERS };
        const char *const compact[] = { "D 每日", "T 限时", "L 教学", "C 续玩", "P 玩家" };
        const char *const labels[] = { "D 每日挑战", "T 限时连胜", "L 新手教学", "C 存档续玩", "P 切换玩家" };
        int width = ui_min(b.w, 86), at = b.x + (b.w - width) / 2;
        for (i = 0; i < 5; i++) {
            int left = at + width * i / 5, right = at + width * (i + 1) / 5;
            TcRect button = { left, l.height - 2, right - left - 1, 1 };
            int state = tc_target(button, ids[i]);
            ui_tag(left, button.y, button.w, width >= 60 ? labels[i] : compact[i],
                   state ? TC_WHITE : TC_CYAN, state ? TC_INDIGO : TC_COAL);
        }
    }
    if (portrait) {
        TcRect r = { b.x + b.w - portrait, b.y, portrait, b.h };
        int state = tc_target(r, A_GREET);
        int greet = a->greet_at && a->now - a->greet_at < 1250;
        art_heroine(r, TC_BLACK, greet ? HEROINE_GREET : state ? HEROINE_SCAN : HEROINE_IDLE,
                    a->now, a->reduced || !a->settings.flash);
    }
}

void tui_draw(const TuiApp *a)
{
    Layout l;
    int margin, top;
    l.width = tc_width();
    l.height = tc_height();
    l.compact = l.height < 22;
    top = l.compact ? 3 : 4;
    margin = l.width >= 78 ? 3 : 1;
    l.body = (TcRect){ margin, top, l.width - margin * 2, l.height - top - 2 };
    if (l.width < 40 || l.height < 16) {
        tc_center((TcRect){ 0, l.height / 2 - 1, l.width, 1 }, TC_CYAN, TC_BLACK, "HEX GUESS");
        tc_center((TcRect){ 0, l.height / 2 + 1, l.width, 1 }, TC_PAPER, TC_BLACK, "请扩大窗口至 40×16");
        return;
    }
    tc_fill((TcRect){ 0, 0, l.width, l.height }, ' ', TC_BLACK, TC_BLACK);
    if (a->view == V_INTRO || a->view == V_EXIT) {
        opening(a, l);
        return;
    }
    if (!a->reduced && a->settings.flash &&
        ((a->view == V_ROUND && a->result.won) ||
         (a->view == V_CLASSIC_END && a->classic.won) ||
         (a->view == V_DUEL_END && a->match.last_winner) ||
         (a->view == V_SPRINT_END && a->sprint.wins))) {
        art_fireworks((TcRect){ 0, 0, l.width, l.height }, a->now - a->opened_at);
    }
    header(a, l);
    switch (a->view) {
        case V_HOME: home(a, l); break;
        case V_PLAYERS: case V_RESUME: case V_DAILY: case V_SPRINT: case V_SPRINT_END:
            ui_challenges(a, l); break;
        case V_ARENA: case V_CLASSIC: ui_arena(a, l); break;
        case V_ROUND: case V_CLASSIC_END: ui_result(a, l); break;
        default: ui_pages(a, l); break;
    }
    footer(a, l);
    if (a->reduced || !a->settings.flash || !a->impact_at) { return; }
    /* Composite after the opaque panels. Never carry a guess onto a handoff. */
    if (a->view != V_ARENA && a->view != V_CLASSIC && a->view != V_ROUND &&
        a->view != V_CLASSIC_END && a->view != V_SPRINT_END) { return; }
    if (a->reaction == REACT_INVALID || a->reaction == REACT_REPEAT || a->reaction == REACT_MISS ||
        a->reaction == REACT_CLUE || a->reaction == REACT_LOSS) {
        art_impact((TcRect){ 0, 0, l.width, l.height }, a->now - a->impact_at,
                   a->reaction == REACT_CLUE, a->reaction == REACT_LOSS);
    }
}

#else
typedef int views_require_windows;
#endif
