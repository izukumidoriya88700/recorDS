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

/* ---- bitmap glass buttons -------------------------------------------
 * Buttons are drawn as real per-pixel images on an 8bpp bitmap layer
 * (BG2) of each engine, behind the text console (BG0).  Tile color 0 is
 * transparent on the DS, so the console text (labels, icons) floats on
 * top of the glass.  Bitmap pixel 0 is transparent too, so only the
 * button shapes cover the dark backdrop. */

#define BMP_W 256
#define BMP_H 192
#define BMP_SIZE (256 * 256)

/* glass shading palette entries (free slots of the palette: the console
 * only uses entry 0 (backdrop) and entry 15 of each 16-color bank) */
#define GLASS_BORDER 1 /* ice rim                  */
#define GLASS_SPEC 2   /* specular gloss (reflet)  */
#define GLASS_LIGHT 3  /* light body               */
#define GLASS_MID 4    /* mid body                 */
#define GLASS_DARK 5   /* dark body                */
#define GLASS_DEEP 6   /* deep bottom shade        */

static u8* bmp_gfx[2]; /* [0] main engine (top), [1] sub engine (bottom) */
static int cur_scr;    /* currently selected screen (0 top / 1 bottom)   */

static int isqrt_small(int v) {
    int s = 0;
    while ((s + 1) * (s + 1) <= v) s++;
    return s;
}

/* draws one rounded glass button into the current engine's bitmap layer:
 * ice rim, bright specular band on top with a diagonal reflection,
 * soft vertical gradient, darker body and a light bottom glow */
static void glass_rect(int x0, int y0, int w, int h) {
    u8* bmp = bmp_gfx[cur_scr];
    if (!bmp || w < 16 || h < 16) return;
    int x1 = x0 + w - 1;
    int y1 = y0 + h - 1;
    int r = 6;
    if (h / 2 < r) r = h / 2;
    if (w / 2 < r) r = w / 2;

    for (int y = y0; y <= y1; y++) {
        int ry = y - y0;
        int dy = (ry <= h - 1 - ry) ? ry : (h - 1 - ry);
        int inset = 0;
        if (dy < r) {
            int dyc = r - dy;
            inset = r - isqrt_small(r * r - dyc * dyc);
        }
        int xs = x0 + inset;
        int xe = x1 - inset;
        for (int x = xs; x <= xe; x++) {
            u8 c;
            if (y == y0 || y == y1 || x == xs || x == xe) {
                c = GLASS_BORDER;          /* ice rim all around */
            } else if (ry <= 2) {
                c = GLASS_SPEC;            /* specular top line  */
            } else if (ry <= h * 2 / 5) {
                c = GLASS_LIGHT;
            } else if (ry <= h * 3 / 5) {
                c = GLASS_MID;
            } else if (ry <= h - 3) {
                c = GLASS_DARK;
            } else {
                c = GLASS_LIGHT;           /* bottom inner glow  */
            }
            /* slanted reflection streak in the upper half */
            if ((c == GLASS_LIGHT || c == GLASS_MID) && ry < h / 2) {
                int slant = (x - x0) + ry * 3;
                if (slant >= w * 2 / 5 && slant < w * 11 / 20) c = GLASS_SPEC;
            }
            bmp[y * BMP_W + x] = c;
        }
    }
}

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
    /* glass button shading, used by the bitmap layer (BG2) */
    pal[1] = RGB15(22, 27, 31);  /* ice rim                    */
    pal[2] = RGB15(29, 31, 31);  /* specular gloss (reflet)    */
    pal[3] = RGB15(14, 19, 30);  /* light body                 */
    pal[4] = RGB15(7, 11, 22);   /* mid body                   */
    pal[5] = RGB15(4, 6, 15);    /* dark body                  */
    pal[6] = RGB15(2, 3, 9);     /* deep bottom shade          */
}

void ui_init(void) {
    /* mode 5: text layers on BG0 + 8bpp bitmap layer on BG2 (glass) */
    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_5_2D);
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

    /* bitmap layer on BG2 of each engine, behind the text console (BG0);
     * mapBase 1 = bitmap data 16KB into VRAM (console tiles + map live
     * in the first 16KB) */
    int bg_top = bgInit(2, BgType_Bmp8, BgSize_B8_256x256, 1, 0);
    bmp_gfx[0] = (u8*)bgGetGfxPtr(bg_top);
    int bg_bot = bgInitSub(2, BgType_Bmp8, BgSize_B8_256x256, 1, 0);
    bmp_gfx[1] = (u8*)bgGetGfxPtr(bg_bot);
    if (bmp_gfx[0]) memset(bmp_gfx[0], 0, BMP_SIZE);
    if (bmp_gfx[1]) memset(bmp_gfx[1], 0, BMP_SIZE);
    cur_scr = 0;
}

void ui_use_top(void) {
    consoleSelect(&top_console);
    cur_scr = 0;
}

void ui_use_bottom(void) {
    consoleSelect(&bottom_console);
    cur_scr = 1;
}

void ui_clear(void) {
    printf("\x1b[2J");
    if (bmp_gfx[cur_scr]) memset(bmp_gfx[cur_scr], 0, BMP_SIZE);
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
    ui_button_style(row, height, 1, 30, icon, icon_color, label, 1, 1);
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

    /* glass buttons: real bitmap image on the BG2 layer + console text
     * floating on top (labels follow the selected language) */
    if (glass) {
        glass_rect(col_start * 8, row * 8,
                   (col_end - col_start + 1) * 8, height * 8);
        int n = height - 2;
        int content_k = n >= 2 ? 1 : 0;
        int r = row + 1 + content_k;
        if (left_align) {
            ui_print_left(r, col_start + 1, inner, icon, icon_color, label);
        } else {
            ui_print_centered(r, col_start + 1, inner, icon, icon_color, label);
        }
        return;
    }

    UiColor frame = UI_DIM;

    ui_color(frame);
    printf("\x1b[%d;%dH%c", row + 1, col_start + 1, ICON_CORNER_TL);
    for (int c = 0; c < inner; c++) iprintf("%c", ICON_HLINE_TOP);
    iprintf("%c", ICON_CORNER_TR);

    for (int r = row + 1; r < row_end; r++) {
        int k = r - (row + 1);
        ui_color(frame);
        printf("\x1b[%d;%dH%c", r + 1, col_start + 1, ICON_VLINE);
        if (stacked) {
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
