"""Trim run-on words from the picked Dia lines in Saved/Trailer/Narration3.
Dia runs sentences together, so a pick can end on the first word of the next sentence ("We waited. The").
Each dXX.wav is transcribed again (Whisper small.en, word timestamps, CPU); if words beyond the line's script
are heard at either end, the clip is cut at the quietest point before them, faded, and checked again.
Originals go to Narration3/untrimmed/; narration.json is updated.  python Tools/narration_trim.py [--dry]"""
import os
import shutil
import sys
from pathlib import Path

os.environ["CUDA_VISIBLE_DEVICES"] = ""          # CPU: the GPU may be rendering
sys.path.insert(0, str(Path(__file__).resolve().parent))
import numpy as np
import narrator_dia as nd

DRY = "--dry" in sys.argv
BACKUP = nd.OUT / "untrimmed"


def hear(path):
    w = nd.transcribe(path, {})
    return w["text"], nd.whisper_tokens(w["chunks"])


def fade(x, sr, a=.015, b=.06):
    x = x.copy()
    na, nb = int(a * sr), int(b * sr)
    x[:na] *= np.linspace(0, 1, na)
    x[-nb:] *= np.linspace(1, 0, nb) ** 2
    return x


def main():
    narr = nd.load_json(nd.OUT / "narration.json", {})
    BACKUP.mkdir(exist_ok=True)
    for lid, (_, text) in nd.LINES.items():
        path = nd.OUT / f"{lid}.wav"
        if not path.exists():
            continue
        want = nd.script_tokens(text)
        heard, toks = hear(path)
        i = nd.find_seq(toks, want)
        if i < 0:
            print(f"{lid}: script not found in '{heard}', left alone")
            continue
        n = len(want)
        extra_before, extra_after = toks[:i], toks[i + n:]
        if not extra_before and not extra_after:
            print(f"{lid}: clean | {heard}")
            continue
        x, sr = nd.read_wav(path)
        dur = len(x) / sr
        cs, ce = 0.0, dur
        if extra_before:
            cs = nd.smooth_min(x, sr, extra_before[-1][2] - .05, toks[i][1] - .02)
        if extra_after:
            ce = nd.smooth_min(x, sr, toks[i + n - 1][2] - .02, extra_after[0][1] + .05)
        print(f"{lid}: extra {[t for t, _, _ in extra_before]} | {[t for t, _, _ in extra_after]} -> cut {cs:.2f}-{ce:.2f} of {dur:.2f}s")
        if DRY:
            continue
        if not (BACKUP / path.name).exists():
            shutil.copy2(path, BACKUP / path.name)
        y = fade(x[int(cs * sr):int(ce * sr)], sr)
        nd.write_wav16(path, y, sr)
        heard2, toks2 = hear(path)
        ok = nd.find_seq(toks2, want) == 0 and len(toks2) == n
        print(f"   now: {heard2} {'ok' if ok else '<- check by ear'}")
        line = narr.get("lines", {}).get(lid)
        if line:
            line["duration_s"] = round(len(y) / sr, 3)
            line["speech_onset_s"] = round(max(0.0, line.get("speech_onset_s", 0) - cs), 3)
            line["speech_end_s"] = round(min(len(y) / sr, line.get("speech_end_s", dur) - cs), 3)
            line["whisper_text"] = heard2
            line["trimmed"] = [round(cs, 3), round(ce, 3)]
    if not DRY:
        nd.save_json(nd.OUT / "narration.json", narr)


if __name__ == "__main__":
    main()
