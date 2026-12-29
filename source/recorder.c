#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recorder.h"
#include "i18n.h"

#define STAGE_SIZE 8192
#define WAV_HEADER_SIZE 44

static FILE* rec_file = NULL;
static u32 rec_rate;
static bool rec_bits16;
static u32 rec_bytes;
static RecState rec_state = REC_IDLE;
static int rec_error;

static u8* mic_buf = NULL;
static u32 mic_buf_size;

static u8 stage[2][STAGE_SIZE];
static u32 stage_len[2];
static volatile signed char stage_active;
static volatile bool stage_flush_pending;
static volatile signed char stage_flush_idx;

/* ---------------- spectrum analyzer ---------------- */

#define SPEC_N 256                 /* analyzed window, in samples */
#define SPEC_BANDS 26              /* number of frequency bands */

/* Goertzel coefficients 2*cos(2*pi*f/rate) in Q1.13, precomputed for the
 * three supported sample rates. Band centres are roughly logarithmic from
 * 80 Hz to 7 kHz (26 bands). Bands above ~0.95*rate/2 are zeroed (their
 * coefficient becomes 0 and they are reported as empty). */
static const s16 spec_coeff_8000[SPEC_BANDS] = {
     16352, 16338, 16318, 16290, 16249, 16191, 16108, 15990, 15821, 15582, 15240, 14757, 14074,
     13115, 11778,  9937,  7444,  4154,   -18, -4982,-10266,-14729,     0,     0,     0,     0,
};
static const s16 spec_coeff_16000[SPEC_BANDS] = {
     16376, 16372, 16367, 16360, 16350, 16336, 16315, 16285, 16243, 16182, 16096, 15972, 15796,
     15545, 15189, 14684, 13971, 12971, 11579,  9665,  7080,  3682,  -599, -5640,-10900,-15137,
};
static const s16 spec_coeff_22050[SPEC_BANDS] = {
     16380, 16378, 16375, 16372, 16366, 16359, 16348, 16332, 16310, 16278, 16232, 16167, 16073,
     15941, 15751, 15481, 15098, 14556, 13791, 12719, 11230,  9190,  6447,  2869, -1590, -6739,
};

static s16 spec_hist[SPEC_N];      /* ring of the latest samples */
static u32 spec_pos;               /* next write index in the ring */
static u32 spec_count;             /* valid samples in the ring (<= SPEC_N) */

static s32 isqrt32(s32 v) {
    s32 res = 0, bit = 1 << 30;
    if (v <= 0) return 0;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= res + bit) {
            v -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

/* append freshly captured mic samples to the analyzer ring */
static void spec_capture(const u8* p, u32 len) {
    int bps = rec_bits16 ? 2 : 1;
    u32 n = len / (u32)bps;
    for (u32 i = 0; i < n; i++) {
        s16 v;
        if (bps == 2) {
            v = (s16)(p[0] | (p[1] << 8));
            p += 2;
        } else {
            v = (s16)((((int)p[0]) - 128) << 8);
            p += 1;
        }
        spec_hist[spec_pos] = v;
        spec_pos = (spec_pos + 1u) & (SPEC_N - 1u);
        if (spec_count < SPEC_N) spec_count++;
    }
}

static void write_u32_le(FILE* f, long offset, u32 v) {
    u8 b[4];
    b[0] = (u8)(v & 0xFF);
    b[1] = (u8)((v >> 8) & 0xFF);
    b[2] = (u8)((v >> 16) & 0xFF);
    b[3] = (u8)((v >> 24) & 0xFF);
    fseek(f, offset, SEEK_SET);
    fwrite(b, 1, 4, f);
    fseek(f, 0, SEEK_END);
}

static void update_header(void) {
    if (!rec_file) return;
    write_u32_le(rec_file, 4, 36 + rec_bytes);
    write_u32_le(rec_file, 40, rec_bytes);
}

static bool flush_stage(int idx) {
    if (!rec_file || stage_len[idx] == 0) return true;
    if (fwrite(stage[idx], 1, stage_len[idx], rec_file) != stage_len[idx]) {
        rec_error = STR_WRITE_ERROR;
        return false;
    }
    rec_bytes += stage_len[idx];
    stage_len[idx] = 0;
    update_header();
    return true;
}

void recorder_mic_callback(void* data, int length) {
    if (rec_state != REC_RECORDING || !data || length <= 0) return;
    DC_InvalidateRange(data, (u32)length);
    spec_capture((const u8*)data, (u32)length);
    int cur = stage_active;
    if (stage_len[cur] + (u32)length > STAGE_SIZE) {
        if (stage_flush_pending) return;
        stage_flush_idx = (signed char)cur;
        stage_flush_pending = true;
        cur = stage_active ^ 1;
        stage_active = (signed char)cur;
        stage_len[cur] = 0;
    }
    if (stage_len[cur] + (u32)length > STAGE_SIZE) return;
    memcpy(&stage[cur][stage_len[cur]], data, (size_t)length);
    stage_len[cur] += (u32)length;
}

void recorder_poll(void) {
    if (!stage_flush_pending) return;
    stage_flush_pending = false;
    if (!flush_stage(stage_flush_idx)) {
        if (rec_state == REC_RECORDING) {
            soundMicOff();
            rec_state = REC_FAILED;
        }
    }
}

bool recorder_start(const char* path, u32 rate, bool bits16) {
    if (rec_state != REC_IDLE || !path) return false;
    rec_error = 0;
    mic_buf_size = rate * (bits16 ? 2u : 1u) / 30u * 2u;
    if (mic_buf_size < 512) mic_buf_size = 512;
    mic_buf = (u8*)malloc(mic_buf_size);
    if (!mic_buf) {
        rec_error = STR_MEM_ERROR;
        return false;
    }
    rec_file = fopen(path, "wb");
    if (!rec_file) {
        free(mic_buf);
        mic_buf = NULL;
        rec_error = STR_OPEN_ERROR;
        return false;
    }
    rec_rate = rate;
    rec_bits16 = bits16;
    rec_bytes = 0;
    spec_pos = 0;
    spec_count = 0;
    stage_len[0] = 0;
    stage_len[1] = 0;
    stage_active = 0;
    stage_flush_pending = false;

    {
        u16 bits = bits16 ? 16 : 8;
        u16 align = (u16)(bits / 8);
        u32 byte_rate = rate * align;
        u8 hdr[WAV_HEADER_SIZE] = {
            'R', 'I', 'F', 'F', 0, 0, 0, 0,
            'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
            16, 0, 0, 0,
            1, 0,
            1, 0,
            (u8)(rate & 0xFF), (u8)((rate >> 8) & 0xFF),
            (u8)((rate >> 16) & 0xFF), (u8)((rate >> 24) & 0xFF),
            (u8)(byte_rate & 0xFF), (u8)((byte_rate >> 8) & 0xFF),
            (u8)((byte_rate >> 16) & 0xFF), (u8)((byte_rate >> 24) & 0xFF),
            (u8)(align & 0xFF), 0,
            (u8)bits, 0,
            'd', 'a', 't', 'a', 0, 0, 0, 0
        };
        fwrite(hdr, 1, WAV_HEADER_SIZE, rec_file);
    }
    update_header();

    rec_state = REC_RECORDING;
    if (!soundMicRecord(mic_buf, mic_buf_size, bits16 ? MicFormat_12Bit : MicFormat_8Bit,
                        (int)rate, recorder_mic_callback)) {
        fclose(rec_file);
        rec_file = NULL;
        free(mic_buf);
        mic_buf = NULL;
        rec_state = REC_IDLE;
        rec_error = STR_MIC_ERROR;
        return false;
    }
    return true;
}

void recorder_pause(void) {
    if (rec_state != REC_RECORDING) return;
    soundMicOff();
    rec_state = REC_PAUSED;
}

bool recorder_resume(void) {
    if (rec_state != REC_PAUSED || !mic_buf) return false;
    if (!soundMicRecord(mic_buf, mic_buf_size, rec_bits16 ? MicFormat_12Bit : MicFormat_8Bit,
                        (int)rec_rate, recorder_mic_callback)) {
        rec_error = STR_MIC_ERROR;
        return false;
    }
    rec_state = REC_RECORDING;
    return true;
}

u32 recorder_stop(void) {
    soundMicOff();
    if (stage_flush_pending) {
        stage_flush_pending = false;
        flush_stage(stage_flush_idx);
    }
    if (rec_file) {
        flush_stage(0);
        flush_stage(1);
        fclose(rec_file);
        rec_file = NULL;
    }
    free(mic_buf);
    mic_buf = NULL;
    u32 total = rec_bytes;
    rec_bytes = 0;
    rec_state = REC_IDLE;
    return total;
}

RecState recorder_state(void) {
    return rec_state;
}

int recorder_last_error(void) {
    return rec_error;
}

u32 recorder_bytes(void) {
    return rec_bytes + stage_len[0] + stage_len[1];
}

u32 recorder_elapsed_ms(void) {
    u32 bps = rec_rate * (rec_bits16 ? 2u : 1u);
    if (bps == 0) return 0;
    return recorder_bytes() * 1000u / bps;
}

u32 recorder_rate(void) {
    return rec_rate;
}

bool recorder_16bit(void) {
    return rec_bits16;
}

void recorder_spectrum(int* bands, int nbands) {
    int b;
    if (!bands || nbands <= 0) return;
    if (nbands > SPEC_BANDS) nbands = SPEC_BANDS;
    if (rec_state == REC_IDLE || spec_count == 0) {
        for (b = 0; b < nbands; b++) bands[b] = 0;
        return;
    }
    const s16* coeff = (rec_rate <= 10000u) ? spec_coeff_8000
                     : (rec_rate <= 18000u) ? spec_coeff_16000
                     : spec_coeff_22050;

    /* raw window, oldest sample first (16-bit PCM scale) */
    s32 win[SPEC_N];
    u32 start = (spec_pos + SPEC_N - spec_count) & (SPEC_N - 1u);
    s32 peak = 0;
    for (u32 i = 0; i < spec_count; i++) {
        s32 v = spec_hist[(start + i) & (SPEC_N - 1u)];
        win[i] = v;
        if (v > peak) peak = v;
        if (-v > peak) peak = -v;
    }
    for (u32 i = spec_count; i < SPEC_N; i++) win[i] = 0;

    /* silence gate: below this level it's just background noise */
    if (peak < 300) {
        for (b = 0; b < nbands; b++) bands[b] = 0;
        return;
    }
    /* fixed scale (no auto gain: keeps the display calm and prevents
     * background noise from lighting the low bands) */
    s16 winq[SPEC_N];
    for (u32 i = 0; i < SPEC_N; i++) {
        s32 x = win[i] >> 3;
        if (x > 128) x = 128;
        else if (x < -128) x = -128;
        winq[i] = (s16)x;
    }

    for (b = 0; b < nbands; b++) {
        s32 c = coeff[b];
        if (c == 0) { bands[b] = 0; continue; }
        s32 s1 = 0, s2 = 0;
        for (int i = 0; i < SPEC_N; i++) {
            s32 s = winq[i] + ((c * s1) >> 13) - s2;
            s2 = s1;
            s1 = s;
        }
        s64 p = (s64)s1 * s1 + (s64)s2 * s2 - ((s64)c * s1 >> 13) * s2;
        if (p < 0) p = 0;
        /* band floor: ignore the residual noise each band picks up */
        s32 mag = isqrt32((s32)p);
        if (mag < 2200) { bands[b] = 0; continue; }
        s32 h = (mag - 2200) / 1638;      /* ~10 bars at full scale */
        if (h > 10) h = 10;
        bands[b] = h;
    }
}
