#include <nds.h>
#include <stdio.h>
#include <string.h>
#include "ui.h"

static PrintConsole top_console;
static PrintConsole bottom_console;

void ui_init(void) {
    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    consoleInit(&top_console, 0, BgType_Text8bpp, BgSize_T_256x256, 4, 0, false, true);
    consoleInit(&bottom_console, 0, BgType_Text8bpp, BgSize_T_256x256, 4, 0, true, true);
    consoleSetWindow(&top_console, 0, 0, 32, 24);
    consoleSetWindow(&bottom_console, 0, 0, 32, 24);
}

void ui_use_top(void) {
    consoleSelect(&top_console);
}

void ui_use_bottom(void) {
    consoleSelect(&bottom_console);
}

void ui_clear(void) {
    printf("\x1b[2J");
}

void ui_print_at(int row, int col, const char* s) {
    printf("\x1b[%d;%dH%s", row + 1, col + 1, s);
}

void ui_button(int row, int height, const char* label) {
    ui_button_cols(row, height, 1, 30, label);
}

void ui_button_cols(int row, int height, int col_start, int col_end, const char* label) {
    if (height < 2) height = 2;
    int width = col_end - col_start + 1;
    int inner = width - 2;
    int len = (int)strlen(label);
    int pad = (inner - len) / 2;
    if (pad < 0) pad = 0;
    int row_end = row + height - 1;

    printf("\x1b[%d;%dH+", row + 1, col_start + 1);
    for (int i = 0; i < inner; i++) iprintf("-");
    iprintf("+");

    for (int r = row + 1; r < row_end; r++) {
        printf("\x1b[%d;%dH|", r + 1, col_start + 1);
        for (int i = 0; i < pad; i++) iprintf(" ");
        if (len <= inner) iprintf("%s", label);
        for (int i = pad + len; i < inner; i++) iprintf(" ");
        iprintf("|");
    }

    printf("\x1b[%d;%dH+", row_end + 1, col_start + 1);
    for (int i = 0; i < inner; i++) iprintf("-");
    iprintf("+");
}

bool ui_touch_hits(int px, int py, int row, int height) {
    int r = py / 8;
    int c = px / 8;
    if (r < row || r >= row + height) return false;
    return c >= 0 && c < 32;
}

int ui_touch_col(int px) {
    return px / 8;
}

int ui_touch_row(int py) {
    return py / 8;
}
