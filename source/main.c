#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <dirent.h>
#include <fat.h>
#include <sys/statvfs.h>
#include "i18n.h"
#include "settings.h"
#include "recorder.h"
#include "player.h"
#include "ui.h"
#include "keyboard.h"
#include "font_icons.h"

typedef enum {
    ST_MENU = 0,
    ST_REC,
    ST_NAME,
    ST_LIST,
    ST_SETTINGS
} AppState;

#define MAX_FILES 128
#define MAX_NAME_LEN 24
#define LIST_PAGE 6      /* glass entry panels (3 text rows each) */

static const Language* lang;
static bool sd_ok;
static AppState state;

static char tmp_path[300];
static char files[MAX_FILES][64];
static int n_files;
static int list_top;
static int playing_idx;
static bool delete_mode;     /* list: tap an entry to delete it  */
static int confirm_idx;      /* entry pending delete confirmation */
static u32 deleted_frames;   /* "Deleted!" flash remaining frames */
static u32 saved_frames;     /* "Saved!" flash remaining frames    */

static char name_input[MAX_NAME_LEN + 1];
static int name_len;
static bool kb_shift;
static bool quit_requested;
static u32 g_frames;

static const char* tr(StrId id) {
    return lang->str[id];
}

static bool storage_info(u64* total, u64* avail) {
    struct statvfs st;
    if (statvfs("fat:/", &st) != 0) return false;
    *total = (u64)st.f_frsize * (u64)st.f_blocks;
    *avail = (u64)st.f_frsize * (u64)st.f_bavail;
    return true;
}

static void fmt_size(u64 bytes, char* out, int n) {
    if (bytes >= 1000000000ull) {
        unsigned long long tenth = (bytes + 50000000ull) / 100000000ull;
        snprintf(out, n, "%llu.%llu Go", tenth / 10, tenth % 10);
    } else {
        unsigned long long mo = (bytes + 500000ull) / 1000000ull;
        snprintf(out, n, "%llu Mo", mo);
    }
}

static void fmt_max_duration(u64 bytes, char* out, int n) {
    u32 bps = settings_sample_rate() * (settings_16bit() ? 2u : 1u);
    u64 secs = bps ? bytes / bps : 0;
    if (secs > 359999ull) secs = 359999ull;
    snprintf(out, n, "%02u:%02u:%02u",
             (unsigned)(secs / 3600u), (unsigned)((secs / 60u) % 60u),
             (unsigned)(secs % 60u));
}

static KeyboardLayout kb_layout(void) {
    if (g_settings.lang == LANG_FR) return KB_AZERTY;
    if (g_settings.lang == LANG_DE) return KB_QWERTZ;
    return KB_QWERTY;
}

/* ------------------------------------------------------------------ */
/* Screens                                                             */
/* ------------------------------------------------------------------ */

static void draw_menu(void) {
    ui_use_top();
    ui_clear();
    ui_print_at_c(1, 12, UI_TEXT, tr(STR_TITLE));
    if (!sd_ok) {
        ui_print_at_c(6, 1, UI_BRIGHT_RED, tr(STR_SD_ERROR));
    } else {
        ui_glass_icon_at(44, 8, ICON_DOT_BIG, UI_BRIGHT_GREEN);
        ui_print_at_c(6, 3, UI_GREEN, tr(STR_READY));
        u64 total, avail;
        char ts[24], as[24], line[64];
        if (storage_info(&total, &avail)) {
            fmt_size(total, ts, sizeof(ts));
            fmt_size(avail, as, sizeof(as));
            snprintf(line, sizeof(line), "%s: %s / %s", tr(STR_SD_CARD), as, ts);
            ui_print_at_c(10, 0, UI_DIM, line);
            char mx[24];
            fmt_max_duration(avail, mx, sizeof(mx));
            snprintf(line, sizeof(line), "%s: %s", tr(STR_MAX), mx);
            ui_print_at_c(11, 0, UI_DIM, line);
        }
    }

    ui_use_bottom();
    ui_clear();
    ui_button_glass_left(2, 5, ICON_DOT_BIG, UI_BRIGHT_RED, tr(STR_RECORD));
    ui_button_glass_left(8, 5, ICON_MIC, UI_BLUE, tr(STR_RECORDINGS));
    ui_button_glass_left(14, 5, ICON_GEAR, UI_BLUE, tr(STR_SETTINGS));
    ui_button_glass(20, 3, ICON_CLOSE, UI_BRIGHT_RED, tr(STR_EXIT));
}

static void draw_rec_screen(void) {
    ui_use_top();
    ui_clear();
    ui_print_at_c(0, 12, UI_TEXT, tr(STR_TITLE));
    switch (recorder_state()) {
        case REC_RECORDING: ui_print_at_c(3, 8, UI_BRIGHT_RED, tr(STR_RECORDING)); break;
        case REC_PAUSED:    ui_print_at_c(3, 8, UI_YELLOW, tr(STR_PAUSED)); break;
        case REC_FAILED:
            ui_print_at_c(3, 0, UI_BRIGHT_RED, tr(STR_RECORDING));
            ui_print_at_c(4, 0, UI_BRIGHT_RED, tr((StrId)recorder_last_error()));
            break;
        default: break;
    }
    /* hint only while idle: the spectrum analyzer takes over rows 12-21
     * while recording */
    if (recorder_state() == REC_IDLE)
        ui_print_at_c(20, 0, UI_DIM, tr(STR_TOUCH_REC));

    ui_use_bottom();
    ui_clear();
    if (recorder_state() == REC_RECORDING || recorder_state() == REC_PAUSED ||
        recorder_state() == REC_FAILED) {
        if (recorder_state() == REC_PAUSED) {
            ui_button_glass(6, 4, ICON_PLAY, UI_BRIGHT_GREEN, tr(STR_RESUME));
        } else {
            ui_button_glass(6, 4, ICON_PAUSE, UI_BRIGHT_YELLOW, tr(STR_PAUSE));
        }
        ui_button_glass(12, 4, ICON_STOP, UI_BRIGHT_RED, tr(STR_STOP));
    } else {
        ui_button_glass(4, 6, ICON_DOT_BIG, UI_BRIGHT_RED, "REC");
        ui_button_glass(16, 3, ICON_BACK, UI_BLUE, tr(STR_BACK));
    }
}

/* spectrum analyzer display: 26 bars, 10 rows, bottom-left area of the
 * top screen (rows 12-21, columns 3-28) */
#define SPEC_BARS 26
#define SPEC_H 10
#define SPEC_X 3
#define SPEC_ROW0 12

static void draw_spectrum(void) {
    static int smooth[SPEC_BARS];
    int bands[SPEC_BARS];
    recorder_spectrum(bands, SPEC_BARS);
    bool live = recorder_state() == REC_RECORDING;
    ui_use_top();
    for (int c = 0; c < SPEC_BARS; c++) {
        int h = bands[c];
        int prev = (smooth[c] * 3) / 4;   /* bars fall slowly, rise fast */
        if (h < prev) h = prev;
        smooth[c] = h;
        if (live && h == 0) h = 1;   /* small green base: all 26 bars visible */
        for (int r = 0; r < SPEC_H; r++) {
            int row = SPEC_ROW0 + (SPEC_H - 1 - r);
            if (r < h) {
                UiColor col = r < 4 ? UI_GREEN : (r < 7 ? UI_YELLOW : UI_RED);
                ui_print_at_c(row, SPEC_X + c, col, "\140");
            } else {
                ui_print_at_c(row, SPEC_X + c, UI_TEXT, " ");
            }
        }
    }
}

static void update_rec_info(void) {
    g_frames++;
    if (state != ST_REC) return;
    u32 ms = recorder_elapsed_ms();
    u32 ko = recorder_bytes() / 1024u;
    char line[64];
    snprintf(line, sizeof(line), "%02u:%02u",
             (unsigned)(ms / 60000u), (unsigned)((ms / 1000u) % 60u));
    ui_use_top();
    if (recorder_state() == REC_RECORDING) {
        char dot[2];
        dot[0] = (char)((g_frames / 30) % 2 ? ICON_DOT_MED : ICON_DOT_BIG);
        dot[1] = 0;
        ui_print_at_c(3, 6, UI_BRIGHT_RED, dot);
    } else if (recorder_state() == REC_PAUSED) {
        ui_print_at_c(3, 6, UI_YELLOW, "\004");
    }
    ui_print_at(6, 0, "                                ");
    ui_print_at_c(6, 0, UI_TEXT, line);
    snprintf(line, sizeof(line), "%u ko", (unsigned)ko);
    ui_print_at_c(6, 8, UI_DIM, line);
    if ((g_frames - 1) % 30 == 0) {
        u64 total, avail;
        ui_print_at(8, 0, "                                ");
        ui_print_at(9, 0, "                                ");
        if (storage_info(&total, &avail)) {
            char as[24], mx[24];
            fmt_size(avail, as, sizeof(as));
            snprintf(line, sizeof(line), "%s: %s", tr(STR_FREE), as);
            ui_print_at_c(8, 0, UI_DIM, line);
            fmt_max_duration(avail, mx, sizeof(mx));
            snprintf(line, sizeof(line), "%s: %s", tr(STR_MAX), mx);
            ui_print_at_c(9, 0, UI_DIM, line);
        }
    }

    /* live spectrum while recording (or frozen while paused) */
    if (recorder_state() == REC_RECORDING || recorder_state() == REC_PAUSED) {
        if ((g_frames & 1u) == 0) draw_spectrum();
    }
}

static void scan_files(void) {
    n_files = 0;
    DIR* dir = opendir(RECORDS_DIR);
    if (!dir) return;
    struct dirent* ent;
    while ((ent = readdir(dir)) != NULL && n_files < MAX_FILES) {
        const char* n = ent->d_name;
        size_t len = strlen(n);
        if (len < 5 || len >= 64) continue;
        if (strcasecmp(n + len - 4, ".wav") != 0) continue;
        strcpy(files[n_files], n);
        n_files++;
    }
    closedir(dir);
    for (int i = 1; i < n_files; i++) {
        char cur[64];
        strcpy(cur, files[i]);
        int j = i - 1;
        while (j >= 0 && strcasecmp(files[j], cur) > 0) {
            strcpy(files[j + 1], files[j]);
            j--;
        }
        strcpy(files[j + 1], cur);
    }
    list_top = 0;
}

static void draw_list(void) {
    ui_use_top();
    ui_clear();
    ui_print_at_c(0, 12, UI_TEXT, tr(STR_TITLE));
    char line[64];
    snprintf(line, sizeof(line), "%d", n_files);
    ui_print_at_c(2, 0, UI_LABEL, tr(STR_RECORDINGS));
    ui_print_at_c(2, 20, UI_TEXT, line);
    if (confirm_idx >= 0 && confirm_idx < n_files) {
        char name[34];
        snprintf(name, sizeof(name), "%.32s", files[confirm_idx]);
        ui_print_at_c(4, 0, UI_BRIGHT_RED, tr(STR_CONFIRM_DEL));
        ui_print_at_c(6, 0, UI_TEXT, name);
    } else if (deleted_frames > 0) {
        ui_print_at_c(4, 0, UI_BRIGHT_GREEN, tr(STR_DELETED));
    } else if (delete_mode) {
        char hint[36];
        snprintf(hint, sizeof(hint), "%.35s", tr(STR_DEL_HINT));
        ui_print_at_c(4, 0, UI_BRIGHT_RED, hint);
    } else if (player_is_playing() && playing_idx >= 0 && playing_idx < n_files) {
        char name[34];
        snprintf(name, sizeof(name), "%.32s", files[playing_idx]);
        ui_print_at_c(4, 2, UI_GREEN, tr(STR_PLAYING));
        ui_print_at_c(5, 0, UI_TEXT, name);
        ui_print_at_c(9, 0, UI_DIM, tr(STR_STOP_PLAY));
    } else if (n_files == 0) {
        ui_print_at_c(4, 0, UI_DIM, tr(STR_LIST_EMPTY));
    } else {
        char tap[32];
        snprintf(tap, sizeof(tap), "%.31s", tr(STR_LIST_TAP));
        ui_print_at_c(4, 0, UI_DIM, tap);
    }

    ui_use_bottom();
    ui_clear();
    if (confirm_idx >= 0) {
        /* confirmation dialog */
        char name[34];
        snprintf(name, sizeof(name), "%.26s", files[confirm_idx]);
        ui_print_text_centered_c(8, UI_BRIGHT_RED, tr(STR_CONFIRM_DEL));
        ui_print_text_centered_c(10, UI_TEXT, name);
        ui_button_glass_cols(13, 3, 1, 14, ICON_CHECK, UI_BRIGHT_GREEN,
                             tr(STR_YES));
        ui_button_glass_cols(13, 3, 17, 30, ICON_CLOSE, UI_DIM, tr(STR_NO));
        return;
    }
    if (n_files == 0) {
        ui_print_at_c(10, 2, UI_DIM, tr(STR_LIST_EMPTY));
    } else {
        for (int i = 0; i < LIST_PAGE && list_top + i < n_files; i++) {
            int idx = list_top + i;
            int row = i * 3;
            bool active = player_is_playing() && idx == playing_idx;
            char name[32];
            snprintf(name, sizeof(name), "%.26s", files[idx]);
            ui_glass_panel(row, 3, 1, 30);
            int icon = delete_mode ? ICON_TRASH : (active ? ICON_DOT_BIG : ICON_NOTE);
            UiColor icol = delete_mode ? UI_BRIGHT_RED
                          : (active ? UI_BRIGHT_GREEN : UI_BLUE);
            ui_glass_icon_at(row * 8 + 4, 12, icon, icol);
            ui_print_at_c(row + 1, 4, delete_mode ? UI_RED : UI_LABEL, name);
        }
    }
    ui_button_glass_cols(18, 3, 1, 14, ICON_BACK, UI_DIM, "");
    ui_button_glass_cols(18, 3, 17, 30, ICON_NEXT, UI_DIM, "");
    ui_button_glass_cols(21, 3, 1, 14, ICON_BACK, UI_BLUE, tr(STR_BACK));
    if (delete_mode) {
        ui_button_glass_cols(21, 3, 17, 30, ICON_CLOSE, UI_DIM,
                             tr(STR_KB_CANCEL));
    } else {
        ui_button_glass_cols(21, 3, 17, 30, ICON_TRASH, UI_BRIGHT_RED,
                             tr(STR_DELETE));
    }
}

static void draw_settings(void) {
    const char* fmt_val = settings_16bit() ? tr(STR_FMT16) : tr(STR_FMT8);
    const char* q_val;
    switch (g_settings.quality) {
        case Q_LOW: q_val = tr(STR_Q_LOW); break;
        case Q_HIGH: q_val = tr(STR_Q_HIGH); break;
        default: q_val = tr(STR_Q_MEDIUM); break;
    }
    const char* n_val = g_settings.naming == NAME_AUTO ? tr(STR_NAMING_AUTO) : tr(STR_NAMING_ASK);

    ui_use_top();
    ui_clear();
    ui_glass_icon_at(4, 88, ICON_GEAR, UI_YELLOW);
    ui_print_at_c(1, 13, UI_TEXT, tr(STR_TITLE));
    char hint[32];
    snprintf(hint, sizeof(hint), "%.31s", tr(STR_SET_HINT));
    ui_print_at_c(4, 0, UI_DIM, hint);
    ui_print_at_c(8, 0, UI_DIM, "record N.wav");
    ui_print_at_c(10, 0, UI_DIM, "8000 / 16000 / 22050 Hz");
    /* boot diagnostic: tells whether the save file was read at startup */
    ui_print_at_c(12, 0, settings_loaded() ? UI_BRIGHT_GREEN : UI_BRIGHT_RED,
                  settings_loaded() ? tr(STR_SAVE_FOUND) : tr(STR_SAVE_NONE));
    ui_print_at_c(20, 0, UI_DIM, SETTINGS_FILE);

    ui_use_bottom();
    ui_clear();
    /* glass panels behind each setting row (same zones as the touch
     * handler: rows 1-3, 5-7, 9-11, 13-15, 17-19; same width as the
     * buttons) */
    ui_glass_panel(1, 3, 1, 30);
    ui_glass_panel(5, 3, 1, 30);
    ui_glass_panel(9, 3, 1, 30);
    ui_glass_panel(13, 3, 1, 30);
    ui_glass_panel(17, 3, 1, 30);
    ui_glass_icon_at(8, 12, ICON_NOTE, UI_BLUE);
    ui_print_at_c(1, 4, UI_DIM, tr(STR_SET_FORMAT));
    ui_print_at_c(2, 4, UI_TEXT, fmt_val);
    ui_glass_icon_at(40, 12, ICON_SPEAKER, UI_BRIGHT_GREEN);
    ui_print_at_c(5, 4, UI_DIM, tr(STR_SET_QUALITY));
    ui_print_at_c(6, 4, UI_TEXT, q_val);
    ui_glass_icon_at(72, 12, ICON_PENCIL, UI_YELLOW);
    ui_print_at_c(9, 4, UI_DIM, tr(STR_SET_NAMING));
    ui_print_at_c(10, 4, UI_TEXT, n_val);
    ui_glass_icon_at(104, 12, ICON_BUBBLE, UI_BRIGHT_MAGENTA);
    ui_print_at_c(13, 4, UI_DIM, tr(STR_SET_LANG));
    ui_print_at_c(14, 4, UI_TEXT, lang_native_name((Lang)g_settings.lang));
    ui_print_at_c(17, 4, UI_DIM, tr(STR_THEME));
    /* 7 theme swatches on the theme row (16px squares, 32px pitch) */
    ui_theme_squares(18, 140, g_settings.theme);
    ui_button_glass(21, 3, ICON_BACK, UI_BLUE, tr(STR_BACK));
}

static void draw_name_screen(void) {
    ui_use_top();
    ui_clear();
    ui_glass_icon_at(12, 8, ICON_PENCIL, UI_YELLOW);
    ui_print_at_c(2, 3, UI_TEXT, tr(STR_ASK_NAME));
    char line[40];
    snprintf(line, sizeof(line), "%s_", name_input);
    ui_print_at_c(5, 0, UI_TEXT, line);

    ui_use_bottom();
    ui_clear();
    /* letter keys: one 16x16 glass tile per key, on a 24px grid.
     * the character sits exactly in the middle of its tile. */
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 10; c++) {
            int ch = keyboard_char(kb_layout(), r, c, kb_shift);
            if (ch < 0) continue;
            char s[2] = { (char)ch, 0 };
            int row = 1 + 3 * r;
            int col = 1 + 3 * c;
            ui_glass_rect_at(col * 8 - 4, row * 8 - 4, 16, 16);
            ui_print_at_c(row, col, UI_LABEL, s);
        }
    }
    /* space bar directly below the keyboard */
    ui_button_glass(13, 3, -1, UI_LABEL, tr(STR_KB_SPACE));
    ui_button_glass_cols(17, 3, 1, 14, ICON_UP,
                         kb_shift ? UI_BRIGHT_YELLOW : UI_DIM,
                         tr(STR_KB_SHIFT));
    ui_button_glass_cols(17, 3, 17, 30, ICON_BACK, UI_BRIGHT_RED,
                         tr(STR_KB_BACKSPACE));
    ui_button_glass_cols(20, 3, 1, 14, ICON_CHECK, UI_BRIGHT_GREEN,
                         tr(STR_KB_OK));
    ui_button_glass_cols(20, 3, 17, 30, ICON_CLOSE, UI_BRIGHT_RED,
                         tr(STR_KB_CANCEL));
}

/* ------------------------------------------------------------------ */
/* Actions                                                             */
/* ------------------------------------------------------------------ */

static void finish_with_name(const char* name) {
    char final_path[300];
    settings_build_path(name, final_path, (int)sizeof(final_path));
    if (strcmp(final_path, tmp_path) != 0) {
        remove(final_path);
        rename(tmp_path, final_path);
    }
    player_stop();
    state = ST_MENU;
    draw_menu();
}

static void finalize_recording(void) {
    u32 bytes = recorder_stop();
    if (bytes == 0) {
        remove(tmp_path);
        state = ST_MENU;
        draw_menu();
        return;
    }
    if (g_settings.naming == NAME_AUTO) {
        u32 n = settings_next_number();
        char name[40];
        snprintf(name, sizeof(name), "record %u", (unsigned)n);
        settings_set_number(n);
        settings_save();
        finish_with_name(name);
    } else {
        u32 n = settings_next_number();
        snprintf(name_input, sizeof(name_input), "record %u", (unsigned)n);
        name_len = (int)strlen(name_input);
        kb_shift = false;
        state = ST_NAME;
        draw_name_screen();
    }
}

static void start_recording(void) {
    settings_tmp_path(tmp_path, (int)sizeof(tmp_path));
    remove(tmp_path);
    if (!recorder_start(tmp_path, settings_sample_rate(), settings_16bit())) {
        ui_use_top();
        ui_print_at(8, 0, tr((StrId)recorder_last_error()));
        return;
    }
    draw_rec_screen();
}

static void handle_rec_touch(int px, int py) {
    RecState st = recorder_state();
    if (st == REC_RECORDING || st == REC_PAUSED || st == REC_FAILED) {
        if (ui_touch_hits(px, py, 6, 4)) {
            if (st == REC_RECORDING) {
                recorder_pause();
            } else if (st == REC_PAUSED) {
                recorder_resume();
            }
            draw_rec_screen();
        } else if (ui_touch_hits(px, py, 12, 4)) {
            finalize_recording();
        }
    } else if (st == REC_IDLE) {
        if (ui_touch_hits(px, py, 4, 6)) {
            start_recording();
        } else if (ui_touch_hits(px, py, 16, 3)) {
            state = ST_MENU;
            draw_menu();
        }
    }
}

static void update_list_playback(void) {
    static bool was_playing = false;
    bool playing = player_is_playing() && playing_idx >= 0;
    if (playing) {
        char line[40];
        u32 p = player_position_ms() / 1000u;
        u32 d = player_duration_ms() / 1000u;
        snprintf(line, sizeof(line), "%02u:%02u / %02u:%02u",
                 (unsigned)(p / 60u), (unsigned)(p % 60u),
                 (unsigned)(d / 60u), (unsigned)(d % 60u));
        ui_use_top();
        ui_print_at(7, 0, "                               ");
        ui_print_at_c(7, 0, UI_TEXT, line);
    }
    if (was_playing && !playing) {
        draw_list();
    }
    was_playing = playing;
}

/* deletes the confirmed recording and refreshes the list */
static void do_delete_confirmed(void) {
    int idx = confirm_idx;
    confirm_idx = -1;
    if (idx < 0 || idx >= n_files) {
        draw_list();
        return;
    }
    if (playing_idx == idx && player_is_playing()) {
        player_stop();
        playing_idx = -1;
    } else if (playing_idx > idx) {
        playing_idx--;          /* keep pointing at the same file */
    }
    char path[300];
    snprintf(path, sizeof(path), RECORDS_DIR "/%s", files[idx]);
    remove(path);
    delete_mode = false;
    deleted_frames = 150;       /* flash "Deleted!" on the top screen */
    scan_files();
    draw_list();
}

static void handle_list_touch(int px, int py) {
    int col = ui_touch_col(px);
    int row = ui_touch_row(py);

    if (confirm_idx >= 0) {
        /* confirmation dialog: yes (left) / no (right) */
        if (row >= 13 && row <= 15) {
            if (col <= 14) {
                do_delete_confirmed();
            } else if (col >= 17) {
                confirm_idx = -1;
                draw_list();
            }
        }
        return;
    }
    if (ui_touch_hits(px, py, 21, 3)) {
        if (col <= 14) {
            player_stop();
            playing_idx = -1;
            delete_mode = false;
            state = ST_MENU;
            draw_menu();
        } else if (col >= 17) {
            delete_mode = !delete_mode;
            draw_list();
        }
        return;
    }
    if (ui_touch_hits(px, py, 18, 3)) {
        if (col <= 14 && list_top > 0) {
            list_top -= LIST_PAGE;
            if (list_top < 0) list_top = 0;
            draw_list();
        } else if (col >= 17 && list_top + LIST_PAGE < n_files) {
            list_top += LIST_PAGE;
            draw_list();
        }
        return;
    }
    if (row >= 0 && row < LIST_PAGE * 3) {
        int idx = list_top + row / 3;
        if (idx < n_files) {
            if (delete_mode) {
                confirm_idx = idx;
                draw_list();
                return;
            }
            if (playing_idx == idx && player_is_playing()) {
                player_stop();
                playing_idx = -1;
            } else {
                char path[300];
                snprintf(path, sizeof(path), RECORDS_DIR "/%s", files[idx]);
                if (player_play(path)) {
                    playing_idx = idx;
                } else {
                    playing_idx = -1;
                    ui_use_top();
                    ui_print_at(9, 0, tr(STR_PLAY_ERROR));
                }
            }
            draw_list();
        }
    }
}

static void handle_settings_touch(int px, int py) {
    if (ui_touch_hits(px, py, 1, 3)) {
        g_settings.format = (AudioFormat)(((int)g_settings.format + 1) % FORMAT_COUNT);
    } else if (ui_touch_hits(px, py, 5, 3)) {
        g_settings.quality = (Quality)(((int)g_settings.quality + 1) % QUALITY_COUNT);
    } else if (ui_touch_hits(px, py, 9, 3)) {
        g_settings.naming = (NamingMode)(((int)g_settings.naming + 1) % NAMING_COUNT);
    } else if (ui_touch_hits(px, py, 13, 3)) {
        g_settings.lang = ((int)g_settings.lang + 1) % LANG_COUNT;
        lang = i18n_language((Lang)g_settings.lang);
    } else if (ui_touch_hits(px, py, 17, 3)) {
        /* theme swatches: 16px squares on a 32px pitch starting at x=18 */
        if (px >= 18 && px < 18 + UI_THEME_COUNT * 32) {
            int t = (px - 18) / 32;
            g_settings.theme = t;
            ui_set_theme(t);
        } else {
            return;
        }
    } else if (ui_touch_hits(px, py, 21, 3)) {
        if (settings_save()) {
            saved_frames = 120;
            state = ST_MENU;
            draw_menu();
            ui_use_top();
            ui_print_at_c(14, 10, UI_BRIGHT_GREEN, tr(STR_SAVED));
        } else {
            /* stay here and show why nothing was written */
            ui_use_top();
            ui_print_at_c(16, 0, UI_BRIGHT_RED, tr(STR_SAVE_ERR));
        }
        return;
    } else {
        return;
    }
    settings_save();
    draw_settings();
}

static void handle_name_touch(int px, int py) {
    int col = ui_touch_col(px);

    /* letter keys: 16x16 glass tiles on a 24px grid starting at (4,4) */
    if (px >= 4 && py >= 4) {
        int kc = (px - 4) / 24;
        int kr = (py - 4) / 24;
        if (kc <= 9 && kr <= 3 &&
            (px - 4) - kc * 24 < 16 && (py - 4) - kr * 24 < 16) {
            int ch = keyboard_char(kb_layout(), kr, kc, kb_shift);
            if (ch >= 0 && name_len < MAX_NAME_LEN) {
                name_input[name_len++] = (char)ch;
                name_input[name_len] = 0;
                if (kb_shift) kb_shift = false;
                draw_name_screen();
            }
            return;
        }
    }
    /* space bar directly below the keyboard */
    if (ui_touch_hits(px, py, 13, 3)) {
        if (name_len < MAX_NAME_LEN) {
            name_input[name_len++] = ' ';
            name_input[name_len] = 0;
            draw_name_screen();
        }
        return;
    }
    /* shift / backspace */
    if (ui_touch_hits(px, py, 17, 3)) {
        if (col <= 14) {
            kb_shift = !kb_shift;
            draw_name_screen();
        } else if (name_len > 0) {
            name_input[--name_len] = 0;
            draw_name_screen();
        }
        return;
    }
    /* ok / cancel */
    if (ui_touch_hits(px, py, 20, 3)) {
        if (col <= 14) {
            char trimmed[MAX_NAME_LEN + 1];
            snprintf(trimmed, sizeof(trimmed), "%s", name_input);
            char* end = trimmed + strlen(trimmed);
            while (end > trimmed && end[-1] == ' ') end--;
            *end = 0;
            if (trimmed[0] == 0) {
                u32 n = settings_next_number();
                snprintf(trimmed, sizeof(trimmed), "record %u", (unsigned)n);
                settings_set_number(n);
                settings_save();
            }
            finish_with_name(trimmed);
        } else {
            remove(tmp_path);
            player_stop();
            state = ST_MENU;
            draw_menu();
        }
    }
}

static void handle_menu_touch(int px, int py) {
    if (!sd_ok) return;
    if (ui_touch_hits(px, py, 2, 5)) {
        state = ST_REC;
        draw_rec_screen();
    } else if (ui_touch_hits(px, py, 8, 5)) {
        player_stop();
        playing_idx = -1;
        delete_mode = false;
        confirm_idx = -1;
        deleted_frames = 0;
    saved_frames = 0;
        scan_files();
        state = ST_LIST;
        draw_list();
    } else if (ui_touch_hits(px, py, 14, 5)) {
        state = ST_SETTINGS;
        draw_settings();
    } else if (ui_touch_hits(px, py, 20, 3)) {
        quit_requested = true;
    }
}

/* ------------------------------------------------------------------ */

int main(void) {
    ui_init();
    settings_defaults();

    sd_ok = fatInitDefault();
    if (sd_ok) {
        settings_ensure_dirs();
    }
    settings_load();
    lang = i18n_language((Lang)g_settings.lang);
    ui_set_theme(g_settings.theme);
    soundEnable();

    state = ST_MENU;
    draw_menu();

    bool touch_latched = false;

    while (pmMainLoop() && !quit_requested) {
        swiWaitForVBlank();
        scanKeys();
        u32 keys = keysDown();

        recorder_poll();
        player_poll();
        update_rec_info();
        if (state == ST_LIST) {
            update_list_playback();
            if (deleted_frames > 0 && --deleted_frames == 0) {
                draw_list();      /* clear the "Deleted!" flash */
            }
        }
        if (state == ST_MENU && saved_frames > 0 && --saved_frames == 0) {
            draw_menu();          /* clear the "Saved!" flash */
        }

        /* retry reading the settings for a few seconds in case the SD
         * card was slow to mount at boot */
        if (state == ST_MENU && sd_ok && !settings_loaded() &&
            g_frames < 1800 && (g_frames & 31u) == 0) {
            if (settings_load()) {
                lang = i18n_language((Lang)g_settings.lang);
                ui_set_theme(g_settings.theme);
                draw_menu();
            }
        }

        if ((keys & KEY_START) && state == ST_MENU && recorder_state() == REC_IDLE) break;

        if (keys & KEY_TOUCH) {
            if (!touch_latched) {
                touchPosition touch;
                touchRead(&touch);
                touch_latched = true;
                switch (state) {
                    case ST_MENU: handle_menu_touch(touch.px, touch.py); break;
                    case ST_REC: handle_rec_touch(touch.px, touch.py); break;
                    case ST_NAME: handle_name_touch(touch.px, touch.py); break;
                    case ST_LIST: handle_list_touch(touch.px, touch.py); break;
                    case ST_SETTINGS: handle_settings_touch(touch.px, touch.py); break;
                }
            }
        } else if (!(keysHeld() & KEY_TOUCH)) {
            touch_latched = false;
        }
    }

    if (recorder_state() != REC_IDLE) recorder_stop();
    player_stop();
    settings_save();
    return 0;
}
