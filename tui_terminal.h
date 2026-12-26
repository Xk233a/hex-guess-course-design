#ifndef HEXGUESS_TUI_TERMINAL_H
#define HEXGUESS_TUI_TERMINAL_H

#include <stdint.h>

#define TC_MAX_W 160
#define TC_MAX_H 56

enum TcColor {
    TC_KEEP_BG = -1, /* Overlay a glyph on the existing cell background. */
    /* TC_BLACK is the canvas and focus label, TC_WHITE is the strongest ink. */
    TC_BLACK, TC_COAL, TC_PANEL, TC_INDIGO, TC_EDGE, TC_MUTED, TC_SOFT,
    TC_PAPER, TC_WHITE, TC_CYAN, TC_BRIGHT, TC_LILAC, TC_FLARE,
    TC_DANGER, TC_WINE, TC_MINT, TC_JADE, TC_SLATE,
    TC_GLOW0, TC_GLOW1, TC_GLOW2, TC_GLOW3, TC_GLOW4, TC_GLOW5, TC_GLOW6,
    TC_PORTRAIT, TC_GRADIENT = TC_PORTRAIT + 29,
    TC_SKY = TC_GRADIENT + 32, TC_FOCUS = TC_SKY + 24,
    TC_FIREWORK = TC_FOCUS + 16, TC_IMPACT = TC_FIREWORK + 20,
    TC_CLUE = TC_IMPACT + 16, TC_RAISED = TC_CLUE + 16,
    TC_CITY, TC_MOON = TC_CITY + 8,
    TC_CANVAS = TC_MOON + 8, TC_CLOUD = TC_CANVAS + 64, TC_HILLS = TC_CLOUD + 8,
    TC_ORBIT = TC_HILLS + 12, TC_BANNER_INK = TC_ORBIT + 32,
    TC_SHEET, TC_SHADOW, TC_P1, TC_P2 = TC_P1 + 8, TC_SPRITE = TC_P2 + 8,
    TC_LAKE = TC_SPRITE + 10, TC_LAVA = TC_LAKE + 32, TC_COLORS = TC_LAVA + 32
};

typedef struct { int x, y, w, h; } TcRect;
enum TcEventKind { TC_IDLE, TC_KEY, TC_CLICK, TC_POINTER, TC_SCROLL, TC_RESIZE, TC_STOP };
typedef struct {
    enum TcEventKind kind;
    unsigned key, character;
    int target, scroll, shift, control, alt, repeat;
} TcEvent;

int tc_open(void);
void tc_theme(int theme, int light);
int tc_is_light(void);
void tc_close(void);
uint64_t tc_now(void);
int tc_begin(int focus);
int tc_width(void);
int tc_height(void);
int tc_truecolor(void);
void tc_present(void);
TcEvent tc_wait(unsigned milliseconds);
void tc_clear_private(void);
void tc_clear_targets(void);

void tc_pixel(int x, int y, unsigned glyph, int foreground, int background);
void tc_backdrop_pixel(int x, int y, int upper, int lower, unsigned star, int ink);
void tc_light(int x, int y, unsigned accent, int foreground, int shade);
void tc_fill(TcRect box, unsigned glyph, int foreground, int background);
void tc_line(int x, int y, int length, unsigned glyph, int foreground, int background);
int tc_text_width(const char *text);
int tc_text(int x, int y, int space, int foreground, int background, const char *text);
int tc_printf(int x, int y, int space, int foreground, int background, const char *format, ...);
void tc_center(TcRect row, int foreground, int background, const char *text);
int tc_gradient(int column, int width);
void tc_meter(int x, int y, int width, int value, int maximum, int lit, int dim, int background);

/* Registers a visible hit area and reports normal, focus, hover, or pressed. */
int tc_target(TcRect box, int id);
int tc_focus_step(int current, int dx, int dy, int cycle);

#endif
