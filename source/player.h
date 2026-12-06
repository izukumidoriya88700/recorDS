#ifndef PLAYER_H
#define PLAYER_H

#include <nds/ndstypes.h>
#include <stdbool.h>

bool player_play(const char* path);
void player_stop(void);
void player_poll(void);
bool player_is_playing(void);
u32 player_position_ms(void);
u32 player_duration_ms(void);

#endif
