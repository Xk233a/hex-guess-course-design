#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <windows.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "tui_terminal.h"

#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#ifndef DISABLE_NEWLINE_AUTO_RETURN
#define DISABLE_NEWLINE_AUTO_RETURN 0x0008
#endif
#ifndef COMMON_LVB_LEADING_BYTE
#define COMMON_LVB_LEADING_BYTE 0x0100
#define COMMON_LVB_TRAILING_BYTE 0x0200
#endif

#define MAX_W TC_MAX_W
#define MAX_H TC_MAX_H
#define MAX_TARGETS 96
#define VT_SIZE (MAX_W * MAX_H * 47 + 4096)
typedef struct { unsigned char r, g, b; WORD native; } Color;
static Color palette[TC_COLORS];
static int current_theme, current_light;
static const Color original[TC_COLORS] = {
    {  10,  13,  24,  0 },
    {  17,  22,  38,  0 },
    {  25,  32,  53,  0 },
    {  46,  54,  94,  1 },
    {  59,  71, 101,  8 },
    { 148, 163, 193,  7 },
    { 186, 198, 224,  7 },
    { 225, 233, 251, 15 },
    { 250, 252, 255, 15 },
    { 131, 218, 255, 11 },
    { 187, 241, 255, 15 },
    { 192, 181, 255, 13 },
    { 154, 143, 255, 13 },
    { 255, 145, 172, 12 },
    {  66,  29,  52,  4 },
    { 104, 235, 195, 10 },
    {  18,  64,  64,  2 },
    { 117, 145, 198,  3 },
    {  30,  38,  61,  0 },
    {  43,  55,  83,  1 },
    {  62,  83, 128,  1 },
    {  98, 123, 199,  9 },
    { 139, 166, 255,  9 },
    { 157, 199, 255, 11 },
    { 204, 238, 255, 15 },

    /* Portrait colors A-Z, a-c. */
    {  19,  22,  53,  0 },
    {  26,  34,  71,  1 },
    {  32,  45,  89,  1 },
    {  41,  56, 107,  1 },
    {  50,  71, 128,  1 },
    {  67,  97, 160,  9 },
    {  91, 132, 194,  9 },
    { 128, 173, 241, 11 },
    { 170, 205, 251, 11 },
    { 216, 233, 255, 15 },
    { 255, 250, 255, 15 },
    { 180, 188, 214,  7 },
    { 125, 135, 174,  7 },
    {  80,  45,  66,  4 },
    { 147,  71,  76,  4 },
    { 186,  95, 100, 12 },
    { 215, 130, 121, 12 },
    { 238, 162, 144, 12 },
    { 247, 184, 158,  7 },
    { 255, 206, 180,  7 },
    { 255, 219, 196, 15 },
    { 255, 229, 210, 15 },
    { 255, 241, 226, 15 },
    {  18,  19,  41,  0 },
    { 239, 113, 117, 12 },
    {  75,  97, 218,  9 },
    { 124, 234, 255, 11 },
    { 132, 151, 255,  9 },
    { 164, 154, 255, 13 },
};

static void ramp(int first, int last, unsigned from, unsigned to, WORD native)
{
    int i, size = last - first;
    for (i = 0; i <= size; ++i) {
        palette[first+i].r = ((from >> 16) * (size-i) + (to >> 16) * i) / size;
        palette[first+i].g = (((from >> 8) & 255) * (size-i) + ((to >> 8) & 255) * i) / size;
        palette[first+i].b = ((from & 255) * (size-i) + (to & 255) * i) / size;
        palette[first+i].native = native;
    }
}

/* White paper, cool shadows and dark ink. Leave the portrait colors intact. */
static void daylight_palette(int mint)
{
    static const Color blue[] = {
        {255,255,255,15}, {245,248,255,15}, {235,240,252,7}, {222,216,255,7}, {140,158,194,8},
        {69,81,108,0}, {55,71,102,0}, {31,45,76,0}, {14,25,51,0},
        {0,81,157,1}, {28,53,148,1}, {82,46,171,5}, {103,74,204,5},
        {157,22,63,4}, {255,223,232,7}, {0,92,72,2}, {194,242,225,7}, {76,107,163,1}
    };
    static const Color teal[] = {
        {255,255,255,15}, {242,250,249,15}, {227,243,240,7}, {255,234,183,7}, {124,162,161,8},
        {56,85,88,0}, {39,74,76,0}, {20,55,60,0}, {7,39,43,0},
        {0,91,78,3}, {0,68,64,3}, {133,66,0,4}, {152,88,4,4},
        {155,27,49,4}, {255,222,219,7}, {0,78,123,1}, {197,234,254,7}, {58,111,110,3}
    };
    memcpy(palette, mint ? teal : blue, sizeof(blue));
    palette[TC_RAISED] = mint ? (Color){204,230,227,7} : (Color){218,227,246,7};
    if (mint) {
        ramp(TC_GLOW0, TC_GLOW6, 0xd5eae6, 0x006558, 3);
        ramp(TC_GRADIENT, TC_GRADIENT+15, 0x006181, 0x006b55, 3);
        ramp(TC_GRADIENT+16, TC_GRADIENT+31, 0x006b55, 0x895300, 2);
        ramp(TC_FOCUS, TC_FOCUS+15, 0x125677, 0x007564, 3);
        ramp(TC_SKY, TC_SKY+17, 0x55c8db, 0xc6f6e5, 11);
        ramp(TC_SKY+18, TC_SKY+23, 0xd1f7e3, 0xffefc5, 15);
        ramp(TC_CITY, TC_CITY+7, 0x287581, 0x98d8ce, 3);
    } else {
        ramp(TC_GLOW0, TC_GLOW6, 0xdfe7fa, 0x244ba9, 1);
        ramp(TC_GRADIENT, TC_GRADIENT+15, 0x7036c6, 0x344dc8, 5);
        ramp(TC_GRADIENT+16, TC_GRADIENT+31, 0x344dc8, 0x006198, 1);
        ramp(TC_FOCUS, TC_FOCUS+15, 0x6440cf, 0x0067ae, 1);
        ramp(TC_SKY, TC_SKY+17, 0x62b6fc, 0xc9ebff, 11);
        ramp(TC_SKY+18, TC_SKY+23, 0xd3edff, 0xffe3cd, 15);
        ramp(TC_CITY, TC_CITY+7, 0x4567ac, 0xabcdf2, 9);
    }
    ramp(TC_MOON, TC_MOON+7, 0xfff6bd, 0xffac35, 14);
    /* Daytime bursts fade toward paper. The first ten wave colors sit under text. */
    ramp(TC_FIREWORK,    TC_FIREWORK+3,  0xffe0a8, 0xd56500, 6);
    ramp(TC_FIREWORK+4,  TC_FIREWORK+7,  0xded3ff, 0x6436df, 5);
    ramp(TC_FIREWORK+8,  TC_FIREWORK+11, 0xbde4ff, 0x0068cd, 1);
    ramp(TC_FIREWORK+12, TC_FIREWORK+15, 0xb4efdf, 0x00856a, 2);
    ramp(TC_FIREWORK+16, TC_FIREWORK+19, 0xffcce3, 0xcf236a, 4);
    ramp(TC_IMPACT,    TC_IMPACT+3,  0xfff8fa, 0xffe4eb, 15);
    ramp(TC_IMPACT+4,  TC_IMPACT+9,  0xffdce6, 0xffbace, 7);
    ramp(TC_IMPACT+10, TC_IMPACT+15, 0xff779f, 0xc01046, 4);
    ramp(TC_CLUE,      TC_CLUE+3,    0xf9f8ff, 0xe9e6ff, 15);
    ramp(TC_CLUE+4,    TC_CLUE+9,    0xe3dfff, 0xc8c1ff, 7);
    ramp(TC_CLUE+10,   TC_CLUE+15,   0x8b7bf5, 0x2b4ccc, 1);
}

/* The landscape colors are independent of UI ink. Their low-resolution
   console equivalents use the same brightness and dominant RGB channels. */
static void art_colors(int first, const unsigned *rgb, int count)
{
    int i;
    for (i = 0; i < count; ++i) {
        unsigned r = rgb[i] >> 16, g = (rgb[i] >> 8) & 255, b = rgb[i] & 255;
        unsigned peak = r > g ? r : g;
        unsigned limit;
        if (b > peak) { peak = b; }
        limit = peak * 2 / 3;
        palette[first + i] = (Color){ r, g, b, peak < 80 ? 0 :
            (peak > 184 ? 8 : 0) | (r > limit ? 4 : 0) | (g > limit ? 2 : 0) | (b > limit ? 1 : 0) };
    }
}

static void scenery_palette(int day, int mint)
{
    static const unsigned sprite[] = {
        0x302956, 0xfffcf1, 0x64e2df, 0x3898b8, 0xff90b6, 0xc54f91, 0xff8951, 0xffdf88, 0xb7fff6, 0xffd4dc
    };
    static const unsigned lake[] = {
        0x479bee, 0x59b5f3, 0x77cff8, 0x97e3fa, 0xb9eff9, 0xe1f6ee, 0xfff1bd, 0xffda85,
        0xfffbdc, 0xffffff, 0xd6eaff, 0x93bddf, 0x729dd3, 0x6982ba, 0x54669e, 0x386786,
        0x5cbaad, 0x31939a, 0x216a81, 0x154765, 0x112f51, 0x8de4e4, 0x44cbd9, 0x27a0be,
        0x117ea2, 0x205d84, 0xc2f69e, 0x72ca70, 0x37966e, 0xfa745e, 0xb34153, 0x783d56
    };
    static const unsigned lava[] = {
        0x282353, 0x43296b, 0x67337c, 0x883c83, 0xb3457c, 0xda5072, 0xfd685e, 0xff9065,
        0xffb565, 0xffdc89, 0xfff5bf, 0xffded0, 0xf998ac, 0xda6081, 0x933c69, 0x5d2f5c,
        0x382349, 0x291e3f, 0x1e1734, 0x151328, 0x44203d, 0x84263c, 0xd0393e, 0xff5729,
        0xff8f3c, 0xffc25d, 0xfff3a0, 0xffdfeb, 0xdba3f5, 0xa25dd6, 0xef7292, 0xffbdb0
    };
    if (day) {
        ramp(TC_CANVAS, TC_CANVAS + 31, mint ? 0xbfe8eb : 0xc6d5fb, mint ? 0xeafff4 : 0xf3f0ff, 15);
        ramp(TC_CANVAS + 32, TC_CANVAS + 63, mint ? 0xeafff4 : 0xf3f0ff, mint ? 0xffebc6 : 0xffdecc, 15);
        ramp(TC_CLOUD, TC_CLOUD + 7, mint ? 0xdaffff : 0xe2ebff, 0xfffdf4, 15);
        ramp(TC_HILLS, TC_HILLS + 11, mint ? 0xb7dad7 : 0xc2cdf0, mint ? 0xeaf8dd : 0xffe3df, 7);
        ramp(TC_P1, TC_P1 + 7, 0xe9faf5, 0xd1ede7, 7);
        ramp(TC_P2, TC_P2 + 7, 0xfff0f6, 0xf6dbe7, 7);
        palette[TC_SHEET] = (Color){255, 254, 253, 15};
        palette[TC_SHADOW] = (Color){193, 190, 220, 7};
    } else {
        ramp(TC_CANVAS, TC_CANVAS + 31, mint ? 0x031925 : 0x0c112a, mint ? 0x0c343c : 0x232850, 0);
        ramp(TC_CANVAS + 32, TC_CANVAS + 63, mint ? 0x0c343c : 0x232850, mint ? 0x21433f : 0x492e56, 0);
        ramp(TC_CLOUD, TC_CLOUD + 7, mint ? 0x143a48 : 0x303567, mint ? 0x69a7a1 : 0x948bcb, 8);
        ramp(TC_HILLS, TC_HILLS + 11, mint ? 0x071a24 : 0x0d1229, mint ? 0x163e41 : 0x393464, 0);
        ramp(TC_P1, TC_P1 + 7, 0x133947, 0x132838, 3);
        ramp(TC_P2, TC_P2 + 7, 0x462640, 0x2e2038, 5);
        palette[TC_SHEET] = (Color){20, 24, 44, 0};
        palette[TC_SHADOW] = (Color){8, 10, 25, 0};
    }
    ramp(TC_ORBIT, TC_ORBIT + 7, mint ? 0x0a3044 : 0x232054, mint ? 0x165c69 : 0x494093, 1);
    ramp(TC_ORBIT + 8, TC_ORBIT + 15, 0x5345a8, 0x96f9ff, 9);
    ramp(TC_ORBIT + 16, TC_ORBIT + 23, day ? 0x67dcec : 0xb6fdf7, mint ? 0x175f94 : 0x4936a4, 11);
    ramp(TC_ORBIT + 24, TC_ORBIT + 27, day ? 0xffcb70 : 0xfff3c4, mint ? 0xfc9967 : 0xed71b1, 14);
    ramp(TC_ORBIT + 28, TC_ORBIT + 31, 0xffcde6, 0xbb91fb, 13);
    palette[TC_BANNER_INK] = (Color){255, 255, 255, 15};
    art_colors(TC_SPRITE, sprite, 10);
    art_colors(TC_LAKE, lake, 32);
    art_colors(TC_LAVA, lava, 32);
}

static void init_palette(void)
{
    memcpy(palette, original, sizeof(palette));
    scenery_palette(current_light, current_theme == 1);
    if (current_light) { daylight_palette(current_theme == 1); return; }
    palette[TC_RAISED] = (Color){ 37, 46, 73, 1 };
    ramp(TC_GRADIENT, TC_GRADIENT+15, 0xb99bff, 0x859fff, 13);
    ramp(TC_GRADIENT+16, TC_GRADIENT+31, 0x85a4ff, 0x71ecf2, 11);
    ramp(TC_SKY, TC_SKY+7, 0x161b3e, 0x303779, 1);
    ramp(TC_SKY+8, TC_SKY+17, 0x383e8b, 0x717ae2, 9);
    ramp(TC_SKY+18, TC_SKY+23, 0x8887ed, 0xffbbd9, 13);
    ramp(TC_CITY, TC_CITY+7, 0x111632, 0x6766af, 1);
    ramp(TC_MOON, TC_MOON+7, 0xf0ffff, 0x84bbff, 11);
    ramp(TC_FOCUS, TC_FOCUS+15, 0xb2a6ff, 0x82dbff, 11);
    ramp(TC_FIREWORK,    TC_FIREWORK+3,  0x79502e, 0xffe09a, 14);
    ramp(TC_FIREWORK+4,  TC_FIREWORK+7,  0x514288, 0xe3bdff, 13);
    ramp(TC_FIREWORK+8,  TC_FIREWORK+11, 0x255c8d, 0xb3f8ff, 11);
    ramp(TC_FIREWORK+12, TC_FIREWORK+15, 0x265c55, 0xadffdf, 10);
    ramp(TC_FIREWORK+16, TC_FIREWORK+19, 0x713c62, 0xffaccf, 12);
    /* Dark tints for the playfield and brighter accents for the perimeter. */
    ramp(TC_IMPACT,    TC_IMPACT+3,  0x120f27, 0x381535, 0);
    ramp(TC_IMPACT+4,  TC_IMPACT+9,  0x481738, 0x8d2147, 4);
    ramp(TC_IMPACT+10, TC_IMPACT+15, 0xc52b59, 0xffc1d6, 12);
    ramp(TC_CLUE,      TC_CLUE+3,    0x10112a, 0x231d4d, 0);
    ramp(TC_CLUE+4,    TC_CLUE+9,    0x2c235e, 0x553c99, 1);
    ramp(TC_CLUE+10,   TC_CLUE+15,   0x7467cb, 0xb4efff, 11);
}

int tc_gradient(int column, int width)
{
    return TC_GRADIENT + (width <= 1 ? 0 : column * 31 / (width - 1));
}

typedef struct {
    unsigned code;
    unsigned short fg, bg;
    unsigned char width;
} Cell;

typedef struct { TcRect rect; int id; } Hit;

static struct {
    HANDLE input, original, output;
    DWORD old_input, old_output;
    CONSOLE_CURSOR_INFO cursor;
    SMALL_RECT window;
    int active, vt, w, h, x, y, screen_x, screen_y, redraw, broken;
    int mouse_x, mouse_y, mouse_down, pressed, focus;
    int ntarget;
    Hit target[MAX_TARGETS];
    Cell frame[MAX_H][MAX_W];
    Cell shown[MAX_H][MAX_W];
    CHAR_INFO native_cells[MAX_W * MAX_H];
    WCHAR vt_text[VT_SIZE];
    size_t vt_count;
    int vt_fg, vt_bg;
} con;

static int min_int(int a, int b) { return a < b ? a : b; }
static int max_int(int a, int b) { return a > b ? a : b; }

uint64_t tc_now(void)
{
    static uint64_t frequency;
    LARGE_INTEGER counter;
    if (!frequency) {
        QueryPerformanceFrequency(&counter);
        frequency = (uint64_t)counter.QuadPart;
    }
    QueryPerformanceCounter(&counter);
    return ((uint64_t)counter.QuadPart / frequency) * 1000 +
           ((uint64_t)counter.QuadPart % frequency) * 1000 / frequency;
}

static int console_write(const WCHAR *data, size_t count)
{
    size_t offset = 0;
    while (offset < count) {
        DWORD written = 0;
        DWORD ask = (DWORD)(count - offset > 16384 ? 16384 : count - offset);
        if (offset + ask < count && data[offset + ask - 1] >= 0xd800 &&
            data[offset + ask - 1] <= 0xdbff) { ask--; }
        if (!WriteConsoleW(con.output, data + offset, ask, &written, NULL) || !written) {
            con.broken = 1;
            return 0;
        }
        offset += written;
    }
    return 1;
}

static int control_sequence(const WCHAR *data)
{
    return console_write(data, wcslen(data));
}

int tc_open(void)
{
    DWORD input_mode;
    CONSOLE_CURSOR_INFO hidden = { 25, FALSE };
    CONSOLE_SCREEN_BUFFER_INFO info;
    init_palette();
    con.input = GetStdHandle(STD_INPUT_HANDLE);
    con.original = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!GetConsoleMode(con.input, &con.old_input) ||
        !GetConsoleMode(con.original, &con.old_output) ||
        !GetConsoleScreenBufferInfo(con.original, &info)) { return 0; }

    GetConsoleCursorInfo(con.original, &con.cursor);
    input_mode = (con.old_input & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT |
                                   ENABLE_PROCESSED_INPUT | ENABLE_QUICK_EDIT_MODE)) |
                 ENABLE_EXTENDED_FLAGS | ENABLE_MOUSE_INPUT | ENABLE_WINDOW_INPUT;
    /* ReadConsoleInputW delivers records rather than a VT input byte stream. */
    input_mode &= ~0x0200u; /* ENABLE_VIRTUAL_TERMINAL_INPUT */
    if (!SetConsoleMode(con.input, input_mode)) { return 0; }

    con.output = con.original;
    con.vt = SetConsoleMode(con.output, con.old_output | ENABLE_PROCESSED_OUTPUT |
                            ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN) != 0;
    if (!con.vt) {
        con.vt = SetConsoleMode(con.output, con.old_output | ENABLE_PROCESSED_OUTPUT |
                                ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
    }
    con.active = 1;
    if (con.vt) {
        /* Alternate buffer keeps animation and local duel screens out of scrollback. */
        /* The first tc_begin clears using the player's saved palette. */
        if (!control_sequence(L"\x1b[?1049h\x1b[?25l\x1b[?7l\x1b[0m")) {
            tc_close();
            return 0;
        }
    } else {
        con.output = CreateConsoleScreenBuffer(GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CONSOLE_TEXTMODE_BUFFER, NULL);
        if (con.output == INVALID_HANDLE_VALUE || !SetConsoleActiveScreenBuffer(con.output)) {
            tc_close();
            return 0;
        }
        SetConsoleCursorInfo(con.output, &hidden);
    }
    con.mouse_x = con.mouse_y = -1;
    con.redraw = 1;
    atexit(tc_close);
    return 1;
}

void tc_close(void)
{
    if (!con.active) { return; }
    con.active = 0;
    if (con.vt) {
        control_sequence(L"\x1b[0m\x1b[?7h\x1b[?1049l");
        control_sequence(con.cursor.bVisible ? L"\x1b[?25h" : L"\x1b[?25l");
    } else if (con.output != INVALID_HANDLE_VALUE) {
        SetConsoleActiveScreenBuffer(con.original);
        CloseHandle(con.output);
    }
    SetConsoleMode(con.original, con.old_output);
    SetConsoleMode(con.input, con.old_input | ENABLE_EXTENDED_FLAGS);
    SetConsoleMode(con.input, con.old_input);
    if (con.cursor.dwSize) { SetConsoleCursorInfo(con.original, &con.cursor); }
}

static void vt_string(const WCHAR *text);
static void vt_color(int color, int background);

static void clear_viewport(void)
{
    if (con.vt) {
        con.vt_count = 0;
        vt_string(L"\x1b[0m");
        vt_color(TC_BLACK, 1);
        vt_string(L"\x1b[2J\x1b[H");
        console_write(con.vt_text, con.vt_count);
    } else {
        int y;
        DWORD written;
        WORD background = (WORD)(palette[TC_BLACK].native << 4);
        int width = con.window.Right - con.window.Left + 1;
        for (y = con.window.Top; y <= con.window.Bottom; y++) {
            COORD at = { con.window.Left, (SHORT)y };
            FillConsoleOutputCharacterW(con.output, L' ', (DWORD)width, at, &written);
            FillConsoleOutputAttribute(con.output, background, (DWORD)width, at, &written);
        }
    }
    con.redraw = 1;
}

int tc_is_light(void) { return current_light; }

void tc_theme(int theme, int light)
{
    int i;
    if (theme == current_theme && light == current_light) { return; }
    current_theme = theme;
    current_light = light;
    init_palette();
    if (theme == 1 && !light) {
        /* Change the interface and the sky while keeping natural skin tones. */
        static const Color mint[] = {
            {4,20,22,0}, {8,30,35,0}, {12,41,46,0}, {11,73,74,3}, {39,116,119,3},
            {126,184,182,7}, {171,222,215,7}, {218,251,240,15}, {247,255,247,15},
            {86,242,198,10}, {180,255,211,15}, {239,227,144,14}, {249,213,122,14},
            {255,148,136,12}, {82,36,39,4}, {145,245,251,11}, {13,74,83,3}, {84,171,162,3}
        };
        memcpy(palette, mint, sizeof(mint));
        ramp(TC_GLOW0, TC_GLOW6, 0x0d3237, 0x84fede, 10);
        ramp(TC_GRADIENT, TC_GRADIENT+15, 0x62e8fb, 0x61ffc3, 11);
        ramp(TC_GRADIENT+16, TC_GRADIENT+31, 0x68ffbe, 0xffe887, 14);
        palette[TC_RAISED] = (Color){ 22, 61, 66, 3 };
        ramp(TC_SKY, TC_SKY+17, 0x082334, 0x198f98, 3);
        ramp(TC_SKY+18, TC_SKY+23, 0x35a8a2, 0xbaf7c9, 10);
        ramp(TC_CITY, TC_CITY+7, 0x091d29, 0x13737d, 3);
        ramp(TC_MOON, TC_MOON+7, 0xf0fff5, 0x7bedda, 11);
        ramp(TC_FOCUS, TC_FOCUS+15, 0x82ecdb, 0xcaf4ae, 10);
    } else if (theme == 2) {
        for (i = 0; i < TC_COLORS; ++i) {
            Color c = palette[i];
            int shade = (c.r * 3 + c.g * 6 + c.b) / 10;
            if (i == TC_BLACK) { shade = light ? 255 : 0; }
            if (i == TC_MUTED || i == TC_DANGER) { shade = light ? 64 : 204; }
            if (i == TC_WHITE || i == TC_LILAC || i == TC_CYAN) { shade = light ? 0 : 255; }
            /* Grayscale conversion alone makes the three clue cards nearly identical. */
            if (light && i == TC_JADE) { shade = 183; }
            if (light && i == TC_INDIGO) { shade = 204; }
            if (light && i == TC_RAISED) { shade = 225; }
            palette[i] = (Color){ shade, shade, shade, shade < 40 ? 0 : shade < 100 ? 8 : shade < 185 ? 7 : 15 };
        }
    }
    if (con.w) { clear_viewport(); }
}

void tc_clear_targets(void)
{
    con.ntarget = 0;
    con.pressed = 0;
    con.mouse_x = con.mouse_y = -1;
}

void tc_clear_private(void)
{
    /* Clear both the host viewport and the in-process diff buffers. */
    clear_viewport();
    memset(con.frame, 0, sizeof(con.frame));
    memset(con.shown, 0, sizeof(con.shown));
    memset(con.vt_text, 0, sizeof(con.vt_text));
    memset(con.native_cells, 0, sizeof(con.native_cells));
    FlushConsoleInputBuffer(con.input);
    tc_clear_targets();
    con.mouse_down = 0;
}

int tc_begin(int focus)
{
    int w, h, x, y, i, j;
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (con.broken || !GetConsoleScreenBufferInfo(con.output, &info)) { return 0; }
    w = info.srWindow.Right - info.srWindow.Left + 1;
    h = info.srWindow.Bottom - info.srWindow.Top + 1;
    x = (w - min_int(w, MAX_W)) / 2;
    y = (h - min_int(h, MAX_H)) / 2;
    if (memcmp(&info.srWindow, &con.window, sizeof(con.window))) {
        con.window = info.srWindow;
        clear_viewport();
        tc_clear_targets();
    }
    con.w = min_int(w, MAX_W);
    con.h = min_int(h, MAX_H);
    con.x = x;
    con.y = y;
    con.screen_x = x + con.window.Left;
    con.screen_y = y + con.window.Top;
    con.focus = focus;
    con.ntarget = 0;
    for (i = 0; i < con.h; i++) {
        for (j = 0; j < con.w; j++) {
            con.frame[i][j] = (Cell){ ' ', TC_BLACK, TC_BLACK, 1 };
        }
    }
    return 1;
}

int tc_width(void) { return con.w; }
int tc_height(void) { return con.h; }
int tc_truecolor(void) { return con.vt; }

static int glyph_width(unsigned cp)
{
    if (cp < 32 || (cp >= 0x7f && cp < 0xa0) || cp == 0xad ||
        (cp >= 0x300 && cp <= 0x36f) || (cp >= 0x200b && cp <= 0x200f) ||
        (cp >= 0x202a && cp <= 0x202e) || (cp >= 0x2060 && cp <= 0x206f) ||
        (cp >= 0xfe00 && cp <= 0xfe0f) || cp == 0xfeff) { return 0; }
    if (cp >= 0x1100 && (cp <= 0x115f || cp == 0x2329 || cp == 0x232a ||
        (cp >= 0x2e80 && cp <= 0xa4cf && cp != 0x303f) ||
        (cp >= 0xac00 && cp <= 0xd7a3) || (cp >= 0xf900 && cp <= 0xfaff) ||
        (cp >= 0xfe10 && cp <= 0xfe19) || (cp >= 0xfe30 && cp <= 0xfe6f) ||
        (cp >= 0xff00 && cp <= 0xff60) || (cp >= 0xffe0 && cp <= 0xffe6) ||
        cp > 0xffff)) { return 2; }
    return 1;
}

static unsigned utf8_next(const unsigned char **pointer)
{
    const unsigned char *p = *pointer;
    unsigned cp = *p++;
    unsigned n;
    unsigned minimum;
    if (cp < 0x80) { *pointer = p; return cp; }
    if (cp >= 0xc2 && cp <= 0xdf) { n = 1; minimum = 0x80; cp &= 0x1f; }
    else if (cp >= 0xe0 && cp <= 0xef) { n = 2; minimum = 0x800; cp &= 0x0f; }
    else if (cp >= 0xf0 && cp <= 0xf4) { n = 3; minimum = 0x10000; cp &= 7; }
    else { *pointer = p; return 0xfffd; }
    while (n--) {
        if ((*p & 0xc0) != 0x80) { *pointer = p; return 0xfffd; }
        cp = (cp << 6) | (*p++ & 0x3f);
    }
    *pointer = p;
    if (cp < minimum || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) { return 0xfffd; }
    return cp;
}

static void erase_span(int x, int y)
{
    Cell *row = con.frame[y];
    if (!row[x].width && x > 0) {
        row[x - 1].code = ' ';
        row[x - 1].width = 1;
    } else if (row[x].width == 2 && x + 1 < con.w) {
        row[x + 1].code = ' ';
        row[x + 1].width = 1;
    }
}

void tc_pixel(int x, int y, unsigned glyph, int foreground, int background)
{
    int width = glyph_width(glyph);
    if (!width || x < 0 || x + width > con.w || y < 0 || y >= con.h) { return; }
    if (background == TC_KEEP_BG) { background = con.frame[y][x].bg; }
    erase_span(x, y);
    if (width == 2) { erase_span(x + 1, y); }
    con.frame[y][x] = (Cell){ glyph, (unsigned short)foreground, (unsigned short)background, (unsigned char)width };
    if (width == 2) {
        con.frame[y][x + 1] = (Cell){ 0, (unsigned short)foreground, (unsigned short)background, 0 };
    }
}

/* Composite into unused canvas only, after the feedback wave. Text and the
   trailing cell of a CJK glyph must share one background, even on a ridge. */
void tc_backdrop_pixel(int x, int y, int upper, int lower, unsigned star, int ink)
{
    Cell *cell;
    if (x < 0 || y < 0 || x >= con.w || y >= con.h) { return; }
    cell = &con.frame[y][x];
    if (cell->bg != TC_BLACK || !cell->width) { return; }
    if (cell->code == ' ' && cell->fg == TC_BLACK && (star || upper != lower)) {
        cell->code = star ? star : 0x2580;
        cell->fg = (unsigned short)(star ? ink : upper);
    } else if (cell->code == 0x2584) { lower = upper; }
    cell->bg = (unsigned short)lower;
    if (cell->width == 2) { cell[1].bg = cell->bg; }
}

static int surface_tint(int color, int shade)
{
    if (color == TC_BLACK) { return shade; }
    if (color == TC_COAL) { return shade + 1; }
    if (color == TC_PANEL) { return shade + 2; }
    if (color == TC_RAISED) { return shade + 3; }
    return color;
}

/* Tint only interface surfaces. Keep both cells of a wide glyph together and
   preserve the two independent colors of half-block portrait pixels. */
void tc_light(int x, int y, unsigned accent, int foreground, int shade)
{
    Cell *cell;
    if (x < 0 || y < 0 || x >= con.w || y >= con.h) { return; }
    cell = &con.frame[y][x];
    if (!cell->width || surface_tint(cell->bg, shade) == cell->bg ||
        (cell->fg >= TC_PORTRAIT && cell->fg < TC_GRADIENT)) { return; }
    /* Only decorate blank margins, never the spaces within a text label. */
    if (cell->code == ' ' && cell->fg == TC_BLACK && cell->bg == TC_BLACK && accent) {
        cell->code = accent;
        cell->fg = (unsigned short)foreground;
    }
    /* The top and bottom of padded buttons paint their face with foreground ink. */
    if (cell->code == 0x2580 || cell->code == 0x2584) {
        cell->fg = (unsigned short)surface_tint(cell->fg, shade);
    }
    cell->bg = (unsigned short)surface_tint(cell->bg, shade);
    /* A bright wave can pass behind both the status text and muted labels. */
    if (!current_light && (cell->bg - (shade >= TC_CLUE ? TC_CLUE : TC_IMPACT)) >= 7 &&
        (cell->fg == TC_MUTED || cell->fg == TC_DANGER)) {
        cell->fg = cell->fg == TC_DANGER ? TC_WHITE : TC_PAPER;
    }
    if (cell->width == 2) { cell[1].bg = cell->bg; cell[1].fg = cell->fg; }
}

void tc_fill(TcRect box, unsigned glyph, int foreground, int background)
{
    int y, x;
    int end_x = min_int(box.x + box.w, con.w);
    int end_y = min_int(box.y + box.h, con.h);
    int step = glyph_width(glyph);
    if (!step) { return; }
    for (y = max_int(box.y, 0); y < end_y; y++) {
        for (x = max_int(box.x, 0); x + step <= end_x; x += step) {
            tc_pixel(x, y, glyph, foreground, background);
        }
    }
}

void tc_line(int x, int y, int length, unsigned glyph, int foreground, int background)
{
    tc_fill((TcRect){ x, y, length, 1 }, glyph, foreground, background);
}

int tc_text_width(const char *text)
{
    const unsigned char *p = (const unsigned char *)text;
    int width = 0;
    while (*p) { width += glyph_width(utf8_next(&p)); }
    return width;
}

int tc_text(int x, int y, int space, int foreground, int background, const char *text)
{
    const unsigned char *p = (const unsigned char *)text;
    int width = 0;
    int end = min_int(space, con.w - x);
    if (end <= 0 || y < 0 || y >= con.h) { return 0; }
    while (*p) {
        unsigned cp = utf8_next(&p);
        int n = glyph_width(cp);
        if (!n) { continue; }
        if (width + n > end) { break; }
        tc_pixel(x + width, y, cp, foreground, background);
        width += n;
    }
    return width;
}

int tc_printf(int x, int y, int space, int foreground, int background, const char *format, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    return tc_text(x, y, space, foreground, background, buffer);
}

void tc_center(TcRect row, int foreground, int background, const char *text)
{
    int offset = max_int(0, (row.w - tc_text_width(text)) / 2);
    tc_text(row.x + offset, row.y + max_int(0, (row.h - 1) / 2), row.w - offset,
            foreground, background, text);
}

void tc_meter(int x, int y, int width, int value, int maximum, int lit, int dim, int background)
{
    int i;
    int filled;
    if (width <= 0) { return; }
    filled = maximum > 0 ? (int)((int64_t)min_int(maximum, max_int(0, value)) * width / maximum) : 0;
    for (i = 0; i < width; i++) {
        tc_pixel(x + i, y, i < filled ? 0x2586 : 0x2582, i < filled ? (lit == TC_CYAN ? tc_gradient(i, width) : lit) : dim, background);
    }
}

static int inside(TcRect r, int x, int y)
{
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

static int find_target(int x, int y)
{
    int i;
    for (i = con.ntarget - 1; i >= 0; i--) {
        if (inside(con.target[i].rect, x, y)) { return con.target[i].id; }
    }
    return 0;
}

int tc_target(TcRect box, int id)
{
    int right = min_int(con.w, box.x + box.w);
    int bottom = min_int(con.h, box.y + box.h);
    box.x = max_int(0, box.x);
    box.y = max_int(0, box.y);
    box.w = right - box.x;
    box.h = bottom - box.y;
    if (!id || box.w <= 0 || box.h <= 0 || con.ntarget >= MAX_TARGETS) { return 0; }
    con.target[con.ntarget++] = (Hit){ box, id };
    if (inside(box, con.mouse_x, con.mouse_y)) {
        return (con.pressed == id && con.mouse_down) ? 3 : 2;
    }
    return con.focus == id ? 1 : 0;
}

int tc_focus_step(int current, int dx, int dy, int cycle)
{
    int i = 0, j, best = current, merit = INT_MAX;
    TcRect source;
    if (!con.ntarget) { return 0; }
    while (i < con.ntarget && con.target[i].id != current) { i++; }
    if (i == con.ntarget) { return con.target[0].id; }
    if (cycle) {
        j = (i + cycle + con.ntarget) % con.ntarget;
        return con.target[j].id;
    }
    source = con.target[i].rect;
    for (j = 0; j < con.ntarget; j++) {
        TcRect other = con.target[j].rect;
        int x = (other.x - source.x) * 2 + other.w - source.w;
        int y = (other.y - source.y) * 2 + other.h - source.h;
        int forward = x * dx + y * dy;
        int cross = abs(x * dy + y * dx);
        int score = forward * 3 + cross * 8;
        if (forward > 0 && score < merit) { merit = score; best = con.target[j].id; }
    }
    return best;
}

static void vt_char(WCHAR ch)
{
    if (con.vt_count < VT_SIZE) { con.vt_text[con.vt_count++] = ch; }
}

static void vt_string(const WCHAR *text)
{
    while (*text) { vt_char(*text++); }
}

static void vt_number(int number)
{
    if (number > 9) { vt_number(number / 10); }
    vt_char((WCHAR)(L'0' + number % 10));
}

static void vt_at(int x, int y)
{
    vt_string(L"\x1b[");
    vt_number(y + con.y + 1);
    vt_char(L';');
    vt_number(x + con.x + 1);
    vt_char(L'H');
}

static void vt_color(int color, int background)
{
    vt_string(background ? L"\x1b[48;2;" : L"\x1b[38;2;");
    vt_number(palette[color].r);
    vt_char(L';');
    vt_number(palette[color].g);
    vt_char(L';');
    vt_number(palette[color].b);
    vt_char(L'm');
}

static void vt_cell(Cell cell)
{
    unsigned cp = cell.code;
    if (!cell.width) { return; }
    if (cell.code != ' ' && cell.fg != con.vt_fg) {
        vt_color(cell.fg, 0);
        con.vt_fg = cell.fg;
    }
    if (cell.bg != con.vt_bg) {
        vt_color(cell.bg, 1);
        con.vt_bg = cell.bg;
    }
    if (cp > 0xffff) {
        vt_char((WCHAR)(0xd800 + ((cp - 0x10000) >> 10)));
        vt_char((WCHAR)(0xdc00 + ((cp - 0x10000) & 0x3ff)));
    } else { vt_char((WCHAR)cp); }
}

static int cell_changed(int x, int y)
{
    Cell a = con.frame[y][x], b = con.shown[y][x];
    return a.code != b.code || a.width != b.width || a.bg != b.bg ||
           (a.code != ' ' && a.fg != b.fg);
}

static void present_vt(void)
{
    int x, y;
    con.vt_count = 0;
    con.vt_fg = con.vt_bg = -1;
    for (y = 0; y < con.h; y++) {
        x = 0;
        while (x < con.w) {
            int start, end, scan;
            /* After ED an empty canvas cell is already correct. */
            if (con.redraw ? (con.frame[y][x].code == ' ' && con.frame[y][x].bg == TC_BLACK)
                           : !cell_changed(x, y)) { x++; continue; }
            start = x;
            end = x + 1;
            if (start > 0 && (!con.frame[y][start].width || !con.shown[y][start].width)) { start--; }
            for (scan = end; scan < con.w && scan <= end + 4; scan++) {
                if (con.redraw ? (con.frame[y][scan].code != ' ' || con.frame[y][scan].bg != TC_BLACK)
                               : cell_changed(scan, y)) { end = scan + 1; }
            }
            if (end < con.w && !con.frame[y][end].width) { end++; }
            vt_at(start, y);
            for (scan = start; scan < end; scan++) { vt_cell(con.frame[y][scan]); }
            x = end;
        }
    }
    if (con.vt_count) { console_write(con.vt_text, con.vt_count); }
}

static void present_native(void)
{
    int x, y;
    COORD size = { (SHORT)con.w, (SHORT)con.h };
    COORD source = { 0, 0 };
    SMALL_RECT destination = { (SHORT)con.screen_x, (SHORT)con.screen_y,
        (SHORT)(con.screen_x + con.w - 1), (SHORT)(con.screen_y + con.h - 1) };
    for (y = 0; y < con.h; y++) {
        for (x = 0; x < con.w; x++) {
            Cell cell = con.frame[y][x];
            CHAR_INFO *out = &con.native_cells[y * con.w + x];
            out->Attributes = palette[cell.fg].native | ((palette[cell.bg].native & 15) << 4);
            out->Char.UnicodeChar = (WCHAR)cell.code;
            if (cell.width == 2) {
                out->Attributes |= COMMON_LVB_LEADING_BYTE;
                if (cell.code > 0xffff) {
                    out->Char.UnicodeChar = (WCHAR)(0xd800 + ((cell.code - 0x10000) >> 10));
                }
            } else if (!cell.width && x > 0) {
                unsigned cp = con.frame[y][x - 1].code;
                out->Attributes |= COMMON_LVB_TRAILING_BYTE;
                out->Char.UnicodeChar = cp > 0xffff ? (WCHAR)(0xdc00 + ((cp - 0x10000) & 0x3ff)) : (WCHAR)cp;
            }
        }
    }
    WriteConsoleOutputW(con.output, con.native_cells, size, source, &destination);
}

void tc_present(void)
{
    if (con.w <= 0 || con.h <= 0) { return; }
    if (con.vt) { present_vt(); }
    else { present_native(); }
    memcpy(con.shown, con.frame, sizeof(con.frame));
    con.redraw = 0;
}

TcEvent tc_wait(unsigned milliseconds)
{
    TcEvent event = { TC_IDLE, 0, 0, 0, 0, 0, 0, 0, 0 };
    uint64_t until = tc_now() + milliseconds;
    for (;;) {
        INPUT_RECORD input;
        DWORD received;
        uint64_t now = tc_now();
        DWORD remaining = now < until ? (DWORD)(until - now) : 0;
        DWORD status = WaitForSingleObject(con.input, remaining);
        if (status == WAIT_TIMEOUT) { return event; }
        if (status != WAIT_OBJECT_0 || !ReadConsoleInputW(con.input, &input, 1, &received)) {
            event.kind = TC_STOP;
            return event;
        }
        if (!received) { return event; }
        if (input.EventType == KEY_EVENT && input.Event.KeyEvent.bKeyDown) {
            KEY_EVENT_RECORD key = input.Event.KeyEvent;
            /* An idle pointer must not override the item described by keyboard focus. */
            if (!con.mouse_down) { con.mouse_x = con.mouse_y = -1; }
            event.kind = TC_KEY;
            event.key = key.wVirtualKeyCode;
            event.character = key.uChar.UnicodeChar;
            event.shift = (key.dwControlKeyState & SHIFT_PRESSED) != 0;
            event.control = (key.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
            event.alt = (key.dwControlKeyState & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) != 0;
            event.repeat = key.wRepeatCount;
            if ((!event.alt && event.control && event.key == 'C' && event.character == 3) ||
                key.wVirtualKeyCode == VK_CANCEL) { event.kind = TC_STOP; }
            return event;
        }
        if (input.EventType == WINDOW_BUFFER_SIZE_EVENT) {
            event.kind = TC_RESIZE;
            return event;
        }
        if (input.EventType == FOCUS_EVENT && !input.Event.FocusEvent.bSetFocus) {
            con.mouse_x = con.mouse_y = -1;
            con.mouse_down = con.pressed = 0;
            event.kind = TC_POINTER;
            return event;
        }
        if (input.EventType == MOUSE_EVENT) {
            MOUSE_EVENT_RECORD mouse = input.Event.MouseEvent;
            int down = (mouse.dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED) != 0;
            int target;
            con.mouse_x = mouse.dwMousePosition.X - con.screen_x;
            con.mouse_y = mouse.dwMousePosition.Y - con.screen_y;
            target = find_target(con.mouse_x, con.mouse_y);
            if (mouse.dwEventFlags == MOUSE_WHEELED) {
                event.kind = TC_SCROLL;
                event.target = target;
                event.scroll = (SHORT)HIWORD(mouse.dwButtonState) > 0 ? -1 : 1;
                return event;
            }
            if (down && !con.mouse_down) { con.pressed = target; }
            if (!down && con.mouse_down) {
                if (target && con.pressed == target) {
                    event.kind = TC_CLICK;
                    event.target = target;
                }
                con.pressed = 0;
            }
            con.mouse_down = down;
            if (event.kind == TC_IDLE) { event.kind = TC_POINTER; event.target = target; }
            return event;
        }
        if (tc_now() > until) { return event; }
    }
}
#else
typedef int terminal_requires_windows;
#endif
