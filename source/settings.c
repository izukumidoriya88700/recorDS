#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "settings.h"
#include "i18n.h"

Settings g_settings;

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
    g_settings.counter = 0;
}

bool settings_load(void) {
    FILE* f = fopen(SETTINGS_FILE, "r");
    if (!f) f = fopen(LEGACY_SETTINGS_FILE, "r");
    if (!f) return false;
    char line[64];
    Settings s = g_settings;
    while (fgets(line, sizeof(line), f)) {
        int v;
        if (sscanf(line, "format=%d", &v) == 1 && v >= 0 && v < FORMAT_COUNT) s.format = (AudioFormat)v;
        else if (sscanf(line, "quality=%d", &v) == 1 && v >= 0 && v < QUALITY_COUNT) s.quality = (Quality)v;
        else if (sscanf(line, "naming=%d", &v) == 1 && v >= 0 && v < NAMING_COUNT) s.naming = (NamingMode)v;
        else if (sscanf(line, "lang=%d", &v) == 1 && v >= 0 && v < LANG_COUNT) s.lang = v;
        else if (sscanf(line, "counter=%d", &v) == 1 && v >= 0) s.counter = (u32)v;
    }
    fclose(f);
    g_settings = s;
    return true;
}

bool settings_save(void) {
    settings_ensure_dirs();
    FILE* f = fopen(SETTINGS_FILE, "w");
    if (!f) return false;
    fprintf(f, "format=%d\n", (int)g_settings.format);
    fprintf(f, "quality=%d\n", (int)g_settings.quality);
    fprintf(f, "naming=%d\n", (int)g_settings.naming);
    fprintf(f, "lang=%d\n", g_settings.lang);
    fprintf(f, "counter=%u\n", (unsigned)g_settings.counter);
    fclose(f);
    return true;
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
