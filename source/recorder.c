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
