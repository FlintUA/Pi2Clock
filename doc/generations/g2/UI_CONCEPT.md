# G2 user interface concept

> **Status (2026-11-23): preliminary concept for testing on the prototype.** Translated and condensed from the user's early document `PicoClock_V4_UI_Control_Concept.md` of 2026-11-13 ([original](sources/references/early_V4_concepts/PicoClock_V4_UI_Control_Concept.md)), written when the next device was still called "V4". Where it differs from the newer [HARDWARE.md](HARDWARE.md), the newer document wins; differences are marked **Review**.

Purpose: an autonomous talking desk clock for kitchen, bedroom, hallway and desk.

## Controls

The 2026-11-13 concept proposed **one central encoder with push button** for navigation and value changes, plus five TTP223 touch sensors for quick actions (chosen because they are silent):

- Rotate outside an editor — choose a function or menu item.
- Short press — enter the item or confirm a value.
- Rotate inside an editor — change the selected value.
- Short press again — confirm and save (simple values) or go to the next field (multi-field editors).
- Long press — back to the home screen, leaving any editor safely.

**Decision (2026-11-23):** G2 uses **two encoders** (TIMER and VOLUME), as in G1. A one-encoder variant is planned only after the two-encoder G2 release; the UI state machine and input layer must keep it possible.

| Element | Count | Purpose |
| --- | ---: | --- |
| Encoder with push button | 1 or 2 | Navigation, adjustment, confirmation (+ volume) |
| TTP223 | 5 | Silent quick-access keys |
| WS2812 | 4 | Touch confirmation, silent notifications, status |
| OLED SSD1322 3.12" 256×64 | 1 | Main graphic feedback (two modules ordered; a 5.5" SSD1322 later possible with the same driver) |

## Screen hierarchy

```text
HOME
  |
  +-- rotate --> SELECT_FUNCTION
  |               +-- Volume   --> EDIT_VOLUME
  |               +-- Timers   --> TIMERS_OVERVIEW --> TIMER_DETAIL / EDIT
  |               +-- Alarms   --> ALARMS_OVERVIEW --> ALARM_EDITOR
  |               +-- Music    --> MUSIC_PLAYER
  |               +-- Weather  --> WEATHER_VIEW
  |               +-- Bluetooth --> BT_MENU
  |               +-- Settings --> SETTINGS_MENU
  |
  +-- TTP223 --> quick actions / direct jump to a function
  |
  +-- timer finished / alarm --> PRIORITY_NOTIFICATION
```

The current context is always visible on the OLED, every nested page has a clear way back, and key events are reachable without deep menus.

**Home screen priorities:** large time; date and weekday; small Wi-Fi and Bluetooth status; next alarm; the active timer or the number of running timers; weather when a current forecast exists. Not everything fits 256×64 permanently; details are one step away. The OLED runs dimmed when idle and brightens while being operated; night mode and silent mode are independent.

**Volume:** applied immediately while rotating; a press only ends the mode; bar and number on the OLED; separate levels for the built-in speaker and Bluetooth (as in G1); predictable exit by long press or timeout (about 5 s, to be tested). Quick volume access during playback should stay available through a touch key.

## Two independent timers

**Decision 2026-11-29:** two timers, not three (two are needed far more often). Controls, approved the same day and implemented in G2 0.2:

| Control | Action |
| --- | --- |
| TIMER_MODE short | Switch T1 / T2 and show the timer view |
| TIMER_MODE long | Precise H:M:S editor for the selected stopped timer (TIMER encoder or SETTINGS = next field / confirm, MINUS = back, TIMER_MODE = cancel) |
| TIMER encoder rotate | Duration of the selected timer while it is stopped (minutes, G1 acceleration); a running or paused timer is never changed |
| TIMER encoder press / long press | Start, pause, resume / stop and reset to the set duration |
| Any key while a finished timer is shown | Acknowledges that timer only; the key does nothing else |

The timer view returns to the clock after 10 s without input (MINUS returns at once); running timers appear in the bottom line of the clock screen.

*Original text (three timers):* **TIMERS_OVERVIEW** shows all running timers at once when two or three run; the one with the least remaining time is large, the others compact; a finished but unacknowledged timer has top priority.

```text
TIMERS        3 ACTIVE
T1
04:32      T2  12:45
           T3  28:16
```

- Rotate in the list to choose T1/T2/T3; press to open it.
- In the editor rotation changes the duration of a **stopped** timer only; rotation never changes a running timer by accident.
- Start, pause, stop and reset are explicit commands.
- Several timers finishing together are announced one after another.
- The finished message names the timer number and its **initial** duration: «Первый таймер на 14 минут завершён» ("The first timer of 14 minutes has finished"); store `initial_duration` separately from `remaining_duration` ([VOICE.md](VOICE.md#three-timers)).

## Alarms and birthdays

**Decisions 2026-11-29**, implemented in G2 0.3. The schedule is the shared G1 engine (`firmware/common/app/alarm_engine`, `birthday`): **ten alarms since G2 0.4.1** (user request 2026-11-30; G1 keeps five, the engine takes the count per program) with weekdays and SIGNAL / MUSIC (track N of `music/`) / RANDOM, 15 annual birthdays saved once per year.

| Where | Control | Action |
| --- | --- | --- |
| Clock | ALARM short | Alarm list (ten alarms and an *Alarm volume* row; four rows visible). With snoozes pending: cancel all snoozes (as G1) |
| Clock | ALARM long | Music (placeholder until the player screen exists) |
| Clock | MINUS long | Show and speak the next alarm or snooze (speech since 0.13.0) |
| Clock | MINUS short | Speak the date; while a timer runs or is paused: its time left (0.13.0, as G1) |
| Clock | MODE long | Speak the time (0.13.0, as G1) |
| List | TIMER encoder rotate / press | Choose a row / open the editor (on the volume row: the volume screen) |
| List | SETTINGS **long** | Switch the selected alarm on/off (on the volume row: fade-in on/off). Long press only since G2 0.4.3: short touches switched alarms on by accident during the tests; a short touch shows the hint |
| List | MINUS, ALARM, 10 s without input | Back to the clock |
| Editor | TIMER encoder rotate / press | Change the field / next field; the last field saves |
| Editor | MINUS / TIMER_MODE | Previous field (cancel from the first) / cancel without saving |
| Editor | SETTINGS in the sound or track field | Listen / stop listening |
| Volume screen | TIMER encoder rotate / press, SETTINGS | Alarm volume (the signal plays at that level) / save, fade-in on/off (the preview restarts with the fade-in) |
| Ringing | ALARM / TIMER_MODE / volume encoder | Stop / snooze 3 minutes / volume of this ring; other keys do nothing |

- Editors (timer, alarm, alarm volume) are cancelled without saving after 60 s without input (G2 0.3.1), so an editor left open cannot be changed by accident later.
- Editor fields: ON/OFF → hour → minute → days (Daily, Mon-Fri, Sat-Sun, Custom; Custom continues with the seven single days, at least one must stay on) → sound → track (MUSIC only). Opening the editor proposes ON; nothing is applied until the last field is confirmed.
- **Ringing:** OLED `ALARM N` with the time, all four LEDs flash white once per second. Without a reaction the alarm stops after **5 minutes** and leaves a **missed** mark (LED 4 steady yellow, bottom line of the clock "Missed alarm N HH:MM"); the next key press acknowledges it and does nothing else.
- **Snooze:** 3 minutes (as G1), RAM only; LED 4 breathes yellow and the clock's date line shows `Zz 07:03`. A random track is kept for the repeat. Editing or disabling an alarm cancels its snooze and missed mark.
- **Volume:** a separate alarm volume (default 50 %) with an optional **10 s fade-in** (from −30 dB, off by default; to be tuned by ear). In quiet mode the alarm does what is chosen for it (default: sound and light).
- **Priority:** an alarm rings over every screen (an open editor keeps its draft) and while timers run — G1 deferred alarms during the countdown, which two timers could delay for long. Music stops. A timer finishing during the alarm is shown and signalled after it. A newly due alarm replaces one that is still ringing.
- A MUSIC alarm whose file is missing, or RANDOM without tracks, rings with the signal; a track that ends starts again.
- The clock's date line shows the next alarm (`A 07:00`, or `A Mo 07:00` when it is more than a day away).

**Birthdays:** at the set minute, once per year: OLED `HAPPY BIRTHDAY`, `Birthday N  DD.MM.` and, with a birth year, `turns N`; LEDs a slow rainbow wave; the melody `birthday.mp3` from the card root or the built-in *Happy Birthday* tune (public-domain melody), played once when no alarm or timer signal is sounding. Any key acknowledges (one date per press); the notice ends by itself after 30 minutes. In 0.3 the dates are set over USB (`bday N DD.MM HH:MM [YYYY]`); a SETTINGS menu follows with the other settings.

## Music player

**Decisions 2026-11-30**, implemented in G2 0.4 with the sleep timer of G1 (`music_sleep`); **collections since 0.7.0** (scheme approved 2026-12-01): music in `PI2CLOCK/music/collections/<collection>/` ([SD_LAYOUT.md](SD_LAYOUT.md#what-the-firmware-reads-g2-070)), modes shuffle / repeat one / in order (the mode and the chosen collection are remembered; default shuffle), history for Previous in shuffle.

| Control (panel key number) | Action |
| --- | --- |
| 2-ALARM long on the clock | Open the player; playback starts at once (as G1); with music in the background: back to the player |
| TIMER encoder press / rotate | Pause and resume / next and previous track |
| 5-SETTINGS short / 4-MINUS short | Next / previous (as G1) |
| **5-SETTINGS long** | **Collections (0.7.0): "All music" and every collection with its number of tracks; TIMER encoder chooses, press or 5-SETTINGS plays it, 4-MINUS back to the player, 3-MODE to the clock; back to the player after 30 s** |
| 2-ALARM short | Mode: shuffle → repeat one → in order |
| 1-TIMER_MODE short / long | Sleep timer off → 15 → 30 → 60 → 90 min / start or reset the selected timer (music keeps playing) |
| 3-MODE short | Back to the clock; **the music keeps playing** (new in G2; the clock shows `♪ 3/12` and the elapsed time) |
| 3-MODE, 4-MINUS or 2-ALARM long | Stop and close |
| Volume encoder / press | Volume / quiet mode on and off (0.8.0, was mute); **switching quiet mode on pauses the music, off resumes it** (0.8.2) |

The screen shows the collection (or "Вся музыка") and the mode at the top, ▶ or ‖ with the file name without extension over up to two lines, the place in the list, the elapsed time in large digits, running timers and the sleep timer. The hourly chime and an alarm interrupt the music and it goes on afterwards from where it was (about half a second back), on the same output as before; music paused by hand stays paused. If the speaker goes away the track goes on on the clock from the same place, and it moves back to a speaker that streams again or is newly chosen (0.9.8) and PLAY continues from the same place (0.9.7, as G1, agreed 2026-12-03). A finished timer, the birthday melody or an alarm preview interrupts the music; it then stays paused and PLAY restarts the track (as decided for G1 timers on 2026-11-26).

**Alarm sound MUSIC (0.7.0):** the alarm editor turns through all tracks of the library and shows their names; the alarm keeps the chosen file (a hash of `collection/file`), so new files do not change it. RANDOM picks from all music.

## Clock screen layouts

**Decisions 2026-11-30 (from mock-ups), G2 0.4.5:** a large layout with three digit styles, the earlier layout kept as a fourth choice (`clockface classic|seg|pixel|smooth` over USB until the SETTINGS menu; default *pixel*).

```text
 ┌──────────────────────────┬─────────────────────┐
 │                          │ 30.11.2026 (49)     │  date + ISO week number
 │   2 0 : 0 0   (46 px)    │ Понедельник         │  full weekday
 │                          │ T1 04:32            │  timers, music (♪ 003 2:41),
 │                          │ ♪ 003  2:41         │  otherwise the seconds ":52"
 ├──────────────────────────┴─────────────────────┤  lines fade towards their ends
 │ Wi-Fi 🔔 07:00                23.6°C 39% 997 гПа│  icons + next alarm / problem; climate
 └────────────────────────────────────────────────┘
```

- Digits 28×46: **seven-segment** (DSEG7 Classic Bold, SIL OFL 1.1), **pixel** and **smooth** (Roboto Bold, Apache 2.0, pixel = no anti-aliasing). Licences in `firmware/pico2w_g2/drivers/fonts/`.
- Separators: a vertical and a horizontal line, brightest in the middle and fading to their ends (user choice over full, inset and dotted lines).
- Seconds: shown as ":52" in the first free line of the right column; they give way to timers and music. The colon blinks on every layout: on for one second, off for the next (0.5 Hz, on in even RTC seconds; user decision 2026-11-30 after trying a 1 Hz blink in 0.4.7 and smooth fades in 0.4.8/0.4.9) and is centred between the ink of the neighbouring digits (0.4.8). A seven-segment "1" uses the right segments, so "21" shows a wide gap between its digits — as on real seven-segment clocks. The block of time and column is centred with equal margins (0.4.6; the classic layout's time and seconds since 0.4.7).
- How the clock is connected (user request 2026-11-30, 0.10.0): the Wi-Fi icon for a home network, the Wi-Fi icon with "AP" while the clock runs its own network ("Директ", see [Wi-Fi](#wi-fi-home-networks-and-direct)).
- The bottom row: Wi-Fi and quiet-mode icons, then the next alarm (bell) or snooze (zz), or a problem in words; the indoor climate at the right, the pressure only when it fits. A missed alarm takes the whole row until acknowledged.

## SETTINGS menu

**Structure approved 2026-11-30; G2 0.5.0 has the menu itself and the first five items (accepted on the prototype 2026-11-30), 0.5.1 adds LED brightness and the result of the time check; the other items follow with their functions.** Navigation logic: `firmware/pico2w_g2/app/menu.c` (host test `g2_menu`).

| Control | Action |
| --- | --- |
| 5-SETTINGS long on the clock or timer view | Open the menu (a short touch only shows "SETTINGS долго: меню") |
| TIMER encoder turn | Move through the list; change the value being edited |
| TIMER encoder press or 5-SETTINGS | Enter / start changing a value / confirm and save / next field |
| 4-MINUS | Back one step; while changing a value: cancel and restore the old one |
| 2-ALARM or 3-MODE | Straight back to the clock (a value being changed is restored) |
| No key for 60 s | Back to the clock, nothing changed is kept |

Values are applied **live** while they are changed — the clock face is shown full-screen with its name at the bottom, the font, brightness, flip and language change at once — and are saved only on confirmation (green LED flash). Errors (no network, a time that does not exist, the clock chip not answering) are reported at the top right with a red LED flash.

| Item | 0.5.0 | Contents |
| --- | --- | --- |
| Экран / Anzeige | yes | Clock face (classic, seven-segment, pixel, smooth) with live preview; text font (pixel / smooth); brightness by day and at night 1–16 (0.8.3; night = the quiet-hours window); flip display; pixel shift against burn-in (0.8.4, default on). |
| Язык / Sprache | yes | Русский, Deutsch, English, each in its own name |
| Время и дата | yes | Check with the Internet now ("Сверка...", then "Время сверено" with a green flash or "Сверить не удалось" with a red one, at most 20 s; 0.5.1, user request); set manually (day, month, year, hour, minute; seconds start at 0; the hour skipped when the clocks go forward is refused) |
| Светодиоды / LEDs | 0.5.1, 0.8.3, 0.14.0, 0.14.3 | Since 0.14.3 the last rows of SIGNALS, no longer a top-level item (user: the LEDs are signals too): "Светодиоды днём", "Светодиоды ночью", "Ночь светодиодов с / до". Brightness by day and at night in levels Выкл, 1–20 (0.14.0, user: 10 % was still too bright; level 1 is 1/255, each level about 1.3× the one before, 20 is full; all four LEDs light white while it is changed). The LEDs' own night "Ночь с / Ночь до" in quarter hours (0.14.0, not tied to quiet hours; the same time twice: no night; first set from the quiet hours). The display's night is still the quiet-hours window. |
| Тихий режим / Ruhemodus | 0.6.0, 0.8.0, 0.15.7 | By schedule on/off, workdays start and end in quarter hours (default on, 22:00–07:00), days off start and end (0.15.7, default 22:00–08:00) and "Выходные дни" with each day on or off (default Sat, Sun; a night belongs to its morning: the evening before a day off starts at the days-off time, a day-off morning ends at it); then for each event what it does in quiet mode: alarm, timer, hourly chime, half-hour signal, birthday — sound and light / light only / nothing (see [Quiet mode](#quiet-mode)). |
| Сигналы / Signale | 0.6.0 | Hourly chime: off / strikes (default) / double beep / voice (0.14.0: the hour spoken at the signal volume on the chime's route, "Семнадцать часов ровно", "Полночь."; strikes when the voice cannot speak; quiet mode as for the chime); "Слово \"ровно\"" on/off (0.14.7, default on: the word after every spoken whole hour); melody before the strikes; half-hour signal; (the signal volume moved to Sound in 1.2.0). Each choice plays a sample while it is changed. 0.13.8: "Голос. сообщения" — Все (every timer action spoken: start, pause, resume, reset, finish before the signal; 0.13.9 also quiet mode on/off, snooze, speaker connected/disconnected, Wi-Fi home/Direct) / Важные (the timer finish and, 0.13.9, the birthday greeting) / Выкл. |
| Таймеры, дни рождения, кнопки | later | As approved: timer warning and end sound; birthday editor; touch polarity (needs a safe way back if a wrong polarity makes the keys unusable) |
| Сеть / Netzwerk | yes | Information: state, network name, IP address, signal in dBm, when the time was last checked. The network name is shown on the OLED only, never in the USB log. |
| О часах / Über die Uhr | yes | Model, version, build date, SD card, number of music tracks, climate sensor. (Free space on the card needs a scan of the FAT and is left out.) |
| Голосовые команды / Sprachbefehle | 0.15.0 | Teach and try the voice commands, see [Voice commands](#voice-commands) |
| Проверка / Prüfung | 0.8.4 | Hardware check for assembly and service, see [Check](#check) |

## Hourly chime and quiet hours

**Scheme approved 2026-12-01, G2 0.6.0** (logic in `firmware/pico2w_g2/app/chimes.c`, host test `g2_chimes`):

- **Strikes:** at the full hour as many strikes as the hour on a 12-hour dial (12 at 0:00 and 12:00). With "melody before the chime" on, `chimes/strike00.wav` (the introductory melody of an old clock) plays first. The strikes come from `chimes/strikeNN.wav` (a file with N strikes, as on the G1 card); without it `chimes/strike01.wav` — one strike of the old clock — is repeated N times (user 2026-12-01); without that a built-in bell sounds (a decaying bell tone, one strike every 2.5 s).
- Consecutive files (melody, strikes) play as one continuous sound: the player chains them without stopping the output (0.6.2).
- **Double beep:** the built-in two short beeps of electronic watches (Montana style, user choice); later a voice option ("Четырнадцать часов").
- **Half past:** `chimes/half.wav` (the G1 double beep) or one built-in short beep.
- **Silent when:** quiet mode says so (light only: a soft wave over the LEDs; [Quiet mode](#quiet-mode)), or the player is busy (music, alarm, timer signal, birthday melody, previews) — then the chime is skipped, not delayed. An alarm or timer that starts during a chime ends it.
- Own volume ("Громкость сигналов"), separate from music and alarms. USB: `chime` shows the settings, `chime-test [0-23|half]` plays one now, `wav PATH` plays any WAV from the card.

## Quiet mode

**Scheme approved 2026-12-02, G2 0.8.0** (logic `firmware/pico2w_g2/app/quiet.c`, host test `g2_quiet`). Two modes: 🔊 normal — sound with voice (later) and light; 🔇 quiet — notifications by the WS2812 LEDs as chosen.

- **Switching:** the volume encoder press switches quiet mode on and off (it replaced "mute"). During the quiet hours (SETTINGS → Тихий режим → По расписанию, default 22:00–07:00) it is on by itself; a press lifts it until the quiet hours end, the next quiet hours are quiet again. Switching it on by hand pauses the music, switching it off again resumes it (0.8.2); music started in quiet mode plays (the user asked for it).
- **Icon:** a crossed speaker in the status strip while it is on; nothing in normal mode. The encoder press shows no overlay, only the icon changes (0.8.1, user request).
- **Per event** (SETTINGS → Тихий режим), what happens in quiet mode; in normal mode everything has sound and light:

| Event | Default in quiet mode | Light |
| --- | --- | --- |
| Alarm | Sound and light | all four LEDs white once per second |
| Timer finished | Light only | orange groups of pulses (one for T1, two for T2) |
| Hourly chime | Light only | a soft blue-white wave over LED 1 → 4 (1.6 s) |
| Half-hour signal | Nothing | with "light only": one weak glow of all four (0.8 s) |
| Birthday | Light only | slow rainbow |

"Nothing" keeps both the speaker and the LEDs silent for that event; the screen still shows alarms, finished timers and birthdays. USB: `quiet [on|off]` shows or switches it with the per-event list. Voice messages (later) join the list with default "nothing".

## Check

**Agreed 2026-12-02, G2 0.8.4:** SETTINGS → Проверка, for everyone (kit builders, service), not a developer option. Each test runs until **4-MINUS is held**; the clock keeps time meanwhile.

| Test | What it does |
| --- | --- |
| Экран | Full-screen patterns, without text, changed with the TIMER encoder (turn or press) or 5-SETTINGS: white, 16 grey levels, checkerboard and its inverse, frame and cross, dim grey, black. White and dim grey show burnt-in or darker areas (the large digits age first), the checkerboard stuck pixels, black pixels that stay lit. |
| Клавиши | The last key with its number (`4 Minus: нажата`, `… 120 мс`) and, for both encoders, the turn count and presses: wrong wiring or a swapped key shows at once. |
| Светодиоды | Red, green, blue, white on all four, then a white dot running 1 → 4 (order and colour); at the current brightness. |
| Звук | 440 Hz, 1 kHz, a sweep 50, 100, 200, 440 Hz, 1, 2, 3, 5, 8, 10, 12 kHz, one second each with the frequency on the screen (0.9.7), the built-in bell; the TIMER encoder or 5 changes the sound, the volume encoder the volume. Rattles, distortion and dead ranges are heard. |
| SD-карта | File system, size, read speed (up to 128 KB of a chime file or track), corrected CRC errors, folder `PI2CLOCK`, chime sounds found (of 14), collections and tracks; a press measures again. |
| Часы и датчики | RTC time and whether it was lost (RTC battery), temperature, humidity, pressure, Wi-Fi signal, Bluetooth speaker state (0.9.1), uptime. |
| Микрофон | 0.14.9 (user: step 1 of the [microphone plan](MICROPHONE.md#suggested-order)): the room's sound as a bar from -90 to 0 dBFS (RMS) with the peak held 1.5 s, relative and not calibrated dB SPL; a warning when data also comes in the right slot (L/R pin not at GND) or blocks are lost. A press starts the speaker check: 1 s of room noise, then 100, 200, 440 Hz, 1, 2, 3, 5, 8, 10, 12 kHz for 0.6 s each at the music volume (the volume encoder changes it), each as a bar of dB above the noise; another press returns to the level. The microphone is on only on this page. USB `mic [check\|off]`. |
| Голос и сигналы | 0.14.8 (user: every message and signal on demand, for a video about the clock): 25 scenes - time now, 17:00 with and without "ровно" (whatever the setting), midnight, date, next alarm, five strikes, double beep, half-hour signal, timer started / paused / resumed with 4:30 left / cancelled / finished (a 5-minute timer), timer signal (6 s), alarm ringing (8 s, alarm volume), alarm snoozed, birthday greeting with the melody, quiet mode on/off, speaker connected/disconnected, Wi-Fi connected, access point, Wi-Fi unavailable. The TIMER encoder chooses, a press (or 5) plays; any other key silences; the caption is shown at double size with "N / 25". Each scene plays with its real route and volume, also in quiet mode and with voice messages off, changes nothing (no timer, alarm or setting), and the LEDs show its light signal meanwhile (chime wave, half-hour glow, running/paused timer, finished timer, alarm flash, snooze, birthday rainbow, confirmation flash). USB `demo [N]` lists or plays a scene; on the phone page (0.15.3) Settings → Check → Voice and signals has every scene as a button, highlighted while it sounds. Later (agreed): the real screens of the events instead of captions; an automatic run of all scenes; buttons on the page. |

## Voice commands

**G2 0.15.0 (user: "включи плеер" said by the user and recognised on the clock, without a network).** Speaker-dependent commands by example: the user says each command three times, the clock keeps their features (MFCC, 12 coefficients per 20 ms) and matches a new utterance by dynamic time warping, so faster or slower speech still matches. Another person needs their own takes. Algorithm: `app/kws.c`, host test `g2_kws` (with a folder of WAV files it also measures recognition; on espeak-ng phrases of one voice with three noise levels, 64 of 64 takes were right).

| Action | What happens |
| --- | --- |
| VOLUME knob held (home, timers, player) | After 0.4 s a short beep: say the command, release. Music pauses meanwhile and continues afterwards unless the command changes it. A short press is still quiet mode. Only when at least one command is taught. |
| Understood | Two rising beeps (for stop, next track, timer, quiet mode) or the spoken answer (time, date, next alarm), then the action |
| Not understood | Two falling beeps, nothing done |

Commands (eight places): включи плеер (music play), стоп (music pause, it does not come back), следующий трек, который час, какое число, запусти таймер (timer 1), тихий режим (toggle), следующий будильник. The names are what the action does; the user may say any phrase for it.

**SETTINGS → Голосовые команды:** the TIMER encoder chooses a command ("3/8 OK" when taught); holding the VOLUME knob records a take (three, then the command is saved with its "spread", the largest distance between the takes); 2-ALARM forgets the chosen command; 5-SETTINGS switches to the probe, where a held knob shows what was understood with the distance, the limit and the next command, and does nothing; 4 long leaves. A command is accepted when its distance is at most twice its spread (at least 6) and never above 13.8 (0.15.2, from the probes: right matches 10.6-13.2, foreign phrases 14.0-20.0), and at most 0.88 of the next command's. Takes are kept in Flash, sectors -15..-8, so they survive a card change and a UF2 update. On the phone page (0.15.4), Settings → Voice commands shows the same list with Record (the clock listens 2.5 s after its beep, no knob), Forget and Try a command with the last five results; only numbers leave the clock, never sound.

## Wi-Fi: home networks and Direct

**Agreed 2026-12-03 (as G1's phone page), G2 0.10.0.** The user has two home networks and none at work, where the clock runs its own network ("Директ").

- Up to two home networks. At home the clock connects to the first and, when it does not answer, to the other (network_time).
- SETTINGS → Сеть → Подключение: the saved home networks and "Директ (сеть часов)"; `*` marks the one in use. A home network chosen here is tried first. "Директ" shows the network name and password for 5 s and stays after a restart. New networks are added only from a phone.
- SETTINGS → Сеть → Состояние: at home as before (state, network name, IP, signal, last time check) plus the mode; in Direct the clock's network `Pi2Clock-XXXX`, its password (8 digits, made once), the page address `192.168.4.1` and the number of phones connected.
- **Wi-Fi off (0.13.1, user):** the last row of SETTINGS → Сеть → Подключение, "Wi-Fi выключен", or "Turn Wi-Fi off" on the page: neither a home network nor Direct, no time sync and no page, no Wi-Fi icon; Bluetooth keeps working. Kept after a restart; on again only from the same clock menu.
- Automatic Direct: when no home network is saved, or none answers for 90 s (120 s after a start, 0.10.1), the clock opens its own network; it tries the home networks again every 5 minutes while no phone is connected.
- The page: connect the phone to `Pi2Clock-XXXX` with the password from the screen; the phone usually opens the page by itself (every name points to the clock), otherwise open `http://192.168.4.1`. It lists the saved networks (forget), searches the networks around and adds one with its password. The clock answers, leaves its network after 3 s and tries the new one for up to 45 s: connected — saved in a free place (or over the same name) and used first; not connected — not saved, the clock's network comes back and the page shows the failure when the phone reconnects. With two networks saved, one has to be forgotten first.
- The page is served on the clock's own network (only someone who can read its password on the screen gets in) and, since 0.10.1, also on the home network at the clock's address (State page), which is treated as trusted, as in G1. A network tried from home falls back to home when it does not connect. Network names and passwords are never written to the USB log.

## Phone page

**Agreed 2026-12-03: the G1 phone page, with every block that fits G2 (user).** The page is `firmware/pico2w_g2/web/index.html`: the G1 design (styles, light/dark/automatic theme, English/Russian/German page text with the G1 translations, icons, views with Back, the quick-action footer, timer wheels, alarm and birthday forms, speaker rows), with the data of G2. It opens at the clock's home address and at 192.168.4.1 in Direct. 0.11.0 was a first simple page; 0.12.0 is this one.

- Main: the clock window (time, date, next alarm or snooze, sound or quiet mode, climate); an urgent card for a ringing alarm (Stop, Snooze) or a finished timer (Stop); Timer 1, Timer 2 and Alarms as tabs (start, pause, resume, reset; the G1 wheels and presets to set a duration; ten alarms with a switch each); Music (title, collection and place, output, previous, play/pause, next, stop, the volume of the output in use, collection, order, sleep timer).
- Alarm form: on, time, days (presets or chosen days), sound: signal, a track (collection, then track) or random music.
- Settings: Volume and outputs (1.2.0, every volume in one place: music and speech, signal volume, alarm volume, fade-in, speaker volume, then where each sound plays); Signals and quiet mode (0.14.3, was "Hourly chime and quiet mode": chime, melody, half-hour signal, voice messages, quiet hours, what each event does in quiet mode, LED brightness day and night and the LEDs' night); Display (0.14.3, was "Display and lights": face, font, day and night brightness, rotation, pixel shift); Language (0.14.3: the clock's language and the page's language together); Birthdays (fifteen, G1 form); Date and time (from the phone, NTP now); Bluetooth speakers (saved and found, connect, disconnect, forget, search); Wi-Fi and Direct (mode, saved networks, search, add); About and status; the page's theme and language (this browser only).
- Footer: quiet mode on/off, the speaker (connect a saved one), settings. Saving and errors appear in the status line under the footer (0.12.1).
- Check (0.12.1): starts the clock's tests from the page, with Next step and End check; the test itself runs on the clock.
- 0.12.3: names for alarms and birthdays (shown on the clock while ringing and with the melody); running timers in the clock window on every tab; the network pill switches home/Direct; "Pi2Clock" reloads the page.
- 0.13.8: SETTINGS → Hourly chime and quiet mode → "Voice messages" (All / Important / Off), as the clock's SIGNALS → "Голос. сообщения".
- 0.13.1: the home networks show Connected (with Disconnect = to Direct), Connecting… or Saved (with Connect); "Turn Wi-Fi off" at the end of the network section. Wi-Fi off is also a row of the clock's network list and the only way back on.
- 0.13.0: "Сказать" in the footer, as in G1: current time, today's date, next alarm, time left on the timers (disabled without a running timer or without valid time); the hint tells when the card has no voice.
- Not taken from G1: browser pairing (the page has no sign-in, see below), hourly spoken announcements (not yet), firmware update over the air, the timer finish options (G2 timers beep).

Interface: `/api/clock` (live state, every second), `/api/settings` (settings, alarms, birthdays, speakers, collections; fetched again when its revision changes), `/api/tracks?c=N`, `/api/state` (Wi-Fi), `/api/cmd` (one command at a time: `timer`, `alarm`, `bday`, `time`, `ntp`, `music`, `quiet toggle`, `bt`, `net`, `say time|date|alarm|timer` (0.13.0), `set NAME VALUE` with the menu's values; logged as `[WEB]`).

The page has no sign-in: on the clock's own network its password is the protection, the home network is treated as trusted (as in G1).

## Bluetooth speaker

**Agreed 2026-12-02 ("as in G1: per event"), G2 0.9.1:** SETTINGS → Bluetooth; renamed "Звук" in 0.9.9 (user), rows in the order Музыка, Бой часов, Будильник, Таймер, Колонка, Подключение, Громкость колонки, Забыть колонку.

**Sound, 1.2.0 (user: all the volume controls in one place):** twelve rows - Громкость (speech and music, the knob's value, steps of 2 %), Громкость сигналов (hourly chime, half-hour signal, the hour spoken, the demo scenes of the whole hour and midnight; steps of 5 %), Громкость будильника (steps of 5 %), Нарастание будильника (on/off), Громкость колонки (0-30), then the four routes (Музыка, Бой часов, Будильник, Таймер), Колонка, Подключение, Забыть колонку. Each volume plays a sample while it is changed (a beep, the chime or the hour spoken, the alarm sound with its fade-in; music already playing is heard as it is); MINUS restores the old value. The alarm screen of the ALARM key stays as it was. The stored values and the settings record are unchanged. The phone page has the same sliders on one page (Volume and outputs). Why: the check scenes "17:00 with and without exactly" and "Midnight" play at the signal volume and sounded quieter than the other scenes when it was lower than the music volume.

| Item | What it does |
| --- | --- |
| Колонка | Up to four saved speakers, as in G1 (0.9.4; one plays at a time). Opens the speaker list: the saved speakers first, so they connect without waiting, then "Найти новые..." (0.9.5): a search, which disconnects the current speaker until the list is closed, adds the ones it finds (about 10 s; the list fills while it runs). The TIMER encoder chooses, its press or 5-SETTINGS connects (pairs a new speaker) and saves the choice; 4-MINUS back to the menu, 3-MODE to the clock. `*` marks the saved speaker, `+` a paired one. The row shows the saved speaker's name. |
| Подключение | Shows Подключена / Подключение... / Не подключена; a press disconnects or connects the saved speaker. The clock connects at start only if the speaker was left connected, after Wi-Fi has joined (at most 40 s after start; 0.12.6). |
| Громкость колонки | Also the volume encoder (0.9.3, as in G1) while a sound plays on the speaker, or nothing plays and music goes to a connected speaker; otherwise the encoder sets the clock volume. 0–30, heard at once (AVRCP absolute volume, or gain on the sent audio when the speaker does not accept it); sent again whenever the speaker connects. |
| Музыка, Бой часов, Будильник, Таймер | Колонка or Часы for each event. Defaults: music and chime to the speaker, alarm and timer on the clock. The birthday melody follows music. Key clicks and other beeps always stay on the clock. |
| Забыть колонку | Removes the pairing of the current speaker and drops it from the list; the last used of the other saved speakers becomes the current one (not connected). A fifth chosen speaker pushes the oldest out of the list. |

A sound goes to the speaker only when it is connected and streaming at the moment the sound starts; otherwise it plays on the clock. A speaker lost while playing stops that sound; an alarm or a timer goes on ringing on the clock. A speaker that takes no audio for 2 s without ending the stream counts as lost (0.9.2). Status strip: the Bluetooth rune when a speaker is connected, dim while the saved speaker is being connected.

**Burn-in protection (0.8.4):** the picture moves to the next of nine positions (±2 pixels sideways, ±1 row) every three minutes, on every screen except the display check (SETTINGS → Экран → Сдвиг изображения, default on). Together with the night brightness this slows the ageing of the pixels under the large digits. A direction is used only when the edge it would push out is empty (0.8.5), so nothing is cut: screens with text up to both edges (menus) stay in place sideways, the clock screens keep 2 free pixels at both sides and move.

## Status strip on the clock screen

**Decision 2026-11-30 (variant A of three mock-ups), G2 0.4.4:** the NTP text ("Wi-Fi  NTP 3 min ago") left the clock screen — it means nothing to most users. The bottom left shows icons instead:

- **Wi-Fi:** 1–3 lit arcs from the signal strength (≥ −60 / −70 / −80 dBm) when connected; blinking while connecting after start-up; dim and crossed with "Нет сети" when the network is lost; nothing when no network is set (the clock is used offline).
- **Quiet mode:** a crossed speaker 🔇 while quiet mode is on; no icon in normal mode (0.8.0, user decision 2026-12-02; 0.7.1 showed a moon, 0.7.2 a speaker with "zz"). - **Bluetooth (0.9.1):** the Bluetooth rune when the speaker is connected, with the speaker name beside it (0.9.2, cut to about 60 pixels), dim while the saved speaker is being connected (for example while it is switched off); nothing when no speaker is chosen or it was disconnected in the menu.
- "Время не сверено" when Wi-Fi is set but the clock has not been compared with the Internet for a day (or not since start-up, after ten minutes).
- The rest of the line keeps timers, music and notices; the pressure stays at the right. Network details (name, address, signal, last time check) move to SETTINGS → Сеть (0.5.0).

## Interface language

**Decision 2026-11-30:** the OLED texts are Russian and German (English stays for development and kits); `lang ru|de|en` over USB until the SETTINGS menu, saved. The OLED font covers ASCII, German umlauts and ß, Russian and Ukrainian Cyrillic, ° and a few symbols, plus two drawn icons: a bell for the next alarm and "zz" for a snoozed one. All texts live in one table (`firmware/pico2w_g2/app/i18n.h`); a host test checks that every text exists in every language, fits one line, can be drawn and starts with a capital letter where it stands alone.

**Font style (decision 2026-11-30, G2 0.4.2):** the SSD1322 draws every pixel exactly; the soft look of 0.4.0/0.4.1 came from the anti-aliased font (grey pixels at the letter edges). The default is now a **crisp pixel font** without anti-aliasing (Terminus Font bold, SIL OFL 1.1: 6×13 text, 16×32 digits), as on a monochrome OLED; the anti-aliased DejaVu font stays selectable (`font pixel|smooth`, saved). Grey levels are still used for whole dimmed lines. The user likes both styles; the choice goes into the SETTINGS menu (0.5). The seconds beside the big time use medium digits (12×24 pixel, 15×24 smooth) since 0.4.3 (user request).

## Touch keys

**Prototype order, left to right (confirmed 2026-11-30):** 1 TIMER_MODE, 2 ALARM, 3 MODE, 4 MINUS, 5 SETTINGS. The sensors carry no labels yet; test instructions name them by number. Labels or symbols on the panel are still to be decided.


The five TTP223 give one-touch access to important actions; they do not replace the encoder logic. Preliminary mapping (not approved):

| Sensor | Possible quick action |
| --- | --- |
| 1 | Timers / timer screen |
| 2 | Volume / quiet mode |
| 3 | Alarms / acknowledge while ringing |
| 4 | Settings / mode |
| 5 | Back / cancel / home |

**Review:** [HARDWARE.md](HARDWARE.md#45-five-ttp223-touch-sensors--not-like-mechanical-buttons) keeps the G1 roles ALARM, MODE, MINUS, SETTINGS/PLUS, TIMER_MODE on GP21–GP28. The concept asks to keep the familiar meanings of the five G1 buttons as far as possible and to inventory old combinations such as ALARM hold for the music player ([G1 controls](../g1/CONTROLS_AND_MODES.md)). The final mapping is decided on the prototype.

Required TTP223 tests: through PLA/PETG of the chosen panel thickness (start with 1–2 mm); short and long touches without false repeats; wet fingers and interference from supply, audio and WS2812; optional light confirmation.

## Notifications, silent and night mode

- **Silent mode** turns off spoken and sound notifications but not the events; OLED and WS2812 still show them.
- **Night mode** dims OLED, WS2812 and the key backlight (or turns them off on a schedule) independently of silent mode.
- An alarm or finished timer shows a **priority notification** that can be acknowledged without finding its function in the menu, without accidentally acknowledging another event.

## Light signals and accessibility

Added on 2026-11-24. The four WS2812 are the clock's **silent notification channel**. For deaf and hard-of-hearing users they replace sound, so the signals must be simple, consistent and understandable without the manual. Colours and timings are a plan, to be tuned on the prototype; all signals are drawn by firmware (individually addressable RGB, PIO output, negligible CPU load).

### Reference practice

- **Google Nest Audio** uses four lights with few motion types and fixed meanings: all four pulsing quickly (listening), light running left to right (thinking), running back and forth (connecting to Wi-Fi), filling left to right (update), all slowly pulsing (alarm or timer ringing), one steady light (notification waiting), one to four lights as a volume scale, four orange lights (microphone off) ([Google: lights on your speaker](https://support.google.com/googlenest/answer/7073219)).
- **Alerting systems for deaf people** (Bellman Visit, Lisa, Signolux) give every source its own flash pattern and show a coloured symbol for the source on the receiver ([NDCS](https://www.ndcs.org.uk/information-and-support/parenting-and-family-life/families-magazine/technology-articles/staying-safe-with-home-alerting-systems)); for sleep they add a vibrating pad.
- **Visible fire alarms** for deaf occupants flash white at 1–2 flashes per second ([ADA National Network](https://adata.org/?p=1539)); flash rates above that range raise the risk of photosensitive seizures.
- **WCAG 2.3** forbids flashing more than three times per second and notes that saturated red flashing is the most critical ([W3C](https://www.w3.org/WAI/WCAG21/Understanding/three-flashes.html)).
- **Light alone wakes poorly:** in a Gallaudet study strobes were the weakest waking signal ([Gallaudet TAP](https://tap.gallaudet.edu/Emergency/Nov05Conference/Presentations/JDuBois_files/textonly/slide20.html)); hence the vibration output on GP5.
- **Indicator colours** (IEC 60073 / EN 60204-1): red emergency, yellow abnormal / attention, green normal, blue action required, white neutral.

### Rules

1. **Rhythm = urgency, colour = category, number of flashes or LED position = number** (of a timer or alarm). Colour is never the only carrier of meaning (about 8 % of men confuse red and green).
2. **At most two flashes per second**; prefer smooth pulses to hard flashes; never flash saturated red quickly.
3. **The LEDs get attention, the OLED gives the details** in large text (for example `TIMER 2 FINISHED`).
4. **Important events stay visible until acknowledged**; a missed event leaves a mark until it is seen.
5. **Few patterns, each with one permanent meaning**, plus a legend card in the manual.
6. Gamma-corrected brightness for smooth pulses, a diffuser over the LEDs, software brightness limits (night, current, heat).

### Effect library

| Effect | Motion | Use |
| --- | --- | --- |
| Run right / run left | One dot with a fading tail | Searching / connecting a speaker; cancel or back |
| Back and forth | Dot bouncing between the ends | Connecting to Wi-Fi |
| Fill | 1 → 4 one after another | Loading, OTA update, volume scale (1–4 steps) |
| Countdown | 4 → 0 going out | Last seconds of a timer (visual counterpart of the warning beeps) |
| Slow breathing | All together, smooth | Attention without urgency |
| Pulse groups | N short pulses, pause, repeat | Number of the timer or alarm |
| Double flash and fade | All together, once | Command accepted / refused |
| Single steady dot | Static | Something waiting to be seen |
| Rainbow wave | Smooth gradient moving | Start-up, birthday |

### Signal dictionary

| Event | Colour | Pattern | Duration |
| --- | --- | --- | --- |
| Alarm ringing | White, full brightness, all four | Flash once per second (strobe-like) | Until Stop or Snooze |
| Alarm snoozed | Yellow, one LED | Slow breathing | Until it rings again |
| Timer N finished | Orange, all four | Groups of N pulses, pause, repeat | Until acknowledged |
| Last five seconds of a timer | Timer colour | Countdown 4 → 0 | 5 s |
| Birthday | Rainbow | Slow running wave | Until acknowledged or 30 min |
| Missed event | Yellow, one LED | Steady | Until any key is touched; the OLED lists it |
| Action required / error (no SD card, clock time not set, battery low) | **Red**, LED 3 | Steady | Until resolved |
| Command accepted | Green | Double flash | Once |
| Command not possible | **Red** (user decision 2026-11-30: errors and "not possible" are red) | Double flash, slow | Once |
| Connecting Wi-Fi or speaker | White | Back and forth | While connecting |
| Hourly signal (optional) | Warm white | One soft wave | Once |
| Volume change | White | Fill 1–4 | About 2 s after the last change |
| Microphone active (later) | White | Fast pulsing (≤ 2 per second) | While recording |

**Implemented in G2 0.4 (`app/signals.c`, host-tested):** LED 1–2 = timers 1–2, LED 3 = system (red error, Wi-Fi connecting as a slow white pulse for up to a minute after start-up or a new network), LED 4 = alarms (snoozed breathing yellow, missed steady yellow); whole-strip signals override in this order: alarm ringing, finished timer, birthday, command feedback (green / red double flash), volume fill 1–4 for 2 s, timer countdown 4 → 0. Hourly signal and night dimming follow with the SETTINGS menu (0.5).

**Option for three timers:** LEDs 1–3 belong to timers 1–3 (each glows dimly in its own colour while running, optionally fading as time runs out, and pulses when it finishes), LED 4 shows alarm, connection and silent-mode states. To be compared with the all-four patterns on the prototype.

### Visual alerts mode

A setting for deaf and hard-of-hearing users: maximum LED brightness; the whole OLED inverts and flashes together with the LEDs; alerts last until acknowledged without time limit; the external alert output (GP5, vibration pad or lamp) runs with alarms and finished timers.

### Beyond the clock: notifications on the phone

For a user who is away from the clock or not looking at it, the clock can send a notification over Wi-Fi to the phone or smartwatch, which then vibrates on the wrist — the "vibration mode" of a phone, carried by a device the user is already wearing. Candidates: a push service such as ntfy, a Telegram bot, or Home Assistant. Planned as a later network function; it must be optional and send nothing without the user's configuration. A vibration motor inside the clock is not planned: on a desk it mostly rattles and is barely felt.

## Event handling rules

1. Standard input events: `ROTATE(+/-)`, `PRESS`, `LONG_PRESS`, `TOUCH_i`, `TOUCH_i_LONG`.
2. A context input manager maps events to the current screen's actions.
3. The selected function and the edited field are always visibly distinct.
4. Running timers, alarms and other critical values change only inside an editor.
5. Multi-step menus never apply unconfirmed changes.
6. Finished timers and alarms appear over menus; the interrupted setting can be continued.
7. Wi-Fi, weather requests and Bluetooth never delay local timers and alarms.
8. Critical operations stay understandable without voice and with the WS2812 off.

## Prototype checks

1. Daily use of the two encoders with the touch keys; notes for the later one-encoder variant.
2. Readability of the 256×64 screen from a distance; layout of three timers.
3. Whether five touch keys are enough; long touches and false triggers.
4. Menu behaviour with simultaneous notifications.
5. OLED brightness by day, idle and at night; WS2812 brightness in silent mode.
6. One driver and UI for a later 5.5" SSD1322.

## Decisions

| Decision | Status (2026-11-13 concept) |
| --- | --- |
| One central encoder instead of two | **Superseded (2026-11-23): two encoders for G2; one-encoder variant after the G2 release** |
| Rotate = choose/change, press = enter/confirm | Main concept |
| Five TTP223 instead of five mechanical buttons | Preferred |
| Four WS2812 for silent notifications | Planned |
| Three timers shown together, nearest large | **Superseded (2026-11-29): two timers** |
| Alarm controls, 5-minute ring, 3-minute snooze, alarm volume with fade-in | **Approved 2026-11-29, G2 0.3** |
| OLED SSD1322 3.12" 256×64 | Two modules ordered |
| MAX98357A | Module available |
| Final touch-key mapping | Open |
| Time-outs, short/long presses, back scenarios | To be tuned on the prototype |
| Enclosure shape and size | After a hardware test fit |

**Main recommendation:** implement navigation as a **UI state machine** with a separate input layer and a graphics abstraction of the display, so that the hardware variant (one or two encoders, mechanical or touch keys, 3.12" or 5.5" OLED) changes without rewriting the logic.
