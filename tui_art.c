#include <math.h>
#include <stdlib.h>

#include "tui_art.h"

static int min_int(int a, int b) { return a < b ? a : b; }
static int max_int(int a, int b) { return a > b ? a : b; }

static uint32_t scatter(uint32_t n)
{
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}

int art_pulse(int phase)
{
    int v = phase % 14;
    if (v < 0) { v += 14; }
    return TC_GLOW0 + (v > 6 ? 13 - v : v);
}

void art_burst(TcRect a, int cx, int cy, uint64_t age, int success, int reduced)
{
    int i;
    float seconds;
    int count = success ? 54 : 25;
    if (reduced || age > (uint64_t)(success ? 2100 : 950)) { return; }
    seconds = (float)age / 1000.0f;
    for (i = 0; i < count; i++) {
        uint32_t h = scatter((uint32_t)i + (success ? 8111u : 2711u));
        float speed = 0.6f + (h & 255) / 255.0f;
        double theta = (double)(h >> 16) * (6.28318530718 / 65536.0);
        int x = cx + (int)(cos(theta) * a.w * 0.50f * speed * seconds);
        int y = cy + (int)(sin(theta) * a.h * 0.45f * speed * seconds + 1.5f * seconds * seconds);
        int shade = TC_GLOW4 + (int)((h >> 10) % 3) - (int)(seconds * 2.0f);
        unsigned glyph = (h & 8) ? 0x2726 : (h & 16) ? 0x00b7 : '+';
        if (x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h) {
            tc_pixel(x, y, glyph, success ? max_int(TC_GLOW1, shade) : TC_GLOW3, TC_BLACK);
        }
    }
}

int art_wordmark(TcRect a, uint64_t now, int reduced)
{
    /* H E X [space] G U E S S, drawn two raster rows per character cell. */
    static const unsigned char bitmap[8][7] = {
        {17,17,17,31,17,17,17}, {31,16,16,30,16,16,31}, {17,17,10,4,10,17,17},
        {15,16,16,23,17,17,15}, {17,17,17,17,17,17,14}, {31,16,16,30,16,16,31},
        {15,16,16,14,1,1,30}, {15,16,16,14,1,1,30}
    };
    static const unsigned char small[8][5] = {
        {5,5,7,5,5}, {7,4,6,4,7}, {5,5,2,5,5}, {7,4,5,5,7},
        {5,5,5,5,7}, {7,4,6,4,7}, {7,4,7,1,7}, {7,4,7,1,7}
    };
    int narrow = a.w < 50;
    int cols = narrow ? 3 : 5, rows = narrow ? 5 : 7;
    int letter, y, x, logical = narrow ? 33 : 50;
    int sweep = reduced ? -99 : (int)((now / 46) % 123) - 16;
    if (a.w < logical || a.h < (rows+1)/2) {
        tc_center(a, TC_BRIGHT, TC_BLACK, "H E X   G U E S S");
        return 1;
    }
    a.x += (a.w - logical) / 2;
    for (letter = 0; letter < 8; ++letter) {
        int origin = letter * (cols + 1) + (letter >= 3 ? (narrow ? 2 : 3) : 0);
        const unsigned char *bits = narrow ? small[letter] : bitmap[letter];
        for (y = 0; y <= rows/2; ++y) {
            for (x = 0; x < cols; ++x) {
                int mask = (1 << (cols - 1)) >> x;
                int top = bits[y * 2] & mask;
                int bottom = y < rows/2 && bits[y * 2 + 1] & mask;
                int color = abs(sweep - origin - x + y) < 2 ? TC_WHITE :
                            tc_gradient(origin + x + y, logical + 3);
                if (top || bottom) {
                    tc_pixel(a.x + origin + x, a.y + y,
                             top && bottom ? 0x2588 : top ? 0x2580 : 0x2584, color, TC_BLACK);
                }
            }
        }
    }
    return (rows+1)/2;
}

#include "assets/portrait.h"

static int portrait_pixel(const Portrait *p, int x, int y, int blink, enum CharacterMood mood, int bg)
{
    int eye, radius = p->radius;
    char index;
    if (x < 0 || x >= p->w || y < 0 || y >= p->h) { return bg; }
    if (mood == HEROINE_WIN || mood == HEROINE_MISS || mood == HEROINE_WORRY) {
        int span = p->eyes[2] - p->eyes[0];
        int mx = (p->eyes[0] + p->eyes[2]) / 2;
        int my = (p->eyes[1] + p->eyes[3]) / 2 + max_int(2, span / 2);
        int dx = abs(x - mx), dy = y - my, radius_mouth = max_int(1, span / 5);
        /* Curved smile, downturned mouth and a cyan stress drop. */
        if (dx <= radius_mouth && dy >= 0 && dy <= 1) {
            int edge = dx == radius_mouth;
            if (mood == HEROINE_WORRY && !dx) { return TC_PORTRAIT + 14; }
            if (dy == (mood == HEROINE_WIN ? !edge : edge)) { return TC_PORTRAIT + 14; }
            return TC_PORTRAIT + 20;
        }
        if (mood == HEROINE_WORRY && x == p->eyes[2] + radius + 1 &&
            y >= p->eyes[3] && y <= p->eyes[3] + radius) { return TC_CYAN; }
    }
    for (eye = 0; eye < 2; ++eye) {
        int dx = abs(x - p->eyes[eye * 2]);
        int dy = y - p->eyes[eye * 2 + 1];
        if (!(blink & (1 << eye)) || dx > radius ||
            dy < -radius - 1 || dy > radius) { continue; }
        if (dy == (dx == radius ? (mood == HEROINE_MISS ? -1 : 1) : 0)) { return TC_PORTRAIT + 23; }
        return TC_PORTRAIT + (dy > 0 ? 19 : 20);
    }
    index = p->rows[y][x];
    if (index == '.') { return bg; }
    return TC_PORTRAIT + (index >= 'a' ? index - 'a' + 26 : index - 'A');
}

/* A striped twilight disc behind the cutout. Coordinates are half-cells. */
static int moon(int x, int y, int diameter, int background)
{
    int dx = x * 2, dy = y * 2 - diameter;
    if (dx * dx + dy * dy >= diameter * diameter) { return background; }
    if (y > diameter * 2 / 3 && (diameter - y) % 4 == 0) { return background; }
    return TC_SKY + y * 23 / diameter;
}

void art_heroine(TcRect a, int background, enum CharacterMood mood, uint64_t now, int reduced)
{
    const Portrait *p = portraits;
    int x, y, x0, y0, diameter, blink;
    int limit = (int)(sizeof(portraits) / sizeof(portraits[0]));
    int i = 0;
    while (i < limit && (portraits[i].w > a.w || portraits[i].h > a.h * 2)) { ++i; }
    if (i == limit) { return; }
    p = &portraits[i];
    x0 = (a.w - p->w) / 2;
    y0 = (a.h - p->h / 2) / 2;
    diameter = min_int(a.w - 2, p->h * 9 / 10);
    blink = !reduced && now % 4600 >= 4460 ? 3 : 0;
    if (mood == HEROINE_GREET) { blink = 2; }
    if (mood == HEROINE_WIN || mood == HEROINE_MISS) { blink = 3; }
    for (y = 0; y < a.h; ++y) {
        for (x = 0; x < a.w; ++x) {
            int row = (y - y0) * 2;
            int top = portrait_pixel(p, x - x0, row, blink, mood,
                       moon(x - a.w / 2, row, diameter, background));
            int bottom = portrait_pixel(p, x - x0, row + 1, blink, mood,
                          moon(x - a.w / 2, row + 1, diameter, background));
            if (top != background || bottom != background) {
                tc_pixel(a.x + x, a.y + y, top == bottom ? 0x2588 : 0x2580, top, bottom);
            }
        }
    }
    if (a.w >= 28) {
        static const int stars[][2] = { {12,19}, {85,9}, {4,49}, {94,64}, {78,3} };
        for (i = 0; i < 5; ++i) {
            int lit = !reduced && ((now / 270 + i * 3) % 9 < 2);
            x = a.w * stars[i][0] / 100;
            y = a.h * stars[i][1] / 100;
            if (x >= x0 && x < x0 + p->w && y >= y0 && y < y0 + p->h/2 &&
                (p->rows[(y-y0)*2][x-x0] != '.' || p->rows[(y-y0)*2+1][x-x0] != '.')) { continue; }
            tc_pixel(a.x+x, a.y+y, lit || i < 2 ? 0x2726 : 0x00b7,
                     lit || mood == HEROINE_SCAN ? TC_WHITE : i % 2 ? TC_LILAC : TC_CYAN, background);
        }
    }
}

void art_lock(TcRect a, int open, int color, int background)
{
    static const char *const locked[] = { "   ╭────╮", "   │    │", "╭──┴────┴──╮", "│    ◉     │", "╰──────────╯" };
    static const char *const unlocked[] = { "      ╭────╮", "           │", "╭──────────╯", "│    ◇     │", "╰──────────╯" };
    int x = a.x + (a.w - 12) / 2;
    int y = a.y + (a.h - 5) / 2;
    int i;
    if (a.w < 12 || a.h < 5) {
        tc_center(a, color, background, open ? "◇  OPEN" : "◆  LOCK");
        return;
    }
    for (i = 0; i < 5; i++) { tc_text(x, y + i, 12, color, background, open ? unlocked[i] : locked[i]); }
}

void art_trace(TcRect a, uint64_t now, int reduced)
{
    int x, y, wave, start;
    if (a.w < 4 || a.h < 2) { return; }
    start = reduced ? 27 : (int)((now / 105) % 720);
    for (x = 0; x < a.w; x++) {
        double t = (x + start) * 0.20;
        double sample = sin(t) + sin(t * 1.9) * 0.38 + sin(t * 0.267) * 0.27;
        wave = a.h / 2 - (int)(sample * (a.h - 1) / 3.8);
        wave = min_int(a.h - 1, max_int(0, wave));
        for (y = wave + 1; y < a.h; y++) {
            if (!((x + y) % 3)) { tc_pixel(a.x + x, a.y + y, 0x00b7, TC_GLOW1, TC_PANEL); }
        }
        tc_pixel(a.x + x, a.y + wave, x % 8 == 0 ? 0x25c6 : 0x2022,
                 (x + start) % 17 < 5 ? TC_FLARE : TC_GLOW3, TC_PANEL);
    }
}

void art_digit(TcRect a, char digit, int foreground, int background)
{
    static const unsigned char map[16][5] = {
        {7,5,5,5,7}, {2,6,2,2,7}, {7,1,7,4,7}, {7,1,7,1,7},
        {5,5,7,1,1}, {7,4,7,1,7}, {7,4,7,5,7}, {7,1,2,2,2},
        {7,5,7,5,7}, {7,5,7,1,7}, {2,5,7,5,5}, {6,5,6,5,6},
        {7,4,4,4,7}, {6,5,5,5,6}, {7,4,6,4,7}, {7,4,6,4,4}
    };
    int value = digit >= 'A' && digit <= 'F' ? digit - 'A' + 10 : digit >= '0' && digit <= '9' ? digit - '0' : -1;
    int scale = a.w >= 9 ? 2 : 1, x, y, i;
    if (value < 0 || a.w < 3 || a.h < 3) {
        char text[2] = { digit, '\0' };
        tc_center(a, foreground, background, digit == ' ' ? "·" : text);
        return;
    }
    a.x += (a.w - scale * 3) / 2;
    a.y += (a.h - 3) / 2;
    for (y = 0; y < 3; y++) {
        for (x = 0; x < 3; x++) {
            int top = map[value][y * 2] & (4 >> x);
            int bottom = y < 2 && map[value][y * 2 + 1] & (4 >> x);
            for (i = 0; i < scale; i++) {
                if (top || bottom) {
                    tc_pixel(a.x + x * scale + i, a.y + y, top && bottom ? 0x2588 : top ? 0x2580 : 0x2584,
                             foreground, background);
                }
            }
        }
    }
}
