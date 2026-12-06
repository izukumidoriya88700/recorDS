#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "player.h"

#define PLAYER_MAX_BYTES (2u * 1024u * 1024u)

static int cur_channel = -1;
static u8* play_buf = NULL;

static u32 rd32(const u8* p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u16 rd16(const u8* p) {
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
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

    if (!found_data || rate == 0 || bits == 0) {
        fclose(f);
        return false;
    }

    bool stereo = channels >= 2;
    u32 load = data_size;
    if (bits == 16) load &= ~1u;
    if (stereo) load &= ~1u;
    if (load > PLAYER_MAX_BYTES) load = PLAYER_MAX_BYTES;

    play_buf = (u8*)malloc(load ? load : 1);
    if (!play_buf) {
        fclose(f);
        return false;
    }
    if (fread(play_buf, 1, load, f) != load) {
        free(play_buf);
        play_buf = NULL;
        fclose(f);
        return false;
    }
    fclose(f);

    u32 n = load;
    if (stereo) {
        if (bits == 8) {
            u32 half = load / 2;
            for (u32 j = 0; j < half; j++) play_buf[j] = play_buf[j * 2];
            n = half;
        } else {
            u16* p = (u16*)play_buf;
            u32 half = load / 4;
            for (u32 j = 0; j < half; j++) p[j] = p[j * 2];
            n = half * 2;
        }
    }

    cur_channel = soundPlaySample(play_buf, bits == 8 ? SoundFormat_8Bit : SoundFormat_16Bit,
                                  n, (u16)rate, 127, 64, false, 0);
    if (cur_channel < 0) {
        free(play_buf);
        play_buf = NULL;
        return false;
    }
    return true;
}

void player_stop(void) {
    if (cur_channel >= 0) {
        soundKill(cur_channel);
        cur_channel = -1;
    }
    if (play_buf) {
        free(play_buf);
        play_buf = NULL;
    }
}

bool player_is_playing(void) {
    return cur_channel >= 0;
}
