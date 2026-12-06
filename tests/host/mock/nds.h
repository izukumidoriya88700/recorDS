/* Mock of the libnds surface used by recorDS, for host-side tests. */
#ifndef MOCK_NDS_H
#define MOCK_NDS_H

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "nds/ndstypes.h"

typedef enum { MicFmt_Pcm8 = 0, MicFmt_Pcm16 = 1 } MicFmt;
typedef MicFmt MicFormat;
#define MicFormat_8Bit  MicFmt_Pcm8
#define MicFormat_12Bit MicFmt_Pcm16

typedef enum { SoundFmt_Pcm8 = 0, SoundFmt_Pcm16 = 1 } SoundFmt;
typedef SoundFmt SoundFormat;
#define SoundFormat_8Bit  SoundFmt_Pcm8
#define SoundFormat_16Bit SoundFmt_Pcm16

typedef void (*MicCallback)(void* completedBuffer, int length);
typedef void (*VoidFn)(void);

typedef enum {
    ClockDivider_1 = 0,
    ClockDivider_64 = 1,
    ClockDivider_256 = 2,
    ClockDivider_1024 = 3
} ClockDivider;

/* test hooks (implemented in test_main.c) */
extern int mock_mic_started;
extern int mock_mic_format;
extern int mock_mic_freq;
extern u32  mock_mic_bufsize;
extern int mock_play_count;
extern int mock_play_format;
extern u32  mock_play_size;
extern u32  mock_play_rate;
extern u16  mock_timer0_data;

int soundMicRecord(void* buffer, u32 bufferLength, MicFormat format, int freq, MicCallback callback);
void soundMicOff(void);
int soundPlaySample(const void* data, SoundFormat format, u32 dataSize, u16 freq, u8 volume, u8 pan, bool loop, u16 loopPoint);
void soundKill(int soundId);
void DC_InvalidateRange(const void* addr, u32 size);
void dmaCopy(const void* src, void* dst, u32 size);
void timerStart(int timer, ClockDivider divider, u16 ticks, VoidFn callback);
u16 timerStop(int timer);

#define TIMER0_DATA mock_timer0_data

#endif
