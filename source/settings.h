#ifndef SETTINGS_H
#define SETTINGS_H

#include <nds/ndstypes.h>
#include <stdbool.h>

#ifndef APP_DIR
#define APP_DIR "/recorDS"
#endif
#ifndef SETTINGS_FILE
#define SETTINGS_FILE APP_DIR "/data/settings.cfg"
#endif
#ifndef LEGACY_SETTINGS_FILE
#define LEGACY_SETTINGS_FILE APP_DIR "/settings.cfg"
#endif
#ifndef RECORDS_DIR
#define RECORDS_DIR APP_DIR "/recordings"
#endif
#ifndef REC_TMP_NAME
#define REC_TMP_NAME "_rec_tmp.wav"
#endif

typedef enum {
    FMT_WAV8 = 0,
    FMT_WAV16 = 1,
    FORMAT_COUNT = 2
} AudioFormat;

typedef enum {
    Q_LOW = 0,
    Q_MEDIUM = 1,
    Q_HIGH = 2,
    QUALITY_COUNT = 3
} Quality;

typedef enum {
    NAME_AUTO = 0,
    NAME_ASK = 1,
    NAMING_COUNT = 2
} NamingMode;

typedef struct {
    AudioFormat format;
    Quality quality;
    NamingMode naming;
    int lang;
    int theme;      /* UI color theme, 0..6 (see ui.h UI_THEME_COUNT) */
    u32 counter;
} Settings;

extern Settings g_settings;

void settings_defaults(void);
bool settings_load(void);
bool settings_loaded(void);
bool settings_save(void);
u32 settings_sample_rate(void);
bool settings_16bit(void);
u32 settings_next_number(void);
void settings_set_number(u32 n);
void settings_build_path(const char* name, char* out, int outlen);
void settings_tmp_path(char* out, int outlen);
void settings_ensure_dirs(void);

#endif
