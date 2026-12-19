# Pi2Clock — speaking clock on Raspberry Pi Pico 2 W

Pi2Clock is an open-source speaking clock and DIY kit. The current generation, **G2**, has a 3.12" OLED display, its own I2S amplifier and speaker, one microSD card for music and voice, touch keys, two rotary encoders and four signal LEDs. It speaks the time, runs two timers, ten alarms and birthday reminders, plays music on its own speaker or a Bluetooth speaker, and can be controlled from a phone or tablet browser.

Author: Kostiantyn Vynohradov · [elektroniker.help](https://elektroniker.help)

> **Status (2026-12-19):** current G2 release **[g2-v1.2.0](doc/releases/g2-v1.2.0.md)** (firmware 1.2.0, tested on the bench prototype; Russian and German voice; first release [g2-v1.0.0](doc/releases/g2-v1.0.0.md)). The previous generation, G1, is finished and in daily use ([G1](doc/generations/g1/README.md), release `g1-v1.1.0`).

## What G2 does

- **Clock:** large time with seconds, date, weekday and ISO week; four clock faces; indoor temperature, humidity and pressure (BME280); menus in Russian, German or English. Time kept in a DS3231, synchronised by NTP with Europe/Berlin daylight saving.
- **Voice commands** in the user's own voice, recognised on the clock without a network: hold the volume knob and say "включи плеер", "который час" and six more.
- **Speech** from recorded voice packs on the card (Russian and German): the time, the date, the next alarm, the time left on a timer; spoken confirmations of timer actions, quiet mode, Bluetooth and Wi-Fi changes; a birthday greeting; optionally the hour itself instead of the chime ("Семнадцать часов ровно"). Messages are recorded whole where intonation matters, with pieces as a fallback.
- **Two timers**, **ten alarms** (signal, a chosen track or a random one, snooze, fade-in, own volume) and **fifteen birthdays**.
- **Music player** for collections on the card (MP3 and WAV, long file names), shuffle and repeat, sleep timer.
- **Hourly signal:** strikes, double beep or the spoken hour; half-hour signal; quiet hours and quiet mode with a sound / light / nothing choice per event.
- **Light signals** on four WS2812 LEDs for timers, alarms, birthdays and errors, also as a silent alternative to sound; brightness in 20 levels from barely visible to full, with its own night.
- **Bluetooth speakers** (Classic A2DP, up to four saved) with a choice of output per event.
- **Wi-Fi:** two home networks or the clock's own network (Direct), set up from a phone.
- **Phone page** in the browser (English, Russian, German; light and dark): timers, player, alarms, birthdays, speech, every setting.

Controls and screens: [UI concept](doc/generations/g2/UI_CONCEPT.md). Changes per version: [CHANGELOG](CHANGELOG.md).

## Hardware

Raspberry Pi Pico 2 W; SSD1322 OLED 256×64 (3.12"); MAX98357A I2S amplifier with an 8 Ω 3 W speaker; microSD on SPI (shared with the OLED); DS3231 real-time clock; two rotary encoders with push buttons; five TTP223 touch keys (directly or through an MCP23017); four WS2812 LEDs; BME280 and INMP441 in the Full variant. Modules, pin map, wiring, power and checks before soldering: [G2 hardware](doc/generations/g2/HARDWARE.md).

## The SD card

One FAT32 card with a `PI2CLOCK/` folder: music collections, signal sounds and voice packs. Layout: [SD card](doc/generations/g2/SD_LAYOUT.md); empty skeleton: [sound/g2_sdcard](sound/g2_sdcard/). Speech, recording lists and voice packs: [voice](doc/generations/g2/VOICE.md); a pack is built from numbered recordings with [tools/g2/make_voice_pack.py](tools/g2/make_voice_pack.py).

## Building and flashing (Windows)

Requirements under `%USERPROFILE%\.pico-sdk`: Pico SDK 2.3.1, pico-examples, CMake, Arm GNU toolchain, Ninja, pioasm and picotool; Python 3 (the phone page is embedded at build time). The MP3 decoder is fetched separately:

```powershell
git clone https://github.com/Lefucjusz/Helix-MP3-Decoder.git third_party/Helix-MP3-Decoder
git -C third_party/Helix-MP3-Decoder checkout e4f5adadb5126708144e55a862f59e318cbffb51
powershell -ExecutionPolicy Bypass -File .\build-g2.ps1
```

Ready-made firmware, SD card files and the voice pack are attached to the [release](doc/releases/g2-v1.2.0.md). The result is `C:\pico_clock_compile\g2-firmware\pi2clock_g2.uf2`. Flash it with BOOTSEL (hold the button, connect USB, release, copy the UF2) or with picotool. G2 has no over-the-air update yet. USB commands and source layout: [G2 firmware](firmware/pico2w_g2/README.md).

Host tests (also in GitHub Actions):

```powershell
cmake -S firmware/pico2w_g2/tests -B build/g2-host-tests
cmake --build build/g2-host-tests --config Debug
ctest --test-dir build/g2-host-tests -C Debug --output-on-failure
```

## Repository layout

| Path | Content |
| --- | --- |
| [firmware/pico2w_g2](firmware/pico2w_g2/) | G2 firmware, host tests, phone page |
| [firmware/common](firmware/common/) | Modules shared by G1 and G2: time and NTP, SD and FAT, alarms, birthdays, Bluetooth A2DP source |
| [doc/generations/g2](doc/generations/g2/) | G2 documentation: hardware, SD card, voice, UI, plans |
| [tools/g2](tools/g2/) | Recording lists, voice packs, sound conversion |
| [sound/g2_sdcard](sound/g2_sdcard/) | Skeleton of the G2 card |
| [doc](doc/README.md) | Documentation index, conventions, release notes, history |

## Earlier generations

| Generation | What it is | State |
| --- | --- | --- |
| [G1](doc/generations/g1/README.md) | Pico 2 W, LCD1602, DFPlayer Mini, two SD cards, browser control, A/B updates over the air; C firmware in [firmware/pico2w_c](firmware/pico2w_c/) | Finished, release [g1-v1.1.0](doc/releases/g1-v1.1.0.md); maintained |
| [G0](doc/generations/G0.md) | Raspberry Pi Pico, DFPlayer Mini, MicroPython | Archived in [generations/g0-micropython](generations/g0-micropython/) |

How the generations differ and how firmware identity works: [generations](doc/generations/README.md).

## Licenses

Project: [GPL-3.0](LICENSE). External Helix sources are not included; the wrapper and core retain their GPL/RPSL/RCSL terms. Firmware distribution must also account for the Pico SDK and BTstack licenses. Documentation is written in English ([conventions](doc/DOCUMENTATION.md)).
