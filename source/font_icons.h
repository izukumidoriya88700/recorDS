#ifndef FONT_ICONS_H
#define FONT_ICONS_H

/* Icon glyphs installed in the console font at unused control codepoints
 * (see tools/make_font.py). Codes 0x08, 0x09, 0x0A, 0x0D and 0x1B are
 * avoided because libnds intercepts them. Use octal escapes in string
 * literals: "\001" for ICON_DOT_BIG, etc. */

enum {
    ICON_DOT_BIG   = 0x01, /* record */
    ICON_DOT_SMALL = 0x02,
    ICON_STOP      = 0x03,
    ICON_PAUSE     = 0x04,
    ICON_PLAY      = 0x05,
    ICON_GEAR      = 0x06,
    ICON_NOTE      = 0x07,
    ICON_BLOCK     = 0x60, /* full block for spectrum bars; replaces the
                            * backtick, which the app never prints */
    ICON_DOT_MED   = 0x0E, /* blink alternate of ICON_DOT_BIG */
    ICON_MIC       = 0x0D, /* bitmap-only glossy icon (square + white mic);
                            * never printed on the console (0x0D is
                            * intercepted by libnds), safe as an id */
    ICON_BACK      = 0x0F,
    ICON_CLOSE     = 0x10,
    ICON_CHECK     = 0x11,
    ICON_UP        = 0x12,
    ICON_PENCIL    = 0x13,
    ICON_BUBBLE    = 0x14,
    ICON_SPEAKER   = 0x15,
    ICON_NEXT      = 0x16,
    ICON_CORNER_TL = 0x17, /* rounded box corners */
    ICON_CORNER_TR = 0x18,
    ICON_CORNER_BL = 0x19,
    ICON_CORNER_BR = 0x1A,
    ICON_HLINE_TOP = 0x1C,
    ICON_HLINE_BOT = 0x1D,
    ICON_VLINE     = 0x1E,
    ICON_TRASH     = 0x1F, /* bitmap-only glossy icon (delete) */
    ICON_GLASS_TOP = 0x0B, /* glass fill: highlight line + fade */
    ICON_GLASS_BOT = 0x0C, /* glass fill: body + dark bottom edge */
    ICON_GLASS_MID = 0x7F  /* glass fill: plain body */
};

#endif
