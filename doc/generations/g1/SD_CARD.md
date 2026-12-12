# G1 microSD cards: folders and files

Reference for the files the G1 firmware ([firmware/pico2w_c](../../../firmware/pico2w_c/)) requests, checked against the source on 2026-11-29. G1 uses two cards with **identical** contents: card A in the DFPlayer (local speaker) and card B on SPI1 (Bluetooth: the Pico decodes the same file with Helix). Both use numbered folders in the card root and numbered MP3 files: `FF/NNN.mp3` (two digits, three digits, 8.3 names). The G2 card is described in [generations/g2/SD_LAYOUT.md](../g2/SD_LAYOUT.md).

The repository copy is [sound/_sdcard](../../../sound/_sdcard/); copy its numbered folders to the root of both cards. **The repository copy of folders 07 and 17 is older than the user's working card** and is to be updated from it. Comparison with the working card on 2026-11-30 (file names only):

| Folder | Working card | Repository | Missing in the repository |
| --- | --- | --- | --- |
| 07 | 000–016 (17 files) | 000–014 | `015` (half-hour double beep, used by the firmware), `016` (short click, user 2026-11-30; not used by the firmware) |
| 17 | 000–017 (18 files) | 007, 008, 009, 014, 015 | 13 files, among them `017` ("Minuten", used by the firmware) |
| 18 | 000–012 | 000–012 | — |
| 19 | 001–002 | 001–002 | — |

Other folders were not compared. [sound/_sdcard/FOLDER_LAYOUT.txt](../../../sound/_sdcard/FOLDER_LAYOUT.txt) keeps the historical folder notes; where it differs, this table follows the firmware.

## Speech: numbers and dates

| Russian | German | Files | Used for |
| --- | --- | --- | --- |
| 01 | 11 | 000–023 | Hour of the time ("N часов" / "N Uhr"); RU also the hours of a timer duration and of the remaining time |
| 02 | 12 | 000–059 | Minutes; 000 is the exact-hour phrase (with "exact" on); timer durations and remaining time in minutes |
| 03 | 13 | 001–031 | Day of the month (DE ordinals) |
| 04 | 14 | 001–012 | Month |
| 05 | 15 | 003–009 | Year 2023–2029 (file = last digit of the year); other years are shown but not spoken |
| 06 | 16 | 001–007 | Weekday, 001 = Monday |

Time = hour file + minute file; date = weekday, day, month, year. German timer durations below one hour are `12/NNN` + `17/017` ("Minuten"); folder 11 holds clock hours, not durations.

## Phrases and signals

| File | Used for |
| --- | --- |
| `07/000.mp3` | Birthday melody (both languages) |
| `07/001`–`005.mp3` | RU alarm-slot phrase before the time of a ringing alarm and in "next alarm" (no German recordings: DE speaks the time only) |
| `07/007.mp3`, `17/007.mp3` | "Timer set" (followed by the duration) |
| `07/011.mp3` | RU "timer finished" phrase (no German recording: DE plays only the signal or music) |
| `07/013.mp3` | Signal of a SIGNAL alarm and of a finished timer with the signal sound |
| `07/014.mp3`, `17/014.mp3` | "Timer cancelled" |
| `07/015.mp3` | Half-hour double beep (both languages) |
| `17/017.mp3` | "Minuten" after a German timer duration (on the working card; missing in the repository copy) |
| `18/001`–`012.mp3` | Hourly chime, number of strikes (12 for 0/12 o'clock) |
| `19/001.mp3` | Timer pre-warning tick (interim cue cut from `07/015`, see [TIMER_PREWARNING.md](TIMER_PREWARNING.md)) |

Not requested by the firmware (kept on the card): `07/016` (short click, on the working card only), `07/006`, `07/008`–`010`, `07/012`, `17/008`, `17/009`, `17/015` (the double beep on the working card), `18/000` (chime melody), `19/002`, folder `09` (numbers 000–030).

## Music

| Folder | Files | Used for |
| --- | --- | --- |
| `08` | `001`–`255.mp3` | Music player, alarm sounds MUSIC (fixed track) and RANDOM, music as the timer-finish sound. Only strictly numeric 8.3 names count; gaps are allowed. |

Folders 10 and 20–21 are reserved; no other folders are read.

## Card format

FAT32, 8.3 names, files in the folder root (no subfolders inside a numbered folder). Card B is read by the firmware's own read-only FAT32 driver at 4 MHz (G1), so any file the Bluetooth path may play must be on card B as well; a file missing on card B falls back to the local speaker. MP3 at 44.1 kHz suits Bluetooth best; 32 and 48 kHz are resampled.
