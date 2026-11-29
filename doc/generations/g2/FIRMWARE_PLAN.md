# G2 firmware plan

Status 2026-11-29: proposal. The prototype has passed the hardware bring-up ([G2.md](../G2.md#suggested-stages)): OLED, DS3231, SPI microSD, MAX98357A with MP3 from the card, Wi-Fi load during audio, BME280, INMP441. This document describes how the clock firmware becomes G2 while G1 keeps working.

## Starting point in G1

`firmware/pico2w_c/main.c` has 6,449 lines; around it are separate modules (alarm engine, countdown, playlist, speech plans, settings store, phone web services, OTA, SD/FAT32, MP3 → PCM ring → A2DP). Some parts are already hardware-neutral, others are wired directly to G1 parts:

| Area | G1 coupling | Already neutral |
| --- | --- | --- |
| Keys and encoders | GPIO polling in `drivers/controls.c` | `main.c` only sees `control_event_t` (button press/release, encoder rotate) |
| Display | 16×2 LCD; screens are two 16-character lines built in `main.c` (about 130 `snprintf(top/bottom)`) | The screens are text, not pixels |
| Local sound | DFPlayer: `audio_queue` of folder/track numbers, UART, BUSY pin (about 130 call sites) | Speech plans (`speech.c`) produce folder/track lists |
| Bluetooth sound | — | MP3 from the SPI card → Helix → PCM ring → A2DP |
| RTC | DS1302 (`ds1302_*`, about 45 call sites) | `ds1302_datetime_t` and the clock-time helpers |
| SD | Second card for Bluetooth only, read-only FAT32, 8.3 names | — |

The key observation: G2's local sound is the same pipeline G1 already uses for Bluetooth (MP3 → PCM ring), only with I2S as the consumer instead of A2DP. A DFPlayer folder/track request becomes the file `NN/NNN.mp3` on the single card, exactly as G1 does for Bluetooth today.

## Target structure

One source tree, two board profiles selected at build time (`CLOCK_BOARD=G1|G2`):

```text
logic (shared):   alarms, birthdays, timers, player, speech plans, settings, network, web page, OTA
interfaces:       rtc_*        display_* (text screens)   local_audio_*            keys -> control_event_t
G1 drivers:       DS1302       LCD1602                    DFPlayer (folder/track)  buttons, active low
G2 drivers:       DS3231       SSD1322 (OLED renderer)    MP3 -> PCM ring -> I2S   TTP223, active high
```

- **RTC interface:** read/write local date-time, validity (DS3231 oscillator-stop flag), temperature where available.
- **Display interface, phase 1:** the existing two text lines. The G2 renderer draws them on the OLED (large digits for the clock, two text rows), so every G1 screen and menu works on G2 from the first build. Richer OLED screens (UI concept) come later behind the same screen functions.
- **Local audio interface:** `local_audio_play(folder, track)`, busy/idle, pause/resume, volume. G1: DFPlayer. G2: path `NN/NNN.mp3` → Helix → PCM ring → I2S at 44.1 kHz (the ring and resampler exist). Bluetooth stays as it is.
- **Keys:** G2 touch keys produce the same `control_event_t`; only polarity and debounce differ.

## Steps

Each step is one candidate. Steps 1–3 change G1 only internally and are installed and checked on the G1 clock like any OTA, so G1 users are never left behind.

1. **Interfaces with G1 drivers behind them** (no behaviour change): `rtc_*`, `display_*`, `local_audio_*` wrappers; `main.c` calls only the interfaces. Host tests stay green; G1 OTA build size unchanged within a few KB.
2. **Split `main.c`** into modules by area: audio routing (speech/timer/alarm output and Bluetooth fallback), music player, alarm runtime, timer runtime, LCD menus and screens, USB commands (about 950 lines), phone-command glue, settings runtime. Mechanical moves with shared state kept in one place; one area per candidate.
3. **Board profile option** `CLOCK_BOARD` with pin maps; the G1 profile builds the identical firmware (same build ID scheme `g1-…`).
4. **G2 profile, first build** (`g2-…`, OTA target `0x23500202`, tags `g2-vX.Y.Z`): DS3231, OLED text renderer, I2S local audio, touch keys, one card with the G1 folders copied (`01`–`19`). Goal: G1 functionality on the prototype. Includes the measures from the bring-up: radio initialised before audio, SD at 2 MHz with data CRC check and retry, OLED orientation setting, decoder on the second core if the CPU budget requires it.
5. **G2 card layout:** FatFs with long names, `/PI2CLOCK/` manifests and the music catalog ([SD_LAYOUT.md](SD_LAYOUT.md)); the numbered folders remain as a fallback.
6. **G2 features** in the order of [G2.md](../G2.md#suggested-stages): three timers and the new speech engine, music collections, OLED screens of the UI concept, WS2812 light signals, then Full options (BME280 on the screen, microphone functions, battery, weather).

## Risks and checks

- **Refactoring G1:** every step 1–3 needs a G1 OTA and the user's acceptance check; the host tests must stay green. Moving code without changing behaviour is checked by diffing USB logs of fixed scenarios (start-up, timer, alarm, hourly speech, player) before and after.
- **Flash:** the G1 OTA image is about 931 KB of the 1,536 KiB slot. G2 adds the OLED fonts (Cyrillic and Latin, 4-bit grey), the I2S path and later FatFs; the DFPlayer and LCD code drop out. Measure at step 4.
- **RAM:** PCM ring 64 KiB, I2S blocks (version 8 test: 48 KiB at 32-bit slots; can shrink), OLED frame buffer 8 KiB, Helix, lwIP, BTstack. Measure at step 4.
- **Shared SPI bus:** SD reads and OLED frames come from the main loop only, never from an interrupt; the frame update rate is limited so the decoder is not starved.

## Alternative

A separate G2 program started from a copy of `main.c` is faster at first (no G1 refactoring, no G1 OTAs), but every later fix has to be made twice and the copies drift apart. The recommendation remains one source tree.
