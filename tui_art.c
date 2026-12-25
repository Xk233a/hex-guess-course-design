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
        {27,27,27,31,27,27,27}, {31,24,24,30,24,24,31}, {27,27,14,4,14,27,27},
        {15,24,24,27,25,25,15}, {27,27,27,27,27,27,14}, {31,24,24,30,24,24,31},
        {15,24,24,14,3,3,30}, {15,24,24,14,3,3,30}
    };
    static const unsigned char small[8][5] = {
        {5,5,7,5,5}, {7,4,6,4,7}, {5,5,2,5,5}, {7,4,5,5,7},
        {5,5,5,5,7}, {7,4,6,4,7}, {7,4,7,1,7}, {7,4,7,1,7}
    };
    int narrow = a.w < 50 || a.h < 4;
    int cols = narrow ? 3 : 5, rows = narrow ? 5 : 7;
    int letter, y, x, logical = narrow ? 33 : 50;
    int sweep = reduced ? -99 : (int)((now / 65) % 156) - 16;
    if (a.w < logical || a.h < (rows+1)/2) {
        tc_center(a, TC_BRIGHT, TC_KEEP_BG, "H E X   G U E S S");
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
                int start = narrow ? 14 : 21;
                int color = letter < 3 || abs(sweep - origin - x + y) < 2 ? TC_WHITE :
                            tc_gradient(origin + x + y - start, logical - start + 3);
                if (top || bottom) {
                    tc_pixel(a.x + origin + x, a.y + y,
                             top && bottom ? 0x2588 : top ? 0x2580 : 0x2584, color, TC_KEEP_BG);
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

/* Draw two square pixels per cell. Buildings stay fixed as the sky moves. */
typedef struct { int w, h, orb_x, day, drift; } Sky;

static int skyline(int x, int y, int h, int near, int day)
{
    int width = near ? 6 : 4;
    uint32_t seed = scatter((uint32_t)(x / width + (near ? 139 : 311)));
    int roof = h - h * (int)((near ? 10 : 21) + seed % 19) / 100;
    int col = x % width, row = y - roof;
    if (row < 0) {
        if (col == 1 && (seed & 4) && row >= -3) {
            return row == -3 && !day ? TC_LILAC : TC_CITY + (near ? 1 : 5);
        }
        return -1;
    }
    if (col % 2 && col < width - 1 && row % 3 == 1 &&
        (scatter(seed + (uint32_t)(row * 7 + col)) & 3) == 1) {
        if (day) { return near ? TC_CITY + 5 : TC_SKY + 15; }
        return near ? TC_GLOW4 : TC_SKY + 19;
    }
    return TC_CITY + (near ? 0 : 4) + (int)(seed % 3);
}

/* Two staggered cloud banks, sampled identically through portrait cutouts. */
static int cloud_pixel(int x, int y, int h, int drift)
{
    static const char *const cloud[] = {
        "      ###       ", "     #####  ##  ", "  ############# ", "#########....###", "   .........    "
    };
    int scale = h >= 72 ? 2 : 1;
    int low = y >= h / 3;
    int row = y - h * (low ? 42 : 8) / 100;
    int col;
    if (row < 0 || row >= 5 * scale) { return -1; }
    col = (x / scale + 36 - drift + (low ? 4 : 14)) % 36;
    if (col >= 16 || cloud[row / scale][col] == ' ') { return -1; }
    return cloud[row / scale][col] == '#' ? TC_BLACK : TC_SKY + 17;
}

static int sky_pixel(const Sky *s, int x, int y)
{
    int w = s->w, h = s->h;
    int size = min_int(w, h);
    int dx = x - s->orb_x, dy = y - h * (s->day ? 27 : 31) / 100;
    int d2 = dx * dx + dy * dy;
    int radius = max_int(3, size * (s->day ? 15 : 19) / 100);
    int sky = min_int(23, (y * 29 + x * 2 * h / w) / h);
    int color;
    if (y >= h / 2) {
        color = skyline(x, y, h, 1, s->day);
        if (color >= 0) { return color; }
        color = skyline(x + 7, y, h, 0, s->day);
        if (color >= 0) { return color; }
    }
    if (s->day) {
        color = cloud_pixel(x, y, h, s->drift);
        if (color >= 0) { return color; }
    }
    if (d2 < radius * (radius + 1)) {
        return TC_MOON + (dy + radius) * 7 / (2 * radius);
    }
    if (d2 < 4 * radius * radius) { sky += 4 - d2 / (radius * radius); }
    /* Thin illuminated clouds flank the horizon. */
    if (y > h / 3 && y < h * 3 / 4) {
        uint32_t cloud = scatter((uint32_t)(y + 431));
        if (cloud % 4 == 0 && abs(x - (int)((cloud >> 8) % w)) < w / 5) { sky += 2; }
    }
    return TC_SKY + min_int(23, sky);
}

static void stars(TcRect a, const Sky *sky, uint64_t now, int reduced)
{
    int count = min_int(46, a.w * a.h / 38);
    int i;
    for (i = 0; i < count; i++) {
        uint32_t seed = scatter((uint32_t)(6841 + 97 * i));
        int x = (int)(seed % a.w), y = (int)((seed >> 10) % max_int(1, a.h * 3 / 5));
        int lit = !reduced && (now / 225 + i * 7) % 23 < 2;
        int color = lit ? TC_WHITE : i % 3 ? TC_GLOW5 : TC_LILAC;
        if (sky_pixel(sky, x, y * 2) >= TC_MOON || sky_pixel(sky, x, y * 2 + 1) >= TC_MOON) { continue; }
        tc_pixel(a.x + x, a.y + y, i % 11 == 0 ? 0x2726 : 0x00b7, color, TC_KEEP_BG);
    }
    if (!reduced && a.w >= 20 && a.h >= 8) {
        int head = (int)((now / 56) % 116);
        for (i = 0; i < 6 && i <= head; i++) {
            int x = a.w - 2 - head + i, y = head - i;
            if (x < 0 || y >= a.h * 2 / 3) { continue; }
            tc_pixel(a.x + x, a.y + y, i ? 0x2571 : 0x2726, TC_GLOW6 - i, TC_KEEP_BG);
        }
    }
}

void art_scene(TcRect a, int left, int reveal, enum CharacterMood mood, uint64_t now, int reduced)
{
    const Portrait *p;
    int x, y, x0, y0, blink;
    Sky sky = { a.w, a.h * 2, left + (a.w - left) * 29 / 100, tc_is_light(),
                reduced ? 0 : (int)((now / 640) % 36) };
    int limit = (int)(sizeof(portraits) / sizeof(portraits[0]));
    int i = 0;
    if (a.w < 1 || a.h < 1) { return; }
    for (y = 0; y < a.h; ++y) {
        for (x = 0; x < a.w; ++x) {
            int top = sky_pixel(&sky, x, 2 * y);
            int bottom = sky_pixel(&sky, x, 2 * y + 1);
            tc_pixel(a.x + x, a.y + y, top == bottom ? ' ' : 0x2580, top, bottom);
        }
    }
    if (!sky.day) { stars(a, &sky, now, reduced); }
    if (!reveal) { return; }
    while (i < limit && (portraits[i].w > a.w - left || portraits[i].h > a.h * 2)) { ++i; }
    if (i == limit) { return; }
    p = &portraits[i];
    x0 = left + (a.w - left - p->w) * 2 / 3;
    y0 = a.h - p->h * reveal / 200;
    blink = !reduced && now % 4600 >= 4460 ? 3 : 0;
    for (y = y0; y < a.h; ++y) {
        for (x = x0; x < x0 + p->w; ++x) {
            int row = (y - y0) * 2;
            int top = portrait_pixel(p, x - x0, row, blink, -1);
            int bottom = portrait_pixel(p, x - x0, row + 1, blink, -1);
            if (top < 0 && bottom < 0) { continue; }
            if (top < 0) { top = sky_pixel(&sky, x, 2 * y); }
            if (bottom < 0) { bottom = sky_pixel(&sky, x, 2 * y + 1); }
            tc_pixel(a.x + x, a.y + y, top == bottom ? 0x2588 : 0x2580, top, bottom);
        }
    }
    if (mood == HEROINE_GREET) {
        tc_pixel(a.x + a.w - 3, a.y + 1, 0x2665, TC_DANGER, TC_KEEP_BG);
    } else if (mood == HEROINE_SCAN) {
        tc_pixel(a.x + a.w - 3, a.y + 1, 0x2726, TC_WHITE, TC_KEEP_BG);
    }
}

/* A calm ridge and a steep summit identify the two difficulty choices. */
void art_peaks(TcRect a, int hard, int active)
{
    int x, y, h = 2 * a.h;
    int day = tc_is_light();
    int radius = max_int(2, h / 5);
    for (x = 0; x < a.w; x++) {
        int dx = x - a.w * (hard ? 2 : 3) / 5;
        int distance = abs(x - a.w * (hard ? 3 : 2) / 5);
        int peak = hard ? h / 7 + distance : h * 2 / 5 + distance / 2;
        int back = h * 2 / 3 - abs(x - a.w / 2) / 4;
        int foot = h - 1 - abs(x - a.w * 3 / 5) / 4;
        int top = 0;
        for (y = 0; y < h; ++y) {
            int dy = y - h / 3;
            int color = TC_SKY + min_int(23, (hard ? 3 : 0) + y * 26 / h);
            if (dx * dx + dy * dy < radius * (radius + 1)) { color = TC_MOON + 2; }
            else if (!day && scatter((uint32_t)(y * 71 + x)) % 39 == 7) { color = TC_GLOW5; }
            if (y >= back) { color = TC_CITY + 6; }
            if (y >= peak) {
                int snow = hard && y < h / 3 + (x * 11 % 3);
                color = snow ? (day ? TC_BLACK : TC_MOON + 5) :
                        x < a.w * (hard ? 3 : 2) / 5 ? TC_CITY + 4 : TC_CITY + 2;
            }
            if (y >= foot) { color = TC_CITY; }
            if (!active && color >= TC_SKY && color < TC_FOCUS) { color = TC_SKY + (color - TC_SKY) * 3 / 4; }
            if (!(y % 2)) { top = color; }
            else { tc_pixel(a.x + x, a.y + y / 2, top == color ? ' ' : 0x2580, top, color); }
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
