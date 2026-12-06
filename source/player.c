#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "player.h"

/* Streaming WAV player: reads the file chunk by chunk from the SD card and
 * refeeds the sound hardware, so playback length is not limited by RAM.
 *
 * Sync: the ARM7 sets the channel timer to (u16)(-0x1000000/freq) (libnds
 * SOUND_FREQ), so the real channel rate is (BUS_CLOCK/2)/X with X the reload.
 * A free-running ARM9 timer at BUS_CLOCK/1024 ticks at exactly 512/X samples
 * of the channel per tick (same base clock), which gives sample-exact
 * scheduling without any refresh-rate guesswork. */

#define STREAM_BUF_BYTES (32u * 1024u)
#define STREAM_MIN_CHUNK 8192u
#define STREAM_MAX_CHUNK STREAM_BUF_BYTES

static FILE* stream_file = NULL;
static u8* stream_buf[2] = { NULL, NULL };
static u32 chunk_frames[2];
static bool chunk_final[2];
static u32 full_chunk_raw;
static u32 raw_frame;
static u32 mono_frame;
static u32 stream_rate;
static u32 stream_timer_x;
static SoundFormat stream_fmt;

static int stream_channel = -1;
static int stream_active;
static u64 samples_target;
static u64 total_samples;
static u64 consumed_samples;

static bool tm_running;
static u16 tm_prev;
static u64 tm_acc;

static u32 rd32(const u8* p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u16 rd16(const u8* p) {
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static void ticks_begin(void) {
    timerStart(0, ClockDivider_1024, 0, NULL);
    tm_prev = (u16)TIMER0_DATA;
    tm_acc = 0;
    tm_running = true;
}

static void ticks_poll(void) {
    if (!tm_running) return;
    u16 cur = (u16)TIMER0_DATA;
    tm_acc += (u32)(cur - tm_prev) & 0xFFFFu;
    tm_prev = cur;
}

static void ticks_end(void) {
    tm_running = false;
    timerStop(0);
}

static void load_chunk(int idx) {
    chunk_frames[idx] = 0;
    chunk_final[idx] = true;
    if (!stream_file) return;
    u32 got = (u32)fread(stream_buf[idx], 1, full_chunk_raw, stream_file);
    got -= got % raw_frame;
    if (got == 0) return;
    u32 frames = got / raw_frame;
    if (raw_frame != mono_frame) {
        if (mono_frame == 1) {
            u8* p = stream_buf[idx];
            for (u32 j = 0; j < frames; j++) p[j] = p[j * 2];
        } else {
            u16* p = (u16*)stream_buf[idx];
            for (u32 j = 0; j < frames; j++) p[j] = p[j * 2];
        }
    }
    chunk_frames[idx] = frames;
    chunk_final[idx] = got < full_chunk_raw;
}

static bool start_chunk(int idx) {
    u32 bytes = chunk_frames[idx] * mono_frame;
    stream_channel = soundPlaySample(stream_buf[idx], stream_fmt, bytes,
                                     (u16)stream_rate, 127, 64, false, 0);
    return stream_channel >= 0;
}

void player_stop(void) {
    if (stream_channel >= 0) {
        soundKill(stream_channel);
        stream_channel = -1;
    }
    ticks_end();
    for (int i = 0; i < 2; i++) {
        if (stream_buf[i]) {
            free(stream_buf[i]);
            stream_buf[i] = NULL;
        }
    }
    if (stream_file) {
        fclose(stream_file);
        stream_file = NULL;
    }
    samples_target = 0;
    total_samples = 0;
    consumed_samples = 0;
}

bool player_play(const char* path) {
    player_stop();
    FILE* f = fopen(path, "rb");
    if (!f) return false;

    u8 hdr[12];
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        fclose(f);
        return false;
    }

    u32 rate = 0;
    u16 bits = 0;
    u16 channels = 1;
    bool found_data = false;
    u32 data_size = 0;

    for (;;) {
        u8 ch[8];
        if (fread(ch, 1, 8, f) != 8) break;
        u32 sz = rd32(ch + 4);
        if (memcmp(ch, "fmt ", 4) == 0) {
            u8 fmt[16];
            u32 rd = sz < 16 ? sz : 16;
            if (fread(fmt, 1, rd, f) != rd) break;
            if (sz > rd) fseek(f, (long)(sz - rd), SEEK_CUR);
            channels = rd16(fmt + 2);
            rate = rd32(fmt + 4);
            bits = rd16(fmt + 14);
            if (bits != 8 && bits != 16) { fclose(f); return false; }
        } else if (memcmp(ch, "data", 4) == 0) {
            data_size = sz;
            found_data = true;
            break;
        } else {
            fseek(f, (long)((sz + 1) & ~1u), SEEK_CUR);
        }
    }

    if (!found_data || rate == 0 || bits == 0 || data_size == 0) {
        fclose(f);
        return false;
    }

    raw_frame = (u32)(bits / 8) * channels;
    mono_frame = bits / 8;
    stream_rate = rate;
    stream_fmt = bits == 8 ? SoundFormat_8Bit : SoundFormat_16Bit;
    stream_timer_x = 16777216u / rate;
    if (stream_timer_x == 0) stream_timer_x = 1;
    total_samples = data_size / raw_frame;

    full_chunk_raw = rate * raw_frame / 2u;
    if (full_chunk_raw < STREAM_MIN_CHUNK) full_chunk_raw = STREAM_MIN_CHUNK;
    if (full_chunk_raw > STREAM_MAX_CHUNK) full_chunk_raw = STREAM_MAX_CHUNK;
    full_chunk_raw -= full_chunk_raw % raw_frame;

    for (int i = 0; i < 2; i++) {
        stream_buf[i] = (u8*)malloc(STREAM_BUF_BYTES);
        if (!stream_buf[i]) {
            fclose(f);
            player_stop();
            return false;
        }
    }
    stream_file = f;

    load_chunk(0);
    if (chunk_frames[0] == 0) {
        player_stop();
        return false;
    }
    load_chunk(1);

    ticks_begin();
    if (!start_chunk(0)) {
        player_stop();
        return false;
    }
    stream_active = 0;
    samples_target = chunk_frames[0];
    return true;
}

void player_poll(void) {
    if (stream_channel < 0) return;
    ticks_poll();
    consumed_samples = tm_acc * 512u / stream_timer_x;

    u64 margin = stream_rate / 60u;
    u64 kill_at = samples_target;
    if (samples_target > margin && !chunk_final[stream_active]) {
        kill_at = samples_target - margin;
    }
    if (consumed_samples < kill_at) return;

    if (chunk_final[stream_active]) {
        player_stop();
        return;
    }
    int nxt = stream_active ^ 1;
    if (chunk_frames[nxt] == 0) {
        player_stop();
        return;
    }
    soundKill(stream_channel);
    if (!start_chunk(nxt)) {
        player_stop();
        return;
    }
    stream_active = nxt;
    samples_target += chunk_frames[nxt];
    load_chunk(nxt ^ 1);
}

bool player_is_playing(void) {
    return stream_channel >= 0;
}

u32 player_position_ms(void) {
    u64 pos = consumed_samples;
    if (pos > total_samples) pos = total_samples;
    return (u32)(pos * 1000u / stream_rate);
}

u32 player_duration_ms(void) {
    return (u32)(total_samples * 1000u / stream_rate);
}
