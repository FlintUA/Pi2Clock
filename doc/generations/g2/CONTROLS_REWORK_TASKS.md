# G2 controls rework — implementation tasks

Target behaviour: [CONTROLS_REWORK.md](CONTROLS_REWORK.md), approved on 2027-01-02. This file splits the work into tasks for `firmware/pico2w_g2` on branch `codex/g2-firmware`. The tasks were written from the code as of G2 1.2.0 (`main.c` `handle_input()`, `ringing_input()`, `vc_key()`, `drivers/inputs.c`, `app/menu.c`).

Rules for every task: host tests pass (`cmake -S firmware/pico2w_g2/tests -B build/g2-host-tests; cmake --build build/g2-host-tests --config Debug; ctest --test-dir build/g2-host-tests -C Debug`); `build-g2.ps1` builds; **no flashing (USB or OTA) without the owner's approval for that build**; the prototype is on COM7, never COM8.

## Decision for T11 (owner, 2027-01-02): option A

**VOLUME long press.** Today, holding the VOLUME knob is *push-to-talk*: it beeps, listens while the knob is held and recognises a taught command (`vc_key()`, 0.15.0). The new mapping says "long press = voice control (wake-phrase listening) on/off", but the firmware has no wake-phrase listening. Options were:

- **A.** Keep push-to-talk on VOLUME hold until wake-phrase listening exists. The printed "HOLD + microphone" label fits both. **Chosen.**
- **B.** Build always-on wake-phrase listening first (a new feature: CPU, power, false triggers), then make the hold a toggle. Not now: the always-on voice plan (G2-VOICE-001.1a) is postponed until this rework is done.

Also decided: push-to-talk starts on the common `INPUT_HOLD` at 0.8 s (T1), not on its own 400 ms timer (`VC_HOLD_MS` today). Today the 400 ms push-to-talk fires before the 900 ms long press, so the knob has two competing hold rules; after the rework VOLUME has one rule: short = quiet mode, hold = push-to-talk. The cost is that listening starts 0.4 s later.

## Stage 1 — foundations (no visible change of meaning yet)

### T1. Input layer: long touch at 0.8 s, fired once
- `drivers/inputs.h/.c`: add an `INPUT_HOLD` event. It is sent **once**, when a key or encoder button has been held for `INPUT_LONG_PRESS_MS`. Change that constant from 900 to **800 ms**. The `RELEASE` after a hold carries a flag, so the short action does not run as well.
- Add a separate threshold `INPUT_STOP_HOLD_MS = 1000` for stopping an alarm (T4). Either send a second hold event or let the ringing handler time it.
- Put the press/hold/release state machine into a pure module (for example `app/keys.c`) with a host test (`g2_keys`): short, hold at exactly 800 ms, no repeat while held, release after hold, bounce.
- **Done when:** the old release-with-`held_ms` logic is not used anywhere, and `handle_input()` reacts to `INPUT_HOLD` for long actions.

### T2. Rename the roles
- `input_key_t`: `KEY_TIMER_MODE → KEY_TIMERS`, `KEY_MODE → KEY_HOME`, `KEY_MINUS → KEY_BACK`, `KEY_SETTINGS → KEY_MENU`, `KEY_TIMER_ENC → KEY_SELECT_ENC`. Also rename `inputs_key_name()` strings, the log lines, the USB help, `board.h` comments and `menu.h`.
- The GPIO and MCP23017 bit assignments do not change.
- **Done when:** a build and all host tests pass, and the behaviour is unchanged.

### T3. Mapping table instead of the `if` chain
- New pure module `app/controls.c/.h`: `action = controls_map(mode, key, short|long)` for the matrix in CONTROLS_REWORK.md §2 and §3. `main.c` only executes actions.
- Host test `g2_controls`: one case per cell of the matrix, including the "—" cells (no action).
- **Done when:** `handle_input()` only handles the priority layers (ringing, finished timer, birthday, missed alarm, check) and then calls `controls_map()`.

## Stage 2 — behaviour changes

### T4. Alarm ringing: snooze by anything, stop by holding ALARM
- `ringing_input()`: any touch key **or** encoder press = snooze 3 min. **ALARM held 1 s = stop.** At the first ALARM touch, show the hint "Hold to stop" for the hold time. VOLUME rotation still sets this ring's volume and does not snooze.
- The rule is the same after a snooze.
- Test: extend `g2_alarms` or `g2_controls` with snooze on every key, stop only at ≥1 s, no stop on a short ALARM touch.

### T5. Quiet mode never silences an alarm by accident
- Check `app/quiet.c`: an alarm keeps "sound and light" unless the user set it otherwise in SETTINGS → Тихий режим. Neither the VOLUME press nor the schedule may change that.
- Show the quiet-mode icon on the alarm list screen.
- Test: a `g2_quiet` case, quiet on by press and by schedule, where the alarm still has sound.

### T6. Clock screen
| Key | Short | Long |
|---|---|---|
| TIMERS | Timers screen | Timer fine setting |
| ALARM | Alarm list (with snoozes pending: cancel them, as today) | Speak the next alarm |
| HOME | **Info screen** (T7) | Speak the time |
| BACK | **Night mode on/off** (manual override, like quiet mode: lasts until the next scheduled change) | — |
| MENU | Menu | **Player** |

- Removed from the clock screen: ALARM hold opens the player, MINUS short speaks the date or the timers, MINUS hold speaks the next alarm (it moves to ALARM long).
- Night mode: today `night_now()` / `led_night_now()` follow the schedule only. Add a manual override and a status icon.

### T7. HOME info screen
- New `ui_info()`: date and weekday; the weather when a current forecast exists; the next alarm or snooze; indoor temperature and humidity (pressure if it fits).
- It returns to the clock after a timeout (as other screens do) or on HOME/BACK.

### T8. Editors: no silent loss on HOME
- Timer editor, alarm editor, alarm volume, menu values. HOME with unsaved changes opens "Save? SELECT = yes, BACK = no"; HOME without changes leaves at once.
- BACK = previous field; BACK long = cancel everything and leave. MENU = more options.
- The 60 s idle cancel stays as today.
- Test: `g2_menu` cases for HOME with and without a changed value.

### T9. Timers and alarm screens
- Timers: TIMERS short switches T1/T2, long opens fine setting. SELECT rotate/short/long = adjust / start-pause / reset. BACK = back to the clock. HOME = clock. MENU = menu, long = player.
- Alarm list: ALARM short = list/next, long = speak the next alarm. MENU short = options, long = selected alarm on/off (as SETTINGS long today). BACK = back. TIMERS = timers.

### T10. Player and collections
- SELECT: rotate = previous/next track, short = play/pause, long = stop. BACK = back, **no track switching**. HOME = clock while the music keeps playing; HOME long speaks the time.
- MENU = player menu: sleep timer, repeat, shuffle, collections, audio output. Move these items there if they live elsewhere.
- Reached from anywhere by MENU long (T6); ALARM no longer opens it.

### T11. VOLUME knob (decision A above)
- Short = quiet mode on/off everywhere (as today). Long = push-to-talk, started by `INPUT_HOLD` at 0.8 s; remove the separate `VC_HOLD_MS` (400 ms) timer. Listening, recognition and the result stay as today; the knob release still ends listening.
- Test: a `g2_keys` or `g2_controls` case where a VOLUME hold gives push-to-talk only at 0.8 s and never quiet mode as well.
- SETTINGS → Голосовые команды (`vcmd_screen_*`) and the check (`test_input`, `mic_test_input`) name keys by number today ("5 switches teaching/probe, 2 forgets, 4 long leaves"). Re-map these to the new names: MENU switches, ALARM forgets, BACK long leaves.

### T12. Menu navigation (`app/menu.c`, `g2_menu`)
- SELECT short = enter/confirm, SELECT rotate = move/change, BACK = back (cancels a value being changed), HOME = leave to the clock (revert or confirm as in T8), MENU = context options.

## Stage 3 — texts, first-run help, documents

### T13. Texts and the web page
- `app/i18n.c`: every hint and overlay that names a key (RU/DE/EN), such as `T_HINT_MENU_HOLD`. Use the icon names (Таймеры/Будильники/Главный экран/Назад/Меню, Timer/Wecker/Startseite/Zurück/Menü) and the encoder names VOLUME/SELECT (Громкость/Выбор, Lautstärke/Auswahl).
- `web/index.html`: texts that mention "4-MINUS", "TIMER knob" and similar, in all three languages.
- Check the voice phrases (`sound/.../phrases`) for key names. Change none without the owner's approval; recording is separate.

### T14. One-time "new key meanings" screen
- A settings flag (bump the settings version with a default of "not shown"). After the first start with this firmware, show the five icons with their meanings and the two knobs; any key dismisses it; the flag is saved, so it never returns after a restart.
- Test: settings migration keeps the other values; the flag is set after dismissal.

### T15. Documents
- `UI_CONCEPT.md`: Controls, Touch keys, Alarms (ringing), Music player and Quiet mode describe the new mapping. Keep the old one as history.
- `HARDWARE.md`: key names next to the GPIO.
- `CONTROLS_REWORK.md`: status "implemented in G2 x.y.z".
- Release notes for the version.

## Stage 4 — prototype check (COM7, after the owner approves flashing)

- [ ] Every cell of the matrix, on every screen, by touch and by knob.
- [ ] Long touch at 0.8 s: no double actions, no false long touches during fast use, wet fingers.
- [ ] Alarm: every key snoozes; ALARM 1 s stops; a short ALARM touch does not stop; the same after a snooze; quiet mode on.
- [ ] HOME in each editor with and without changes.
- [ ] Night mode on BACK and back to the schedule.
- [ ] The first-run screen appears once and survives a restart as "seen".
- [ ] Through the printed front panel with the new flat, engraved keys: TTP223 sensitivity on all five keys.

## Suggested order and releases

1. **T1–T3** in one version, with no visible change of meaning (safe refactor; the host tests carry it).
2. **T4–T12** in the next version, the new behaviour.
3. **T13–T15**, together with 2 or right after it.
4. **Stage 4** on the prototype, then merge into `main` and tag only with the owner's approval.
