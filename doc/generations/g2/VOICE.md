# G2 speech: events, phrases and voice packs

> **Status (2026-12-05): firmware 0.13.0 speaks the time, the date, the next alarm and the timers** from a Russian pack (`app/speech.c`, Russian rules built in; templates and rule sets from the pack are still to come). No recorded voice exists yet; `tools/g2/make_test_voice.py` synthesises the test voice `ru-RU/test_01` with espeak-ng (robotic, for tests only; the firmware prefers any recorded pack: male_01, female_01, male_02, female_02, male_03, female_03, then test_01). Earlier status (2026-11-23): editorial script. The texts are phrases to be recorded or synthesised, not transcripts of the G1 DFPlayer files. Translated and structured from the user's `Pi2Clock_G2_VOICE_PHRASES_RU_DE.md` ([original](sources/docs/Pi2Clock_G2_VOICE_PHRASES_RU_DE.md)). The complete event catalogue is the machine-readable [voice_phrases_ru_de.csv](voice_phrases_ru_de.csv); review notes are marked **Review**.

## Conventions

- An **event ID** (for example `timer.finished`) is a permanent identifier used by the firmware.
- Placeholders `[N]`, `[ORD]`, `[TIME]`, `[HOUR]`, `[DURATION]`, `[DATE]`, `[WEEKDAY]`, `[DAY]`, `[MONTH]`, `[YEAR]`, `[NAME]`, `[TEMP]`, `[HUMIDITY]`, `[PRESSURE]`, `[PERCENT]`, `[VOICE]`, `[LEVEL]`, `[CONDITION]` are **variables** assembled by the speech engine from verified tokens. Brackets and variable names are never spoken.
- **Languages (decision 2026-11-30):** four main languages — Russian (`ru-RU`), German (`de-DE`), Ukrainian (`uk-UA`) and English (`en-US`, decided 2026-11-30) — and **further languages as installable packs** without a firmware change (see [Language packs](#language-packs)). The original plan of six voices per language (`female_01..03`, `male_01..03`) stays the naming scheme; packs are recorded in this order: **RU male and female first, then DE male and female**, then UK and EN. Every pack declared installed must pass full validation. Voices are never mixed within one sentence.
- **G2 uses new recordings only (decision 2026-11-30).** The G1 recordings stay on the G1 cards in their numbered folders ([doc/SD_CARD.md](../g1/SD_CARD.md)) and are not copied into G2 packs; the user re-records every message for G2 and adds the missing ones.
- Speech must never delay the timer or alarm event itself.

## Event catalogue

The CSV has 122 events with Russian and German text, notes (playback conditions) and status (`plan` for all). Groups:

| Group | Events | Examples |
| --- | ---: | --- |
| `alarm.*` | 10 | announced, enabled, disabled, next, snoozed, stopped |
| `birthday.*` | 3 | today, tomorrow, age |
| `bt.*` | 11 | connected, disconnected, searching, output local/remote |
| `clock.*` | 7 | current time and date, exact hour, chime, sync |
| `music.*` | 11 | started, paused, next, shuffle, sleep timer, track missing |
| `network.*`, `wifi.*` | 3 + 5 | web interface, Wi-Fi connected/unavailable |
| `ota.*` | 7 | checking, installing, success, rollback |
| `recording.*` | 3 | start, saved, failed (microphone) |
| `sound.*` | 7 | enabled, disabled, volume, night and silent mode |
| `system.*` | 18 | ready, SD missing, battery, audio unavailable |
| `timer.*` | 16 | set, started, remaining, finished, cancelled, paused for three timers |
| `voice.*` | 2 | voice changed, preview |
| `weather.*` | 19 | temperature, humidity, pressure, forecast, stale data |

The CSV in this folder was cleaned from the original: stray closing quotation marks removed, notes translated to English, and notes about G1 updated (for example, snooze already exists in G1).

## Phrases that cannot be assembled from generic words

### Time

| Time | RU | DE (official 24-hour style) |
| --- | --- | --- |
| 00:00 | Сейчас полночь. | Es ist Mitternacht. |
| 01:00 | Сейчас один час ровно. | Es ist ein Uhr. |
| 02:01 | Сейчас два часа одна минута. | Es ist zwei Uhr eins. |
| 05:02 | Сейчас пять часов две минуты. | Es ist fünf Uhr zwei. |
| 14:25 | Сейчас четырнадцать часов двадцать пять минут. | Es ist vierzehn Uhr fünfundzwanzig. |
| 23:59 | Сейчас двадцать три часа пятьдесят девять минут. | Es ist dreiundzwanzig Uhr neunundfünfzig. |

Russian needs agreement of `час/часа/часов` and `минута/минуты/минут`; clock time uses the masculine "один час", a duration after "на" uses "одну минуту". German uses `ein Uhr` for 01:00 and the standard 24-hour reading otherwise; colloquial forms like *halb drei* are optional.

### Two timers

Since 2026-11-29 G2 has two timers; the T3 row below is kept as a grammar example for long durations.

| Event | RU | DE |
| --- | --- | --- |
| T1, 14 min, set | Первый таймер установлен на четырнадцать минут. | Timer eins auf vierzehn Minuten eingestellt und gestartet. |
| T1, 14 min, finished | **Первый таймер на четырнадцать минут завершён.** | **Timer eins über vierzehn Minuten ist abgelaufen.** |
| T2, 1 min, finished | Второй таймер на одну минуту завершён. | Timer zwei über eine Minute ist abgelaufen. |
| T3, 1 h 2 min 3 s, finished | Третий таймер на один час две минуты три секунды завершён. | Timer drei über eine Stunde, zwei Minuten und drei Sekunden ist abgelaufen. |
| T2, 5 s left | Второй таймер — осталось пять секунд. | Timer zwei: noch fünf Sekunden. |

The finished message speaks the **originally set duration**, not the remaining zero; the timer state must keep `initial_duration` separately from the remaining time. Events finishing together are queued and each is confirmed separately.

**Decision (2026-11-23):** the German pattern is "Timer [N] über [DURATION] ist abgelaufen" (as in the CSV); the original document's alternative "Timer [N] mit [DURATION] Laufzeit ist abgelaufen" is not used. Note the accusative after "über": "über eine Minute", "über eine Stunde".

### Whole recordings (2026-12-10)

User decision: record as many messages as possible whole, because pieces recorded apart do not match in intonation. Firmware 0.13.10 prefers them when the pack has them and falls back to the pieces otherwise (per file, so a pack may be partly recorded):

- `phrases/timer.{1,2}.{started,paused,resumed,cancelled,finished}.wav` (345-354): "Первый таймер запущен.", "… приостановлен.", "… продолжен.", "… отменён.", "… завершён." Started is followed by the duration ("Первый таймер запущен. Пять минут."), resumed by what is left ("Первый таймер продолжен. Осталось четыре минуты тридцать секунд."); paused, cancelled and finished stand alone.
- Number and unit together: `tokens/hours/00..23.wav` (355-378, "ноль часов" … "двадцать три часа"), `tokens/minutes/01..59.wav` (379-437), `tokens/seconds/01..59.wav` (438-496), nominative. Used for the clock time ("Семь часов. Двадцать две минуты."), the timer's time left and the durations above. The accusative after "на" ("одну минуту") still comes from pieces in the fallback.

### Colloquial time (extension, not in the firmware yet)

User decision 2026-12-12: no 12/24-hour switch for the display (24 hours is the norm for the RU and DE users; a 12-hour display belongs to an English language pack). Planned instead: a speech setting "19 часов" / "7 вечера" that leaves the display alone. "Семь часов двадцать две минуты вечера", "Час ночи", "Полдень." Recordings 497-501: `tokens/words/part_night|part_morning|part_day|part_evening.wav` ("ночи", "утра", "дня", "вечера") and `phrases/clock.noon.wav`; hours 1-12 come from `tokens/hours/`. Boundaries to be decided (proposal: night 0-4, morning 4-12, day 12-17, evening 17-24).

### Dates and birthdays

| Event | RU | DE |
| --- | --- | --- |
| 1 November 2026 | Сегодня воскресенье, первое ноября две тысячи двадцать шестого года. | Heute ist Sonntag, der erste November zweitausendsechsundzwanzig. |
| Alarm 4, 07:30 | Будильник номер четыре. Сейчас семь часов тридцать минут. | Wecker vier. Es ist sieben Uhr dreißig. |
| Birthday | Сегодня день рождения Михаила. | Heute hat Michail Geburtstag. |

If a name is not in the voice dictionary, announce the neutral «Напоминание о дне рождения» / „Geburtstagserinnerung" and show the name on the OLED; never substitute another file.

## Required tokens (in every voice pack)

1. `numbers/cardinal`: 0–59 at least, 60–100 and hundreds for percent, years, pressure, temperature. German compounds (`einundzwanzig`, `zweiundvierzig`, …) must be checked.
2. `numbers/ordinal_timer`: RU первый/второй/третий; DE eins/zwei/drei or erste/zweite/dritte, consistent with the chosen syntax.
3. `numbers/alarm` 1–10 (`tokens/words/alarm_1` … `alarm_10`); `numbers/birthday` 1–15 (event number); age 0–120 if needed.
4. `units/duration`: RU `час/часа/часов`, `минуту/минуты/минут`, `секунду/секунды/секунд`, and for "осталось" the nominative `минута/минуты/минут`, `секунда/секунды/секунд`; DE `eine Stunde/Stunden`, `eine Minute/Minuten`, `eine Sekunde/Sekunden`.
5. `calendar`: seven weekdays in both languages; twelve months (RU genitive: января, февраля, …; DE nominative); day ordinals RU `первое … тридцать первое`, DE `erste … einunddreißigste` after "der" (separate forms after "am" if used).
6. `time`: `Uhr`, `ровно`, `полночь`, `сейчас`, `Es ist`, fixed phrases for 00:00 and 01:00; Russian in 24-hour form.
7. `weather`: `минус`, `градус/градуса/градусов`, `Prozent`, `Hektopascal`, weather categories, data age; weather is spoken only when fresh.
8. `ui`: Wi-Fi/Bluetooth connections, menus, SD errors, voice/sound, battery, fallback notices (if the card is available).

**Grammar is a program rule, not file magic.** For example, Russian after "на": 1 → одну минуту; 2/3/4 → две/три/четыре минуты; 5/11/14/25 → пять/одиннадцать/четырнадцать/двадцать пять минут. Test the forms for 1, 2, 5, 11, 12, 14, 21, 22, 25 and 101 with several units.

## Audio files

- Path: `/PI2CLOCK/voices/<language>/<voice_id>/phrases/<event_id>.wav` for complete messages without variables (for example `system.ready.wav`); messages with parameters use `templates/<event_id>.json` plus named files under `tokens/`.
- **Do not copy** old G1 files such as `01/001.mp3` or `17/013.mp3` by number; their content is not verified without listening.
- **Format (decision 2026-11-30):** WAV, 44.1 kHz, 16-bit, mono — the output rate of I2S and Bluetooth, so no resampling. MP3 is not used for tokens: every MP3 file carries encoder delay and padding (silence of roughly 25–50 ms that the Helix decoder does not remove), which would put audible gaps between the parts of an assembled message. MP3 stays for music.
- **Edges and level (decision 2026-12-06):** the firmware joins files without gaps, so the pause between words is the silence at the end of one file plus the start of the next. Every file keeps 10 ms before the speech and gets 25 ms after it (words and numbers, `tokens/`) or 150 ms (whole phrases, `phrases/`) - 15 ms for the day of the month (`tokens/ord_n/`, so "девятое декабря" joins closer), no pause after numbers (`tokens/num/`, `tokens/num_f/`) and 3 ms before units (`tokens/units/`), so "семь часов", "двадцать две минуты" join; first 50 ms, shortened by the user on 2026-12-09 after listening ("остался один час одна минута одна секунда") - with 5 ms fades against clicks, and the speech is brought to the same mean level (-20 dBFS, peak at most -1 dBFS). Recordings are made with any silence around them and in any format, named by their number (`016.mp3`); [tools/g2/make_voice_pack.py](../../../tools/g2/make_voice_pack.py) cuts, levels, converts and places them by the CSV (the encoder padding of MP3 is cut with the silence). The pause can be changed later by rebuilding, without recording again. A pair with minutes (`tokens/minutes/`) gets 250 ms after it, so "осталось четыре минуты | тридцать секунд" breathes (user 2026-12-12).
- **Tone (decision 2026-12-12):** clear speech with the quiet sounds a little louder: after the cut every file gets a low cut at 80 Hz, +2 dB around 4 kHz, gentle compression (-24 dB, 3:1, attack 7 ms, release 120 ms) and a limiter at -1 dBFS, from a common peak so every take is treated alike (`--tone soft`, the default; `strong` and `none` for comparison). On a test phrase the spread between loud and quiet parts went from 15 to 11 dB at the same mean level.
- All voices share the event IDs, loudness levels and normalised dynamics. Check the licences for synthesis and for distributing recordings in kits.
- `voice.json` and `manifest.json` describe the packs actually installed, schema version, format and checksums. A missing file means text on the OLED and the fallback tone from Flash — never a random other track.

## Language packs

A language must be addable by copying a pack to the card, without a firmware update. The firmware therefore contains no word lists and no language-specific sentence code; it contains:

- a small set of **grammar rules selected by the pack**, not by the language code: plural categories in the CLDR style (`one`/`few`/`many`/`other`; Russian and Ukrainian use one/few/many, German and English one/other), number composition (units before tens as in German *einundzwanzig*, or tens before units as in Russian, Ukrainian and English), grammatical gender or case variants of number words where a token table asks for them (Russian *один час* / *одну минуту*);
- a **template interpreter**: `templates/<event_id>.json` lists the parts of a message — fixed phrase files, variables such as `[N]` or `[DURATION]`, and the token table to use for each variable (for example `minutes.accusative`) — so the word order belongs to the pack;
- validation: a pack is used only if `voice.json` names a rule set the firmware knows, every phrase and token its templates reference exists, and the formats are supported; otherwise the clock falls back to another installed pack of the user's choice or to text on the OLED with the fallback tone.

A new language then needs: its recordings, its templates, its token tables and the choice of rule set. A language whose grammar needs a rule the firmware does not yet have (for example a new plural pattern) needs that rule added once in the firmware; after that every voice of the language is a pure pack.

The event IDs are the same in every language (the [CSV](voice_phrases_ru_de.csv) has Russian and German texts; Ukrainian and English columns are added before those packs are recorded). The OLED texts of the interface are a separate translation table and are not part of a voice pack.

**Recording scripts:** one per language, each with its own frozen numbering — German: [recording/de-DE.txt](recording/de-DE.txt) (505 files since 2026-12-13, when the whole timer sentences, "N Uhr" for hours 0–23, "genau", and number-plus-word pairs for hours, minutes and seconds of durations were added as in Russian; the first German pack is [recording/de-DE_first_pack.txt](recording/de-DE_first_pack.txt), 412 files: what the Russian female_01 pack covers, without weather, music, updates, battery and recording; whole numbers 0–99 because German writes them as one word, "der erste" … "der einunddreißigste" for dates, "ein" for *ein Uhr*, "eine"/"einer" for *eine Minute* / *in einer Minute*, the timer pattern "Timer eins über … ist abgelaufen"). Russian additions for female_01 after 1.0.0: [recording/ru-RU_add_2026-12-13.txt](recording/ru-RU_add_2026-12-13.txt) (11 files the firmware already asks for). Russian: [recording/ru-RU.txt](recording/ru-RU.txt) lists every file of a Russian pack, numbered, with its path inside the pack and the text to speak (344 files: whole phrases under `phrases/`, words and numbers under `tokens/` from which the firmware assembles messages); [recording/ru-RU.csv](recording/ru-RU.csv) is the same list for tools and [recording/ru-RU_tts.txt](recording/ru-RU_tts.txt) the texts alone, numbered, for text-to-speech services. **Wording rule (user decision 2026-11-30):** every phrase must be understood by ear alone, also by blind users and without looking at the clock, and stay short for hard-of-hearing users. Drop only words the situation itself already says — the time is "Четырнадцать часов двадцать пять минут", not "Сейчас …"; the date starts with the weekday; "Полночь."; "Будильник четыре" without "номер" — but always name the subject and the result: "Bluetooth-колонка подключена.", "Нет подключения к интернету.", "Следующая композиция." All three are generated by [tools/g2/voice_script.py](../../../tools/g2/voice_script.py); change the script, not the outputs. **Numbers are frozen** (since recording started on 2026-11-30): the CSV is the register, a file keeps its number for good, a new file gets the next free number, removed numbers go to `recording/ru-RU_retired.txt` and are never reused. Each run prints the NEW / CHANGED / REMOVED files — the list to record or re-record — and that list goes with every update of the script to the person recording. The list follows the G2 decisions (two timers, ten alarms (since firmware 0.4.1), birthdays without spoken names) and differs from the event catalogue where a phrase was rebuilt so it can be assembled from tokens (for example the weather forecast as whole sentences per condition, the found-devices count as "Найдено устройств: N"). Files: WAV 44.1 kHz, 16-bit, mono (decision 2026-11-30); not spoken: SD-card errors (no card, no voice).

**Recording order and scope:** RU `male_01` and `female_01`, then DE `male_01` and `female_01`; each pack starts with what the firmware speaks first (time, date, timers, alarms, birthdays) and grows with the event catalogue.

## Notification priority

Alarm or finished timer → mandatory indication and, if allowed by the settings, sound → other spoken status messages → music. Network-dependent speech is never a mandatory source. In silent mode OLED and WS2812 indication is mandatory; the alarm sound policy is a separate setting. Queued messages must not be lost while the audio path is busy.

## Test cases for recording

- RU/DE 00:00, 01:01, 02:02, 05:05, 14:14, 23:59; dates with day 1, 2, 5, 21, 31 and years 2027, 2030, 2099.
- T1 = 14 min, T2 = 1 min, T3 = 01:02:03; simultaneous finish and confirming one timer.
- Birthday with a name in the dictionary and without; ten alarms; choosing each of the six voices per language.
- No Wi-Fi, NTP long ago, SD removed, Bluetooth lost, low battery, no answer from the weather service.
- Speech interrupting music; Bluetooth stereo → local mono; the track must not restart after a notification.
