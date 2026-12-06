#ifndef PLAYER_H
#define PLAYER_H

#include <stdbool.h>

bool player_play(const char* path);
void player_stop(void);
bool player_is_playing(void);

#endif
