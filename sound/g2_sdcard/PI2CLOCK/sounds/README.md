# Pi2Clock G2 sounds

Chimes and signals, WAV PCM 16-bit mono 44.1 kHz, 8.3 names. Converted from the G1 card with
`tools/g2/convert_g1_sounds.py <G1 card> <G2 card>` (needs ffmpeg). Every file is optional:
without it the firmware plays its built-in sound.

- `chimes/strike01.wav` … `strike12.wav` — hourly chime (G1 `18/001`–`012`)
- `chimes/strike00.wav` — chime melody (G1 `18/000`)
- `chimes/half.wav` — half-hour double beep (G1 `07/015`)
- `alerts/birthday.wav` — birthday melody (G1 `07/000`)
- `alerts/signal.wav` — G1 timer and alarm signal (G1 `07/013`)
- `alerts/prewarn.wav` — timer pre-warning tick (G1 `19/001`)
- `ui/click.wav` — short click (G1 `07/016`)
- `ui/beep2.wav` — two short beeps (G1 `19/002`)

Specification: [doc/generations/g2/SD_LAYOUT.md](../../../../doc/generations/g2/SD_LAYOUT.md#5-sounds).
