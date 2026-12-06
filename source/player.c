#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "player.h"

/* Streaming WAV player: a single looping sound channel plays a ring buffer
 * that is refilled in place from the SD card behind the play head, so
 * playback length is not limited by RAM and there are no channel
 * restarts (the old kill/restart scheme clicked at every chunk boundary
 * and dropped audio when a VBlank poll was late).
 *
 * Sync: the ARM7 sets the channel timer to (u16)(-0x1000000/freq) (libnds
 * SOUND_FREQ), so the real channel rate is (BUS_CLOCK/2)/X with X the reload.
 * A free-running ARM9 timer at BUS_CLOCK/1024 ticks at exactly 512/X samples
 * of the channel per tick (same base clock), which gives sample-exact
 * scheduling without any refresh-rate guesswork.
 *
 * Cache: the ARM9 fills the ring through its data cache while the ARM7
 * fetches samples with DMA from physical memory, so every refill ends
 * with DC_FlushRange or the hardware would play stale bytes (crackling). */

#define RING_BYTES      (64u * 1024u)
#define CHUNK_MIN_BYTES 8192u
#define CHUNK_MAX_BYTES (32u * 1024u)

static FILE* stream_file = NULL;
static u8* ring_buf = NULL;
static u32 ring_samples;
static u32 ring_bytes;
static u32 chunk_frames_max;
static u32 raw_frame;
static u32 mono_frame;
static u32 stream_rate;
static u32 stream_timer_x;
static SoundFormat stream_fmt;

static int stream_channel = -1;
static int stream_active;
static int stream_eof;
static u64 filled_upto;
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

/* Read at most one chunk of file data into the free region of the ring,
 * downmix stereo to mono in place and flush the cache so the ARM7 DMA
 * sees the new bytes. Returns true when something was written. */
static bool fill_ring(void) {
    if (stream_eof || !stream_file || !ring_buf) return false;

    u32 guard = stream_rate / 30u;
    if (filled_upto - consumed_samples + guard + 1u >= ring_samples) return false;

    u32 free_frames = ring_samples - (u32)(filled_upto - consumed_samples) - guard;
    u32 write_off = (u32)(filled_upto % ring_samples);
    u32 contig = ring_samples - write_off;
    u32 frames = chunk_frames_max;
    if (frames > free_frames) frames = free_frames;
    if (frames > contig) frames = contig;
    if (frames == 0) return false;

    u8* dst = ring_buf + write_off * mono_frame;
    u32 want = frames * raw_frame;
    u32 got = (u32)fread(dst, 1, want, stream_file);
    got -= got % raw_frame;
    if (got == 0) {
        stream_eof = 1;
        return false;
    }
    u32 got_frames = got / raw_frame;
    if (raw_frame != mono_frame) {
        if (mono_frame == 1) {
            for (u32 j = 0; j < got_frames; j++) dst[j] = dst[j * 2];
        } else {
            u16* p = (u16*)dst;
            for (u32 j = 0; j < got_frames; j++) p[j] = p[j * 2];
        }
    }
    DC_FlushRange(dst, got_frames * mono_frame);
    filled_upto += got_frames;
    if (got < want) stream_eof = 1;
    return true;
}

void player_stop(void) {
    if (stream_channel >= 0) {
        soundKill(stream_channel);
        stream_channel = -1;
    }
    stream_active = 0;
    ticks_end();
    if (ring_buf) {
        free(ring_buf);
        ring_buf = NULL;
    }
    if (stream_file) {
        fclose(stream_file);
        stream_file = NULL;
    }
    stream_eof = 0;
    filled_upto = 0;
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

    ring_samples = RING_BYTES / mono_frame;
    ring_bytes = ring_samples * mono_frame;

    chunk_frames_max = rate * raw_frame / 2u;
    if (chunk_frames_max < CHUNK_MIN_BYTES) chunk_frames_max = CHUNK_MIN_BYTES;
    if (chunk_frames_max > CHUNK_MAX_BYTES) chunk_frames_max = CHUNK_MAX_BYTES;
    chunk_frames_max /= raw_frame;
    if (chunk_frames_max == 0) chunk_frames_max = 1;
    if (chunk_frames_max > ring_samples) chunk_frames_max = ring_samples;

    ring_buf = (u8*)malloc(RING_BYTES);
    if (!ring_buf) {
        fclose(f);
        return false;
    }
    memset(ring_buf, bits == 8 ? 0x80 : 0x00, RING_BYTES);

    stream_file = f;
    stream_eof = 0;
    filled_upto = 0;
    consumed_samples = 0;

    while (fill_ring()) {}
    if (filled_upto == 0) {
        player_stop();
        return false;
    }

    ticks_begin();
    DC_FlushRange(ring_buf, ring_bytes);
    stream_channel = soundPlaySample(ring_buf, stream_fmt, ring_bytes,
                                     (u16)stream_rate, 127, 64, true, 0);
    if (stream_channel < 0) {
        player_stop();
        return false;
    }
    stream_active = 1;
    return true;
}

void player_poll(void) {
    if (!stream_active) return;
    ticks_poll();
    consumed_samples = tm_acc * 512u / stream_timer_x;

    while (fill_ring()) {}

    if (stream_eof && consumed_samples >= filled_upto) {
        player_stop();
    }
}

bool player_is_playing(void) {
    return stream_active;
}

u32 player_position_ms(void) {
    u64 pos = consumed_samples;
    if (pos > total_samples) pos = total_samples;
    return (u32)(pos * 1000u / stream_rate);
}

u32 player_duration_ms(void) {
    return (u32)(total_samples * 1000u / stream_rate);
}
