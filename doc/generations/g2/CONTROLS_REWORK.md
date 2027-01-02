# G2 controls rework — target mapping for the firmware

Status: **approved by the owner on 2027-01-02 as the target; not implemented yet.**
Source: the owner's naming and control-matrix proposal (2027-01-02) and the review of it in the enclosure session. The printed front markings follow this naming (see [enclosure/FIX_LIST.md](enclosure/FIX_LIST.md)).
Implementation tasks: [CONTROLS_REWORK_TASKS.md](CONTROLS_REWORK_TASKS.md).
Current behaviour stays documented in [UI_CONCEPT.md](UI_CONCEPT.md) until this rework ships; update UI_CONCEPT.md, the on-screen hints and the voice phrases together with the code.

## 1. Naming

The touch keys carry icons only, with no text. The encoders carry text labels on the front panel.

| # | GPIO role today | New name (EN) | Russian | German | Front marking |
|---|---|---|---|---|---|
| 1 | TIMER_MODE | TIMERS | Таймеры | Timer | stopwatch icon |
| 2 | ALARM | ALARM | Будильники | Wecker | alarm-clock icon |
| 3 | MODE | HOME | Главный экран | Startseite | house icon |
| 4 | MINUS | BACK | Назад | Zurück | left arrow |
| 5 | SETTINGS | MENU | Меню | Menü | three bars |
| Left encoder | VOLUME | VOLUME | Громкость | Lautstärke | "VOLUME", below it "HOLD" + microphone |
| Right encoder | TIMER | SELECT | Выбор | Auswahl | "SELECT" |

Rename the roles in code, logs and USB commands (`TIMER_MODE` → `TIMERS`, `MODE` → `HOME`, `MINUS` → `BACK`, `SETTINGS` → `MENU`, encoder `TIMER` → `SELECT`). The GPIO assignments do not change.

## 2. Touch keys by mode (short touch / long touch)

| Mode | TIMERS | ALARM | HOME | BACK | MENU |
|---|---|---|---|---|---|
| Clock | Timers / fine setting | Alarms / speak the next alarm | Info / speak the time | **Night mode on/off** (see §4.3) / — | Menu / player |
| Timers | T1/T2 / fine setting | Alarms / next alarm | Clock / speak the time | Back | Menu / player |
| Alarms | Timers | List / next alarm | Clock / speak the time | Back | Options / selected alarm on/off |
| Editors | — | — | Leave to the clock (**see §4.4**) | Previous field / cancel all | More options |
| Alarm ringing | **Snooze** (see §4.1) | **Snooze; hold 1 s = stop** | Snooze | Snooze | Snooze |
| Player | Timers | Alarms | Clock, music keeps playing / speak the time | Back | Player menu / collections |
| Collections | — | — | Clock | Back | Options |
| Settings | — | — | Clock | Back | Context options |
| Diagnostics | — | — | Leave to the clock | Back / leave the test | Test options |

## 3. Encoders

| Situation | VOLUME | SELECT |
|---|---|---|
| Rotate, normal modes | Volume | Choose, adjust |
| Short press | Quiet mode on/off | OK, confirm |
| Long press | Voice control (wake phrase listening) on/off | Context action |
| Timers: short | Quiet mode | Start, pause |
| Timers: long | Voice control | Reset the timer |
| Player: rotate | Volume | Previous / next track |
| Player: short | Quiet mode | Play/Pause |
| Player: long | Voice control | Stop playback |
| Menu: rotate | Volume | Navigate, change the value |
| Menu: short | Quiet mode | Confirm |
| Voice training: long | Record a sample | — |
| Alarm ringing: rotate / press | Volume of this ring / **snooze** | **Snooze** |

## 4. Changes agreed in the review (2027-01-02)

1. **Alarm ringing, snooze or stop.** Today ALARM stops and TIMER_MODE snoozes, and a sleepy wrong touch switches the alarm off. New: **any touch key or encoder press = snooze**. **Stop = hold ALARM for 1 s** (show a hint on the screen at the first touch). VOLUME rotation still sets the volume of this ring and does not snooze.
2. **Quiet mode never silences an alarm** by an accidental VOLUME press. The default per-event table already keeps "Alarm: sound and light". Make sure no setting and no quick press can turn an alarm into light only without an explicit choice in the menu, and show the quiet-mode icon on the alarm list screen.
3. **BACK on the clock screen** gets a job. Short = night mode on/off (dim the OLED and the LEDs). The alternative "repeat the last announcement" stays open; decide it on the prototype.
4. **HOME in editors must not lose edits silently.** With unsaved changes, HOME asks for confirmation ("Save? SELECT = yes, BACK = no"). Without changes, it leaves at once.
5. ALARM no longer opens the music player (the G1 habit "hold ALARM = player" ends). The player is reached through MENU.
6. BACK no longer switches tracks. In the player, tracks go on SELECT rotation.
7. HOME always means the main screen and information.
8. MENU opens the main menu or the context menu.
9. SELECT becomes the one control for choosing and confirming.
10. VOLUME long press switches voice control (wake-phrase listening) on and off. **Until wake-phrase listening exists** (owner, 2027-01-02, decision A in [CONTROLS_REWORK_TASKS.md](CONTROLS_REWORK_TASKS.md)): VOLUME long press stays push-to-talk, started by the same 0.8 s hold as every other long action. The "Voice control" cells of §3 mean push-to-talk until then.
11. The player menu holds the sleep timer, repeat, shuffle, collections and the audio output choice.

## 5. Decisions on the former open points (owner, 2027-01-02)

1. **Quick access to the player:** a long touch of MENU opens the player directly from any mode where MENU has no other long action. A short touch of MENU opens the menu.
2. **HOME info screen:** a short touch shows the date, the weather (when a current forecast exists), the next alarm and the indoor climate. A long touch speaks the time.
3. **Long touch on the touch keys:** the firmware treats a touch held for **0.8 s** as long. A long touch fires once per touch, with no repeats; the action runs at the 0.8 s mark, not on release. Verify it on the prototype with the false-repeat tests in [UI_CONCEPT.md](UI_CONCEPT.md#touch-keys).
4. **Stopping a ringing alarm:** hold ALARM for **1 s**. It is the same every time, including after a snooze. No longer or second hold.
5. **Migration from G1:** after the update that brings this mapping, show a one-time "new key meanings" screen with the icons and their functions. Dismiss it with any key. It does not come back after a restart. See [G1 controls](../g1/CONTROLS_AND_MODES.md) for the habits that change: ALARM hold no longer opens the player, and MINUS/BACK no longer switches tracks.

## 6. Still open

- BACK short on the clock screen: night mode (chosen in §4.3) or "repeat the last announcement". Confirm on the prototype.
