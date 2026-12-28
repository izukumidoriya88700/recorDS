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
extern int mock_play_loop;
extern int mock_flush_count;
extern u16  mock_timer0_data;

int soundMicRecord(void* buffer, u32 bufferLength, MicFormat format, int freq, MicCallback callback);
void soundMicOff(void);
int soundPlaySample(const void* data, SoundFormat format, u32 dataSize, u16 freq, u8 volume, u8 pan, bool loop, u16 loopPoint);
void soundKill(int soundId);
void DC_InvalidateRange(const void* addr, u32 size);
void DC_FlushRange(const void* addr, u32 size);
void dmaCopy(const void* src, void* dst, u32 size);
void timerStart(int timer, ClockDivider divider, u16 ticks, VoidFn callback);
u16 timerStop(int timer);

#define TIMER0_DATA mock_timer0_data

/* --- minimal video/console/input surface used by ui.c and main.c ---
 * Enough for host-side syntax checks (-fsyntax-only), not for linking. */

#define RGB15(r, g, b) ((u16)((r) | ((g) << 5) | ((b) << 10)))
#define MODE_0_2D 0x0
#define MODE_5_2D 0x10005
#define DISPLAY_BG2_ACTIVE (1 << 10)

#define VRAM_A_MAIN_BG 0
#define VRAM_C_SUB_BG 2

extern u16 BG_PALETTE[256];
extern u16 BG_PALETTE_SUB[256];
extern u16 BG_GFX[256 * 192];
extern u16 BG_GFX_SUB[256 * 192];

void videoSetMode(u32 mode);
void videoSetModeSub(u32 mode);
void vramSetBankA(int bank);
void vramSetBankC(int bank);

typedef enum { BgType_Text4bpp = 0, BgType_Text8bpp = 1, BgType_Bmp8 = 4 } BgType;
typedef enum {
    BgSize_T_256x256 = 0,
    BgSize_B8_256x256 = ((1 << 14) | (1 << 7) | (3 << 16))
} BgSize;

int bgInit(int layer, BgType type, BgSize size, int mapBase, int tileBase);
int bgInitSub(int layer, BgType type, BgSize size, int mapBase, int tileBase);
u16* bgGetGfxPtr(int id);

typedef struct ConsoleFont {
    u16* gfx;
    u16* pal;
    u16 numColors;
    u8 bpp;
    u16 asciiOffset;
    u16 numChars;
    bool convertSingleColor;
} ConsoleFont;

typedef struct PrintConsole {
    ConsoleFont font;
    int fontCurPal;
} PrintConsole;

PrintConsole* consoleInit(PrintConsole* console, int layer, BgType type, BgSize size,
                          int mapBase, int tileBase, bool mainDisplay, bool loadGraphics);
void consoleSetWindow(PrintConsole* console, int x, int y, int width, int height);
PrintConsole* consoleSelect(PrintConsole* console);
void consoleSetFont(PrintConsole* console, ConsoleFont* font);

#define iprintf printf

#define KEY_TOUCH 0x1000
#define KEY_START 0x8

typedef struct {
    u16 px;
    u16 py;
} touchPosition;

void scanKeys(void);
void soundEnable(void);
u32 keysDown(void);
u32 keysHeld(void);
void touchRead(touchPosition* data);
void swiWaitForVBlank(void);
bool pmMainLoop(void);

#endif
