/* Host-side tests for recorDS logic modules (recorder, player, settings,
 * i18n, keyboard) using a mock of the small libnds surface they use.
 *
 * Build & run:  make -f tests/host/Makefile test
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "nds.h"
#include "settings.h"
#include "i18n.h"
#include "recorder.h"
#include "player.h"
#include "keyboard.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

/* ---------------- mock libnds ---------------- */

static MicCallback mock_mic_cb;
int mock_mic_started = 0;
int mock_mic_format = -1;
int mock_mic_freq = 0;
u32 mock_mic_bufsize = 0;
int mock_play_count = 0;
int mock_play_format = -1;
u32 mock_play_size = 0;
u32 mock_play_rate = 0;
int mock_play_loop = 0;
int mock_flush_count = 0;
u16 mock_timer0_data = 0;
static int mock_timer_running = 0;

int soundMicRecord(void* buffer, u32 bufferLength, MicFormat format, int freq, MicCallback callback) {
    (void)buffer;
    mock_mic_started++;
    mock_mic_format = (int)format;
    mock_mic_freq = freq;
    mock_mic_bufsize = bufferLength;
    mock_mic_cb = callback;
    return 1;
}

void soundMicOff(void) {
    mock_mic_cb = NULL;
}

int soundPlaySample(const void* data, SoundFormat format, u32 dataSize, u16 freq,
                    u8 volume, u8 pan, bool loop, u16 loopPoint) {
    (void)data; (void)volume; (void)pan; (void)loopPoint;
    mock_play_count++;
    mock_play_format = (int)format;
    mock_play_size = dataSize;
    mock_play_rate = freq;
    mock_play_loop = loop ? 1 : 0;
    return 0;
}

void soundKill(int soundId) {
    (void)soundId;
}

void DC_InvalidateRange(const void* addr, u32 size) {
    (void)addr; (void)size;
}

void DC_FlushRange(const void* addr, u32 size) {
    (void)addr; (void)size;
    mock_flush_count++;
}

void dmaCopy(const void* src, void* dst, u32 size) {
    memcpy(dst, src, size);
}

void timerStart(int timer, ClockDivider divider, u16 ticks, VoidFn callback) {
    (void)timer; (void)divider; (void)ticks; (void)callback;
    mock_timer0_data = 0;
    mock_timer_running = 1;
}

u16 timerStop(int timer) {
    (void)timer;
    mock_timer_running = 0;
    return 0;
}

/* advance the fake hardware timer by n ticks (32728 ticks/s like the DS) */
static void advance_ticks(u32 n) {
    mock_timer0_data = (u16)(mock_timer0_data + (u16)n);
}

static void feed(const void* data, int len) {
    if (mock_mic_cb) mock_mic_cb((void*)data, len);
}

/* ---------------- helpers ---------------- */

static u8 pattern_byte(int i) {
    return (u8)(i * 7 + 3);
}

static void fill_pattern(u8* buf, int len) {
    for (int i = 0; i < len; i++) buf[i] = pattern_byte(i);
}

static u32 rd32f(FILE* f, long off) {
    u8 b[4];
    fseek(f, off, SEEK_SET);
    if (fread(b, 1, 4, f) != 4) return 0xFFFFFFFFu;
    return (u32)b[0] | ((u32)b[1] << 8) | ((u32)b[2] << 16) | ((u32)b[3] << 24);
}

static u16 rd16f(FILE* f, long off) {
    u8 b[2];
    fseek(f, off, SEEK_SET);
    if (fread(b, 1, 2, f) != 2) return 0xFFFF;
    return (u16)((u16)b[0] | ((u16)b[1] << 8));
}

static void rm_rf_records(void) {
    char path[300];
    for (int i = 0; i < 1000; i++) {
        snprintf(path, sizeof(path), RECORDS_DIR "/record %d.wav", i);
        remove(path);
    }
    remove(RECORDS_DIR "/" REC_TMP_NAME);
}

/* ---------------- settings ---------------- */

static void test_settings(void) {
    settings_defaults();
    CHECK(g_settings.format == FMT_WAV16);
    CHECK(g_settings.quality == Q_MEDIUM);
    CHECK(g_settings.naming == NAME_AUTO);
    CHECK(g_settings.lang == 0);
    CHECK(g_settings.theme == 0);
    CHECK(g_settings.counter == 0);

    g_settings.format = FMT_WAV8;
    g_settings.quality = Q_HIGH;
    g_settings.naming = NAME_ASK;
    g_settings.lang = LANG_DE;
    g_settings.theme = 5;
    g_settings.counter = 42;
    CHECK(settings_save());

    settings_defaults();
    CHECK(settings_load());
    CHECK(g_settings.format == FMT_WAV8);
    CHECK(g_settings.quality == Q_HIGH);
    CHECK(g_settings.naming == NAME_ASK);
    CHECK(g_settings.lang == LANG_DE);
    CHECK(g_settings.theme == 5);
    CHECK(g_settings.counter == 42);

    /* theme out of range in the file falls back to the default */
    {
        remove(SETTINGS_FILE);
        remove(LEGACY_SETTINGS_FILE);
        FILE* tf = fopen(SETTINGS_FILE, "w");
        CHECK(tf != NULL);
        fprintf(tf, "theme=99\n");
        fclose(tf);
        settings_defaults();
        CHECK(!settings_load());   /* nothing recognized -> keep defaults */
        CHECK(g_settings.theme == 0);
        /* restore the full roundtrip file for the checks below */
        g_settings.format = FMT_WAV8;
        g_settings.quality = Q_HIGH;
        g_settings.naming = NAME_ASK;
        g_settings.lang = LANG_DE;
        g_settings.theme = 5;
        g_settings.counter = 42;
        CHECK(settings_save());
    }

    /* atomic save: no .tmp leftover, and the saved file reloads */
    CHECK(settings_save());
    {
        char tmpchk[300];
        FILE* tf;
        snprintf(tmpchk, sizeof(tmpchk), SETTINGS_FILE ".tmp");
        tf = fopen(tmpchk, "rb");
        CHECK(tf == NULL);
        if (tf) fclose(tf);
    }
    g_settings.quality = Q_LOW;
    CHECK(settings_load());
    CHECK(g_settings.quality == Q_HIGH);

    /* a corrupt primary file must be ignored in favor of the legacy file */
    {
        FILE* sf = fopen(SETTINGS_FILE, "w");
        CHECK(sf != NULL);
        if (sf) {
            fputs("garbage!!!\n", sf);
            fclose(sf);
        }
        sf = fopen(LEGACY_SETTINGS_FILE, "w");
        CHECK(sf != NULL);
        if (sf) {
            fprintf(sf, "format=%d\n", (int)FMT_WAV8);
            fprintf(sf, "quality=%d\n", (int)Q_HIGH);
            fprintf(sf, "counter=9\n");
            fclose(sf);
        }
    }
    g_settings.format = FMT_WAV16;
    g_settings.quality = Q_LOW;
    g_settings.counter = 0;
    CHECK(settings_load());
    CHECK(g_settings.format == FMT_WAV8);
    CHECK(g_settings.quality == Q_HIGH);
    CHECK(g_settings.counter == 9);
    remove(SETTINGS_FILE);
    remove(LEGACY_SETTINGS_FILE);

    settings_defaults();

    rm_rf_records();
    g_settings.counter = 0;
    CHECK(settings_next_number() == 1);

    char path[300];
    snprintf(path, sizeof(path), RECORDS_DIR "/record 1.wav");
    FILE* f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f) fclose(f);
    CHECK(settings_next_number() == 2);
    snprintf(path, sizeof(path), RECORDS_DIR "/record 2.wav");
    f = fopen(path, "wb");
    if (f) fclose(f);
    CHECK(settings_next_number() == 3);

    settings_set_number(7);
    CHECK(g_settings.counter == 7);

    char p2[300];
    settings_build_path("hello world", p2, (int)sizeof(p2));
    CHECK(strcmp(p2, RECORDS_DIR "/hello world.wav") == 0);
    settings_tmp_path(p2, (int)sizeof(p2));
    CHECK(strcmp(p2, RECORDS_DIR "/" REC_TMP_NAME) == 0);
}

/* ---------------- i18n ---------------- */

static void test_i18n(void) {
    for (int l = 0; l < LANG_COUNT; l++) {
        const Language* L = i18n_language((Lang)l);
        CHECK(L != NULL);
        CHECK(L->native_name != NULL && L->native_name[0] != 0);
        for (int s = 0; s < STR_COUNT; s++) {
            CHECK(L->str[s] != NULL && L->str[s][0] != 0);
        }
    }
    CHECK(strcmp(i18n_language(LANG_FR)->native_name, "Francais") == 0);
    CHECK(strcmp(i18n_language(LANG_EN)->native_name, "English") == 0);
    CHECK(strcmp(i18n_language(LANG_ES)->native_name, "Espanol") == 0);
    CHECK(strcmp(i18n_language(LANG_IT)->native_name, "Italiano") == 0);
    CHECK(strcmp(i18n_language(LANG_DE)->native_name, "Deutsch") == 0);
    CHECK(i18n_language((Lang)999) == i18n_language(LANG_FR));
}

/* ---------------- keyboard ---------------- */

static void test_keyboard(void) {
    CHECK(keyboard_char(KB_QWERTY, 0, 0, false) == '1');
    CHECK(keyboard_char(KB_QWERTY, 0, 9, false) == '0');
    CHECK(keyboard_char(KB_QWERTY, 0, 10, false) == -1);
    CHECK(keyboard_char(KB_QWERTY, 1, 0, false) == 'q');
    CHECK(keyboard_char(KB_QWERTY, 2, 0, false) == 'a');
    CHECK(keyboard_char(KB_QWERTY, 3, 6, false) == 'm');
    CHECK(keyboard_char(KB_QWERTY, 3, 7, false) == -1);
    CHECK(keyboard_char(KB_QWERTY, 1, 0, true) == 'Q');
    CHECK(keyboard_char(KB_QWERTY, 4, 0, false) == -1);

    CHECK(keyboard_char(KB_AZERTY, 1, 0, false) == 'a');
    CHECK(keyboard_char(KB_AZERTY, 1, 1, false) == 'z');
    CHECK(keyboard_char(KB_AZERTY, 2, 0, false) == 'q');
    CHECK(keyboard_char(KB_AZERTY, 2, 9, false) == 'm');
    CHECK(keyboard_char(KB_AZERTY, 3, 0, false) == 'w');
    CHECK(keyboard_char(KB_AZERTY, 3, 5, false) == 'n');
    CHECK(keyboard_char(KB_AZERTY, 3, 6, false) == -1);

    CHECK(keyboard_char(KB_QWERTZ, 1, 0, false) == 'q');
    CHECK(keyboard_char(KB_QWERTZ, 1, 4, false) == 't');
    CHECK(keyboard_char(KB_QWERTZ, 1, 5, false) == 'z');
    CHECK(keyboard_char(KB_QWERTZ, 1, 6, false) == 'u');
    CHECK(keyboard_char(KB_QWERTZ, 2, 0, false) == 'a');
    CHECK(keyboard_char(KB_QWERTZ, 3, 0, false) == 'y');
    CHECK(keyboard_char(KB_QWERTZ, 3, 6, false) == 'm');
    CHECK(keyboard_char(KB_QWERTZ, 3, 7, false) == -1);
    CHECK(keyboard_char(KB_QWERTZ, 1, 0, true) == 'Q');

    CHECK(keyboard_special(4, 0) == KB_SHIFT);
    CHECK(keyboard_special(4, 3) == KB_SHIFT);
    CHECK(keyboard_special(4, 4) == KB_NONE);
    CHECK(keyboard_special(4, 6) == KB_BACKSPACE);
    CHECK(keyboard_special(5, 0) == KB_SPACE);
    CHECK(keyboard_special(5, 6) == KB_OK);
    CHECK(keyboard_special(5, 8) == KB_CANCEL);
    CHECK(keyboard_special(0, 0) == KB_NONE);
}

/* ---------------- recorder ---------------- */

static void test_recorder(void) {
    const u32 rate = 16000;
    char path[300];
    snprintf(path, sizeof(path), RECORDS_DIR "/testrec.wav");
    remove(path);

    /* callback while idle must be ignored */
    u8 junk[16];
    recorder_mic_callback(junk, (int)sizeof(junk));
    CHECK(recorder_bytes() == 0);

    CHECK(recorder_start(path, rate, true));
    CHECK(recorder_state() == REC_RECORDING);
    CHECK(mock_mic_started == 1);
    CHECK(mock_mic_format == (int)MicFormat_12Bit);
    CHECK(mock_mic_freq == (int)rate);
    CHECK(mock_mic_bufsize > 0);

    /* double start refused */
    CHECK(!recorder_start(path, rate, true));

    /* feed 15000 bytes in chunks of 1500 (500 ms of 16 kHz 16-bit mono) */
    u8 chunk[1500];
    for (int c = 0; c < 10; c++) {
        fill_pattern(chunk, (int)sizeof(chunk));
        feed(chunk, (int)sizeof(chunk));
        recorder_poll();
    }
    CHECK(recorder_bytes() == 15000);
    CHECK(recorder_elapsed_ms() == 468); /* 15000*1000/32000 */

    /* pause stops the mic, data kept */
    recorder_pause();
    CHECK(recorder_state() == REC_PAUSED);
    CHECK(recorder_bytes() == 15000);

    /* resume restarts the mic */
    CHECK(recorder_resume());
    CHECK(recorder_state() == REC_RECORDING);
    CHECK(mock_mic_started == 2);

    /* resume without pause refused */
    CHECK(!recorder_resume());

    fill_pattern(chunk, (int)sizeof(chunk));
    feed(chunk, (int)sizeof(chunk));
    recorder_poll();
    CHECK(recorder_bytes() == 16500);

    u32 total = recorder_stop();
    CHECK(total == 16500);
    CHECK(recorder_state() == REC_IDLE);
    CHECK(recorder_bytes() == 0);

    /* validate the WAV file */
    FILE* f = fopen(path, "rb");
    CHECK(f != NULL);
    if (!f) return;
    u8 tag[4];
    fseek(f, 0, SEEK_SET);
    CHECK(fread(tag, 1, 4, f) == 4 && memcmp(tag, "RIFF", 4) == 0);
    CHECK(rd32f(f, 4) == 36 + 16500);
    fseek(f, 8, SEEK_SET);
    CHECK(fread(tag, 1, 4, f) == 4 && memcmp(tag, "WAVE", 4) == 0);
    fseek(f, 12, SEEK_SET);
    CHECK(fread(tag, 1, 4, f) == 4 && memcmp(tag, "fmt ", 4) == 0);
    CHECK(rd32f(f, 16) == 16);          /* PCM fmt chunk size */
    CHECK(rd16f(f, 20) == 1);           /* PCM */
    CHECK(rd16f(f, 22) == 1);           /* mono */
    CHECK(rd32f(f, 24) == rate);
    CHECK(rd32f(f, 28) == rate * 2);    /* byte rate */
    CHECK(rd16f(f, 32) == 2);           /* block align */
    CHECK(rd16f(f, 34) == 16);          /* bits */
    fseek(f, 36, SEEK_SET);
    CHECK(fread(tag, 1, 4, f) == 4 && memcmp(tag, "data", 4) == 0);
    CHECK(rd32f(f, 40) == 16500);

    /* data content matches what was fed (same 1500-byte chunk pattern) */
    fseek(f, 44, SEEK_SET);
    int ok = 1;
    for (int i = 0; i < 16500 && ok; i++) {
        int c = fgetc(f);
        if (c != pattern_byte(i % 1500)) ok = 0;
    }
    CHECK(ok);
    fclose(f);

    /* streaming playback of the produced file: one looping channel over
     * a 64KB ring buffer, cache flushed for the ARM7 */
    mock_play_count = 0;
    mock_flush_count = 0;
    CHECK(player_play(path));
    CHECK(player_is_playing());
    CHECK(mock_play_count == 1);
    CHECK(mock_play_loop == 1);
    CHECK(mock_play_size == 65536);
    CHECK(mock_flush_count > 0);
    CHECK(mock_play_rate == rate);
    CHECK(mock_play_format == (int)SoundFormat_16Bit);
    CHECK(player_duration_ms() == 515); /* 8250 frames */

    advance_ticks(500);
    player_poll();
    CHECK(player_is_playing());
    CHECK(player_position_ms() > 0);
    CHECK(player_position_ms() < 515);

    /* playback must stop by itself at end of file */
    int guard = 0;
    while (player_is_playing() && guard++ < 400) {
        advance_ticks(500);
        player_poll();
    }
    CHECK(!player_is_playing());
    player_stop();
    CHECK(!player_is_playing());

    remove(path);

    /* spectrum analyzer on a clean 440 Hz sine (separate recording so the
     * WAV checks above stay untouched) */
    {
        char spath[300];
        snprintf(spath, sizeof(spath), RECORDS_DIR "/spectest.wav");
        remove(spath);
        CHECK(recorder_start(spath, rate, true));
        s16 sine[750];
        for (int i = 0; i < 750; i++) {
            double t = 2.0 * 3.14159265358979 * 440.0 * i / 16000.0;
            sine[i] = (s16)(9000.0 * sin(t));
        }
        feed(sine, (int)sizeof(sine));
        recorder_poll();
        int bands[26];
        recorder_spectrum(bands, 26);
        int lo = 0, hi = 0;
        for (int i = 0; i < 26; i++) {
            CHECK(bands[i] >= 0 && bands[i] <= 10);
            if (bands[i] > 0) {
                if (i < 13) lo++; else hi++;
            }
        }
        CHECK(lo > 0);          /* energy around 440 Hz (bands 8-10) */
        CHECK(hi == 0);         /* nothing up at 1.4 kHz+ (noise floor) */
        recorder_spectrum(NULL, 26);   /* must be ignored, not crash */
        recorder_spectrum(bands, 0);   /* ditto */
        CHECK(recorder_stop() == sizeof(sine));
        remove(spath);
    }
}

static void test_recorder_8bit(void) {
    const u32 rate = 8000;
    char path[300];
    snprintf(path, sizeof(path), RECORDS_DIR "/testrec8.wav");
    remove(path);

    CHECK(recorder_start(path, rate, false));
    CHECK(mock_mic_format == (int)MicFormat_8Bit);
    u8 chunk[400];
    fill_pattern(chunk, (int)sizeof(chunk));
    feed(chunk, (int)sizeof(chunk));
    recorder_poll();
    CHECK(recorder_stop() == 400);

    FILE* f = fopen(path, "rb");
    CHECK(f != NULL);
    if (!f) return;
    CHECK(rd32f(f, 24) == rate);
    CHECK(rd32f(f, 28) == rate);        /* byte rate = 8000 * 1 */
    CHECK(rd16f(f, 32) == 1);           /* block align */
    CHECK(rd16f(f, 34) == 8);           /* bits */
    CHECK(rd32f(f, 40) == 400);
    fclose(f);

    mock_play_count = 0;
    CHECK(player_play(path));
    CHECK(mock_play_format == (int)SoundFormat_8Bit);
    CHECK(mock_play_size == 65536);
    CHECK(mock_play_rate == rate);
    CHECK(player_duration_ms() == 50);
    int guard = 0;
    while (player_is_playing() && guard++ < 100) {
        advance_ticks(500);
        player_poll();
    }
    CHECK(!player_is_playing());
    player_stop();
    remove(path);
}

static void test_player_stereo(void) {
    /* build a stereo 16-bit WAV: 1000 frames, 4000 bytes of data */
    char path[300];
    snprintf(path, sizeof(path), RECORDS_DIR "/stereo.wav");
    FILE* f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    u8 hdr[44] = {
        'R','I','F','F', 0,0,0,0, 'W','A','V','E','f','m','t',' ',
        16,0,0,0, 1,0, 2,0, 0,0,0,0, 0,0,0,0, 4,0, 16,0, 'd','a','t','a', 0,0,0,0
    };
    u32 rate = 8000;
    u32 byte_rate = rate * 4;
    hdr[24] = (u8)(rate & 0xFF); hdr[25] = (u8)((rate >> 8) & 0xFF);
    hdr[26] = (u8)((rate >> 16) & 0xFF); hdr[27] = (u8)((rate >> 24) & 0xFF);
    hdr[28] = (u8)(byte_rate & 0xFF); hdr[29] = (u8)((byte_rate >> 8) & 0xFF);
    hdr[30] = (u8)((byte_rate >> 16) & 0xFF); hdr[31] = (u8)((byte_rate >> 24) & 0xFF);
    u32 data_size = 4000;
    hdr[40] = (u8)(data_size & 0xFF); hdr[41] = (u8)((data_size >> 8) & 0xFF);
    fwrite(hdr, 1, 44, f);
    u8* data = malloc(data_size);
    fill_pattern(data, (int)data_size);
    fwrite(data, 1, data_size, f);
    free(data);
    fclose(f);

    mock_play_count = 0;
    CHECK(player_play(path));
    CHECK(mock_play_count == 1);
    /* stereo is downmixed to mono: left channel only */
    CHECK(mock_play_size == 65536);
    CHECK(mock_play_rate == 8000);
    CHECK(mock_play_format == (int)SoundFormat_16Bit);
    CHECK(player_duration_ms() == 125);
    int guard = 0;
    while (player_is_playing() && guard++ < 100) {
        advance_ticks(500);
        player_poll();
    }
    CHECK(!player_is_playing());
    player_stop();
    remove(path);
}

static void test_player_errors(void) {
    mock_play_count = 0;
    CHECK(!player_play(RECORDS_DIR "/does_not_exist.wav"));
    CHECK(mock_play_count == 0);

    char path[300];
    snprintf(path, sizeof(path), RECORDS_DIR "/bad.wav");
    FILE* f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f) {
        fwrite("NOTAWAVEFILE........", 1, 20, f);
        fclose(f);
    }
    CHECK(!player_play(path));
    remove(path);
}

int main(void) {
    test_settings();
    test_i18n();
    test_keyboard();
    test_recorder();
    test_recorder_8bit();
    test_player_stereo();
    test_player_errors();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
