#ifndef UI_H
#define UI_H

#include <stdbool.h>

/* ANSI color codes mapped onto the 16 console palette banks.
 * The actual colors are set by ui_init() (dark theme) in both BG palettes. */
typedef enum {
    UI_GLASS          = 30, /* glass shading bank (borders + fills) */
    UI_TEXT           = 39, /* bright white (default) */
    UI_LABEL          = 37, /* soft white for button labels */
    UI_DIM            = 40, /* dim gray for borders and hints */
    UI_RED            = 31,
    UI_GREEN          = 32,
    UI_YELLOW         = 33,
    UI_BLUE           = 34,
    UI_MAGENTA        = 35,
    UI_CYAN           = 36,
    UI_BRIGHT_RED     = 41,
    UI_BRIGHT_GREEN   = 42,
    UI_BRIGHT_YELLOW  = 43,
    UI_BRIGHT_BLUE    = 44,
    UI_BRIGHT_MAGENTA = 45,
    UI_BRIGHT_CYAN    = 46
} UiColor;

/* UI color themes (indices used by the settings screen swatches) */
enum {
    UI_THEME_DARK = 0,
    UI_THEME_LIGHT,
    UI_THEME_PASTEL_GREEN,
    UI_THEME_PASTEL_RED,
    UI_THEME_PASTEL_MAUVE,
    UI_THEME_PASTEL_PINK,
    UI_THEME_PASTEL_BLUE,
    UI_THEME_COUNT
};

void ui_init(void);
void ui_set_theme(int theme);
void ui_use_top(void);
void ui_use_bottom(void);
void ui_clear(void);
void ui_color(UiColor c);
void ui_print_at(int row, int col, const char* s);
void ui_print_at_c(int row, int col, UiColor c, const char* s);
void ui_print_text_centered_c(int row, UiColor c, const char* s);
void ui_button(int row, int height, int icon, UiColor icon_color, const char* label);
void ui_button_cols(int row, int height, int col_start, int col_end, int icon,
                    UiColor icon_color, const char* label);
void ui_button_left(int row, int height, int icon, UiColor icon_color, const char* label);
void ui_button_left_cols(int row, int height, int col_start, int col_end, int icon,
                         UiColor icon_color, const char* label);
void ui_button_glass(int row, int height, int icon, UiColor icon_color, const char* label);
void ui_button_glass_cols(int row, int height, int col_start, int col_end, int icon,
                          UiColor icon_color, const char* label);
void ui_button_glass_left(int row, int height, int icon, UiColor icon_color, const char* label);
void ui_glass_panel(int row, int height, int col_start, int col_end);
void ui_glass_rect_at(int x, int y, int w, int h);
void ui_theme_squares(int x, int y, int current);
void ui_glass_icon_at(int y, int x, int icon, UiColor color);
bool ui_touch_hits(int px, int py, int row, int height);
int ui_touch_col(int px);
int ui_touch_row(int py);

#endif
