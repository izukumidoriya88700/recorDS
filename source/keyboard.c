#include <string.h>
#include "keyboard.h"

static const char* const rows_qwerty[4] = {
    "1234567890",
    "qwertyuiop",
    "asdfghjkl",
    "zxcvbnm"
};

static const char* const rows_azerty[4] = {
    "1234567890",
    "azertyuiop",
    "qsdfghjklm",
    "wxcvbn"
};

int keyboard_char(KeyboardLayout layout, int row, int col, bool shift) {
    if (row < 0 || row > 3 || col < 0 || col > 9) return -1;
    const char* r = (layout == KB_AZERTY) ? rows_azerty[row] : rows_qwerty[row];
    if (col >= (int)strlen(r)) return -1;
    char c = r[col];
    if (shift && c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    return c;
}

KbSpecial keyboard_special(int row, int col) {
    if (row == 4) {
        if (col <= 3) return KB_SHIFT;
        if (col >= 6) return KB_BACKSPACE;
    } else if (row == 5) {
        if (col <= 4) return KB_SPACE;
        if (col == 6 || col == 7) return KB_OK;
        if (col >= 8) return KB_CANCEL;
    }
    return KB_NONE;
}
