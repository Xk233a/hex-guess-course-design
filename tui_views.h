#ifndef HEXGUESS_TUI_VIEWS_H
#define HEXGUESS_TUI_VIEWS_H

#include "tui_art.h"
#include "tui_model.h"

typedef struct {
    TcRect body;
    int width, height, compact;
} Layout;

enum ButtonStyle { BUTTON_PLAIN, BUTTON_PRIMARY, BUTTON_DANGER, BUTTON_DISABLED };

int ui_min(int a, int b);
int ui_max(int a, int b);
void ui_title(Layout l, const char *index, const char *title, const char *detail);
void ui_panel(TcRect rect, const char *label, int edge);
void ui_button(TcRect rect, int id, const char *label, enum ButtonStyle style);
void ui_buttons(TcRect row, const int *ids, const char *const *labels, int count, int primary);
void ui_tag(int x, int y, int w, const char *label, int fg, int bg);
void ui_back(Layout l);
void ui_scroll(TcRect row, int offset, int total, int capacity);
void ui_arena(const TuiApp *a, Layout l);
void ui_history(const TuiApp *a, TcRect rect, int offset, int classic);
void ui_exclusions(const TuiApp *a, TcRect rect, int background);
void ui_result(const TuiApp *a, Layout l);
void ui_challenges(const TuiApp *a, Layout l);
void ui_pages(const TuiApp *a, Layout l);
int ui_max_scroll(const TuiApp *a);
extern const char *const ui_achievement[ACH_COUNT];

#endif
