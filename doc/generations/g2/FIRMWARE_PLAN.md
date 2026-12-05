# G2 firmware plan

Status 2026-11-29. The prototype has passed the hardware bring-up ([G2.md](../G2.md#suggested-stages)). This document describes how the G2 firmware is built.

## Decision: shared modules, separate programs

An earlier version of this plan (same day) proposed one source tree with board profiles and a step-by-step refactoring of G1's `main.c`. The user chose differently on 2026-11-29: **G1 is practically finished** (remaining work: sound files) and should not be refactored for G2; the effort goes into G2.

```text
firmware/
  common/       shared, hardware-neutral (README there): alarm engine, countdown, birthdays,
                civil time and DST, playlist/sleep/catalog/retry, SD over SPI and FAT32,
                Wi-Fi/NTP, Wi-Fi scan, OTA layout/image/boot/upload
  pico2w_c/     G1 as it is: main.c with LCD menus, DFPlayer, DS1302, buttons, phone page, A2DP
  pico2w_g2/    G2 program (new): OLED UI, I2S audio, DS3231, MCP23017/TTP223, WS2812, own settings
  g2_hardware_test/   bring-up program, source of the proven G2 drivers
```

- **G1** changes only where a shared module changes; then the G1 host tests and build must stay green. G1 keeps its version line and OTA sequence.
- **G2** writes its own top level (screens, menus, event handling, audio routing) for the UI concept and two timers instead of carrying over the 16×2 LCD logic.
- **Shared later, when G2 needs it:** modules still in `pico2w_c` that G2 will reuse are moved to `common` at that time, again without code changes and with the same check: phone web services and access control, Bluetooth A2DP source and device catalog, PCM ring and MP3 decoding, settings store parts. A module moves only when both programs use it.

## Step 1 (done 2026-11-29): `firmware/common`

Moved without code changes: `app/` (alarm engine, birthday, civil time, countdown, timer controls and warning, music catalog/playlist/retry/sleep, `clock_datetime.h`), `drivers/` (`sd_spi`, `sd_fat32`), `services/` (`network_time`, `wifi_scan`, `ota_layout`, `ota_boot`, `ota_upload`, `ota_image`). `device_identity.h` stays per program. The G1 build was compared before and after: compile flags unchanged (including `-Os` for app and services), all 18 modules produce identical code and data sections, all symbol sizes identical; the only difference in the final image is the version string. Host tests 37/37.

## Step 2: G2 program skeleton (`firmware/pico2w_g2`)

Status 2026-11-29: version 0.1.0 written ([README](../../../firmware/pico2w_g2/README.md)), builds without warnings; first run on the prototype pending. Not yet in 0.1: OTA, host tests for G2 logic, decoder on the second core, SD data-CRC check (the shared driver is unchanged; the bus runs at 2 MHz). The data-CRC check with retry came with 0.6.4.

Identity: model "Pi2Clock G2", build IDs `g2-…`, OTA target `0x23500202`, tags `g2-vX.Y.Z`, version line starting at 0.1.0. Contents of the first candidate:

- Drivers from the bring-up program: SSD1322 (orientation setting), DS3231 (OSF check), SD at 2 MHz with data-CRC check and retry, PIO I2S output (64 BCLK/frame), INMP441 receiver (idle), encoders in the GPIO interrupt, touch keys on MCP23017 or direct GPIO (detected at start, polarity setting), WS2812 with brightness cap, BME280 if present.
- Clock screen on the OLED: time, date, weekday, indoor climate; brightness by command.
- Shared modules: civil time and DST, Wi-Fi/NTP with the radio started before any audio.
- Audio: a test sound from the card through I2S; MP3 decoding on the second core if the budget requires it.
- USB serial commands for diagnosis, as in G1.
- Host tests for new pure logic in `pico2w_g2/tests` (CTest), added to CI.

Flashing for development: BOOTSEL/UF2 on the prototype. A/B OTA is added once the image layout is settled (step 4).

## Next steps

3. Two timers (0.2, done), alarms and birthdays (0.3, in test) on the shared engines; music player screen.
4. Settings in Flash (G2 schema), phone web page and its services (moved to `common` first), A/B OTA.
5. Bluetooth A2DP (moved to `common` first), audio routing local/Bluetooth. **2026-12-02:** the A2DP source patch, its headers and the PCM ring moved to `firmware/common/bt` and `firmware/common/audio` (the G1 image built from the same sources differs only in the embedded commit hash); G2 0.9.0 builds the Bluetooth stack and plays any sound to a speaker with USB commands (`bt-*`); 0.9.1: menu, saved speaker, routing per event (accepted 0.9.0 on 2026-12-02).
6. **0.13.0:** first speech step: time, date, next alarm and timers from Russian tokens with built-in Russian rules (`app/speech.c`), synthesised test voice until the recordings exist. Still to come: template interpreter, rule sets chosen by the pack, validation, German. G2 card layout: FatFs with long names, manifests, music catalog, voice packs ([SD_LAYOUT.md](SD_LAYOUT.md)). Speech comes with it (decision 2026-11-30: new recordings in voice packs, no G1 numbered folders): template interpreter, grammar rule sets, pack validation ([VOICE.md](VOICE.md#language-packs)); first packs RU male/female, then DE.
7. UI concept screens, WS2812 light signals and visual-alerts mode, BME280 and microphone functions ([UI_CONCEPT.md](UI_CONCEPT.md), [MICROPHONE.md](MICROPHONE.md)).

## Risks and checks

- **Shared module changes** can affect G1: every change in `common` runs the G1 host tests and the G1 build; a G1 OTA is only needed when the G1 behaviour actually changes.
- **Flash and RAM** are measured with every G2 candidate (PCM ring, I2S blocks, OLED frame buffer, Helix, lwIP, BTstack, fonts).
- **Shared SPI bus:** SD reads and OLED frames only from the main loop or the same core, never from an interrupt; the frame rate is limited so the decoder is not starved.
