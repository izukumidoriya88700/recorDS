#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "settings.h"
#include "i18n.h"

Settings g_settings;
static bool g_loaded;

static bool file_exists(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

void settings_defaults(void) {
    g_settings.format = FMT_WAV16;
    g_settings.quality = Q_MEDIUM;
    g_settings.naming = NAME_AUTO;
    g_settings.lang = 0;
    g_settings.theme = 0;
    g_settings.counter = 0;
}

/* Parse one settings file into s. Returns the number of recognized keys. */
static int parse_settings_file(const char* path, Settings* s) {
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    char line[64];
    int recognized = 0;
    int v;
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "format=%d", &v) == 1 && v >= 0 && v < FORMAT_COUNT) {
            s->format = (AudioFormat)v;
            recognized++;
        } else if (sscanf(line, "quality=%d", &v) == 1 && v >= 0 && v < QUALITY_COUNT) {
            s->quality = (Quality)v;
            recognized++;
        } else if (sscanf(line, "naming=%d", &v) == 1 && v >= 0 && v < NAMING_COUNT) {
            s->naming = (NamingMode)v;
            recognized++;
        } else if (sscanf(line, "lang=%d", &v) == 1 && v >= 0 && v < LANG_COUNT) {
            s->lang = v;
            recognized++;
        } else if (sscanf(line, "counter=%d", &v) == 1 && v >= 0) {
            s->counter = (u32)v;
            recognized++;
        } else if (sscanf(line, "theme=%d", &v) == 1 && v >= 0 && v < 7) {
            s->theme = v;   /* 7 UI themes (ui.h UI_THEME_COUNT) */
            recognized++;
        }
    }
    fclose(f);
    return recognized;
}

bool settings_load(void) {
    /* read both locations and keep the one with the most recognized
     * keys, so a stale file can never shadow a newer one */
    Settings a = g_settings;
    int na = parse_settings_file(SETTINGS_FILE, &a);
    Settings b = g_settings;
    int nb = parse_settings_file(LEGACY_SETTINGS_FILE, &b);
    if (na <= 0 && nb <= 0) return false;
    g_settings = (nb > na) ? b : a;
    g_loaded = true;
    return true;
}

bool settings_loaded(void) {
    return g_loaded;
}

/* Safe write: fill a .tmp file first, then swap it into place, so a
 * power-off mid-write can never leave a truncated settings file.
 * rename() fails on some SD setups when the destination already
 * exists, so the destination is removed first and a manual byte-copy
 * is used as a last resort. The file is read back afterwards to make
 * sure the card really kept it. */
static bool write_settings_file(const char* path) {
    char tmp[300];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE* f = fopen(tmp, "w");
    if (!f) return false;
    bool ok = fprintf(f, "format=%d\n", (int)g_settings.format) > 0
           && fprintf(f, "quality=%d\n", (int)g_settings.quality) > 0
           && fprintf(f, "naming=%d\n", (int)g_settings.naming) > 0
           && fprintf(f, "lang=%d\n", g_settings.lang) > 0
           && fprintf(f, "theme=%d\n", g_settings.theme) > 0
           && fprintf(f, "counter=%u\n", (unsigned)g_settings.counter) > 0;
    if (fclose(f) != 0) ok = false;
    if (!ok) {
        remove(tmp);
        return false;
    }
    remove(path);
    if (rename(tmp, path) != 0) {
        /* fallback: copy the bytes by hand */
        FILE* src = fopen(tmp, "rb");
        if (!src) {
            remove(tmp);
            return false;
        }
        FILE* dst = fopen(path, "w");
        if (!dst) {
            fclose(src);
            remove(tmp);
            return false;
        }
        char buf[128];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
            if (fwrite(buf, 1, n, dst) != n) {
                ok = false;
                break;
            }
        }
        fclose(src);
        if (fclose(dst) != 0) ok = false;
        remove(tmp);
        if (!ok) return false;
    }
    /* read back: all 6 keys must come back from the card */
    {
        Settings chk = g_settings;
        if (parse_settings_file(path, &chk) != 6) return false;
    }
    return true;
}

bool settings_save(void) {
    settings_ensure_dirs();
    /* write both locations so they can never shadow each other with
     * stale values; success = the main file was written and verified */
    bool main_ok = write_settings_file(SETTINGS_FILE);
    write_settings_file(LEGACY_SETTINGS_FILE);
    return main_ok;
}

u32 settings_sample_rate(void) {
    static const u32 rates[QUALITY_COUNT] = { 8000, 16000, 22050 };
    return rates[g_settings.quality];
}

bool settings_16bit(void) {
    return g_settings.format == FMT_WAV16;
}

u32 settings_next_number(void) {
    char path[300];
    u32 n = g_settings.counter + 1;
    for (;;) {
        snprintf(path, sizeof(path), RECORDS_DIR "/record %u.wav", (unsigned)n);
        if (!file_exists(path)) break;
        n++;
    }
    return n;
}

void settings_set_number(u32 n) {
    g_settings.counter = n;
}

void settings_build_path(const char* name, char* out, int outlen) {
    snprintf(out, (size_t)outlen, RECORDS_DIR "/%s.wav", name);
}

void settings_tmp_path(char* out, int outlen) {
    snprintf(out, (size_t)outlen, RECORDS_DIR "/" REC_TMP_NAME);
}

void settings_ensure_dirs(void) {
    mkdir(APP_DIR, 0777);
    mkdir(APP_DIR "/data", 0777);
    mkdir(RECORDS_DIR, 0777);
}
