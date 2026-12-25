#ifdef _WIN32
#include <stdio.h>
#include <string.h>

#include "tui_views.h"

int ui_min(int a, int b) { return a < b ? a : b; }
int ui_max(int a, int b) { return a > b ? a : b; }

Layout ui_fit(Layout l, int width, int height)
{
    int w = ui_min(l.body.w, width), h = ui_min(l.body.h, height);
    l.body.x += (l.body.w - w) / 2;
    l.body.y += (l.body.h - h) / 2;
    l.body.w = w;
    l.body.h = h;
    return l;
}

void ui_tag(int x, int y, int w, const char *label, int fg, int bg)
{
    if (w < 1) { return; }
    tc_line(x, y, w, ' ', bg, bg);
    tc_center((TcRect){ x, y, w, 1 }, fg, bg, label);
}

/* Half-block padding separates adjacent rows without reducing their hit areas.
   TC_FOCUS denotes the whole focus ramp. Labels keep the local background. */
void ui_surface(TcRect r, int color)
{
    int i, inset = r.h >= 3;
    if (r.h <= 0 || r.w <= 0) { return; }
    for (i = 0; i < r.w; ++i) {
        int shade = color == TC_FOCUS ? TC_FOCUS + i * 15 / ui_max(1, r.w - 1) : color;
        tc_fill((TcRect){ r.x + i, r.y + inset, 1, r.h - inset * 2 }, ' ', shade, shade);
        if (inset && i && i < r.w - 1) {
            tc_pixel(r.x + i, r.y, 0x2584, shade, TC_KEEP_BG);
            tc_pixel(r.x + i, r.y + r.h - 1, 0x2580, shade, TC_KEEP_BG);
        }
    }
}

void ui_panel(TcRect rect, const char *label, int edge)
{
    tc_fill(rect, ' ', TC_PANEL, TC_PANEL);
    if (label && rect.w > 4) {
        tc_pixel(rect.x, rect.y, 0x2503, edge, TC_PANEL);
        tc_text(rect.x + 2, rect.y, rect.w - 3, edge == TC_EDGE ? TC_SOFT : edge, TC_PANEL, label);
    }
}

void ui_title(Layout l, const char *index, const char *title, const char *detail)
{
    TcRect b = l.body;
    int start;
    ui_tag(b.x, b.y, 5, index, TC_LILAC, TC_INDIGO);
    start = tc_text(b.x + 7, b.y, b.w - 7, TC_WHITE, TC_BLACK, title);
    if (detail && !l.compact && b.w - start >= 20) {
        int x = b.x + ui_max(start + 10, b.w - tc_text_width(detail));
        tc_text(x, b.y, b.x + b.w - x, TC_MUTED, TC_BLACK, detail);
    }
}

void ui_button(TcRect r, int id, const char *label, enum ButtonStyle style)
{
    int state = style == BUTTON_DISABLED ? 0 : tc_target(r, id);
    int bg = style == BUTTON_PRIMARY ? TC_INDIGO : style == BUTTON_KEY ? TC_RAISED :
             style == BUTTON_PLAIN ? TC_PANEL : TC_COAL;
    int fg = style == BUTTON_PRIMARY ? TC_BRIGHT : style == BUTTON_DISABLED ? TC_MUTED :
             style == BUTTON_QUIET ? TC_SOFT : TC_PAPER;
    if (r.w < 1 || r.h < 1) { return; }
    if (style == BUTTON_EXACT) { bg = TC_JADE; fg = TC_MINT; }
    if (style == BUTTON_PARTIAL) { bg = TC_INDIGO; fg = TC_LILAC; }
    if (style == BUTTON_EXCLUDED) { bg = TC_COAL; fg = TC_MUTED; }
    if (state == 1) { bg = TC_FOCUS; fg = TC_BLACK; }
    if (state == 2) { bg = TC_INDIGO; fg = TC_WHITE; }
    if (state == 3) { bg = TC_BRIGHT; fg = TC_BLACK; }
    ui_surface(r, bg);
    tc_center(r, fg, TC_KEEP_BG, label);
    if (state && r.w >= tc_text_width(label) + 4) {
        tc_pixel(r.x + 1, r.y + (r.h - 1) / 2, 0x203a, state == 2 ? TC_CYAN : fg, TC_KEEP_BG);
    }
}

void ui_buttons(TcRect row, const int *ids, const char *const *labels, int count, int primary)
{
    int i, total = 0, x = row.x, extra;
    int available = row.w - (count - 1);
    if (count <= 0) { return; }
    for (i = 0; i < count; i++) { total += tc_text_width(labels[i]); }
    extra = available - total;
    for (i = 0; i < count; i++) {
        int width = extra >= 0 ? tc_text_width(labels[i]) + extra / count + (i < extra % count) :
                    available / count + (i < available % count);
        enum ButtonStyle style = i == primary ? BUTTON_PRIMARY : ids[i] ? BUTTON_PLAIN : BUTTON_DISABLED;
        ui_button((TcRect){ x, row.y, width, row.h }, ids[i], labels[i], style);
        x += width + 1;
    }
}

TcRect ui_actions(Layout l)
{
    TcRect b = l.body;
    int h = b.h >= 16 ? 3 : 1;
    return (TcRect){ b.x, b.y + b.h - h, b.w, h };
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
    int audio = a->view != V_SETTINGS;
    int space = l.body.w - (!audio ? 13 : l.width >= 82 ? 53 : l.width >= 56 ? 41 : 24);
    tc_line(x, y, l.body.w, ' ', TC_BLACK, TC_BLACK);
    if (a->view == V_HOME) {
        int state = tc_target((TcRect){ x, y, space, 1 }, A_PLAYER_LINK);
        const char *name = !a->profile->slot ? "访客" : a->profile->name[0] ? a->profile->name : "新玩家";
        int small = space < 21;
        int w = tc_text(x + (small ? 2 : 3), y, space - (small ? 6 : 13), state ? TC_CYAN : TC_WHITE, TC_BLACK, name);
        tc_pixel(x, y, 0x25c6, state ? TC_WHITE : TC_LILAC, TC_BLACK);
        if (small) { tc_printf(x + w + 3, y, 3, TC_MUTED, TC_BLACK, "%03d", a->profile->best_score); }
        else { tc_printf(x + w + 5, y, space - w - 5, TC_MUTED, TC_BLACK, "最高 %03d", a->profile->best_score); }
    } else if (a->mode == MODE_SPRINT && tui_base_view(a) == V_ARENA) {
        int seconds = sprint_remaining(&a->sprint, a->now);
        tc_printf(x, y, space, seconds <= 10 ? TC_DANGER : TC_CYAN, TC_BLACK, "◆  剩余 %02d 秒", seconds);
    } else {
        tc_text(x, y, space, TC_LILAC, TC_BLACK, "◆  HEX GUESS");
    }
    if (audio) {
        ui_button((TcRect){ x + space + 1, y, 10, 1 }, A_TOGGLE_LIGHT,
                  a->settings.light ? "切到黑夜" : "切到白天", BUTTON_QUIET);
    }
    if (audio && l.width >= 82) {
        ui_button((TcRect){ right - 41, y, 13, 1 }, A_MUSIC, a->music_on ? "F8 音乐 开" : "F8 音乐 关", BUTTON_QUIET);
        ui_button((TcRect){ right - 27, y, 13, 1 }, A_EFFECTS, a->effects_on ? "F9 音效 开" : "F9 音效 关", BUTTON_QUIET);
    } else if (audio && l.width >= 56) {
        ui_button((TcRect){ right - 29, y, 8, 1 }, A_MUSIC, a->music_on ? "音乐 开" : "音乐 关", BUTTON_QUIET);
        ui_button((TcRect){ right - 20, y, 8, 1 }, A_EFFECTS, a->effects_on ? "音效 开" : "音效 关", BUTTON_QUIET);
    }
    ui_button((TcRect){ right - 12, y, 12, 1 }, A_SETTINGS, audio ? "F10 设置" : "F10 返回", BUTTON_QUIET);
    tc_line(x, y + 1, l.body.w, 0x2500, TC_GLOW0, TC_BLACK);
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
        case V_HOME: keys = l.width < 60 ? "方向键选择  Enter 确认  M 昼夜  R 回放" :
                     "方向键 / 鼠标  选择    Enter  确认    M  昼夜    R  回放"; break;
        case V_ARENA:
            keys = a->command_open ? "选择或键入   Enter 执行   Esc 取消" :
                   a->mode == MODE_LESSON ? "跟随示例   F4 提示   Esc 离开" :
                   a->mode == MODE_SPRINT ? "Enter 提交   /END 结算   Esc 结束" :
                   tui_can_save(a) ? "Enter 提交   F6 存档   Esc 返回" : "Enter 提交   / 指令   Esc 返回";
            break;
        case V_PLAYERS: keys = "1–4 选择   G 访客   Esc 返回"; break;
        case V_RESUME: keys = "2 单局   3 三关   Esc 返回"; break;
        case V_DAILY: case V_SPRINT: keys = "Enter 开始   Esc 返回"; break;
        case V_CLASSIC: keys = "Enter 提交   Backspace 退格"; break;
        case V_NAME: keys = "回车确认   Backspace 退格"; break;
        case V_SETTINGS: keys = "M 昼夜  T 主题  F 闪烁  Esc 返回"; break;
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
    tc_center((TcRect){ l.body.x, y + 1, l.body.w, 1 }, TC_MUTED, TC_BLACK, keys);
}

static void opening(const TuiApp *a, Layout l)
{
    uint64_t age = a->now - a->opened_at;
    int reduced = a->reduced || !a->settings.flash;
    int phase = reduced ? 3 : age < 430 ? 0 : age < 1020 ? 1 : age < 1710 ? 2 : 3;
    int rise = phase < 2 ? 0 : phase == 3 ? 100 : (int)((age - 1020) * 100 / 690);
    int reveal = 100 - (100 - rise) * (100 - rise) / 100;
    int wide = l.width >= 62;
    int w = wide ? ui_min(62, ui_max(39, l.width / 2 + (l.width >= 100 ? 4 : 0))) : ui_min(48, l.width - 4);
    int h = ui_min(23, l.height - (l.height < 21 ? 2 : 4));
    int x = wide ? (l.width - w) / 7 : (l.width - w) / 2, y = (l.height - h) / 2;
    int logo_h = w >= 54 && h >= 18 ? 4 : 3;
    int tile_w = ui_min(13, (w - 10) / 3);
    int tile_h = h >= 17 ? 5 : 3;
    int tile_y = y + (h + logo_h - tile_h - 1) / 2;
    int span = tile_w * 3 + 4, at = x + (w - span) / 2;
    int i;
    TcRect window = { 0, 0, l.width, l.height };
    const char *status = phase == 0 ? "载入加密字符…" : phase == 1 ? "正在解码…" :
                         phase == 2 ? "身份验证完成" : "欢迎回来";
    if (a->view == V_EXIT) {
        tc_center(window, TC_LILAC, TC_BLACK, "◆  感谢游玩");
        tc_meter((l.width - span) / 2, l.height / 2 + 2, span, ui_max(0, 460 - (int)age),
                 460, TC_CYAN, TC_GLOW1, TC_BLACK);
        return;
    }
    tc_target(window, A_ADVANCE);
    art_scene(window, wide ? x + w + 1 : 0, wide ? reveal : 0, HEROINE_IDLE, age, reduced);
    tc_fill((TcRect){ x, y, w, h }, ' ', TC_BLACK, TC_BLACK);
    tc_center((TcRect){ x, y + 1, w, 1 }, TC_MUTED, TC_BLACK, "ARCADE SYSTEM");
    art_wordmark((TcRect){ x, y + (h >= 18 ? 3 : 2), w, logo_h }, age, reduced);
    for (i = 0; i < 3; i++) {
        int fixed = reduced || age >= (uint64_t)(1020 + 155 * i);
        int color = fixed ? tc_gradient(i, 3) : phase ? art_pulse((int)(age / 58) + i * 3) : TC_MUTED;
        char digit = fixed ? "1F2"[i] : HEX_POOL[(age / (phase == 0 ? 85 : 38) + i * 5) % 16];
        TcRect tile = { at + i * (tile_w + 2), tile_y, tile_w, tile_h };
        tc_fill(tile, ' ', TC_PANEL, TC_PANEL);
        art_digit(tile, digit, color, TC_PANEL);
    }
    tc_center((TcRect){ x, tile_y + tile_h + (h >= 19), w, 1 }, TC_PAPER, TC_BLACK, status);
    tc_meter(at, y + h - 4, span, reduced ? 100 : ui_min(100, (int)(age * 100 / 1710)),
             100, TC_CYAN, TC_GLOW1, TC_BLACK);
    ui_button((TcRect){ x + (w - 22) / 2, y + h - 2, 22, 1 }, A_ADVANCE,
              phase == 3 ? "PRESS ANY KEY" : "按任意键跳过", BUTTON_PLAIN);
}

static const char *const menu_name[10] = {
    "退出", "经典猜数", "密码破译", "三关试炼", "双人对战",
    "榜单与回放", "十六进制表", "玩法说明", "个人档案", "经典 HEX"
};

static const char *const menu_hint[10] = {
    "结束本次游玩", "从 0 到 9，猜一个数字", "猜出 3 位不重复的十六进制密码", "连闯三关，共享一枚复活币",
    "同屏轮流猜，单场或三局两胜", "按玩法查看排行与逐步回放", "查看十六进制、十进制与二进制",
    "操作、规则与计分方式", "战绩、段位与成就", "8 次机会，只有位置正确才计数"
};

static int menu_item(TcRect box, int item)
{
    int state = tc_target(box, A_MENU_NUM + item);
    int y = box.y + (box.h - 1) / 2;
    int pad = box.w >= 23 ? 2 : 1;
    int bright = state == 1 || state == 3;
    int fg = bright ? TC_BLACK : state ? TC_WHITE : item ? TC_PAPER : TC_SOFT;
    char key[2] = { (char)('0' + item), 0 };
    ui_surface(box, state == 1 ? TC_FOCUS : state == 3 ? TC_BRIGHT : state ? TC_INDIGO : TC_PANEL);
    ui_tag(box.x + pad, y, 3, key, bright ? TC_WHITE : TC_LILAC, bright ? TC_INDIGO : TC_RAISED);
    tc_text(box.x + pad + 4, y, box.w - pad - 4, fg, TC_KEEP_BG, menu_name[item]);
    if (state && box.w >= 18) { tc_pixel(box.x + box.w - 2, y, 0x203a, fg, TC_KEEP_BG); }
    return state;
}

static void dock(TcRect r)
{
    static const int ids[] = { A_DAILY, A_SPRINT, A_LESSON, A_RESUME, A_PLAYERS };
    static const char *const compact[] = { "D 每日", "T 限时", "L 教学", "C 续玩", "P 玩家" };
    static const char *const labels[] = { "D 每日挑战", "T 限时连胜", "L 新手教学", "C 存档续玩", "P 切换玩家" };
    int i;
    for (i = 0; i < 5; i++) {
        int left = r.x + (r.w + 1) * i / 5, right = r.x + (r.w + 1) * (i + 1) / 5;
        ui_button((TcRect){ left, r.y, right - left - 1, r.h }, ids[i],
                  r.w >= 60 ? labels[i] : compact[i], BUTTON_QUIET);
    }
}

static void home(const TuiApp *a, Layout l)
{
    TcRect b = l.body;
    int reduced = a->reduced || !a->settings.flash;
    int portrait = b.w >= 54 ? ui_min(b.w - 39, b.w * 44 / 100) : 0;
    int gap = portrait ? (b.w >= 106 ? 5 : 3) : 0;
    int menu = ui_min(64, b.w - portrait - gap);
    int width = menu + gap + portrait;
    int x = b.x + (b.w - width) / 2;
    int split = menu >= 44 ? 2 : 1;
    int col = (menu - split) / 2;
    int dock_h = b.h >= 26 ? 3 : 1;
    int dock_y = l.height - 1 - dock_h - (b.h >= 18);
    int room = dock_y - b.y - (b.h >= 14);
    int title = room >= 13 ? (menu >= 50 && room >= 14 ? 4 : 3) : 1;
    int hint = room >= title + 12;
    int spacing = room >= title + 18 ? (room >= title + 24 ? 4 : 3) : 2;
    int row_h = spacing < 3 ? 1 : 3;
    int menu_h = 4 * spacing + row_h;
    int divider = ui_min(hint ? 5 : 2, room - title - menu_h);
    int content = title + divider + menu_h;
    int y = b.y + (room - content) / 2;
    int selected = a->focus - A_MENU_NUM;
    int i;
    art_wordmark((TcRect){ x, y, menu, title }, a->now, reduced);
    for (i = 0; i < 10; i++) {
        int row = y + title + divider + (i % 5) * spacing;
        TcRect item = { x + (i / 5) * (col + split), row, i < 5 ? col : menu - split - col, row_h };
        if (menu_item(item, i) >= 2) { selected = i; }
    }
    if (hint) {
        const char *text = selected >= 0 && selected < 10 ? menu_hint[selected] : "选择玩法，开始游戏";
        tc_center((TcRect){ x, y + title + (divider - 1) / 2, menu, 1 }, TC_SOFT, TC_BLACK, text);
    }
    if (portrait) {
        int h = ui_min(room, ui_min(portrait * 3 / 4, ui_max(content, 19) + ui_max(4, (room - content) * 2 / 3)));
        TcRect r = { x + menu + gap, b.y + (room - h) / 2, portrait, h };
        int state = tc_target(r, A_GREET);
        int greet = a->greet_at && a->now - a->greet_at < 1250;
        art_scene(r, 0, 100, greet ? HEROINE_GREET : state ? HEROINE_SCAN : HEROINE_IDLE, a->now, reduced);
    }
    dock((TcRect){ x, dock_y, width, dock_h });
}

int ui_has_room(void)
{
    return tc_width() >= 40 && tc_height() >= 16;
}

Layout ui_layout(void)
{
    Layout l;
    int margin, top;
    l.width = tc_width();
    l.height = tc_height();
    l.compact = l.height < 22;
    top = l.compact ? 3 : 4;
    margin = l.width >= 78 ? 3 : 1;
    l.body = (TcRect){ margin, top, l.width - margin * 2, l.height - top - 2 };
    return l;
}

void tui_draw(const TuiApp *a)
{
    Layout l = ui_layout();
    if (!ui_has_room()) {
        const char *prompt = l.width >= 18 ? "请扩大窗口至 40×16" : "40×16";
        if (l.height >= 4 && l.width >= 9) {
            tc_center((TcRect){ 0, l.height / 2 - 1, l.width, 1 }, TC_CYAN, TC_BLACK, "HEX GUESS");
        }
        tc_center((TcRect){ 0, l.height / 2 + (l.height >= 4), l.width, 1 }, TC_PAPER, TC_BLACK, prompt);
        return;
    }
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
