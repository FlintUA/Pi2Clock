#!/usr/bin/env python3
"""Build a G2 voice pack from numbered recordings.

The person recording saves each file under its number from recording/<lang>.csv (001.mp3, 016.wav, ...),
any format ffmpeg reads and with any amount of silence around the speech. This tool gives every file the
same shape, so the firmware can join words without audible seams:

  1. decode to mono, 44.1 kHz;
  2. cut the silence before and after the speech (threshold: 40 dB below the file's own peak, so quiet
     and loud takes are cut alike; MP3 encoder padding goes with it);
  3. keep 10 ms before the speech and add a pause after it: 25 ms for words and numbers (tokens/...),
     150 ms for whole phrases (phrases/...), 15 ms for the day of the month (tokens/ord_n/, so it joins its
     month), none after numbers (tokens/num/, tokens/num_f/) and 3 ms before units (tokens/units/), so
     "семь часов", "двадцать две минуты" join -
     user decisions 2026-12-09 after listening; 5 ms fades at both edges against clicks;
  4. even loudness: the speech is brought to the same mean level (-20 dBFS by default), with the peak
     kept at -1 dBFS at most;
  5. write WAV PCM 16-bit mono 44.1 kHz to <card>/PI2CLOCK/voices/<lang>/<voice>/<path from the CSV>.

Usage: make_voice_pack.py <recordings folder> <card root or output folder> <voice id> [--lang ru-RU]
                          [--tail-ms 25] [--phrase-tail-ms 150] [--head-ms 10] [--level -20]
Example: make_voice_pack.py C:/rec/ru_male out male_01
Needs ffmpeg on PATH. Prints every file with its length and gain, then the numbers still missing.
"""
import argparse
import array
import wave
import csv
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REC = os.path.join(HERE, "..", "..", "doc", "generations", "g2", "recording")
AUDIO = (".mp3", ".wav", ".flac", ".ogg", ".m4a", ".aac", ".opus", ".wma")
# Pause after the speech by path prefix, before the general --tail-ms (user decision 2026-12-09: the day of
# the month joins its month closer, "девятое декабря" with half the pause). Change with --tail-for.
TAIL_FOR = {"tokens/ord_n/": 15, "tokens/num/": 0, "tokens/num_f/": 0,   # numbers join their unit: "семь часов"
            "tokens/minutes/": 250}   # "осталось четыре минуты | тридцать секунд" (user 2026-12-12)
# Lead before the speech by path prefix, before --head-ms: units follow a number almost without a gap.
HEAD_FOR = {"tokens/units/": 3}


# Clearer speech, quiet sounds louder (user 2026-12-12): low cut, a little presence, gentle compression,
# a limiter against peaks. Same for every file, so pieces of old and new takes match at the joins.
TONE = {
    "none": None,
    "soft": "highpass=f=80,equalizer=f=4000:t=q:w=1:g=2,"
            "acompressor=threshold=-24dB:ratio=3:attack=7:release=120,alimiter=limit=-1dB:level=0",
    "strong": "highpass=f=80,equalizer=f=4000:t=q:w=1:g=3.5,"
              "acompressor=threshold=-30dB:ratio=4:attack=5:release=100,alimiter=limit=-1dB:level=0",
}


def ffmpeg(args, capture=False):
    r = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", *args], capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(r.stderr.strip().splitlines()[-1] if r.stderr.strip() else "ffmpeg failed")
    return r.stderr if capture else None


def quiet_blips(path, thr):
    """Silence a short sound standing apart before or after the speech (a click, a breath, an MP3 edge):
    under 60 ms long and 200 ms or more away from the rest. Else the cut stops at it and the take keeps
    up to a second of silence (de-DE 2026-12-16: "Januar", "der neunte", "bestätigt")."""
    with wave.open(path, "rb") as w:
        rate, n = w.getframerate(), w.getnframes()
        data = array.array("h", w.readframes(n))
    step = rate // 100                                    # 10 ms
    loud = []
    for i in range(0, len(data), step):
        chunk = data[i:i + step]
        loud.append(chunk and (sum(x * x for x in chunk) / len(chunk)) ** 0.5 > thr * 32768)
    runs, i = [], 0                                       # [start, end) of the loud stretches, in 10 ms
    while i < len(loud):
        if loud[i]:
            j = i
            while j < len(loud) and loud[j]:
                j += 1
            runs.append([i, j]); i = j
        else:
            i += 1
    changed = False
    while len(runs) > 1 and runs[-1][1] - runs[-1][0] < 6 and runs[-1][0] - runs[-2][1] >= 20:
        a, b = runs.pop(); data[a * step:b * step] = array.array("h", bytes(2 * len(data[a * step:b * step]))); changed = True
    while len(runs) > 1 and runs[0][1] - runs[0][0] < 6 and runs[1][0] - runs[0][1] >= 20:
        a, b = runs.pop(0); data[a * step:b * step] = array.array("h", bytes(2 * len(data[a * step:b * step]))); changed = True
    if changed:
        with wave.open(path, "wb") as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(data.tobytes())


def volumes(path):
    """(mean dBFS, max dBFS) of a file."""
    out = ffmpeg(["-i", path, "-af", "volumedetect", "-f", "null", "-"], capture=True)
    mean = re.search(r"mean_volume:\s*(-?[\d.]+|-inf) dB", out)
    peak = re.search(r"max_volume:\s*(-?[\d.]+|-inf) dB", out)
    f = lambda m: float("-inf") if not m or m.group(1) == "-inf" else float(m.group(1))
    return f(mean), f(peak)


def duration(path):
    out = ffmpeg(["-i", path, "-f", "null", "-"], capture=True)
    t = re.findall(r"time=(\d+):(\d+):([\d.]+)", out)
    if not t:
        return 0.0
    h, m, s = t[-1]
    return int(h) * 3600 + int(m) * 60 + float(s)


def main() -> int:
    ap = argparse.ArgumentParser(description="Build a G2 voice pack from numbered recordings.")
    ap.add_argument("source")
    ap.add_argument("card")
    ap.add_argument("voice", help="male_01, female_01, ...")
    ap.add_argument("--lang", default="ru-RU")
    ap.add_argument("--head-ms", type=int, default=10)
    ap.add_argument("--tail-ms", type=int, default=25)
    ap.add_argument("--phrase-tail-ms", type=int, default=150)
    ap.add_argument("--level", type=float, default=-20.0, help="mean level of the speech, dBFS")
    ap.add_argument("--tone", choices=sorted(TONE), default="soft",   # chosen by the user 2026-12-12
                    help="clarity and gentle compression after the cut (soft or strong)")
    ap.add_argument("--tail-for", action="append", default=[], metavar="PREFIX=MS",
                    help="pause after files whose path starts with PREFIX, e.g. tokens/ord_n/=20 (repeatable)")
    a = ap.parse_args()
    if not shutil.which("ffmpeg"):
        print("ffmpeg not found on PATH")
        return 1
    with open(os.path.join(REC, a.lang + ".csv"), encoding="utf-8-sig") as f:
        rows = list(csv.DictReader(f))
    key = list(rows[0].keys())[0]
    register = {int(r[key]): r for r in rows}
    found = {}
    for name in sorted(os.listdir(a.source)):
        m = re.fullmatch(r"(\d{1,3})(\D.*)?", os.path.splitext(name)[0])
        if m and os.path.splitext(name)[1].lower() in AUDIO:
            n = int(m.group(1))
            if n in found:
                print(f"! {name}: number {n:03d} given twice, {os.path.basename(found[n])} kept")
            elif n not in register:
                print(f"! {name}: no file {n:03d} in {a.lang}.csv, skipped")
            else:
                found[n] = os.path.join(a.source, name)
    tails = dict(TAIL_FOR)
    for item in a.tail_for:
        prefix, _, ms = item.partition("=")
        tails[prefix] = int(ms)
    pack = os.path.join(a.card, "PI2CLOCK", "voices", a.lang, a.voice)
    problems = 0
    with tempfile.TemporaryDirectory() as tmp:
        for n in sorted(found):
            row = register[n]
            out = os.path.join(pack, *row["path"].split("/"))
            os.makedirs(os.path.dirname(out), exist_ok=True)
            phrase = row["path"].startswith("phrases/")
            tail_ms = next((ms for prefix, ms in sorted(tails.items(), key=lambda t: -len(t[0]))
                            if row["path"].startswith(prefix)), a.phrase_tail_ms if phrase else a.tail_ms)
            tail = tail_ms / 1000.0
            head_ms = next((ms for prefix, ms in HEAD_FOR.items() if row["path"].startswith(prefix)), a.head_ms)
            try:
                raw = os.path.join(tmp, "raw.wav")
                ffmpeg(["-y", "-i", found[n], "-ac", "1", "-ar", "44100", "-c:a", "pcm_s16le", raw])
                _, peak = volumes(raw)
                if peak == float("-inf"):
                    raise RuntimeError("silent file")
                quiet_blips(raw, 10 ** ((peak - 40) / 20))
                thr = f"{peak - 40:.1f}dB"
                cut = os.path.join(tmp, "cut.wav")
                trim = (f"silenceremove=start_periods=1:start_threshold={thr},areverse,"
                        f"silenceremove=start_periods=1:start_threshold={thr},"
                        f"afade=t=in:d=0.005,areverse,afade=t=in:d=0.005,"
                        f"adelay={head_ms}:all=1,apad=pad_dur={tail}")
                ffmpeg(["-y", "-i", raw, "-af", trim, "-c:a", "pcm_s16le", cut])
                if TONE[a.tone]:                  # from a common peak, so the threshold means the same
                    _, p0 = volumes(cut)
                    toned = os.path.join(tmp, "toned.wav")
                    ffmpeg(["-y", "-i", cut, "-af", f"volume={-3.0 - p0:.2f}dB,{TONE[a.tone]}",
                            "-ac", "1", "-ar", "44100", "-c:a", "pcm_s16le", toned])
                    cut = toned
                mean, peak = volumes(cut)
                gain = min(a.level - mean, -1.0 - peak)
                ffmpeg(["-y", "-i", cut, "-af", f"volume={gain:.2f}dB", "-ac", "1", "-ar", "44100",
                        "-c:a", "pcm_s16le", "-map_metadata", "-1", "-fflags", "+bitexact", out])
                length = duration(out)
                note = ""
                if gain > 20:
                    note = "  (very quiet take)"
                if length - head_ms / 1000 - tail < 0.12:
                    note += "  (very short: check the cut)"
                    problems += 1
                print(f"{n:03d} {row['path']:<40} {length * 1000:5.0f} ms  gain {gain:+5.1f} dB  {row['text']}{note}")
            except RuntimeError as e:
                problems += 1
                print(f"! {n:03d} {os.path.basename(found[n])}: {e}")
    missing = [n for n in sorted(register) if n not in found]
    print(f"\n{len(found)} of {len(register)} files written to {pack}; {problems} to check.")
    if missing:
        groups, start = [], missing[0]
        for p, q in zip(missing, missing[1:] + [None]):
            if q != p + 1:
                groups.append(f"{start:03d}" if start == p else f"{start:03d}-{p:03d}")
                if q is not None:
                    start = q
        print("Missing:", ", ".join(groups))
    return 0


if __name__ == "__main__":
    sys.exit(main())
