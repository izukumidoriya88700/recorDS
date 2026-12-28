#include <nds.h>
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "font_icons.h"
#include "app_font_data.h"

static PrintConsole top_console;
static PrintConsole bottom_console;

static void ui_button_style(int row, int height, int col_start, int col_end, int icon,
                            UiColor icon_color, const char* label, int left_align,
                            int glass);

#define THEME_BG RGB15(1, 2, 4)

/* entry 15 of each palette bank, banks 0..15 in ANSI code order
 * (30-37 -> 0-7, 40-47 -> 8-15, 39 -> 15) */
static const u16 theme_text[16] = {
    RGB15(19, 24, 31),  /* 30  glass border (soft ice blue)   */
    RGB15(31, 10, 12),  /* 31  red                        */
    RGB15(8, 28, 14),   /* 32  green                      */
    RGB15(31, 25, 6),   /* 33  yellow                     */
    RGB15(12, 18, 31),  /* 34  blue                       */
    RGB15(29, 12, 28),  /* 35  magenta                    */
    RGB15(8, 25, 30),   /* 36  cyan                       */
    RGB15(21, 23, 27),  /* 37  white    -> soft           */
    RGB15(14, 16, 20),  /* 40  dim gray (bright black)    */
    RGB15(31, 5, 5),    /* 41  bright red                 */
    RGB15(10, 31, 18),  /* 42  bright green               */
    RGB15(31, 31, 10),  /* 43  bright yellow              */
    RGB15(16, 22, 31),  /* 44  bright blue                */
    RGB15(31, 12, 31),  /* 45  bright magenta             */
    RGB15(12, 31, 31),  /* 46  bright cyan                */
    RGB15(29, 30, 31)   /* 39/47 bright white             */
};

static void apply_theme(u16* pal) {
    for (int b = 0; b < 16; b++) {
        pal[b * 16 + 0] = THEME_BG;
        pal[b * 16 + 15] = theme_text[b];
    }
    /* glass shading bank (bank 0, ANSI 30): gradient entries used by the
     * glass fill glyphs; entry 15 is the soft ice-blue border */
    pal[0 * 16 + 1] = RGB15(24, 28, 31);  /* specular highlight line  */
    pal[0 * 16 + 2] = RGB15(6, 10, 20);   /* glass body               */
    pal[0 * 16 + 3] = RGB15(2, 3, 8);     /* dark bottom edge         */
    pal[0 * 16 + 4] = RGB15(13, 17, 27);  /* fade below the highlight */
}

void ui_init(void) {
    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    /* the main engine drives the top LCD by default, the sub engine the
     * bottom one */
    consoleInit(&top_console, 0, BgType_Text4bpp, BgSize_T_256x256, 4, 0, true, true);
    consoleInit(&bottom_console, 0, BgType_Text4bpp, BgSize_T_256x256, 4, 0, false, true);
    consoleSetWindow(&top_console, 0, 0, 32, 24);
    consoleSetWindow(&bottom_console, 0, 0, 32, 24);

    ConsoleFont font;
    font.gfx = (u16*)app_font_gfx;
    font.pal = NULL;
    font.numColors = 0;
    font.bpp = 4;
    font.asciiOffset = 0;
    font.numChars = 128;
    /* raw 4bpp copy: keeps the glass glyphs' palette levels 1-4 (the font
     * generator already normalized text pixels to 15) */
    font.convertSingleColor = false;
    consoleSelect(&top_console);
    consoleSetFont(&top_console, &font);
    consoleSelect(&bottom_console);
    consoleSetFont(&bottom_console, &font);

    apply_theme(BG_PALETTE);
    apply_theme(BG_PALETTE_SUB);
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

void ui_color(UiColor c) {
    printf("\x1b[%dm", c);
}

void ui_print_at(int row, int col, const char* s) {
    printf("\x1b[%d;%dH%s", row + 1, col + 1, s);
}

void ui_print_at_c(int row, int col, UiColor c, const char* s) {
    printf("\x1b[%d;%dH\x1b[%dm%s", row + 1, col + 1, c, s);
}

static void ui_print_text_centered(int row, int col_start, int inner, const char* label) {
    int len = (int)strlen(label);
    int pad = (inner - len) / 2;
    if (pad < 0) pad = 0;
    int right = inner - pad - len;
    if (right < 0) right = 0;

    printf("\x1b[%d;%dH", row + 1, col_start + 1);
    for (int i = 0; i < pad; i++) iprintf(" ");
    printf("\x1b[%dm%s", UI_LABEL, label);
    for (int i = 0; i < right; i++) iprintf(" ");
}

static void ui_print_icon_centered(int row, int col_start, int inner, int icon,
                                   UiColor icon_color) {
    int col = col_start + (inner - 1) / 2;
    printf("\x1b[%d;%dH\x1b[%dm%c", row + 1, col + 1, icon_color, icon);
}

static void ui_print_left(int row, int col_start, int inner, int icon,
                          UiColor icon_color, const char* label) {
    int len = (int)strlen(label);
    int used = 2 + (icon >= 0 ? 2 : 0) + len;
    printf("\x1b[%d;%dH", row + 1, col_start + 1);
    iprintf("  ");
    if (icon >= 0) {
        printf("\x1b[%dm%c ", icon_color, icon);
    }
    printf("\x1b[%dm%s", UI_LABEL, label);
    for (int i = used; i < inner; i++) iprintf(" ");
}

static void ui_print_centered(int row, int col_start, int inner, int icon,
                              UiColor icon_color, const char* label) {
    int len = (int)strlen(label);
    int total = len + (icon >= 0 ? 2 : 0);
    if (total > inner) {
        icon = -1;
        total = len;
    }
    int pad = (inner - total) / 2;
    if (pad < 0) pad = 0;
    int right = inner - pad - total;
    if (right < 0) right = 0;

    printf("\x1b[%d;%dH", row + 1, col_start + 1);
    for (int i = 0; i < pad; i++) iprintf(" ");
    if (icon >= 0) {
        printf("\x1b[%dm%c ", icon_color, icon);
    }
    printf("\x1b[%dm%s", UI_LABEL, label);
    for (int i = 0; i < right; i++) iprintf(" ");
}

void ui_button(int row, int height, int icon, UiColor icon_color, const char* label) {
    ui_button_cols(row, height, 1, 30, icon, icon_color, label);
}

void ui_button_glass(int row, int height, int icon, UiColor icon_color, const char* label) {
    ui_button_style(row, height, 1, 30, icon, icon_color, label, 0, 1);
}

void ui_button_glass_left(int row, int height, int icon, UiColor icon_color, const char* label) {
    ui_button_style(row, height, 2, 30, icon, icon_color, label, 1, 1);
}

void ui_button_left(int row, int height, int icon, UiColor icon_color, const char* label) {
    ui_button_left_cols(row, height, 2, 30, icon, icon_color, label);
}

void ui_button_left_cols(int row, int height, int col_start, int col_end, int icon,
                         UiColor icon_color, const char* label) {
    ui_button_style(row, height, col_start, col_end, icon, icon_color, label, 1, 0);
}

void ui_button_cols(int row, int height, int col_start, int col_end, int icon,
                    UiColor icon_color, const char* label) {
    ui_button_style(row, height, col_start, col_end, icon, icon_color, label, 0, 0);
}

static void ui_button_style(int row, int height, int col_start, int col_end, int icon,
                            UiColor icon_color, const char* label, int left_align,
                            int glass) {
    if (height < 2) height = 2;
    int row_end = row + height - 1;
    int inner = col_end - col_start - 1;
    int stacked = !glass && height >= 4;
    int mid = (height - 2) / 2;
    UiColor frame = glass ? UI_GLASS : UI_DIM;

    ui_color(frame);
    printf("\x1b[%d;%dH%c", row + 1, col_start + 1, ICON_CORNER_TL);
    for (int c = 0; c < inner; c++) iprintf("%c", ICON_HLINE_TOP);
    iprintf("%c", ICON_CORNER_TR);

    /* glass layout: highlight band on top, dark edge at the bottom, the
     * label floats on the plain background between them */
    int n = height - 2;
    int content_k = glass ? (n >= 2 ? 1 : 0) : 0;

    for (int r = row + 1; r < row_end; r++) {
        int k = r - (row + 1);
        ui_color(frame);
        printf("\x1b[%d;%dH%c", r + 1, col_start + 1, ICON_VLINE);
        if (glass) {
            if (k == content_k) {
                if (left_align) {
                    ui_print_left(r, col_start + 1, inner, icon, icon_color, label);
                } else {
                    ui_print_centered(r, col_start + 1, inner, icon, icon_color, label);
                }
            } else {
                char fill = (k == 0) ? ICON_GLASS_TOP
                          : (k == n - 1) ? ICON_GLASS_BOT
                          : ICON_GLASS_MID;
                ui_color(UI_GLASS);
                printf("\x1b[%d;%dH", r + 1, col_start + 2);
                for (int c = 0; c < inner; c++) iprintf("%c", fill);
            }
        } else if (stacked) {
            if (icon >= 0 && k == mid - 1) {
                ui_print_icon_centered(r, col_start + 1, inner, icon, icon_color);
            } else if (k == mid) {
                ui_print_text_centered(r, col_start + 1, inner, label);
            } else {
                for (int c = 0; c < inner; c++) iprintf(" ");
            }
        } else if (k == 0) {
            if (left_align) {
                ui_print_left(r, col_start + 1, inner, icon, icon_color, label);
            } else {
                ui_print_centered(r, col_start + 1, inner, icon, icon_color, label);
            }
        } else {
            for (int c = 0; c < inner; c++) iprintf(" ");
        }
        ui_color(frame);
        printf("\x1b[%d;%dH%c", r + 1, col_end + 1, ICON_VLINE);
    }

    ui_color(frame);
    printf("\x1b[%d;%dH%c", row_end + 1, col_start + 1, ICON_CORNER_BL);
    for (int c = 0; c < inner; c++) iprintf("%c", ICON_HLINE_BOT);
    iprintf("%c", ICON_CORNER_BR);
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
