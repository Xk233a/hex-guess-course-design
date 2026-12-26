#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "tui_art.h"
#include "assets/landscapes.h"

/* The sky, clouds and shoreline share a two-pixels-per-cell grid. Only the
   resolution and time of day affect their geometry. Color comes from the theme. */
static int noise(unsigned x, unsigned y)
{
    uint32_t n = x * 3023u + y * 6907u + 865u;
    n ^= n >> 7;
    n *= 2654435761u;
    return (int)(n >> 16);
}

static int ridge(int x, int w, int offset)
{
    static const int heights[] = {
        6, 9, 7, 5, 8, 6, 4, 5, 4, 3, 4, 2, 1, 2, 3, 1,
        2, 1, 2, 4, 3, 4, 6, 5, 4, 5, 8, 7, 6, 8, 10, 7
    };
    int i = x * 32 / w + offset, k = x * 32 % w;
    return (heights[i % 32] * (w - k) + heights[(i + 1) % 32] * k) / w;
}

/* A single tilted planet provides the focal point in the lobby and banners. */
static int planet(int dx, int dy, int radius)
{
    int r2 = radius * radius, d = dx * dx + dy * dy;
    int ring_y = dy * 5 + dx * 2;
    int ring = dx * dx * 2 + ring_y * ring_y;
    int near = ring_y > 0;
    int band = ring >= 6 * r2 && ring <= 10 * r2;
    if (band && near) { return TC_ORBIT + 24 + (dx < 0) + (ring > 9 * r2); }
    if (d <= r2 + radius / 2) {
        int shade = (dy + radius) * 5 / (2 * radius) + (dx > 0);
        if (dy * 3 + dx / 2 >= -radius && dy * 3 + dx / 2 < -radius / 3) { shade--; }
        if (dx > 0 && d * 3 > r2 * 2) { shade++; }
        if (dx < 0 && dy < 0 && 3 * d > r2 * 2) { shade = 0; }
        return TC_ORBIT + 16 + (shade < 0 ? 0 : shade);
    }
    if (band || (radius < 4 && ring >= 5 * r2 && ring <= 13 * r2)) { return TC_ORBIT + 27; }
    return -1;
}

static int backdrop(int x, int y, int w, int h, int day)
{
    int horizon = h * 84 / 100;
    int grade = x * 27 / w + (y / 2) * 36 / (h / 2);
    int sky = TC_CANVAS + grade;
    if (y >= horizon) {
        int d = y - horizon;
        int ripple = noise((x + y % 5) / 5, y);
        int reflection = abs(x - w * 4 / 5) < (h / 11 + ripple % 6);
        if (d == 0) { return TC_HILLS + 3; }
        if (ripple % 11 < (reflection ? 5 : 1)) { return reflection ? TC_CANVAS + 62 : TC_HILLS + 10; }
        return TC_HILLS + 3 + (h - y) * 5 / (h - horizon) + x * 2 / w;
    }
    if (y > h / 2) {
        int top = horizon - (ridge(x, w, 2) * h / 53) - noise(x / 2, 0) % 2;
        int far = horizon - (ridge(x, w, 0) * h / 35) - noise(x / 3, 1) % 2;
        if (y >= top) { return TC_HILLS + (x * 4 / w); }
        if (y >= far) { return TC_HILLS + 6 + x * 5 / w; }
    }
    if (day) {
        /* Rounded cumulus banks with a warm highlight along their tops. */
        static const int banks[][3] = { { 7, 31, 9 }, { 92, 21, 7 }, { 61, 48, 5 }, { 18, 59, 7 }, { 97, 58, 11 } };
        int i;
        for (i = 0; i < 5; i++) {
            int base = h * banks[i][1] / 100;
            int radius = h * banks[i][2] / 100;
            int dx = x - w * banks[i][0] / 100, dy = base - y;
            if (dy < 0 || dy > radius || abs(dx) > 3 * radius) { continue; }
            if (!dy || dx * dx + dy * dy < radius * radius ||
                (abs(dx) - radius) * (abs(dx) - radius) + dy * dy < radius * radius / 2) {
                return TC_CLOUD + 3 + dy * 4 / radius;
            }
        }
    }
    return sky;
}

void art_backdrop(int lobby, uint64_t now, int reduced)
{
    static unsigned short sky[TC_MAX_H * 2][TC_MAX_W];
    static int width, height, day;
    int x, y;
    if (width != tc_width() || height != tc_height() || day != tc_is_light()) {
        width = tc_width();
        height = tc_height();
        day = tc_is_light();
        for (y = 0; y < height * 2; ++y) {
            for (x = 0; x < width; ++x) {
                sky[y][x] = (unsigned short)backdrop(x, y, width, height * 2, day);
            }
        }
    }
    for (y = 0; y < height; ++y) {
        for (x = 0; x < width; ++x) {
            int upper = sky[2 * y][x], lower = sky[2 * y + 1][x];
            int star = 0, ink = TC_CLOUD;
            if (!day && y > 2 && lower < TC_CLOUD && lower >= TC_CANVAS) {
                int seed = noise(x, y);
                if (seed % 63 == 0) {
                    int lit = lobby && !reduced && (now / 270 + seed) % 17 < 2;
                    star = seed % 4 ? 0x00b7 : 0x2726;
                    ink = lit ? TC_GLOW5 : TC_CLOUD + 2 + seed % 5;
                }
            }
            tc_backdrop_pixel(x, y, upper, lower, star, ink);
        }
    }
}

/* Bound the entire orbit to the unoccupied part of the lobby. The largest
   horizontal reach of the tilted ring is about 2.24 times its radius. */
void art_planet(TcRect a)
{
    int x, y, radius = (a.w - 1) / 5;
    int center;
    if (radius > a.h - 1) { radius = a.h - 1; }
    if (radius < 2) { return; }
    center = (a.w - 1) / 2 - (a.w - 5 * radius) / 6;
    a.y += (a.h - radius - 1) / 3;
    for (y = 0; y < a.h; ++y) {
        int dy = 2 * y - radius - 1;
        if (dy > radius + 1) { break; }
        for (x = 0; x < a.w; ++x) {
            int top = planet(x - center, dy, radius);
            int bottom = planet(x - center, dy + 1, radius);
            if (top >= 0 && bottom >= 0) {
                tc_pixel(a.x + x, a.y + y, 0x2580, top, bottom);
            } else if (top >= 0 || bottom >= 0) {
                tc_pixel(a.x + x, a.y + y, top < 0 ? 0x2584 : 0x2580, top < 0 ? bottom : top, TC_KEEP_BG);
            }
        }
    }
}

static void paint(TcRect a, int x, int y, int upper, int lower)
{
    tc_pixel(a.x + x, a.y + y, upper == lower ? ' ' : 0x2580, upper, lower);
}

/* The two pilots stay recognizable by silhouette in monochrome, too. */
static void sprite(TcRect a, const char *const *rows, int w, int h, int player)
{
    static const char symbols[] = "#o*s=+!~";
    const int colors[] = { TC_SPRITE, TC_SPRITE + 1, TC_SPRITE + 2 + 2 * player,
                           TC_SPRITE + 3 + 2 * player, TC_SPRITE + 6, TC_SPRITE + 7,
                           TC_SPRITE + 8 + player, TC_SPRITE + 4 };
    int x, y;
    if (a.w < w || a.h * 2 < h) { return; }
    a.x += (a.w - w) / 2;
    a.y += (a.h - h / 2) / 2;
    for (y = 0; y < h / 2; ++y) {
        for (x = 0; x < w; ++x) {
            const char *u = strchr(symbols, rows[y * 2][x]);
            const char *v = strchr(symbols, rows[y * 2 + 1][x]);
            if (u && v) { paint(a, x, y, colors[u - symbols], colors[v - symbols]); }
            else if (u || v) {
                tc_pixel(a.x + x, a.y + y, u ? 0x2580 : 0x2584, colors[(u ? u : v) - symbols], TC_KEEP_BG);
            }
        }
    }
}

void art_mascot(TcRect a, int player)
{
    static const char *const cat[] = {
        "..##........##..", "..#*##....##*#..", "..#*!######!*#..", "..#!********!#..",
        ".#****s**s****#.", ".#**!!!!!!!!**#.", "##*!oooooooo!*##", "#**oo##oo##oo**#",
        "#s*oo##oo##oo*s#", "#s*o~~oooo~~o*s#", ".##*ooo##ooo*##.", "..#ss**++**ss#..",
        "...#oo####oo#...", "....##....##...."
    };
    static const char *const bunny[] = {
        "...###....###...", "..#*o#....#o*#..", "..#*!#....#!*#..", "..#*!#....#!*#..",
        "...#**####**#...", "..#**********#..", ".#**!oooooo!**#.", ".#*!oooooooo!*#.",
        ".#*oo#oooo#oo*#.", ".#soo#oooo#oos#.", "..#*!=o##o=!*#..", "..#s***++***s#..",
        "...#oo####oo#...", "....##....##...."
    };
    static const char *const medium_cat[] = {
        ".##......##.", ".#*##..##*#.", ".#!**##**!#.", "#***!!!!***#",
        "#**oooooo**#", "#*o#oooo#o*#", "#so#oooo#os#", ".#o~o##o~o#.",
        "..#ss++ss#..", "...##..##..."
    };
    static const char *const medium_bunny[] = {
        "..##....##..", ".#*!#..#!*#.", ".#*!#..#!*#.", "..#**##**#..",
        ".#**!oo!**#.", ".#*oooooo*#.", ".#o#oooo#o#.", ".#o=o##o=o#.",
        "..#ss++ss#..", "...##..##..."
    };
    static const char *const mini_cat[] = {
        ".##....##.", ".#*####*#.", "#**oooo**#", "#*o#oo#o*#", ".#o~oo~o#.", "..######.."
    };
    static const char *const mini_bunny[] = {
        "..##..##..", "..#*##*#..", ".#******#.", ".#o#oo#o#.", ".#o~oo~o#.", "..######.."
    };
    if (a.w >= 16 && a.h >= 7) { sprite(a, player ? bunny : cat, 16, 14, player); }
    else if (a.w >= 12 && a.h >= 5) { sprite(a, player ? medium_bunny : medium_cat, 12, 10, player); }
    else { sprite(a, player ? mini_bunny : mini_cat, 10, 6, player); }
}

/* A tilted ring passes behind the north pole and in front of the southern
   hemisphere. The left half is kept dark enough for the title in every theme. */
static int orbit_pixel(int x, int y, int w, int h)
{
    int dx = x - w * 76 / 100, dy = y - (h - 1) / 2;
    int radius = (h * 2 + 1) / 5;
    int star = noise(x, y), color;
    if (radius < 1) { radius = 1; }
    if (x < w / 2) { return TC_ORBIT + 12 * x / w; }
    color = planet(dx, dy, radius);
    if (color >= 0) { return color; }
    if (h >= 6) {
        int tail = x - (x > w * 9 / 10 ? w * 92 / 100 : w * 56 / 100);
        if (tail >= 0 && tail <= 7 && y == h * 2 / 3 - tail / 2) { return TC_ORBIT + 15 - tail; }
        if (x == w * 63 / 100 && y == h / 5) { return TC_ORBIT + 24; }
    }
    if (star % 27 == 0) { return TC_ORBIT + 28 + star % 4; }
    if (star % 15 == 0) { return TC_ORBIT + 9; }
    return TC_ORBIT + 7 - abs(dx) * 15 / w;
}

void art_banner(TcRect a, int gamepad)
{
    static const char *const pad[] = {
        "..!!!!!!!!!!..", ".!oooooooooo!.", ".oo#oooooo~oo.", "!o###ooo*oooo!",
        "!oo#ooooooooo!", "!ooo!!!!!!ooo!", "!oos......soo!", ".ss........ss."
    };
    int x, y;
    for (y = 0; y < a.h; ++y) {
        for (x = 0; x < a.w; ++x) {
            paint(a, x, y, orbit_pixel(x, y * 2, a.w, a.h * 2), orbit_pixel(x, y * 2 + 1, a.w, a.h * 2));
        }
    }
    if (gamepad) { sprite((TcRect){ a.x + 2, a.y, 14, a.h }, pad, 14, 8, 0); }
}

static int shade(char code)
{
    return code >= 'a' ? code - 'a' + 26 : code - 'A';
}

void art_landscape(TcRect a, int hard)
{
    const Landscape *p = &scenes[hard][a.h <= 5 ? 2 : a.h <= 11 ? 1 : 0];
    int base = hard ? TC_LAVA : TC_LAKE;
    int x, y;
    for (y = 0; y < a.h; ++y) {
        int top = (4 * y + 1) * p->h / (4 * a.h);
        int bottom = (4 * y + 3) * p->h / (4 * a.h);
        for (x = 0; x < a.w; ++x) {
            int col = (2 * x + 1) * p->w / (2 * a.w);
            paint(a, x, y, base + shade(p->rows[top][col]), base + shade(p->rows[bottom][col]));
        }
    }
}
