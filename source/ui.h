#ifndef UI_H
#define UI_H

#include <stdbool.h>

void ui_init(void);
void ui_use_top(void);
void ui_use_bottom(void);
void ui_clear(void);
void ui_print_at(int row, int col, const char* s);
void ui_button(int row, int height, const char* label);
void ui_button_cols(int row, int height, int col_start, int col_end, const char* label);
bool ui_touch_hits(int px, int py, int row, int height);
int ui_touch_col(int px);
int ui_touch_row(int py);

#endif
