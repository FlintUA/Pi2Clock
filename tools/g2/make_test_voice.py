#!/usr/bin/env python3
"""Synthesise the Russian test voice test_01 for G2 firmware tests.

The real voices are recorded by the user (doc/generations/g2/VOICE.md); until they exist, this
script speaks every file of doc/generations/g2/recording/ru-RU.csv with espeak-ng, so the speech
engine (firmware 0.13.0, "Сказать") can be tested on the clock. The voice is robotic and only for
tests: the firmware prefers any recorded pack (male_01, female_01, ...) over test_01.

Usage: make_test_voice.py <G2 card root or output folder>
Needs espeak-ng and ffmpeg on PATH. Writes <output>/PI2CLOCK/voices/ru-RU/test_01/ in the pack format
of SD_LAYOUT.md: WAV PCM 16-bit, mono, 44.1 kHz, silence trimmed, a 60 ms pause after each part,
loudness normalised. Existing files are overwritten.
"""
import csv
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "..", "doc", "generations", "g2", "recording", "ru-RU.csv")
FILTER = ("silenceremove=start_periods=1:start_threshold=-45dB,areverse,"
          "silenceremove=start_periods=1:start_threshold=-45dB,areverse,"
          "apad=pad_dur=0.06,loudnorm=I=-18:TP=-2:LRA=7,aresample=44100")


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    for tool in ("espeak-ng", "ffmpeg"):
        if not shutil.which(tool):
            print(f"{tool} not found on PATH")
            return 1
    pack = os.path.join(sys.argv[1], "PI2CLOCK", "voices", "ru-RU", "test_01")
    with open(SCRIPT, encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    with tempfile.TemporaryDirectory() as tmp:
        raw = os.path.join(tmp, "raw.wav")
        for row in rows:
            out = os.path.join(pack, *row["path"].split("/"))
            os.makedirs(os.path.dirname(out), exist_ok=True)
            text = row["text"].rstrip(".!").replace("«", "").replace("»", "")
            subprocess.run(["espeak-ng", "-v", "ru", "-s", "145", "-p", "45", "-w", raw, text], check=True)
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", raw, "-af", FILTER, "-ac", "1", "-ar", "44100",
                            "-c:a", "pcm_s16le", "-map_metadata", "-1", out], check=True)
    with open(os.path.join(pack, "voice.json"), "w", encoding="utf-8") as f:
        json.dump({"id": "test_01", "language": "ru-RU", "name": "Test voice (espeak-ng)", "rules": "ru",
                   "format": "wav 44100 16-bit mono", "installed": True, "files": len(rows),
                   "note": "Synthesised for firmware tests; replace with recorded voices."}, f, ensure_ascii=False, indent=2)
    print(f"{len(rows)} files in {pack}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
