# G2 microSD layout, offline and network data

> **Status (2026-11-23): specification for the new G2 card.** Firmware 0.7.0 reads this layout with long names: see [What the firmware reads](#what-the-firmware-reads-g2-070); music and voice packs not yet read are marked as planned. The G1 cards are described in [doc/SD_CARD.md](../g1/SD_CARD.md). Not compatible with the numbered folders 01–19 of the G1 DFPlayer cards. The skeleton in [`sound/g2_sdcard`](../../../sound/g2_sdcard/) contains only folders and example JSON, no audio. Translated and structured from the user's `Pi2Clock_G2_SD_LAYOUT.md` ([original](sources/docs/Pi2Clock_G2_SD_LAYOUT.md)); review notes are marked **Review**.

## What the firmware reads (G2 0.7.0)

Since firmware 0.7.0 the card is read with FatFs (`firmware/common/third_party/fatfs`, R0.16): long file names in UTF-8 (Cyrillic and umlauts included), nested folders, FAT32 and exFAT (cards over 32 GB), read-only. Files it uses:

```text
microSD (FAT32 or exFAT)
└── PI2CLOCK/
    ├── music/collections/<collection>/*.mp3, *.wav   # music: player, alarm sounds MUSIC and RANDOM
    └── sounds/
        ├── chimes/strike00.wav, strike01–12.wav, half.wav   # hourly chime (0.6.0)
        └── alerts/birthday.wav                       # birthday melody; without it the built-in melody
```

- **Music** (decision 2026-12-01): one folder per collection under `PI2CLOCK/music/collections/`, any names (`000.mp3` or long names), MP3 at 8–48 kHz or WAV PCM 16-bit. The firmware scans the collections at start (and with the USB command `tracks`); **no `catalog.json` is needed**. Collections are sorted by name, tracks by name within a collection with numbers by value (`2` before `10`). Hidden files (`._name` from macOS) and other file types (cover images) are ignored. Limits: 48 collections, 1500 tracks, about 96 KB of names; more is left out with a log line.
- A MUSIC alarm stores its track as a hash of `collection/file`: adding files does not change it; a deleted or renamed file makes the alarm ring with the signal.
- The interim layout of firmware 0.1–0.6 (`music/NNN.mp3` and `birthday.mp3` in the card root) is no longer read. MUSIC alarms set with it ring the signal until a track is chosen again.

## 1. Format and limits

- FAT32, one file system, ASCII `snake_case` names, short unique `track_id`s; artist and title as UTF-8 inside JSON. Test 8/16/32 GB A1/U1 cards from reliable makers first.
- The G1 driver `firmware/common/drivers/sd_fat32.c` reads 8.3 names only and is read-only. **G2 needs** FatFs with long file names (or an equivalent proven driver), nested folders, safe writes and no SD access during an unfinished SPI transaction with the OLED.
- One `/PI2CLOCK/` folder in the card root. Files are identified by **path and manifest**, not by DFPlayer numbers.
- Schema `g2-sd-1`; change only with a migration. On first start check integrity and never delete unknown user files.

## 2. Folder tree

```text
microSD (FAT32)
└── PI2CLOCK/
    ├── manifest.json                  # card schema and the packs ACTUALLY installed
    ├── config/
    │   ├── README.md
    │   └── user_settings.example.json # example only, not read by the firmware
    ├── voices/
    │   ├── README.md
    │   ├── ru-RU/
    │   │   ├── female_01/{voice.json, phrases/, tokens/, templates/}
    │   │   ├── female_02/ … female_03/
    │   │   └── male_01/ … male_03/
    │   ├── de-DE/ (the same voice names)
    │   ├── uk-UA/, en-US/              # main languages planned 2026-11-30
    │   └── <other language>/           # added as packs, no firmware change
    ├── music/
    │   ├── catalog.json               # tracks and collections (empty at first)
    │   ├── collections/
    │   │   ├── classical/             # add your own licensed MP3 files here
    │   │   ├── disco/
    │   │   └── ru_music/
    │   └── playlists/                 # later
    ├── sounds/                        # see section 5
    │   ├── ui/                        # click.wav, beep2.wav
    │   ├── alerts/                    # birthday.wav, signal.wav, prewarn.wav
    │   └── chimes/                    # strike00.wav (melody), strike01–12.wav, half.wav
    ├── cache/
    │   ├── weather/                   # optional cached forecasts
    │   └── ntp/                       # optional last successful sync
    ├── logs/                          # ring diagnostic log with size limits
    ├── recordings/                    # optional voice notes from the INMP441
    ├── updates/                       # service downloads only; firmware protects A/B
    └── backup/                        # settings/alarm export without secrets
```

Empty folders hold `.gitkeep` files so they survive copying on Windows and Git. A voice folder does not mean recordings exist.

## 3. Music catalog

`music/catalog.json` lists tracks `{track_id, path, artist, title, collection, enabled}` and the collections. A `track_id` does not depend on FAT32 order; playlists and alarms store `track_id`s, not file indexes.

```json
{
  "schema": "g2-music-1",
  "tracks": [
    {
      "track_id": "song_0001",
      "path": "music/collections/classical/artist_-_title.mp3",
      "artist": "Example Artist",
      "title": "Example Title",
      "collection": "classical",
      "enabled": true
    }
  ],
  "collections": ["classical", "disco", "ru_music"]
}
```

If a file is deleted or renamed, its `track_id` becomes unavailable: the player skips it, an alarm falls back to a safe system signal, and the event is logged. The number of files in a folder is never assumed to be the number of songs. Modes: sequential, shuffle, repeat-one and *All music*; `voices/` and `sounds/` are never part of a random selection.

**Decided 2026-12-01: the firmware scans the collections; no catalog file is required.** Earlier review note: who writes `catalog.json`? Writing it by hand for hundreds of tracks is impractical. Options: a PC tool (`tools/g2_catalog.py`) that scans the collections, reads ID3 tags and writes the catalog, or the firmware building an index in Flash/RAM by scanning the collections at start. A PC tool keeps the firmware simple and can also run the validator.

## 4. Voice packs

- **Firmware 1.1.0** follows the clock language: with German menus `voices/de-DE/<voice>/` ([recording/de-DE.csv](recording/de-DE.csv), German grammar) is looked for first, then `voices/ru-RU/<voice>/`; Russian and English menus use `voices/ru-RU/`.
- **Firmware 0.13.0 reads** `voices/ru-RU/<voice>/` with the token paths of [recording/ru-RU.csv](recording/ru-RU.csv): the first of male_01, female_01, male_02, female_02, male_03, female_03, test_01 that has `tokens/num/000.wav`. `test_01` is the synthesised test voice of `tools/g2/make_test_voice.py`.
- One pack = one language + one voice: `voices/ru-RU/female_01/`, `voices/de-DE/male_02/`, `voices/uk-UA/male_01/`, … A new language is a new folder with its packs; `voice.json` names the grammar rule set ([VOICE.md](VOICE.md#language-packs)).
- `voice.json`: ID, language, display name, licence, audio parameters, grammar rule set, `installed=false` until audio exists and has been validated, list of supported phrases.
- `phrases/` for **complete fixed** phrases (`system.ready.wav`, `wifi.connected.wav`); `tokens/` for numbers, dates, units, ordinals; `templates/` for grammar rules that assemble messages. A variable such as `[TIME]` is never stored as a whole WAV.

Token subfolders follow the recording scripts (`doc/generations/g2/recording/<lang>.csv`, the register of every file): RU `num`, `num_f`, `num_f_acc`, `ord_n`, `ord_g`, `month_g`, `units`, `weekday`, `words`; DE `num`, `num_ein`, `num_f`, `num_f_dat`, `ord_n`, `month`, `units`, `weekday`, `words`.

```text
voices/ru-RU/female_01/phrases/system.ready.wav
voices/ru-RU/female_01/tokens/words/timer_1_on.wav     «Первый таймер на»
voices/ru-RU/female_01/tokens/num/014.wav              «четырнадцать»
voices/ru-RU/female_01/tokens/units/minute_5.wav       «минут»
voices/ru-RU/female_01/tokens/words/finished.wav       «завершён»
voices/de-DE/female_01/tokens/words/timer_1_on.wav     „Timer eins auf"
voices/de-DE/female_01/tokens/units/minute_n.wav       „Minuten"
```

Example template `timer.finished` (RU): `timer_1_on + num/014 + minute_5 + finished` → «Первый таймер на четырнадцать минут завершён» ("The first timer of fourteen minutes has finished"). The German template is built independently with German word order, not translated token by token. Details: [VOICE.md](VOICE.md).

## 5. Sounds

**Decision 2026-12-01:** the chimes and signals of G1 are converted for G2 (the user converts them from the G1 card with [tools/g2/convert_g1_sounds.py](../../../tools/g2/convert_g1_sounds.py), which needs ffmpeg). Format as the voice packs: **WAV PCM 16-bit, mono, 44.1 kHz**. All names are valid 8.3 names, so the files can be read before long names are supported. Every sound is optional: when a file is missing the firmware uses its built-in sound, so the clock never stays silent because of the card. Firmware 0.6.0 reads `chimes/` (strike00–12, half); the other files follow with their functions. `strike01.wav` is one strike and is repeated when `strikeNN.wav` for the hour is missing.

| File in `PI2CLOCK/sounds/` | From G1 | Used for |
| --- | --- | --- |
| `chimes/strike01.wav` … `strike12.wav` | `18/001`–`012` | Hourly chime, number of strikes (12 at 0:00 and 12:00) |
| `chimes/strike00.wav` | `18/000` | Introductory melody of an old clock, played before the strikes when "melody before the chime" is on (user naming 2026-12-01: strike00 = melody, strike01–12 = strikes) |
| `chimes/half.wav` | `07/015` | Half-hour double beep |
| `alerts/birthday.wav` | `07/000` | Birthday melody; the built-in melody stays selectable (the user likes both) |
| `alerts/signal.wav` | `07/013` | The G1 timer and alarm signal; the built-in signal stays selectable and is the default |
| `alerts/prewarn.wav` | `19/001` | Timer pre-warning tick |
| `ui/click.wav` | `07/016` | Short click for touch feedback (later, optional) |
| `ui/beep2.wav` | `19/002` | Two short beeps (spare) |

`07/015` and `07/016` exist only on the user's working G1 card, not in the repository copy ([doc/SD_CARD.md](../g1/SD_CARD.md)). Converted from the repository copy the set is about 28 MB, most of it the long strike files. Since 0.7.0 the birthday melody is `alerts/birthday.wav`; the interim `birthday.mp3` in the card root is no longer read.

## 6. What the card must hold for offline operation

**Required for full offline sound:** speech files with their manifests (at least one voice for RU and DE), `sounds/alerts/` and `sounds/chimes/`, and optionally music with its catalog. Clock and timers must work **without** the SD card, then without voice and music; a minimal beep from Flash (or PIO) plus OLED and WS2812 indication is mandatory for critical events.

**Kept in Flash, not only on SD:** time and RTC state, time zone and DST, alarm schedules, timers and event IDs, language and voice choice, volumes (separate local/Bluetooth), saved Bluetooth devices, Wi-Fi credentials, browser permissions, OTA A/B metadata. A backup on SD is allowed **without passwords and keys**. Without network the time comes from the DS3231 if fitted, otherwise only from the running clock while powered; NTP is not needed for music, speech or timers.

**Timers after a reset:** restoring a running timer requires a trustworthy clock and a saved state; without an RTC and a dedicated journal, keeping a running timer across a full power loss cannot be promised.

## 7. With a network

- Wi-Fi and Bluetooth drivers are part of the firmware, not files on the card.
- NTP corrects the clock; DST for Europe/Berlin is computed by the firmware rules (as in G1). A DS3231 receives the correction; without NTP use the RTC or manual setting with a validity indicator.
- `cache/weather/` keeps only the last forecast with timestamp and expiry; **an expired cache is never shown as current weather**. Alarms never depend on a server.
- Browser control, permissions and A/B OTA come from G1 and keep critical settings in Flash; the SD card is only for temporary files, logs and exports. OTA writes must not conflict with audio or display and never erase the active slot without verification.
- Bluetooth A2DP from G1 keeps the saved addresses and names, but G2 must verify I2S, MP3, SD, OLED and CYW43 working together. The built-in speaker plays a mono mix of L+R; Bluetooth keeps stereo.

## 8. Audio formats and resources

- Speech (decision 2026-11-30) and sounds (2026-12-01): PCM WAV mono 16-bit at **44.1 kHz** for phrases, tokens, chimes and signals (no MP3 encoder delay, no audible joins, no resampling). Music stays MP3.
- OLED 256×64 at 4 bits per pixel = 8,192 bytes of frame buffer. Never hold a whole MP3 in RAM; read in chunks. Serialise the shared SPI1 between SD and OLED (separate CS).
- An early build may use 8.3 names, but that is not the requested folder hierarchy; the real plan needs VFAT long names and recursive traversal. A `manifest.json` validator is required for a G2 release.

**Review:** the G1 pipeline converts everything to 44.1 kHz (Bluetooth requires it; the I2S clock can stay at 44.1 kHz too). Speech recorded at 22.05 kHz converts by an exact factor of two; 16 or 24 kHz needs fractional resampling, which G1 already has (linear interpolation for 32 and 48 kHz). Either works; 22.05 kHz is the simplest and about the same card space as 24 kHz. **Decided 2026-11-30: 44.1 kHz** (the user prefers a clear, bright voice; card space is no concern: about 40 MB per voice).

## 9. Open questions

- Licence and a complete set of WAV files for every installed voice pack (RU and DE male/female first).
- OLED and card current; the 3.3 V regulator and power path.
- GPIO state with simultaneous microphone RX and amplifier TX.
- FAT32 long names, recursive search, write permissions, card wear.
- Detecting a missing or bad card and a graceful fallback without missing a timer.
