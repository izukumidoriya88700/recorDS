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

#define THEME_BG RGB15(3, 3, 3)  /* mockup background #1E1E1E */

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
 * only uses entry 0 (backdrop) and entry 15 of each 16-color bank).
 * Photo style: dark gray glass, light rim, subtle top-dark/bottom-light
 * gradient. */
#define GLASS_RIM 1    /* light gray rim            */
#define GLASS_TOP 2    /* darker top interior       */
#define GLASS_MID 3    /* body                      */
#define GLASS_BOT 4    /* lighter bottom interior   */
#define GLASS_WHITE 29 /* specular white (icons)    */
/* glossy icon shades: 4 hues x 3 gradient steps (light/mid/dark) */
#define HUE_RED 17
#define HUE_BLUE 20
#define HUE_YELLOW 23
#define HUE_GREEN 26

static u8* bmp_gfx[2]; /* [0] main engine (top), [1] sub engine (bottom) */
static int cur_scr;    /* currently selected screen (0 top / 1 bottom)   */

static int isqrt_small(int v) {
    int s = 0;
    while ((s + 1) * (s + 1) <= v) s++;
    return s;
}

/* draws one rounded glass button into the current engine's bitmap layer,
 * following the mockup photo: light gray rim, interior slightly darker on
 * top and lighter at the bottom (subtle dark glass) */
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
        u8 body;
        if (ry <= h / 4) {
            body = GLASS_TOP;
        } else if (ry <= h * 3 / 4) {
            body = GLASS_MID;
        } else {
            body = GLASS_BOT;
        }
        for (int x = xs; x <= xe; x++) {
            bmp[y * BMP_W + x] =
                (y == y0 || y == y1 || x == xs || x == xe) ? GLASS_RIM : body;
        }
    }
}

/* ---- glossy bitmap icons (16x16, drawn on the glass layer) ----------- */

static void bmp_px8(int x, int y, u8 c) {
    if (x < 0 || x >= BMP_W || y < 0 || y >= BMP_H) return;
    bmp_gfx[cur_scr][y * BMP_W + x] = c;
}

/* hue of an icon from its console color (base palette entry) */
static int icon_hue(UiColor c) {
    switch (c) {
        case UI_RED:
        case UI_BRIGHT_RED:
            return HUE_RED;
        case UI_YELLOW:
        case UI_BRIGHT_YELLOW:
            return HUE_YELLOW;
        case UI_GREEN:
        case UI_BRIGHT_GREEN:
            return HUE_GREEN;
        default:
            return HUE_BLUE;
    }
}

/* rounded-rectangle membership test */
static int in_rrect(int x, int y, int rx0, int ry0, int rw, int rh, int r) {
    if (x < rx0 || x >= rx0 + rw || y < ry0 || y >= ry0 + rh) return 0;
    int cx = x - rx0;
    int cy = y - ry0;
    int nx = (cx < rw - 1 - cx) ? cx : (rw - 1 - cx);
    int ny = (cy < rh - 1 - cy) ? cy : (rh - 1 - cy);
    if (nx < r && ny < r && (r - nx) * (r - nx) + (r - ny) * (r - ny) > r * r)
        return 0;
    return 1;
}

/* shade by vertical position inside a 16px icon: light top, dark bottom */
static u8 icon_shade(int y, int base) {
    if (y < 5) return (u8)base;
    if (y < 11) return (u8)(base + 1);
    return (u8)(base + 2);
}

/* glossy ball (record dot) */
static void icon_ball(int x0, int y0, int base) {
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int fx = x * 2 - 15;
            int fy = y * 2 - 15;
            if (fx * fx + fy * fy > 225) continue;
            u8 c;
            if (fx + fy < -12) {
                c = (u8)base;              /* lit top-left        */
            } else if (fx + fy < 10) {
                c = (u8)(base + 1);
            } else {
                c = (u8)(base + 2);        /* shaded bottom-right */
            }
            int sx = fx + 8;
            int sy = fy + 10;
            if (sx * sx + sy * sy <= 18) c = GLASS_WHITE;  /* shine */
            bmp_px8(x0 + x, y0 + y, c);
        }
    }
}

/* glossy rounded square; with_mic adds the white microphone of the
 * mockup's recordings icon */
static void icon_square(int x0, int y0, int base, int with_mic) {
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            if (!in_rrect(x, y, 0, 0, 16, 16, 4)) continue;
            u8 c = icon_shade(y, base);
            int sx = x - 2;
            int sy = y - 2;
            if (sx * sx + sy * sy <= 4) c = GLASS_WHITE;   /* corner shine */
            bmp_px8(x0 + x, y0 + y, c);
        }
    }
    if (!with_mic) return;
    /* white microphone: capsule, stem, base arc */
    for (int y = 3; y <= 8; y++)
        for (int x = 6; x <= 9; x++)
            if (in_rrect(x, y, 6, 3, 4, 6, 1)) bmp_px8(x0 + x, y0 + y, GLASS_WHITE);
    for (int y = 9; y <= 10; y++) {
        bmp_px8(x0 + 7, y0 + y, GLASS_WHITE);
        bmp_px8(x0 + 8, y0 + y, GLASS_WHITE);
    }
    for (int x = 5; x <= 10; x++) bmp_px8(x0 + x, y0 + 11, GLASS_WHITE);
    bmp_px8(x0 + 5, y0 + 10, GLASS_WHITE);
    bmp_px8(x0 + 10, y0 + 10, GLASS_WHITE);
}

/* glossy gear (settings) with a transparent center hole */
static void icon_gear(int x0, int y0, int base) {
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int fx = x * 2 - 15;
            int fy = y * 2 - 15;
            int solid = (fx * fx + fy * fy <= 144);           /* body    */
            /* 8 teeth: axis-aligned + diagonal blocks */
            if (in_rrect(x, y, 7, 0, 2, 3, 1) || in_rrect(x, y, 7, 13, 2, 3, 1) ||
                in_rrect(x, y, 0, 7, 3, 2, 1) || in_rrect(x, y, 13, 7, 3, 2, 1) ||
                in_rrect(x, y, 2, 2, 3, 3, 1) || in_rrect(x, y, 11, 2, 3, 3, 1) ||
                in_rrect(x, y, 2, 11, 3, 3, 1) || in_rrect(x, y, 11, 11, 3, 3, 1))
                solid = 1;
            if (fx * fx + fy * fy <= 16) solid = 0;           /* hole    */
            if (!solid) continue;
            u8 c = icon_shade(y, base);
            int sx = fx + 7;
            int sy = fy + 8;
            if (sx * sx + sy * sy <= 10) c = GLASS_WHITE;     /* shine   */
            bmp_px8(x0 + x, y0 + y, c);
        }
    }
}

/* glossy pause bars */
static void icon_pause(int x0, int y0, int base) {
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            if (!in_rrect(x, y, 3, 2, 4, 12, 2) &&
                !in_rrect(x, y, 9, 2, 4, 12, 2)) continue;
            u8 c = icon_shade(y, base);
            if (y == 2 || y == 3) c = (u8)base;
            if (y == 2 && (x == 4 || x == 10)) c = GLASS_WHITE;
            bmp_px8(x0 + x, y0 + y, c);
        }
    }
}

/* glossy play triangle */
static void icon_play(int x0, int y0, int base) {
    for (int y = 2; y <= 13; y++) {
        int d = (y * 2 - 15);
        if (d < 0) d = -d;
        int ext = 10 - (d * 9) / 13;
        if (ext < 1) ext = 1;
        for (int x = 3; x <= 3 + ext && x < 16; x++) {
            u8 c = icon_shade(y, base);
            if (y <= 4 && x <= 6) c = (u8)base;
            if (y == 3 && x == 4) c = GLASS_WHITE;
            bmp_px8(x0 + x, y0 + y, c);
        }
    }
}

/* draws the bitmap version of a console icon on the glass layer */
static void glass_icon(int icon, int x, int y, UiColor color) {
    int base = icon_hue(color);
    switch (icon) {
        case ICON_DOT_BIG:
        case ICON_DOT_MED:
            icon_ball(x, y, base);
            break;
        case ICON_STOP:
            icon_square(x, y, base, 0);
            break;
        case ICON_MIC:
            icon_square(x, y, base, 1);
            break;
        case ICON_GEAR:
            icon_gear(x, y, base);
            break;
        case ICON_PAUSE:
            icon_pause(x, y, base);
            break;
        case ICON_PLAY:
            icon_play(x, y, base);
            break;
        default:
            break;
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
    /* photo-style glass (bitmap layer): dark gray, light rim, subtle
     * top-dark/bottom-light gradient */
    pal[GLASS_RIM] = RGB15(6, 6, 6);
    pal[GLASS_TOP] = RGB15(3, 3, 3);
    pal[GLASS_MID] = RGB15(4, 4, 4);
    pal[GLASS_BOT] = RGB15(5, 5, 5);
    pal[GLASS_WHITE] = RGB15(31, 31, 31);
    /* glossy icon hues: light / mid / dark */
    pal[HUE_RED + 0] = RGB15(31, 12, 12);
    pal[HUE_RED + 1] = RGB15(29, 4, 6);
    pal[HUE_RED + 2] = RGB15(20, 1, 3);
    pal[HUE_BLUE + 0] = RGB15(12, 23, 31);
    pal[HUE_BLUE + 1] = RGB15(4, 15, 27);
    pal[HUE_BLUE + 2] = RGB15(1, 8, 18);
    pal[HUE_YELLOW + 0] = RGB15(31, 28, 10);
    pal[HUE_YELLOW + 1] = RGB15(28, 20, 3);
    pal[HUE_YELLOW + 2] = RGB15(19, 12, 1);
    pal[HUE_GREEN + 0] = RGB15(12, 30, 14);
    pal[HUE_GREEN + 1] = RGB15(5, 25, 9);
    pal[HUE_GREEN + 2] = RGB15(1, 16, 5);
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

static int ui_print_left(int row, int col_start, int inner, int icon,
                          UiColor icon_color, const char* label, int glass) {
    int len = (int)strlen(label);
    int used = 2 + (icon >= 0 ? (glass ? 3 : 2) : 0) + len;
    printf("\x1b[%d;%dH", row + 1, col_start + 1);
    iprintf("  ");
    int icon_px = -1;
    if (icon >= 0) {
        icon_px = (col_start + 2) * 8;  /* pixel x where the icon is drawn */
        if (glass) {
            iprintf("   ");             /* 16px bitmap icon + gap */
        } else {
            printf("\x1b[%dm%c ", icon_color, icon);
        }
    }
    printf("\x1b[%dm%s", UI_LABEL, label);
    for (int i = used; i < inner; i++) iprintf(" ");
    return icon_px;
}

static int ui_print_centered(int row, int col_start, int inner, int icon,
                              UiColor icon_color, const char* label, int glass) {
    int len = (int)strlen(label);
    int total = len + (icon >= 0 ? (glass ? 3 : 2) : 0);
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
    int icon_px = -1;
    if (icon >= 0) {
        icon_px = (col_start + pad) * 8;  /* pixel x where the icon is drawn */
        if (glass) {
            iprintf("   ");               /* 16px bitmap icon + gap */
        } else {
            printf("\x1b[%dm%c ", icon_color, icon);
        }
    }
    printf("\x1b[%dm%s", UI_LABEL, label);
    for (int i = 0; i < right; i++) iprintf(" ");
    return icon_px;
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

    /* glass buttons: bitmap image on the BG2 layer + glossy bitmap icon,
     * console label floating on top (follows the selected language) */
    if (glass) {
        glass_rect(col_start * 8, row * 8,
                   (col_end - col_start + 1) * 8, height * 8);
        int n = height - 2;
        int content_k = n >= 2 ? 1 : 0;
        int r = row + 1 + content_k;
        int icon_px = -1;
        if (left_align) {
            icon_px = ui_print_left(r, col_start + 1, inner, icon, icon_color,
                                    label, 1);
        } else {
            icon_px = ui_print_centered(r, col_start + 1, inner, icon,
                                        icon_color, label, 1);
        }
        if (icon >= 0 && icon_px >= 0) {
            glass_icon(icon, icon_px, r * 8 - 4, icon_color);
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
                ui_print_left(r, col_start + 1, inner, icon, icon_color, label, 0);
            } else {
                ui_print_centered(r, col_start + 1, inner, icon, icon_color,
                                  label, 0);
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
