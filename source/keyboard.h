#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdbool.h>

typedef enum {
    KB_QWERTY = 0,
    KB_AZERTY = 1,
    KB_QWERTZ = 2
} KeyboardLayout;

typedef enum {
    KB_NONE = 0,
    KB_SHIFT,
    KB_BACKSPACE,
    KB_SPACE,
    KB_OK,
    KB_CANCEL
} KbSpecial;

/* Letter grid rows 0..3 (10 columns), or -1 if there is no letter there. */
int keyboard_char(KeyboardLayout layout, int row, int col, bool shift);

/* Button rows 4 (Shift/Backspace) and 5 (Space/OK/Cancel). */
KbSpecial keyboard_special(int row, int col);

#endif
