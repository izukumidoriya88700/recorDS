#ifndef RECORDER_H
#define RECORDER_H

#include <nds/ndstypes.h>
#include <stdbool.h>

typedef enum {
    REC_IDLE = 0,
    REC_RECORDING,
    REC_PAUSED,
    REC_FAILED
} RecState;

bool recorder_start(const char* path, u32 rate, bool bits16);
void recorder_pause(void);
bool recorder_resume(void);
u32 recorder_stop(void);
void recorder_poll(void);

RecState recorder_state(void);
int recorder_last_error(void);
u32 recorder_bytes(void);
u32 recorder_elapsed_ms(void);
u32 recorder_rate(void);
bool recorder_16bit(void);

void recorder_mic_callback(void* data, int length);

#endif
