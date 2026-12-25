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

static void spark(TcRect a, double x, double y, unsigned glyph, int color)
{
    if (x >= 0 && x < a.w && y >= 0 && y < a.h) {
        tc_pixel(a.x + (int)x, a.y + (int)y, glyph, color, TC_KEEP_BG);
    }
}

void art_impact(TcRect a, uint64_t age, int clue, int loss)
{
    unsigned duration = loss ? 1460 : clue ? 680 : 940;
    int colors = clue ? TC_CLUE : TC_IMPACT;
    double t, fade, front;
    int x, y;
    if (age >= duration || a.w < 2 || a.h < 2) { return; }
    t = (double)age / duration;
    fade = t < 0.32 ? 1 : (1 - t) / 0.68;
    front = 0.08 + 2.05 * t * (1.6 - t);
    for (y = 0; y < a.h; ++y) {
        int ey = min_int(y, a.h - 1 - y);
        double dy = 1 - 2.0 * ey / (a.h - 1);
        for (x = 0; x < a.w; ++x) {
            int ex = min_int(x, a.w - 1 - x);
            double dx = 1 - 2.0 * ex / (a.w - 1);
            double edge = dx > dy ? dx : dy;
            double distance = fabs(sqrt(dx * dx + dy * dy) - front);
            double ring = distance >= 0.22 ? 0 : 1 - distance / 0.22;
            double glow = edge * edge * edge;
            int light = (int)(fade * (0.75 + 4 * glow + 5 * ring));
            int bright = (int)(fade * (13 + 2 * ring));
            unsigned accent = 0;
            /* Only the margins carry streaks. Text, controls and hit areas stay put. */
            if (!ex) {
                accent = x == 0 ? 0x258c : 0x2590;
            } else if (!ey && a.h >= 22 && (dx > 0.56 || ring > 0)) {
                accent = y == 0 ? 0x2580 : 0x2584;
            } else if (a.w >= 78 && ex < 3 && (ey <= 1 || (ey + ex + (int)(t * 10)) % 6 == 0)) {
                accent = (x < a.w / 2) == (y < a.h / 2) ? 0x2572 : 0x2571;
            }
            if (light || (accent && bright > 2)) {
                tc_light(a.x + x, a.y + y, bright > 2 ? accent : 0,
                         colors + bright, colors + min_int(6, light));
            }
        }
    }
}

void art_fireworks(TcRect a, uint64_t age)
{
    /* Launch time, origin, burst position, ascent duration and palette. */
    static const struct { unsigned start; int origin, x, y, ascent, color; } shells[] = {
        { 0,    27, 19, 28, 380, 0 }, { 105,  67, 77, 35, 430, 2 },
        { 340,  48, 47, 19, 380, 1 }, { 620,  87, 88, 56, 330, 4 },
        { 735,  16, 10, 66, 370, 3 }, { 1000, 60, 63, 25, 430, 0 },
        { 1190, 37, 34, 57, 380, 2 },
    };
    double scale = min_int(a.w, a.h * 2);
    int i;
    if (age >= 3350) { return; }
    for (i = 0; i < (int)(sizeof(shells) / sizeof(shells[0])); ++i) {
        double x, y, t;
        int j, color;
        if (age < shells[i].start) { continue; }
        x = a.w * shells[i].x / 100.0;
        y = a.h * shells[i].y / 100.0;
        t = ((double)(age - shells[i].start) - shells[i].ascent) / 1000.0;
        color = TC_FIREWORK + shells[i].color * 4;
        if (t < 0) {
            for (j = 3; j >= 0; --j) {
                double p = 1 + (t * 1000 - j * 32) / shells[i].ascent;
                double from = a.w * shells[i].origin / 100.0;
                if (p < 0) { continue; }
                spark(a, from + (x - from) * p, y + (a.h - 1 - y) * (1 - p) * (1 - p),
                      j == 0 ? 0x2736 : j == 1 ? 0x2022 : 0x00b7, color + 3 - j);
            }
            continue;
        }
        if (t >= 1.75) { continue; }
        if (t < 0.12) { spark(a, x, y, 0x2736, TC_WHITE); }
        for (j = 0; j < 42; ++j) {
            uint32_t h = scatter((uint32_t)(i * 311 + j * 89 + 7159));
            double angle = (j + (h & 15) / 32.0) * (6.28318530718 / 42);
            double speed = j % 5 == 0 ? 0.52 : 0.73 + ((h >> 9) & 31) / 95.0;
            double life = 0.90 + ((h >> 16) & 63) / 77.0;
            int tail;
            if (t > life) { continue; }
            for (tail = 2; tail >= 0; --tail) {
                double p = t - tail * 0.066;
                double distance;
                int shade = min_int(3, max_int(0, (int)(5 * (1 - t / life)) - tail));
                if (p <= 0 || (tail && (shade == 0 || j % 3 == 0))) { continue; }
                distance = scale * 0.38 * speed * p / (1 + 1.25 * p);
                spark(a, x + cos(angle) * distance, y + sin(angle) * distance * 0.51 + scale * 0.036 * p * p,
                      tail || shade < 2 ? 0x00b7 : (h & 32) ? 0x2727 : 0x2022, color + shade);
            }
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
#include "assets/companion.h"

static int portrait_color(char index, int bg)
{
    return index == '.' ? bg : TC_PORTRAIT + (index >= 'a' ? index - 'a' + 26 : index - 'A');
}

void art_companion(TcRect a, int background, enum CharacterMood mood)
{
    int i, x, y, n;
    int frame = mood == HEROINE_WIN ? 3 : mood == HEROINE_GREET ? 1 :
                mood == HEROINE_MISS ? 2 : mood == HEROINE_WORRY ? 4 : 0;
    const char *const *rows;
    for (i = (int)(sizeof(companion_frames) / sizeof(companion_frames[0])) - 1; i >= 0; --i) {
        n = companion_frames[i].size;
        if (n <= a.w && n / 2 <= a.h) { break; }
    }
    if (i < 0) { return; }
    rows = companion_frames[i].frames[frame];
    a.x += (a.w - n) / 2;
    a.y += (a.h - n / 2) / 2;
    for (y = 0; y < n; y += 2) {
        for (x = 0; x < n; ++x) {
            int top = portrait_color(rows[y][x], background);
            int bottom = portrait_color(rows[y + 1][x], background);
            if (top != background || bottom != background) {
                tc_pixel(a.x + x, a.y + y / 2, top == bottom ? 0x2588 : 0x2580, top, bottom);
            }
        }
    }
}

static int portrait_pixel(const Portrait *p, int x, int y, int blink, int bg)
{
    int eye, radius = p->radius;
    char index;
    if (x < 0 || x >= p->w || y < 0 || y >= p->h) { return bg; }
    for (eye = 0; eye < 2; ++eye) {
        int dx = abs(x - p->eyes[eye * 2]);
        int dy = y - p->eyes[eye * 2 + 1];
        if (!(blink & (1 << eye)) || dx > radius ||
            dy < -radius - 1 || dy > radius) { continue; }
        if (dy == (dx == radius ? 1 : 0)) { return TC_PORTRAIT + 23; }
        return TC_PORTRAIT + (dy > 0 ? 19 : 20);
    }
    index = p->rows[y][x];
    return portrait_color(index, bg);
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
    for (y = 0; y < a.h; ++y) {
        for (x = 0; x < a.w; ++x) {
            int row = (y - y0) * 2;
            int top = portrait_pixel(p, x - x0, row, blink,
                       moon(x - a.w / 2, row, diameter, background));
            int bottom = portrait_pixel(p, x - x0, row + 1, blink,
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
