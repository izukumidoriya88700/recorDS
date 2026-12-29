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

#define THEME_BG_DEFAULT RGB15(3, 3, 3)  /* dark theme background */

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
 * 40 gradient steps so every color is one pixel tall on the tallest
 * buttons (1px per color = soft gradient). Light top -> dark bottom. */
#define GLASS_STEPS 40
#define GLASS_WHITE 145 /* specular white (icons, bank 9)           */
#define SWATCH_DARK 150 /* fixed near-black slot for the dark swatch */

/* palette slot of gradient step i (skips console-reserved entries 47/48) */
static u8 grad_slot(int i) {
    if (i < 14) return (u8)(33 + i);        /* bank 2 */
    if (i < 28) return (u8)(49 + i - 14);   /* bank 3 */
    return (u8)(65 + i - 28);               /* bank 4 */
}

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
        u8 c;
        if (y == y0) {
            c = grad_slot(0);                        /* light top rim    */
        } else if (y == y1) {
            c = grad_slot(GLASS_STEPS - 1);          /* dark bottom rim  */
        } else {
            /* one gradient color per pixel: 38 body steps spread over
             * the interior rows, rim rows use the extreme steps */
            int hb = h - 2;
            int ryi = ry - 1;
            int idx = 1 + (ryi * (GLASS_STEPS - 3)) / (hb - 1);
            c = grad_slot(idx);
        }
        for (int x = xs; x <= xe; x++) {
            bmp[y * BMP_W + x] = c;
        }
    }
}

/* ---- glossy bitmap icons (16x16, drawn on the glass layer) ----------- */

static void bmp_px8(int x, int y, u8 c) {
    if (x < 0 || x >= BMP_W || y < 0 || y >= BMP_H) return;
    bmp_gfx[cur_scr][y * BMP_W + x] = c;
}

/* 14 gradient steps per hue (one per icon row): red, blue, yellow,
 * green — light -> dark */
static const u8* hue_table(UiColor c) {
    static const u8 red[14] =
        {81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94};
    static const u8 blue[14] =
        {97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110};
    static const u8 yellow[14] =
        {113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126};
    static const u8 green[14] =
        {129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142};
    static const u8 magenta[14] =
        {161, 162, 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174};
    switch (c) {
        case UI_RED:
        case UI_BRIGHT_RED:
            return red;
        case UI_YELLOW:
        case UI_BRIGHT_YELLOW:
            return yellow;
        case UI_GREEN:
        case UI_BRIGHT_GREEN:
            return green;
        case UI_MAGENTA:
        case UI_BRIGHT_MAGENTA:
            return magenta;
        default:
            return blue;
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

/* vertical gradient index 0..13 (one color per icon row), aero style:
 * light top segment, slightly harder step at the glass horizon, dark
 * bottom segment */
static int icon_band(int y) {
    if (y <= 6) return (y * 5) / 6;          /* 0..5   light segment */
    return 6 + ((y - 7) * 7) / 8;            /* 6..13  dark segment  */
}

/* classic aero sheen: a 2px diagonal reflection streak in the
 * upper-left quadrant of an icon (starting at diagonal s0) */
static int in_sheen(int x, int y, int s0) {
    int s = x + y;
    return x >= 1 && y >= 1 && x <= 10 && y <= 10 &&
           (s == s0 || s == s0 + 1);
}

/* glossy ball (record dot): diagonal shading + smooth crescent
 * highlight along the upper-left edge (no blocky shine) */
static void icon_ball(int x0, int y0, const u8* sh) {
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int fx = x * 2 - 15;
            int fy = y * 2 - 15;
            int d2 = fx * fx + fy * fy;
            if (d2 > 225) continue;
            u8 c;
            if (d2 >= 100 && d2 <= 168 && fx <= -1 && fy <= -1)
                c = GLASS_WHITE;               /* crescent highlight */
            else {
                int d = fx + fy + 30;          /* 0 (top-left) .. 60 */
                int idx = (d * 13) / 60;       /* 0..13 */
                if (idx > 13) idx = 13;
                c = sh[idx];
            }
            bmp_px8(x0 + x, y0 + y, c);
        }
    }
}

/* glossy rounded square (aero glass tile); with_mic adds a clean light
 * microphone on a darker background (user's reference image: white
 * capsule with dark grille on a deep blue tile) */
static void icon_square(int x0, int y0, const u8* sh, int with_mic) {
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            if (!in_rrect(x, y, 0, 0, 16, 16, 5)) continue;
            /* mic tile: use only the dark half of the gradient so the
             * background stays clearly darker than the other icons */
            bmp_px8(x0 + x, y0 + y,
                    with_mic ? sh[5 + (icon_band(y) * 8) / 13] : sh[icon_band(y)]);
        }
    }
    /* aero sheen: diagonal reflection in the upper-left */
    for (int y = 1; y <= 10; y++)
        for (int x = 1; x <= 10; x++)
            if (in_sheen(x, y, 6) && in_rrect(x, y, 0, 0, 16, 16, 5))
                bmp_px8(x0 + x, y0 + y, GLASS_WHITE);
    if (!with_mic) return;
    /* classic vocal microphone: white capsule with dark grille lines,
     * taper ring, stem, wider base */
    for (int y = 1; y <= 9; y++)                           /* capsule */
        for (int x = 5; x <= 10; x++)
            if (in_rrect(x, y, 5, 1, 6, 9, 3))
                bmp_px8(x0 + x, y0 + y, (y <= 5) ? GLASS_WHITE : sh[1]);
    for (int gx = 5; gx <= 10; gx++) {                     /* grille lines */
        bmp_px8(x0 + gx, y0 + 3, sh[10]);
        bmp_px8(x0 + gx, y0 + 5, sh[10]);
        bmp_px8(x0 + gx, y0 + 7, sh[10]);
    }
    for (int x = 5; x <= 10; x++)                          /* taper ring */
        bmp_px8(x0 + x, y0 + 10, sh[1]);
    for (int x = 6; x <= 9; x++)
        bmp_px8(x0 + x, y0 + 11, sh[2]);
    for (int y = 12; y <= 13; y++) {                       /* stem */
        bmp_px8(x0 + 7, y0 + y, GLASS_WHITE);
        bmp_px8(x0 + 8, y0 + y, GLASS_WHITE);
    }
    for (int x = 4; x <= 11; x++)                          /* base */
        bmp_px8(x0 + x, y0 + 14, GLASS_WHITE);
}

/* glossy gear (settings) with a transparent center hole */
static void icon_gear(int x0, int y0, const u8* sh) {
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
            bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
        }
    }
    /* aero sheen on the upper-left of the gear body */
    for (int y = 1; y <= 10; y++) {
        for (int x = 1; x <= 10; x++) {
            if (!in_sheen(x, y, 8)) continue;
            int fx = x * 2 - 15;
            int fy = y * 2 - 15;
            if (fx * fx + fy * fy > 144) continue;        /* body only */
            if (fx * fx + fy * fy <= 16) continue;        /* not hole  */
            bmp_px8(x0 + x, y0 + y, GLASS_WHITE);
        }
    }
}

/* glossy close X */
static void icon_x(int x0, int y0, const u8* sh) {
    for (int y = 2; y <= 13; y++) {
        for (int x = 2; x <= 13; x++) {
            int d1 = x - y;
            int d2 = x + y - 15;
            if (d1 >= -1 && d1 <= 1) {
                bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
            } else if (d2 >= -1 && d2 <= 1) {
                bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
            }
        }
    }
}

/* glossy back arrow (pointing left) */
static void icon_back(int x0, int y0, const u8* sh) {
    for (int y = 6; y <= 9; y++)                           /* shaft */
        for (int x = 6; x <= 13; x++)
            bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
    for (int i = 0; i <= 3; i++) {                         /* head */
        int half = i;
        for (int y = 7 - half; y <= 7 + half; y++)
            bmp_px8(x0 + 3 + i, y0 + y, sh[icon_band(y)]);
    }
    bmp_px8(x0 + 4, y0 + 5, GLASS_WHITE);                  /* shine */
}

/* glossy next arrow (pointing right) */
static void icon_next(int x0, int y0, const u8* sh) {
    for (int y = 6; y <= 9; y++)                           /* shaft */
        for (int x = 2; x <= 9; x++)
            bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
    for (int i = 0; i <= 3; i++) {                         /* head */
        int half = i;
        for (int y = 7 - half; y <= 7 + half; y++)
            bmp_px8(x0 + 12 - i, y0 + y, sh[icon_band(y)]);
    }
    bmp_px8(x0 + 11, y0 + 5, GLASS_WHITE);                 /* shine */
}

/* glossy pause bars */
static void icon_pause(int x0, int y0, const u8* sh) {
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            if (!in_rrect(x, y, 3, 2, 4, 12, 2) &&
                !in_rrect(x, y, 9, 2, 4, 12, 2)) continue;
            u8 c = sh[icon_band(y)];
            if (y <= 3) c = sh[0];
            int lx = (x < 8) ? x - 3 : x - 9;      /* bar-local x */
            int ly = y - 2;                        /* bar-local y */
            if (ly >= 0 && lx >= 0 && lx + ly >= 3 && lx + ly <= 4)
                c = GLASS_WHITE;                   /* small sheen */
            bmp_px8(x0 + x, y0 + y, c);
        }
    }
}

/* glossy play triangle */
static void icon_play(int x0, int y0, const u8* sh) {
    for (int y = 2; y <= 13; y++) {
        int d = (y * 2 - 15);
        if (d < 0) d = -d;
        int ext = 10 - (d * 9) / 13;
        if (ext < 1) ext = 1;
        for (int x = 3; x <= 3 + ext && x < 16; x++) {
            u8 c = sh[icon_band(y)];
            if (y <= 4 && x <= 6) c = sh[0];
            if (x + y >= 7 && x + y <= 8 && x <= 6 && y <= 5)
                c = GLASS_WHITE;                   /* small sheen */
            bmp_px8(x0 + x, y0 + y, c);
        }
    }
}

/* glossy music note (head + stem + flag) */
static void icon_note(int x0, int y0, const u8* sh) {
    for (int y = 8; y <= 14; y++) {                        /* head */
        for (int x = 2; x <= 8; x++) {
            int ex = (x - 5) * 3;
            int ey = (y - 11) * 4;
            if (ex * ex + ey * ey <= 36) bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
        }
    }
    for (int y = 2; y <= 11; y++) {                        /* stem */
        bmp_px8(x0 + 8, y0 + y, sh[icon_band(y)]);
        if (y >= 4) bmp_px8(x0 + 9, y0 + y, sh[icon_band(y)]);
    }
    bmp_px8(x0 + 10, y0 + 2, sh[icon_band(3)]);            /* flag */
    bmp_px8(x0 + 11, y0 + 3, sh[icon_band(4)]);
    bmp_px8(x0 + 11, y0 + 4, sh[icon_band(5)]);
    bmp_px8(x0 + 10, y0 + 5, sh[icon_band(6)]);
}

/* glossy speaker (driver box + cone) */
static void icon_speaker(int x0, int y0, const u8* sh) {
    for (int y = 6; y <= 9; y++)                           /* box */
        for (int x = 2; x <= 5; x++)
            bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
    for (int y = 3; y <= 12; y++) {                        /* cone */
        int half = (y <= 7) ? (y - 3) : (12 - y);
        for (int x = 6; x <= 6 + half && x <= 12; x++)
            bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
    }
}

/* glossy pencil (thick diagonal body + tip) */
static void icon_pencil(int x0, int y0, const u8* sh) {
    for (int i = 0; i <= 8; i++) {                         /* body */
        int x = 4 + i;
        int y = 11 - i;
        bmp_px8(x0 + x,     y0 + y,     sh[icon_band(y)]);
        bmp_px8(x0 + x + 1, y0 + y,     sh[icon_band(y)]);
        bmp_px8(x0 + x,     y0 + y + 1, sh[icon_band(y + 1)]);
        bmp_px8(x0 + x + 1, y0 + y + 1, sh[icon_band(y + 1)]);
    }
    bmp_px8(x0 + 3, y0 + 12, sh[icon_band(12)]);           /* body start  */
    bmp_px8(x0 + 3, y0 + 13, GLASS_WHITE);                 /* wood tip    */
    bmp_px8(x0 + 4, y0 + 13, GLASS_WHITE);
    bmp_px8(x0 + 3, y0 + 14, GLASS_WHITE);
    bmp_px8(x0 + 2, y0 + 14, sh[13]);                      /* graphite    */
    bmp_px8(x0 + 12, y0 + 2, sh[icon_band(2)]);            /* eraser end  */
    bmp_px8(x0 + 13, y0 + 2, sh[icon_band(2)]);
    bmp_px8(x0 + 13, y0 + 3, sh[icon_band(3)]);
    bmp_px8(x0 + 14, y0 + 3, sh[icon_band(3)]);
}

/* glossy speech bubble */
static void icon_bubble(int x0, int y0, const u8* sh) {
    for (int y = 2; y <= 10; y++)
        for (int x = 2; x <= 13; x++)
            if (in_rrect(x, y, 2, 2, 12, 9, 3))
                bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
    bmp_px8(x0 + 5, y0 + 11, sh[icon_band(10)]);           /* tail */
    bmp_px8(x0 + 6, y0 + 12, sh[icon_band(11)]);
    bmp_px8(x0 + 7, y0 + 11, sh[icon_band(10)]);
    for (int x = 4; x <= 11; x++)                          /* text lines */
        bmp_px8(x0 + x, y0 + 5, sh[13]);
    for (int x = 4; x <= 9; x++)
        bmp_px8(x0 + x, y0 + 8, sh[13]);
}

/* glossy trash bin (delete) */
static void icon_trash(int x0, int y0, const u8* sh) {
    for (int x = 3; x <= 12; x++)                          /* lid */
        bmp_px8(x0 + x, y0 + 4, sh[icon_band(4)]);
    for (int x = 6; x <= 9; x++)                           /* handle */
        bmp_px8(x0 + x, y0 + 3, sh[icon_band(3)]);
    for (int y = 5; y <= 13; y++) {                        /* body */
        int inset = (y == 5 || y == 13) ? 1 : 0;
        for (int x = 4 + inset; x <= 11 - inset; x++)
            bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
    }
    for (int y = 6; y <= 12; y++) {                        /* slats */
        bmp_px8(x0 + 6, y0 + y, sh[12]);
        bmp_px8(x0 + 9, y0 + y, sh[12]);
    }
}

/* glossy up arrow (shift) */
static void icon_up(int x0, int y0, const u8* sh) {
    for (int y = 3; y <= 6; y++) {                     /* head */
        int half = y - 3;
        for (int x = 7 - half; x <= 8 + half; x++)
            bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
    }
    for (int y = 7; y <= 13; y++) {                    /* shaft */
        for (int x = 7; x <= 8; x++)
            bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
    }
    bmp_px8(x0 + 6, y0 + 5, GLASS_WHITE);              /* small sheen */
    bmp_px8(x0 + 7, y0 + 5, GLASS_WHITE);
}

/* glossy checkmark (ok) */
static void icon_check(int x0, int y0, const u8* sh) {
    for (int i = 0; i <= 4; i++) {                     /* short arm    */
        int y = 8 + i;
        bmp_px8(x0 + 3 + i, y0 + y, sh[icon_band(y)]);
        bmp_px8(x0 + 4 + i, y0 + y, sh[icon_band(y)]);
        bmp_px8(x0 + 3 + i, y0 + y + 1, sh[icon_band(y + 1)]);
        bmp_px8(x0 + 4 + i, y0 + y + 1, sh[icon_band(y + 1)]);
    }
    for (int i = 0; i <= 8; i++) {                     /* long arm     */
        int x = 7 + (i * 6 + 4) / 8;                   /* 7..13        */
        int y = 12 - i;
        if (y < 0) break;
        bmp_px8(x0 + x, y0 + y, sh[icon_band(y)]);
        bmp_px8(x0 + x + 1, y0 + y, sh[icon_band(y)]);
        bmp_px8(x0 + x, y0 + y + 1, sh[icon_band(y + 1)]);
        bmp_px8(x0 + x + 1, y0 + y + 1, sh[icon_band(y + 1)]);
    }
    bmp_px8(x0 + 3, y0 + 8, GLASS_WHITE);              /* small sheen  */
    bmp_px8(x0 + 4, y0 + 9, GLASS_WHITE);
}

/* draws the bitmap version of a console icon on the glass layer */
static void glass_icon(int icon, int x, int y, UiColor color) {
    const u8* sh = hue_table(color);
    switch (icon) {
        case ICON_DOT_BIG:
        case ICON_DOT_MED:
            icon_ball(x, y, sh);
            break;
        case ICON_STOP:
            icon_square(x, y, sh, 0);
            break;
        case ICON_MIC:
            icon_square(x, y, sh, 1);
            break;
        case ICON_GEAR:
            icon_gear(x, y, sh);
            break;
        case ICON_PAUSE:
            icon_pause(x, y, sh);
            break;
        case ICON_PLAY:
            icon_play(x, y, sh);
            break;
        case ICON_CLOSE:
            icon_x(x, y, sh);
            break;
        case ICON_BACK:
            icon_back(x, y, sh);
            break;
        case ICON_NEXT:
            icon_next(x, y, sh);
            break;
        case ICON_NOTE:
            icon_note(x, y, sh);
            break;
        case ICON_SPEAKER:
            icon_speaker(x, y, sh);
            break;
        case ICON_PENCIL:
            icon_pencil(x, y, sh);
            break;
        case ICON_BUBBLE:
            icon_bubble(x, y, sh);
            break;
        case ICON_TRASH:
            icon_trash(x, y, sh);
            break;
        case ICON_UP:
            icon_up(x, y, sh);
            break;
        case ICON_CHECK:
            icon_check(x, y, sh);
            break;
        default:
            break;
    }
}

/* draws a glossy bitmap icon at an arbitrary pixel position of the
 * current screen (used for status marks like the green "ready" dot on
 * the top screen) */
void ui_glass_icon_at(int y, int x, int icon, UiColor color) {
    glass_icon(icon, x, y, color);
}

/* draws a rounded glass tile at an arbitrary pixel position of the
 * current screen (used for the keyboard keys) */
void ui_glass_rect_at(int x, int y, int w, int h) {
    glass_rect(x, y, w, h);
}

/* draws the 7 theme swatches (16x16 rounded color squares) for the
 * settings screen; 'current' gets a white selection ring */
void ui_theme_squares(int x0, int y0, int current) {
    /* representative palette slot per theme: the first two use fixed
     * slots so they never change with the active theme, the colored
     * themes use mid icon-hue slots matching their background */
    static const int slots[UI_THEME_COUNT] = {
        SWATCH_DARK, GLASS_WHITE, 133, 85, 167, 162, 101
    };
    for (int i = 0; i < UI_THEME_COUNT; i++) {
        int sx = x0 + i * 32;
        u8 c = (u8)slots[i];
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
                if (in_rrect(x, y, 0, 0, 16, 16, 4))
                    bmp_px8(sx + x, y0 + y, c);
        for (int y = 1; y <= 10; y++)               /* tiny sheen */
            for (int x = 1; x <= 10; x++)
                if (in_sheen(x, y, 4) && in_rrect(x, y, 0, 0, 16, 16, 4))
                    bmp_px8(sx + x, y0 + y, GLASS_WHITE);
        if (i == current) {                          /* selection ring */
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++)
                    if (in_rrect(x, y, -1, -1, 18, 18, 5) &&
                        !in_rrect(x, y, 0, 0, 16, 16, 4))
                        bmp_px8(sx + x, y0 + y, GLASS_WHITE);
        }
    }
}


/* draws a glass panel (button background without label) on the current
 * screen — used for the settings rows */
void ui_glass_panel(int row, int height, int col_start, int col_end) {
    glass_rect(col_start * 8, row * 8, (col_end - col_start + 1) * 8,
               height * 8);
}

/* ---- color themes --------------------------------------------------- */

static u16 cur_bg = THEME_BG_DEFAULT;
static int glass_a[3] = { 6, 7, 8 };       /* gradient start (light rim) */
static int glass_b[3] = { 3, 3, 3 };       /* gradient end (= background)*/

/* entry 15 of each palette bank, banks 0..15 in ANSI code order
 * (30-37 -> 0-7, 40-47 -> 8-15, 39 -> 15); refilled by ui_set_theme() */
static u16 theme_text[16] = {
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

/* accents for light/pastel backgrounds: dark text so everything stays
 * readable, hues kept so buttons remain recognizable */
static const u16 text_on_light[16] = {
    RGB15(14, 16, 20),  /* 30  glass border                   */
    RGB15(26, 6, 6),    /* 31  red                        */
    RGB15(4, 20, 9),    /* 32  green                      */
    RGB15(24, 19, 2),   /* 33  yellow                     */
    RGB15(6, 10, 26),   /* 34  blue                       */
    RGB15(22, 6, 21),   /* 35  magenta                    */
    RGB15(2, 17, 21),   /* 36  cyan                       */
    RGB15(9, 10, 13),   /* 37  white    -> soft dark      */
    RGB15(15, 16, 19),  /* 40  dim gray                       */
    RGB15(30, 2, 2),    /* 41  bright red                 */
    RGB15(0, 24, 10),   /* 42  bright green               */
    RGB15(26, 22, 0),   /* 43  bright yellow              */
    RGB15(4, 9, 30),    /* 44  bright blue                */
    RGB15(28, 2, 28),   /* 45  bright magenta             */
    RGB15(0, 22, 26),   /* 46  bright cyan                */
    RGB15(5, 6, 9)      /* 39/47 text color               */
};

typedef struct {
    u16 bg;             /* screen background          */
    int ga[3];          /* glass gradient start       */
    int gb[3];          /* glass gradient end (= bg)  */
} ThemeDef;

static const ThemeDef theme_defs[UI_THEME_COUNT] = {
    /* bg               ga             gb        */
    { RGB15(3, 3, 3),   { 6, 7, 8 },   { 3, 3, 3 } },   /* dark         */
    { RGB15(26, 28, 31), { 31, 31, 31 }, { 27, 29, 31 } }, /* light        */
    { RGB15(4, 16, 9),  { 12, 25, 15 }, { 5, 17, 10 } }, /* green theme  */
    { RGB15(20, 4, 5),  { 28, 12, 13 }, { 20, 5, 6 } },  /* red theme    */
    { RGB15(14, 8, 20), { 23, 16, 28 }, { 15, 9, 21 } },  /* mauve theme  */
    { RGB15(20, 8, 14), { 28, 16, 22 }, { 20, 9, 15 } },  /* pink theme   */
    { RGB15(6, 10, 20), { 14, 19, 28 }, { 7, 11, 21 } }   /* blue theme   */
};

static void apply_theme(u16* pal);

/* per-theme text accents: on the colored themes the accent that matches
 * the background hue is brightened (so it never blends in) and the main
 * text gets a subtle tint of the theme color */
static void fix_accents(int t) {
    u16 text, border;
    switch (t) {
        case UI_THEME_PASTEL_GREEN:
            theme_text[2]  = RGB15(14, 31, 18);   /* green        */
            theme_text[10] = RGB15(16, 31, 22);   /* bright green */
            text = RGB15(26, 31, 28);
            border = RGB15(16, 24, 19);
            break;
        case UI_THEME_PASTEL_RED:
            theme_text[1]  = RGB15(31, 12, 12);   /* red          */
            theme_text[9]  = RGB15(31, 8, 8);     /* bright red   */
            text = RGB15(31, 26, 26);
            border = RGB15(26, 16, 17);
            break;
        case UI_THEME_PASTEL_MAUVE:
            theme_text[5]  = RGB15(29, 16, 31);   /* magenta      */
            theme_text[13] = RGB15(31, 18, 31);   /* br. magenta  */
            text = RGB15(29, 26, 31);
            border = RGB15(22, 17, 26);
            break;
        case UI_THEME_PASTEL_PINK:
            theme_text[5]  = RGB15(31, 18, 26);   /* magenta      */
            theme_text[13] = RGB15(31, 22, 29);   /* br. magenta  */
            text = RGB15(31, 27, 30);
            border = RGB15(26, 18, 22);
            break;
        case UI_THEME_PASTEL_BLUE:
            theme_text[4]  = RGB15(14, 20, 31);   /* blue         */
            theme_text[12] = RGB15(18, 26, 31);   /* bright blue  */
            text = RGB15(26, 29, 31);
            border = RGB15(17, 21, 27);
            break;
        default:
            return;
    }
    theme_text[15] = text;    /* main text color  */
    theme_text[0] = border;   /* glass border     */
}

void ui_set_theme(int t) {
    if (t < 0 || t >= UI_THEME_COUNT) t = 0;
    const ThemeDef* d = &theme_defs[t];
    cur_bg = d->bg;
    for (int i = 0; i < 3; i++) {
        glass_a[i] = d->ga[i];
        glass_b[i] = d->gb[i];
    }
    if (t == UI_THEME_LIGHT) {
        for (int i = 0; i < 16; i++) theme_text[i] = text_on_light[i];
    } else {
        static const u16 dark[16] = {
            RGB15(19, 24, 31), RGB15(31, 10, 12), RGB15(8, 28, 14),
            RGB15(31, 25, 6),  RGB15(12, 18, 31), RGB15(29, 12, 28),
            RGB15(8, 25, 30),  RGB15(21, 23, 27), RGB15(14, 16, 20),
            RGB15(31, 5, 5),   RGB15(10, 31, 18), RGB15(31, 31, 10),
            RGB15(16, 22, 31), RGB15(31, 12, 31), RGB15(12, 31, 31),
            RGB15(29, 30, 31)
        };
        for (int i = 0; i < 16; i++) theme_text[i] = dark[i];
    }
    fix_accents(t);
    apply_theme(BG_PALETTE);
    apply_theme(BG_PALETTE_SUB);
}

static void apply_theme(u16* pal) {
    for (int b = 0; b < 16; b++) {
        pal[b * 16 + 0] = cur_bg;
        pal[b * 16 + 15] = theme_text[b];
    }
    pal[SWATCH_DARK] = RGB15(3, 3, 3);  /* fixed, theme-independent */
    /* glass: smooth 40-step gradient from the light rim tone down to a
     * bottom that settles exactly at the background tone (never darker,
     * so the button bottom never reads as a shadow), 1 pixel per color */
    for (int i = 0; i < GLASS_STEPS; i++) {
        int r = glass_a[0] + ((glass_b[0] - glass_a[0]) * i) / (GLASS_STEPS - 1);
        int g = glass_a[1] + ((glass_b[1] - glass_a[1]) * i) / (GLASS_STEPS - 1);
        int b = glass_a[2] + ((glass_b[2] - glass_a[2]) * i) / (GLASS_STEPS - 1);
        pal[grad_slot(i)] = RGB15(r, g, b);
    }
    pal[GLASS_WHITE] = RGB15(31, 31, 31);
    /* glossy icon hues: smooth 14-step vertical gradients (one palette
     * entry per icon row), light top -> dark bottom, one hue per free
     * palette bank (banks 5-8) */
    static const int hue_ranges[5][7] = {
        /* r0 g0 b0   r1 g1 b1   slot */
        { 31, 14, 14,  14,  0,  2,  81 },  /* red     */
        { 14, 25, 31,   1,  6, 15,  97 },  /* blue    */
        { 31, 30, 14,  15,  8,  1, 113 },  /* yellow  */
        { 14, 31, 16,   1, 13,  4, 129 },  /* green   */
        { 31, 14, 31,  12,  1, 14, 161 }   /* magenta */
    };
    for (int hi = 0; hi < 5; hi++) {
        for (int i = 0; i < 14; i++) {
            int r = hue_ranges[hi][0] +
                    ((hue_ranges[hi][3] - hue_ranges[hi][0]) * i) / 13;
            int g = hue_ranges[hi][1] +
                    ((hue_ranges[hi][4] - hue_ranges[hi][1]) * i) / 13;
            int b = hue_ranges[hi][2] +
                    ((hue_ranges[hi][5] - hue_ranges[hi][2]) * i) / 13;
            pal[hue_ranges[hi][6] + i] = RGB15(r, g, b);
        }
    }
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

/* NOTE: the libnds console ANSI cursor sequence (\x1b[y;xH) is 0-BASED
 * (it assigns cursorY/cursorX directly from the parameters), so all
 * positions are emitted without the usual +1 terminal offset. */
void ui_print_at(int row, int col, const char* s) {
    printf("\x1b[%d;%dH%s", row, col, s);
}

void ui_print_at_c(int row, int col, UiColor c, const char* s) {
    printf("\x1b[%d;%dH\x1b[%dm%s", row, col, c, s);
}

void ui_print_text_centered_c(int row, UiColor c, const char* s) {
    int len = (int)strlen(s);
    int pad = (32 - len) / 2;
    if (pad < 0) pad = 0;
    printf("\x1b[%d;%dH\x1b[%dm%s", row, pad, c, s);
}

static void ui_print_text_centered(int row, int col_start, int inner, const char* label) {
    int len = (int)strlen(label);
    int pad = (inner - len) / 2;
    if (pad < 0) pad = 0;
    int right = inner - pad - len;
    if (right < 0) right = 0;

    printf("\x1b[%d;%dH", row, col_start);
    for (int i = 0; i < pad; i++) iprintf(" ");
    printf("\x1b[%dm%s", UI_LABEL, label);
    for (int i = 0; i < right; i++) iprintf(" ");
}

static void ui_print_icon_centered(int row, int col_start, int inner, int icon,
                                   UiColor icon_color) {
    int col = col_start + (inner - 1) / 2;
    printf("\x1b[%d;%dH\x1b[%dm%c", row, col, icon_color, icon);
}

static int ui_print_left(int row, int col_start, int inner, int icon,
                          UiColor icon_color, const char* label, int glass) {
    int len = (int)strlen(label);
    int used = 2 + (icon >= 0 ? (glass ? 3 : 2) : 0) + len;
    printf("\x1b[%d;%dH", row, col_start);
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
    if (glass && len == 0 && icon >= 0) total = 2; /* icon-only: no gap */
    if (total > inner) {
        icon = -1;
        total = len;
    }
    int pad = (inner - total) / 2;
    if (pad < 0) pad = 0;
    int right = inner - pad - total;
    if (right < 0) right = 0;

    printf("\x1b[%d;%dH", row, col_start);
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

void ui_button_glass_cols(int row, int height, int col_start, int col_end, int icon,
                          UiColor icon_color, const char* label) {
    ui_button_style(row, height, col_start, col_end, icon, icon_color, label, 0, 1);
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
    printf("\x1b[%d;%dH%c", row, col_start, ICON_CORNER_TL);
    for (int c = 0; c < inner; c++) iprintf("%c", ICON_HLINE_TOP);
    iprintf("%c", ICON_CORNER_TR);

    for (int r = row + 1; r < row_end; r++) {
        int k = r - (row + 1);
        ui_color(frame);
        printf("\x1b[%d;%dH%c", r, col_start, ICON_VLINE);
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
        printf("\x1b[%d;%dH%c", r, col_end, ICON_VLINE);
    }

    ui_color(frame);
    printf("\x1b[%d;%dH%c", row_end, col_start, ICON_CORNER_BL);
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
