# Shared modules (G1 and G2)

Hardware-neutral code used by both the G1 clock ([pico2w_c](../pico2w_c/)) and the G2 firmware. Moved here from `pico2w_c` on 2026-11-29 without code changes (the G1 build was compared: all 18 modules compile to identical code and data).

| Path | Content |
| --- | --- |
| `app/` | Countdown and timer editor, timer warning, alarm engine (weekdays, snooze), birthdays, music playlist/sleep/catalog/retry, civil time and Europe/Berlin DST, `clock_datetime.h` |
| `drivers/` | SD card over SPI1, read-only FAT32 (8.3 names); music catalog of `08` (G1) or any folder (`sd_fat32_music_catalog_in`, G2 `music`, added 2026-11-29) |
| `services/` | Wi-Fi station and NTP, Wi-Fi scan, OTA A/B layout, image check, boot and upload |

Rules: no pin numbers, display, audio-device or G1/G2-specific behaviour in this folder; a module that needs the device identity includes `device_identity.h`, which each firmware provides. Host tests stay in `pico2w_c/tests` and cover these modules. A change here must keep the G1 host tests green and is built for both generations.
