#!/usr/bin/env python3
"""Convert the G1 chimes and signals into the G2 card's sounds/ folder.

The G1 card keeps numbered MP3 files (doc/generations/g1/SD_CARD.md); G2 plays WAV PCM 16-bit mono 44.1 kHz,
the same format as the voice packs (doc/generations/g2/SD_LAYOUT.md#sounds). Every name is a
valid 8.3 name, so the firmware can read the files before long names are supported.

Usage: convert_g1_sounds.py <G1 card or sound/_sdcard folder> <G2 card root or output folder>
Needs ffmpeg on PATH. Writes <output>/PI2CLOCK/sounds/...; missing G1 files are reported and
skipped (the firmware then uses its built-in sound). Existing WAV files are overwritten.
"""
import os
import shutil
import subprocess
import sys

# (G1 file, G2 file, purpose) - keep in step with SD_LAYOUT.md#sounds
SOUNDS = [(f"18/{n:03d}.mp3", f"chimes/strike{n:02d}.wav", f"hourly chime, {n} strike(s)") for n in range(1, 13)] + [
    ("18/000.mp3", "chimes/strike00.wav", "chime melody (optional, before the strikes)"),
    ("07/015.mp3", "chimes/half.wav", "half-hour double beep"),
    ("07/000.mp3", "alerts/birthday.wav", "birthday melody (choice: built-in or this file)"),
    ("07/013.mp3", "alerts/signal.wav", "G1 timer/alarm signal (choice: built-in or this file)"),
    ("19/001.mp3", "alerts/prewarn.wav", "timer pre-warning tick"),
    ("07/016.mp3", "ui/click.wav", "short click (touch feedback)"),
    ("19/002.mp3", "ui/beep2.wav", "two short beeps"),
]


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    src, dst = sys.argv[1], os.path.join(sys.argv[2], "PI2CLOCK", "sounds")
    if not shutil.which("ffmpeg"):
        print("ffmpeg not found on PATH")
        return 1
    done = missing = 0
    for g1, g2, purpose in SOUNDS:
        inp, out = os.path.join(src, g1), os.path.join(dst, g2)
        if not os.path.isfile(inp):
            print(f"missing  {g1:12} -> {g2:22} {purpose}")
            missing += 1
            continue
        os.makedirs(os.path.dirname(out), exist_ok=True)
        r = subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", inp, "-ac", "1", "-ar", "44100",
                            "-c:a", "pcm_s16le", "-map_metadata", "-1", out])
        if r.returncode:
            print(f"FAILED   {g1:12} -> {g2}")
            return 1
        print(f"ok       {g1:12} -> {g2:22} {purpose}")
        done += 1
    print(f"{done} converted, {missing} missing")
    return 0


if __name__ == "__main__":
    sys.exit(main())
