#ifndef I18N_H
#define I18N_H

typedef enum {
    LANG_FR = 0,
    LANG_EN,
    LANG_ES,
    LANG_IT,
    LANG_DE,
    LANG_COUNT
} Lang;

typedef enum {
    STR_TITLE,
    STR_RECORD,
    STR_RECORDINGS,
    STR_SETTINGS,
    STR_EXIT,
    STR_PAUSE,
    STR_RESUME,
    STR_STOP,
    STR_BACK,
    STR_READY,
    STR_RECORDING,
    STR_PAUSED,
    STR_TOUCH_REC,
    STR_SD_ERROR,
    STR_WRITE_ERROR,
    STR_OPEN_ERROR,
    STR_MEM_ERROR,
    STR_MIC_ERROR,
    STR_PLAY_ERROR,
    STR_TOO_LONG,
    STR_ASK_NAME,
    STR_KB_OK,
    STR_KB_CANCEL,
    STR_KB_SPACE,
    STR_KB_BACKSPACE,
    STR_KB_SHIFT,
    STR_LIST_EMPTY,
    STR_LIST_TAP,
    STR_PLAYING,
    STR_STOP_PLAY,
    STR_SET_FORMAT,
    STR_SET_QUALITY,
    STR_SET_NAMING,
    STR_SET_LANG,
    STR_SET_HINT,
    STR_NAMING_AUTO,
    STR_NAMING_ASK,
    STR_Q_LOW,
    STR_Q_MEDIUM,
    STR_Q_HIGH,
    STR_FMT8,
    STR_FMT16,
    STR_SD_CARD,
    STR_FREE,
    STR_MAX,
    STR_DELETE,
    STR_DEL_HINT,
    STR_CONFIRM_DEL,
    STR_YES,
    STR_NO,
    STR_DELETED,
    STR_THEME,
    STR_SAVED,
    STR_SAVE_ERR,
    STR_SAVE_FOUND,
    STR_SAVE_NONE,
    STR_COUNT
} StrId;

typedef struct {
    const char* native_name;
    const char* str[STR_COUNT];
} Language;

const Language* i18n_language(Lang lang);
const char* lang_native_name(Lang lang);

#endif
