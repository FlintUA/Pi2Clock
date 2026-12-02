# Pi2Clock G2 firmware

The G2 clock program ([plan](../../doc/generations/g2/FIRMWARE_PLAN.md)). Version 0.1 is the skeleton: it runs on the bench prototype and proves the structure; clock functions follow step by step. Hardware-neutral modules come from [`../common`](../common/); drivers were taken from the bring-up program [`../g2_hardware_test`](../g2_hardware_test/).

## Build and flash

```powershell
powershell -ExecutionPolicy Bypass -File .\build-g2.ps1
```

Result: `C:\pico_clock_compile\g2-firmware\pi2clock_g2.uf2`. Needs `third_party\Helix-MP3-Decoder` like G1. Flash the prototype with BOOTSEL (hold, connect USB, release, copy the UF2). There is no OTA yet.

## What version 0.1 does

0.1.0 was tested on the prototype on 2026-11-29 (time, Wi-Fi/NTP, keys, MP3, LEDs, settings after a power cycle all worked). 0.1.1: encoders use a full-step state machine (a step counts only after the complete detent; a slight turn back is ignored — the TIMER encoder was too sensitive and the VOLUME encoder skipped), mute shows "Muted", air pressure on the clock screen, the start-up text is printed whenever a terminal opens the USB port. 0.1.2: the settings moved out of the last Flash sector, which the RP2350 bootrom erases on every UF2 copy (RP2350-E10 workaround block at `0x10ffff00`; G1 reserves that sector for the same reason) — 0.1.0/0.1.1 lost their settings on every UF2 update; volume overlay with a bar. 0.2.0: two timers (accepted on the prototype 2026-11-29). 0.2.1: air pressure stays on the clock screen while timers run (when it fits beside the timer line); `timer N set` explains that a paused timer must be reset first (accepted 2026-11-29, merged). 0.3.0: alarms and birthdays ([controls](../../doc/generations/g2/UI_CONCEPT.md#alarms-and-birthdays)); settings record extended compatibly (0.2 records load, alarms and birthdays take their defaults); alarm logic and editor host-tested (`g2_alarms`). 0.3.0 on the prototype 2026-11-29/30: list, editor, ringing with fade-in, stop, volume while ringing, missed mark, alarms with timers, next alarm, birthday with the built-in melody and persistence passed; `alarm-test` and `bday-test` showed "missed" / "notice ended" at once. 0.3.1: fixed — the loop time was taken before the USB commands and keys stamped their own (later) times, so the unsigned difference wrapped; the loop time is now taken after them and the comparisons never see a negative age (host test added). Editors (timer, alarm, alarm volume) left alone for 60 s are cancelled without saving. 0.4.0: OLED in Russian (default), German or English (`lang`), Unicode OLED font with Cyrillic and umlauts; music player screen (controls in [UI_CONCEPT.md](../../doc/generations/g2/UI_CONCEPT.md#music-player)); LED signals from `app/signals.c` (command feedback green/red, error red on LED 3, volume fill, timer countdown, Wi-Fi connecting); host tests `g2_i18n`, `g2_signals`. Accepted on the prototype 2026-11-30. 0.4.1: **ten alarms** (shared engine built with `CLOCK_ALARM_COUNT=10u`; 0.3/0.4.0 settings with five alarms are converted on load), every standalone OLED text capitalised (rule in `app/i18n.h`, checked by the host test), the single-day cursor under the day letters. 0.4.2: crisp pixel font by default (Terminus Font bold without anti-aliasing; `font pixel|smooth`, saved; licence in `drivers/fonts/OFL-Terminus.txt`), layout from font metrics instead of fixed numbers. Accepted on the prototype 2026-11-30. 0.4.3: larger seconds on the clock screen (medium digits), quick alarm on/off in the list by a long SETTINGS press only. Accepted 2026-11-30. 0.4.4: status strip instead of the NTP text (Wi-Fi icon with signal strength, crossed + "Нет сети" when lost, mute icon, "Время не сверено"). 0.4.5: large clock layout with three digit styles (seven-segment, pixel, smooth) and the earlier layout as a fourth (`clockface`), date with the ISO week number, full weekday, fading separator lines, a drawn note icon; host test `g2_calendar`. 0.4.6: settings schema `G2S3` stores the real end of the data — 0.4.5 read the new clock-face field from the tail padding of 0.4.2–0.4.4 records and showed the classic layout; the smooth face's colon blinks; the clock block is centred. 0.4.7: the colon blinks once per second on every layout (classic and all three faces); the classic time + seconds are centred too. Accepted 2026-11-30 (settings fix confirmed). 0.4.8: the colon fades in and out instead of switching (only its box is refreshed, about 25 times a second, `ssd1322_flush_rect`), and it is centred between the ink of its neighbours on every layout. Accepted 2026-11-30. 0.4.9: the colon fade is slower, one cycle every two seconds (0.5 Hz). 0.4.9 accepted 2026-11-30. 0.5.0: the colon blinks hard, one second on and one off (user decision instead of the fade); SETTINGS menu, first part ([controls and items](../../doc/generations/g2/UI_CONCEPT.md#settings-menu)): long 5-SETTINGS opens it; display (clock face with live preview, font, brightness, flip), language, time and date, network and about pages; host test `g2_menu`. Accepted 2026-11-30. 0.5.1: the time check in the menu reports its result; LED brightness in the menu. Accepted 2026-11-30. 0.6.0: hourly chime, half-hour signal and quiet hours ([scheme](../../doc/generations/g2/UI_CONCEPT.md#hourly-chime-and-quiet-hours)), WAV from the card in nested folders. Accepted 2026-12-01. 0.6.1: the first strike uses the chime volume from its start. Accepted 2026-12-01. 0.6.2: strikes chained without a gap (no clicks between them); the player catches up after a long loop pass. Accepted 2026-12-01. 0.6.3: diagnosis of a crackle during strikes (`wav-check`, `bell`), rounded output gain. 0.6.4: I2S on two chained DMA channels (no clicks when an interrupt is late), SD sector reads with CRC check and retry. Accepted 2026-12-01 (crackle remained). 0.6.5: crackle diagnosis (`iso`, `tone`). 0.6.6: `sd-load`, `pad-drive` (is the crackle bus traffic?). 0.6.7: SPI and I2S pins at 2 mA with slow edges (the SPI edges caused the crackle). Accepted 2026-12-01. 0.7.0: FatFs with long names, music collections on the card, collection list in the player, alarms keep the chosen file. 0.7.1: moon icon during quiet hours. Accepted 2026-12-01. 0.7.2: the quiet-hours icon is a speaker with "zz". Accepted 2026-12-01. 0.8.0: quiet mode ([scheme](../../doc/generations/g2/UI_CONCEPT.md#quiet-mode)): encoder press and quiet hours, per-event sound/light/nothing, LED wave instead of the chime. 0.8.1: the encoder press shows only the status icon, no overlay.

- **Clock screen** on the OLED: large hours and minutes, seconds, weekday and date, indoor temperature, humidity and air pressure (BME280), Wi-Fi/NTP state. "Time not set" while the DS3231 oscillator-stop flag is set.
- **Time:** local Europe/Berlin time in the DS3231 (as G1). With Wi-Fi configured the shared `network_time` module synchronises by NTP (hourly) and corrects the RTC when it is off by more than one second. The radio is initialised before any audio.
- **Inputs:** encoders in the GPIO interrupt with a full-step state machine; touch keys on the MCP23017 (Full) or directly on GPIO (Base), detected at start; touch polarity auto (all five idle HIGH = active-low modules), normal or inverted. VOLUME encoder: volume (bar); VOLUME press: mute/unmute; timer controls as in [UI_CONCEPT.md](../../doc/generations/g2/UI_CONCEPT.md#two-independent-timers) (TIMER_MODE short T1/T2, long H:M:S editor; TIMER encoder duration while stopped, press start/pause/resume, long press reset); MINUS leaves the timer view; alarm controls as in [UI_CONCEPT.md](../../doc/generations/g2/UI_CONCEPT.md#alarms-and-birthdays) (ALARM short: alarm list, MINUS long: next alarm); ALARM long press: play/stop `music/001.mp3` (until the player screen exists); other keys show their name.
- **Audio:** MP3 from the card through Helix and PIO I2S (64 BCLK/frame) at the file's sample rate; software volume.
- **Two timers (0.2):** see the controls below; finished timer: notice on the OLED, orange LED pulse groups (one for T1, two for T2), an 880 Hz beep pattern for up to one minute (music stops); running timers glow dimly on LED 1/2 (paused: amber) and appear in the bottom line of the clock screen. Set durations are saved (defaults 5 and 15 min).
- **Alarms and birthdays (0.3):** five alarms (ten since 0.4.1) and 15 birthdays on the shared engines; ringing, snooze, missed mark, alarm volume with fade-in, birthday notice and melody (`birthday.mp3` in the card root, otherwise built in); track numbers from `music/NNN.mp3` (until 0.6; since 0.7.0 music collections and `sounds/alerts/birthday.wav`: [SD_LAYOUT.md](../../doc/generations/g2/SD_LAYOUT.md#what-the-firmware-reads-g2-070)).
- **WS2812:** alarm (white flash), finished timer (orange groups), birthday (rainbow), running/paused timers on LED 1/2, snoozed (breathing) or missed (steady) alarm on LED 4 in yellow; colour and brightness cap by command.
- **Settings in Flash** (A/B sectors 6 and 5 from the end, as G1; schema `G2S3` since 0.4.6 with sequence number, CRC32 and the real end of the data — `G2S2` records of earlier versions load): Wi-Fi network, volume, OLED orientation and contrast, touch polarity, LED brightness, timer durations, alarms, alarm volume and fade-in, birthdays (with the last year each fired). Saved by `wifi`, `wifi-forget`, `save` and by the timer, alarm and birthday controls.

## USB commands

| Command | Action |
| --- | --- |
| `help`, `status` | Command list; versions, radio, SD, MCP23017, BME280, touch polarity, Wi-Fi/NTP |
| `time`, `rtc-set YYYY MM DD HH MM SS`, `ntp` | Show the RTC; set local time (clears the oscillator-stop flag); request NTP now |
| `wifi SSID PASSWORD`, `wifi-forget` | Configure or remove the home network (saved; the password is never echoed) |
| `play N` / `play PATH`, `stop`, `vol 0-100`, `sd` | MP3 (`play 3` = `music/003.mp3`); stop; volume; re-initialise the card |
| `flip on\|off`, `contrast 0-255` | OLED orientation and brightness |
| `touch auto\|normal\|inverted` | Touch key polarity |
| `led R G B`, `led-off`, `led-bright 0-100` | WS2812 colour and brightness cap |
| `timer 1\|2 start\|pause\|reset\|set SECONDS` | Timer control for testing |
| `alarm`, `alarm N on\|off`, `alarm N HH:MM [daily\|weekdays\|weekends\|1..7] [signal\|music T\|random]` | List; switch; set (switches it on), for example `alarm 1 06:45 weekdays music 3`, days as digits `135` = Mon, Wed, Fri |
| `alarm-test N`, `next-alarm` | Ring alarm N now; show the next alarm |
| `alarm-vol 0-100`, `alarm-ramp on\|off` | Alarm volume; 10 s fade-in |
| `tracks` | Re-scan `music/` (track numbers for the alarm editor) |
| `bday`, `bday N on\|off`, `bday N DD.MM HH:MM [YYYY]`, `bday-test N` | List set dates; switch; set (switches it on, resets the year it last fired); show the notice now |
| `lang ru\|de\|en` | OLED language (saved) |
| `font pixel\|smooth` | Crisp pixel font (default) or anti-aliased font (saved) |
| `clockface classic\|seg\|pixel\|smooth` | Clock screen: earlier layout or large digits in three styles (saved, default pixel) |
| `save` | Save the current settings |

## Layout

| Path | Content |
| --- | --- |
| `main.c` | Start-up order, main loop, USB commands, input actions |
| `board.h`, `device_identity.h` | G2 pin map; model, OTA target `0x23500202`, version |
| `app/` | `ui` (OLED screens), `settings` (Flash), `player` (MP3, tones and note patterns → I2S), `timers`, `alarms` (ringing, snooze, editor) |
| `drivers/` | SSD1322 + fonts, DS3231, BME280, I2S output, inputs (encoders, MCP23017/GPIO touch keys), WS2812 |
| `../common/` | Civil time and DST, NTP, SD and FAT32, music catalog, alarm engine, birthdays, timer editor |

Host tests: `tests/` (CTest, also in CI): timer logic, alarm ringing/snooze/fade-in and the alarm editor.

Not yet: speech, the SETTINGS menu (birthdays over USB until then), music player screen, web page, Bluetooth, OTA (next steps in the plan).
