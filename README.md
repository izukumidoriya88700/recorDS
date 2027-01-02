
tell us more about what you think of the app!
## ⭐ Avis des utilisateurs

[![Lire les avis](https://shields.io⭐_Voir_les_avis-Mur_des_utilisateurs-gold?style=for-the-badge)](https://lien-vers-votre-mur-senja)
[![Laisser un avis](https://shields.io✍️_give_an_advice-green?style=for-the-badge)](https://senja.io/p/github-KRc/r/Tzm11F)


<a href="https://www.indieappcircle.com/apps/j5752d9gv3nxw2eqbbhxj3q9gx8n0js6?utm_source=badge&ref=e8zx7t" target="_blank" rel="noopener"><img src="https://www.indieappcircle.com/badge/j5752d9gv3nxw2eqbbhxj3q9gx8n0js6.svg?theme=dark" alt="Give us feedback on IndieAppCircle" width="216" height="54" style="border:0" /></a>



# recorDS

**recorDS** is a Nintendo DS / DSi homebrew application that turns your console
into a portable audio recorder. It records sound from the DS microphone, plays
back your recordings straight from the SD card (no matter how long they are),
and offers a fully touch-driven interface in five languages — all wrapped in a
dark, glossy *Frutiger Aero*-style UI with glass buttons, reflective icons and
seven selectable color themes.

A prebuilt `recorDS.nds` is always available in this repository: the CI builds
it on every commit and pushes it back to `main` automatically, so you never
have to install a toolchain just to try the app.

---

## Table of contents

1. [Features](#features)
2. [The screens](#the-screens)
3. [Color themes](#color-themes)
4. [Languages](#languages)
5. [Settings and save file](#settings-and-save-file)
6. [How it works under the hood](#how-it-works-under-the-hood)
7. [Building from source](#building-from-source)
8. [Installing on hardware](#installing-on-hardware)
9. [Running in an emulator](#running-in-an-emulator)
10. [Known limitations](#known-limitations)
11. [Development: tests and tools](#development-tests-and-tools)
12. [Project structure](#project-structure)

---

## Features

- **One-tap recording** — a big glossy `REC` button starts recording with the
  DS microphone. While recording you get **Pause / Resume** and **Stop**
  buttons, a live timer, the current file size, a blinking red indicator and a
  **live spectrum analyzer**.
- **Unlimited-length recordings** — audio is streamed to the SD card in small
  chunks as it is captured, so recordings are only limited by your free
  storage (the top screen shows the **maximum recording duration** based on
  the space left). Two hours and beyond work fine.
- **Crash-safe files** — the WAV header of the file being written is updated
  at every chunk flush, so even if the console is switched off mid-recording
  the file stays a valid, playable WAV containing everything captured so far.
- **Streaming playback** — recordings are *not* loaded into RAM. Playback
  streams samples from the SD card through a ring buffer, so a recording of
  any length can be listened to end to end, with the live position
  (`mm:ss / mm:ss`) shown on screen.
- **Recordings manager** — a paginated list of everything in
  `/recorDS/recordings`; tap a file to play it (tap again to stop), with a
  dedicated **delete mode** (trash icon → confirmation before anything is
  erased).
- **File naming** — either automatic (`record 1`, `record 2`, … with a
  persistent counter) or a **touch keyboard** pops up at the end of each
  recording so you can name the file yourself.
- **Adaptive keyboard layouts** — the on-screen keyboard follows the selected
  language: **AZERTY** for French, **QWERTZ** for German, **QWERTY** for
  English, Spanish and Italian. Every key is its own little glass tile with a
  gradient; the space bar sits below the keyboard, and Shift / Delete / OK /
  Cancel are styled like everything else.
- **5 languages** — French, English, Spanish, Italian, German. Every string in
  the app is translated, and switching language retranslates the whole UI
  instantly.
- **7 color themes** — ⬛ dark (default), ⬜ light, 🟩 pastel green, 🟥 red, 🟪 mauve, 🟥 pink, 🟦blue.
  Switch theme by tapping the color swatch you want; the change
  applies immediately and is saved.
- **SD card dashboard** — the top screen shows total and free storage, and the
  maximum recording duration at the current quality.
- **Live spectrum analyzer** — while recording, 26 frequency bars (80 Hz to
  7 kHz) dance in real time on the top screen: green at the bottom, yellow in
  the middle, red on top.

## The screens

The DS bottom screen is the touch screen; the top screen is a status/display
panel. Everything is reachable from the main menu:

| Screen | What you do there |
|---|---|
| **Menu** | Four large glass buttons: *Record*, *Recordings*, *Settings*, *Exit*. The top screen shows the app title, SD storage info and the maximum possible recording duration. |
| **Record** | Idle: a big `REC` button and a *Back* button. Recording: *Pause/Resume* and *Stop* glass buttons. Top screen: blinking red dot, timer, file size, SD info and the live **spectrum analyzer** (26 bars, bottom-left area). |
| **Name entry** | After a recording (if *ask every time* naming is enabled): a full glass-tile touch keyboard with the selected layout, live text preview, OK / Cancel. |
| **Recordings** | Top screen: number of recordings, playback status and position. Bottom screen: the list (3 entries per page, paginated with arrow buttons), a *Back* button and either *Delete* (trash, red) or — in delete mode — *Cancel*, with a confirmation dialog before deletion. |
| **Settings** | Panels for **Format**, **Quality**, **Default name**, **Language** and **Theme** (tappable color swatches), plus a *Back* button. The top screen shows the app name, the settings file location and whether the save file was found at startup. |

## Color themes

Seven themes are available in *Settings → Theme*: **dark**, **light**,
**green**, **red**, **mauve**, **pink** and **blue** (the colored ones are
darker, pastel-style variations matched to their swatch). Tapping a swatch
applies the theme instantly — backgrounds, glass gradients, button tints and
text accents all change together, with per-theme text colors chosen for
readability (including darker text on the light theme).

## Languages

French, English, Spanish, Italian and German. The language also selects the
keyboard layout (AZERTY / QWERTY / QWERTZ). All UI strings live in
`source/i18n.c`, and a host test verifies that every language table contains
every string id.

## Settings and save file

Settings are stored on the SD card in
**`/recorDS/data/settings.cfg`** (created on first launch; an older
`/recorDS/settings.cfg` is still read as a fallback). The file is plain text:

```
format=1
quality=1
naming=0
lang=0
theme=0
counter=2
```

| Key | Meaning | Values |
|---|---|---|
| `format` | WAV sample format | `0` = 8-bit, `1` = 16-bit |
| `quality` | Sample rate | `0` = 8 000 Hz, `1` = 16 000 Hz, `2` = 22 050 Hz |
| `naming` | File naming | `0` = automatic `record N`, `1` = ask every time |
| `lang` | UI language | `0` = FR, `1` = EN, `2` = ES, `3` = IT, `4` = DE |
| `theme` | Color theme | `0` = dark, `1` = light, `2`–`6` = green / red / mauve / pink / blue |
| `counter` | Auto-naming counter | next number used by `record N` |

Saves are written defensively: the file is written to a temporary name, the
destination is removed, the rename is performed (with a byte-copy fallback for
systems where renaming over an existing file fails), and the result is read
back and verified. Settings are saved when leaving the settings screen, at the
end of each recording and when quitting the app.

> **Tip (TWiLightMenu / nds-bootstrap):** the launcher keeps SD writes in a
> cache and only commits them when the game returns to the menu. Exit recorDS
> with **Quit** *before* switching the console off, otherwise your latest
> settings (and recordings) may not reach the SD card.

## How it works under the hood

**Recording pipeline.** The microphone is driven by libnds' DMA-based
`soundMicRecord` double buffering. A mic IRQ callback copies each fresh buffer
into one of two 8 KB staging buffers (invalidating the data cache first, since
the ARM7 DMA wrote it); each VBlank the main loop hands any completed staging
buffer to libfat and streams it to the WAV file, then patches the RIFF/data
sizes in the header. Because staging and flushing overlap, no audio is lost
while the SD card is busy.

**Playback pipeline.** A recording is played through a single looping hardware
channel over a 64 KB ring buffer. `player_poll()` runs every VBlank: a timer
tracks exactly how many samples the ARM7 has consumed, and buffer regions well
behind the play head are refilled from the SD card and flushed from the CPU
cache (`DC_FlushRange`) so the ARM7 DMA always reads fresh data. This removes
the chunk-boundary clicks and dropouts a kill/restart approach suffers from,
and tolerates roughly a second of SD latency.

**Spectrum analyzer.** The latest 256 microphone samples are kept in a ring.
Every other frame, 26 band energies are computed with fixed-point Goertzel
filters (logarithmically spaced 80 Hz → 7 kHz, precomputed coefficients for
each of the three sample rates). A silence gate plus a per-band noise floor
keep the display calm when nothing is happening, bars fall slowly and rise
instantly for a smooth look, and a small green baseline keeps all 26 bars
visible while recording.

**Interface engine.** Both engines run in 2D bitmap mode: the console text
layer (custom font) sits on BG0, and an 8-bit bitmap layer on BG2 draws the
glass panels and glossy 16×16 icons *behind* the text. Glass gradients are
computed at one color per pixel line (40 steps) with a highlight, so buttons
have real depth instead of dithered approximations. The theme system
recomputes all 16 text-palette banks (background + accent entries) and the
glass gradient endpoints from a per-theme definition table.

**Custom font with icons.** `tools/make_font.py` takes the stock libnds
console font and installs 8×8 icon glyphs (record dot, stop square, pause
bars, play triangle, gear, note, speaker, arrows, check, trash, glass tiles,
spectrum block…) at unused control codepoints, so icons can be printed like
regular characters and tinted with any of the 256 palette colors.

## Building from source

You need [devkitPro](https://devkitpro.org/) with the `devkitARM` toolchain
and libnds 1.8.x:

```bash
export DEVKITPRO=/opt/devkitpro
export DEVKITARM=$DEVKITPRO/devkitARM
make
```

This produces `recorDS.nds`. The libfat filesystem library is linked
automatically (`-lfilesystem -lfat -lnds9`), and `icon.bmp` (the DS menu icon)
is embedded by the makefile.

### Continuous integration

`.github/workflows/build.yml` runs on every push:

- **host-tests** — builds and runs the PC test suite against a mock libnds;
- **build** — compiles the `.nds` inside the official `devkitpro/devkitarm`
  container;
- **publish-nds** — on `main` only, downloads the fresh artifact and, if it
  differs from the committed one, commits the rebuilt `recorDS.nds` back to
  the repository. `main` therefore always contains a current, ready-to-copy
  build.

## Installing on hardware

- **DS with a flashcard** — copy `recorDS.nds` anywhere on the flashcard's SD
  card and launch it from your kernel. SD access goes through DLDI.
- **DSi / 3DS** — with TWiLightMenu (or Unlaunch / hiyaCFW), copy
  `recorDS.nds` to the SD card and launch it. The internal SD card is
  accessible natively.
- All data lives under `/recorDS/` on the SD card (`/recorDS/data` for
  settings, `/recorDS/recordings` for audio files). The folders are created
  automatically on first launch.

## Running in an emulator

melonDS can run recorDS with a "virtual SD card":

1. `Config → Emu settings → DLDI` tab, enable the DLDI SD card and select
   **SD card folder** pointing at an empty folder on your PC;
2. open `recorDS.nds` — melonDS patches DLDI automatically, so libfat sees
   that folder as the SD card and the app creates `/recorDS` inside it;
3. for the microphone (and the spectrum analyzer!), set
   `Config → Audio settings → Microphone input` to *Microphone*, *WAV file*
   or *White noise*.

## Known limitations

- Recordings are **mono WAV (PCM)**. The DS CPU and memory cannot encode MP3
  or AAC in real time; convert on a PC afterwards if needed:
  `ffmpeg -i "record 1.wav" -b:a 192k "record 1.mp3"`.
- 22 050 Hz is about the practical ceiling of the DS microphone.
- The console font is ASCII-only, so UI texts contain no accented characters
  (French strings are written without accents on purpose).

## Development: tests and tools

The logic modules (recorder, player, settings, i18n, keyboard) are covered by
a PC test suite that compiles them against a mock of the small libnds surface
they use — no devkitARM required:

```bash
make -f tests/host/Makefile test   # ~470 checks: WAV round-trip, streaming
                                   # playback, settings, i18n completeness,
                                   # keyboard layouts, spectrum analyzer…
make -f tests/host/Makefile check  # syntax-only check of ui.c / main.c
```

Helper scripts (pure Python 3 standard library):

- `tools/png2icon.py` — converts any PNG into the DS menu icon
  `icon.bmp` (32×32, 8bpp BMP, median-cut palette, alpha-aware box downscale):
  `python3 tools/png2icon.py image.png icon.bmp`
- `tools/make_font.py` — regenerates `source/app_font_data.h` (libnds console
  font + icon glyphs) from a libnds checkout:
  `python3 tools/make_font.py <libnds>/source/arm9/default_font.bin source/app_font_data.h`

## Project structure

```
Makefile                  devkitARM build (produces recorDS.nds)
icon.bmp                  32x32 8bpp DS menu icon (generated)
recorDS.nds               latest build, auto-committed by CI
source/main.c             state machine, screens and touch handlers
source/recorder.c         mic -> streaming WAV recorder + spectrum analyzer
source/player.c           streaming WAV player (64 KB ring buffer)
source/settings.c         persistent settings (tmp/write/rename/verify)
source/i18n.c             all UI strings, 5 languages
source/keyboard.c         AZERTY / QWERTY / QWERTZ touch keyboards
source/ui.c               themes, consoles, glass panels, glossy icons
source/ui.h               public UI API, theme enum, colors
source/font_icons.h       icon glyph codepoints
source/app_font_data.h    console font + icons (generated)
tests/host/               PC test suite (mock libnds) + Makefile
tools/                    png2icon.py, make_font.py
.github/workflows/        CI: host tests, build, publish-nds
```
itch io link: https://haiko-midoriya.itch.io/recor-ds

don't hesitate to say if there's some problems, or if you have questions or ideas ☺️

maybe it's ai but it took me like 20 hours so i personnaly think it's not ai slop
<img width="640" height="962" alt="Capture d&#39;écran 2026-12-29 023046" src="https://github.com/user-attachments/assets/ea3cc491-a27a-497b-b389-bd2437fd7824" />
<img width="637" height="963" alt="Capture d&#39;écran 2026-12-29 023039" src="https://github.com/user-attachments/assets/ada9b83a-485d-4d46-9d32-b8be0ff6e51e" />
<img width="636" height="958" alt="Capture d&#39;écran 2026-12-29 023014" src="https://github.com/user-attachments/assets/e9d13520-5dfd-409e-9001-2428127dd99c" />
<img width="640" height="961" alt="Capture d&#39;écran 2026-12-29 022955" src="https://github.com/user-attachments/assets/bb7d15c5-b146-403f-abb7-a0b8082e88f8" />
<img width="635" height="961" alt="Capture d&#39;écran 2026-12-29 022944" src="https://github.com/user-attachments/assets/72a79119-40a8-43be-bd81-12849f745474" />
<img width="637" height="958" alt="Capture d&#39;écran 2026-12-29 022924" src="https://github.com/user-attachments/assets/9ca2ec54-e411-49be-a14a-201808df70c4" />
<img width="635" height="963" alt="Capture d&#39;écran 2026-12-29 022538" src="https://github.com/user-attachments/assets/cd97884a-e538-4dd6-8a84-3b703ebff6b0" />
<img width="637" height="966" alt="Capture d&#39;écran 2026-12-29 022512" src="https://github.com/user-attachments/assets/efb2194c-abc5-4d85-a141-d17d9482034c" />
<img width="637" height="963" alt="Capture d&#39;écran 2026-12-29 022448" src="https://github.com/user-attachments/assets/a11fab26-33a3-44cc-95fa-e1a953d25769" />
 
