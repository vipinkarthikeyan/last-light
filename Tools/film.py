"""Last Light: the narrated film. Engine takes + a frightened survivor's voice + a recorded-sound score.

1. Render the takes (Source/LastLight/Trailer.cpp, -Film), 2.39:1 at 4K:
     UnrealEditor-Cmd LastLight.uproject /Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode -game -Trailer -Film
       -TrailerOut=Trailer/Film -RenderOffscreen -windowed -ResX=3840 -ResY=1608 -benchmark -fps=30 -unattended -nosound
   (Saved/Trailer/Film: f_*.png, shots.txt, events.txt with every sound the game made and its frame.)
2. Narration: python Tools/narrator.py   (Saved/Trailer/Narration, male Kokoro voice with fear processing)
3. python Tools/film.py [--test] [--audio]
     --test  cuts the 1280x536 preview takes in Saved/Trailer/FilmTest into Saved/Trailer/film_test.mp4
     --audio writes the mix only (Saved/Trailer/film_mix.wav)

Writes Docs/Trailer/LastLight_Film.mp4 (3840x2160, 2.39:1 letterbox, H.264 + AAC, English soft subtitles)
and Docs/Trailer/LastLight_Film.srt. Sound: Sonniss GDC 2026 recordings (licensed, not redistributed),
the game's own sounds on the frames they happened, a sparse synthesized piano motif.
"""
import json
import subprocess
import sys
import wave
from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw
from scipy import signal

sys.path.insert(0, str(Path(__file__).parent))
from make_trailer import FFMPEG, RATE, ROOT, EVENT_MAP, EVENT_GAP, BLAST_ONSETS, BARK_ONSETS, sound, add, font

FPS = 30
TEST = "--test" in sys.argv
TAKES = ROOT / ("Saved/Trailer/FilmTest" if TEST else "Saved/Trailer/Film")
# The model narration (Tools/narrator_models.py) when it exists, else the Kokoro set (Tools/narrator.py).
VOICE = ROOT / ("Saved/Trailer/Narration2" if (ROOT / "Saved/Trailer/Narration2/narration.json").exists() else "Saved/Trailer/Narration")
OUT = ROOT / ("Saved/Trailer/film_test.mp4" if TEST else "Docs/Trailer/LastLight_Film.mp4")
SRT = ROOT / "Docs/Trailer/LastLight_Film.srt"
MIXWAV = ROOT / "Saved/Trailer/film_mix.wav"
W, H = (1280, 720) if TEST else (3840, 2160)
PH = round(W / 2.39) // 2 * 2          # picture height inside the letterbox

# The cut: (take or "black"/"title", in s within the take, seconds, options)
#   push: digital push-in over the segment (1.0 = none), fade_in/fade_out: seconds from/to black,
#   ev: exposure trim in stops, events: gain for the game's own sounds (0 mutes), flash: white frames at the head.
CUT = [
    ("black", 0, 1.3, {}),
    ("Basement", .1, 4.4, {"fade_in": .8, "push": 1.04, "events": .5}),
    ("DawnDome", .2, 5.3, {"push": 1.05}),
    ("Aerial", .6, 3.3, {}),
    ("Jam", .2, 5.0, {"events": .6}),
    ("Doors", .1, 4.0, {"events": .6}),
    ("Burning", .2, 2.9, {"push": 1.04}),
    ("Doorway", .3, 4.3, {"events": .5}),
    ("Listen", .2, 3.3, {"events": .9}),
    ("Husky", .1, 1.9, {"events": .9}),
    ("Dock", .2, 3.7, {"events": .7}),
    ("Crawler", .15, 2.4, {"events": .9}),
    ("Runners", .3, 1.8, {"events": 1, "flash": 2}),
    ("Pistol", .2, 1.5, {"events": 1}),
    ("DogsAttack", .4, 1.7, {"events": 1}),
    ("Blast", .1, 2.6, {"events": 1}),
    ("Bridge", .3, 1.8, {"events": 1}),
    ("Scream", 0, .85, {"events": 1}),
    ("black", 0, 4.1, {}),
    ("LightsOn", .1, 5.4, {"fade_in": .4, "push": 1.03}),
    ("DomeNight", .2, 5.4, {"fade_out": 1.2}),
    ("title", 0, 4.6, {}),
    ("black", 0, .9, {}),
    ("Sting", 0, 1.45, {"events": 1.2}),
    ("black", 0, 1.4, {}),
]
START = {}
t = 0.
for i, (name, _, dur, _) in enumerate(CUT):
    START.setdefault(name, t)
    START[f"{name}#{i}"] = t
    t += dur
TOTAL = t
FRAMES = int(round(TOTAL * FPS))


# Narration: (when the words start, line id). Anchored on speech onset so any voice set lines up.
LINES = [
    (START["Basement"] + .5, "n01"),
    (START["DawnDome"] + .8, "n02"),
    (START["Jam"] + .7, "n03"),
    (START["Doors"] + .7, "n04"),
    (START["Doorway"] + 1.0, "n05"),
    (START["Listen"] + .9, "n06"),
    (START["Dock"] + .6, "n07"),
    (START["Runners"] + .45, "n08"),
    (START["black#18"] + 1.3, "n09"),
    (START["LightsOn"] + 2.4, "n10"),
    (START["DomeNight"] + .7, "n11"),
]
# A real breath before each model line (Sonniss panting, sliced by Tools/narrator.py), by delivery.
BREATH = {"n01": "shaky", "n02": "soft", "n03": "slow", "n04": "catch", "n05": "shaky", "n06": "quick",
          "n07": "shaky", "n08": "gasp", "n09": "sob", "n10": "slow", "n11": "shaky"}


def load_cue():
    cues = {}
    for line in (TAKES / "shots.txt").read_text().split("\n"):
        if line.strip():
            n, a, c = line.split()
            cues[n] = (int(a), int(c))
    return cues


def load_events():
    path = TAKES / "events.txt"
    if not path.exists():
        return {}
    frame_of, out = {}, {}
    lines = [l.split() for l in path.read_text().splitlines() if l.strip()]
    for p in lines:
        if p[1] == "@frame":
            frame_of[int(p[0])] = int(p[2])
    for p in lines:
        if p[1] != "@frame" and int(p[0]) in frame_of:
            out.setdefault(frame_of[int(p[0])], []).append((p[1], float(p[2]), float(p[3]), float(p[4]), float(p[5])))
    return out


def timeline(cues):
    """Per output frame: (kind, take frame index or None, segment index, frame within segment, segment frames)."""
    out = []
    for si, (name, a, dur, o) in enumerate(CUT):
        n = int(round(dur * FPS))
        for j in range(n):
            if name in cues:
                first, count = cues[name]
                out.append(("shot", min(first + count - 1, first + int(round(a * FPS)) + j), si, j, n))
            else:
                out.append((name, None, si, j, n))
    return out


# ------------------------------------------------------------------------------------------- sound
def mono(x):
    return x.mean(axis=1) if x.ndim == 2 else x


def piano(key, dur, rng):
    """A soft felt piano note: slightly inharmonic partials, a felt thump, long decay."""
    f = 440 * 2 ** ((key - 69) / 12)
    t = np.arange(int(dur * RATE)) / RATE
    x = sum(np.sin(2 * np.pi * f * h * t * np.sqrt(1 + .0002 * h * h) + h * .3) * np.exp(-t * (.7 + .35 * h)) / h ** 1.4
            for h in range(1, 9))
    x += .04 * rng.normal(size=len(t)) * np.exp(-60 * t)
    x *= np.minimum(t / .004, 1) * np.clip((dur - t) / .5, 0, 1)
    return x.astype(np.float32)


def pad(keys, dur, rng, bright=.0):
    """A slow string-like pad from detuned partials, swelling in and out."""
    t = np.arange(int(dur * RATE)) / RATE
    x = np.zeros_like(t)
    for k in keys:
        f = 440 * 2 ** ((k - 69) / 12)
        for c in (-6, 0, 5):
            ph = rng.uniform(0, 6.28)
            fd = f * 2 ** (c / 1200)
            x += sum(np.sin(2 * np.pi * fd * h * t + ph * h + .003 * fd / 5 * np.sin(2 * np.pi * 5.1 * t)) / h ** (2.1 - bright)
                     for h in range(1, 6))
    x *= np.sin(np.pi * np.clip(t / dur, 0, 1)) ** 1.2
    return (x / np.max(np.abs(x))).astype(np.float32)


def reverb(x, seconds=1.8, seed=3):
    rng = np.random.default_rng(seed)
    t = np.arange(int(seconds * RATE)) / RATE
    out = np.zeros((len(x) + len(t), 2), np.float32)
    for ch in range(2):
        ir = rng.normal(size=len(t)) * np.exp(-t * 3.6 / seconds * 2) * np.clip((t - .018) * 40, 0, 1)
        ir = signal.sosfilt(signal.butter(2, 5200, fs=RATE, output="sos"), ir)
        ir /= np.linalg.norm(ir)
        y = signal.fftconvolve(mono(x), ir)
        out[:len(y), ch] = y
    return out


TAIL = {"n08": .9}


_bank = None


def voice(name):
    """A narration line, softened at every phrase edge, a little room under it, close and warm.
    Returns (stereo audio, seconds from the start of the audio to the first word)."""
    global _bank
    with wave.open(str(VOICE / (name + ".wav"))) as w:
        x = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float32) / 32768
        sr = w.getframerate()
    if sr != RATE:
        x = signal.resample_poly(x, RATE, sr).astype(np.float32)
    info = json.loads((VOICE / "narration.json").read_text())["lines"][name]
    onset = info["speech_onset_s"]
    if VOICE.name == "Narration2":
        # The model reads fast: open each pause inside the line a little (a frightened man stops to listen).
        env = np.convolve(np.abs(x), np.ones(480) / 480, mode="same")
        quiet = env < np.max(env) * .03
        a0, a1 = int(onset * RATE), int(info["speech_end_s"] * RATE)
        pieces, last, k = [], 0, a0
        while k < a1:
            if quiet[k]:
                j = k
                while j < a1 and quiet[j]:
                    j += 1
                if j - k > .09 * RATE:
                    mid = (k + j) // 2
                    pieces += [x[last:mid], np.zeros(int(min(.32, (j - k) / RATE * 1.4) * RATE), np.float32)]
                    last = mid
                k = j
            k += 1
        x = np.concatenate(pieces + [x[last:]]).astype(np.float32)
        # And a real breath before the words.
        import narrator
        if _bank is None:
            _bank = narrator.breath_bank()
        b = narrator.breath(_bank, BREATH.get(name, "soft"), np.random.default_rng(len(name) * 7 + int(name[1:])))
        b = (b * np.max(np.abs(x)) * .28).astype(np.float32)
        gap = np.zeros(int(.08 * RATE), np.float32)
        lead = int(onset * RATE)
        x = np.concatenate([x[:max(0, lead - int(.05 * RATE))], b, gap, x[max(0, lead - int(.05 * RATE)):]])
        onset += (len(b) + len(gap)) / RATE
    # Trim long breath tails after the words (the panic line ends in several pants).
    end = info["speech_end_s"] + TAIL.get(name, 9)
    if VOICE.name == "Narration" and end * RATE < len(x):
        x = x[:int(end * RATE)].copy()
        r = int(.35 * RATE)
        x[-r:] *= np.linspace(1, 0, r)
    # Smooth every hard edge between phrases (digital silence to speech) with a 7 ms ramp.
    env = np.abs(x) > 1e-4
    edges = np.flatnonzero(np.diff(env.astype(np.int8)))
    ramp = int(.007 * RATE)
    for e in edges:
        a, b = max(0, e - ramp), min(len(x), e + ramp)
        if env[min(len(env) - 1, e + 1)]:
            x[e:b] *= np.linspace(0, 1, b - e)
        else:
            x[a:e + 1] *= np.linspace(1, 0, e + 1 - a)
    # Room tone under the whole line so the gaps are never digital silence.
    rng = np.random.default_rng(len(x))
    tone = signal.sosfilt(signal.butter(2, [120, 3500], fs=RATE, btype="bandpass", output="sos"), rng.normal(size=len(x)))
    tone = tone / np.std(tone) * 10 ** (-58 / 20)
    fade = np.minimum(1, np.minimum(np.arange(len(x)), np.arange(len(x))[::-1]) / (.25 * RATE))
    y = x + tone * fade
    st = np.stack([y, y], 1).astype(np.float32)
    wet = reverb(y, .9, 11)[:len(y)] * .085
    return st + wet, onset


def soundtrack(cues, events):
    mix = np.zeros((int((TOTAL + 1) * RATE), 2), np.float32)
    music = np.zeros_like(mix)
    rng = np.random.default_rng(41)
    srng = np.random.default_rng(7)

    def fx(t, name, src, length, gain, pitch=1., pan=0., fade=.03, reverse=False, bus=None):
        x = sound(name, src, length, pitch, reverse).copy()
        if not len(x) or np.max(np.abs(x)) < 1e-6:
            return
        x *= gain / np.max(np.abs(x))
        r = min(int(RATE * fade), len(x) // 2)
        if r:
            x[:r] *= np.linspace(0, 1, r)[:, None]
            x[-r:] *= np.linspace(1, 0, r)[:, None]
        add(mix if bus is None else bus, t, x, 1, pan)

    S0 = START
    # ---- beds: the place you are in
    fx(0, "rumble", 2, S0["DawnDome"] + .5, .16, .8, fade=.8)                       # B2: the building above
    fx(.4, "rattle", 3, S0["DawnDome"], .05, .7, -.3, fade=1.)
    fx(S0["DawnDome"] - .2, "dawn", 4, S0["Jam"] - S0["DawnDome"] + .4, .14, fade=.9)
    fx(S0["DawnDome"], "trees", 30, S0["Jam"] - S0["DawnDome"] + .2, .07, fade=1.)
    fx(S0["Jam"] - .3, "wind", 12, S0["Doorway"] - S0["Jam"] + .3, .12, fade=.6)
    fx(S0["Jam"], "burn", 1, S0["Doorway"] - S0["Jam"], .11, fade=.5)
    fx(S0["Burning"], "fire", 3, S0["Doorway"] - S0["Burning"] + .1, .2, fade=.15)
    fx(S0["Doorway"] - .1, "storm", 2, S0["Listen"] - S0["Doorway"] + .3, .045, fade=.4)
    fx(S0["Listen"], "fire", 20, S0["Dock"] - S0["Listen"], .13, fade=.3)
    fx(S0["Listen"], "trees", 50, S0["Dock"] - S0["Listen"], .05, fade=.3)
    fx(S0["Dock"] - .2, "lake", 7, S0["Runners"] - S0["Dock"] + .2, .2, fade=.4)
    fx(S0["Dock"], "@Flare", 0, None, .18)
    fx(S0["Crawler"], "@Flare", 0, None, .22)
    fx(S0["LightsOn"], "wind", 60, S0["title"] - S0["LightsOn"], .07, fade=1.2)
    # ---- the game's own sounds, on the frames they happened
    t = 0.
    last = {}
    for si, (name, a, dur, o) in enumerate(CUT):
        eg = o.get("events", 0)
        if name in cues and eg > 0:
            first, count = cues[name]
            for j in range(int(round(dur * FPS))):
                f = min(first + count - 1, first + int(round(a * FPS)) + j)
                for ev, gain, pitch, dist, pan in events.get(f, []):
                    if ev not in EVENT_MAP:
                        continue
                    when = t + j / FPS
                    if when - last.get(ev, -9) < EVENT_GAP.get(ev, 0):
                        continue
                    last[ev] = when
                    att = 1 / (1 + max(0., dist - 150) / 900)
                    if ev in ("Explosion", "Thunder"):
                        att = max(att, .6)
                    for snd, off, length, lg, pr in EVENT_MAP[ev]:
                        if off == "blast":
                            off = BLAST_ONSETS[srng.integers(len(BLAST_ONSETS))] - .015
                        elif off == "bark":
                            off = BARK_ONSETS[srng.integers(len(BARK_ONSETS))]
                        elif off == "rand":
                            off = float(srng.uniform(0, 2.5))
                        g = lg * gain * att * eg * (1.4 if ev in ("Pistol", "Carbine") else 1)
                        add(mix, when, sound(snd, off, length, float(srng.uniform(*pr))), g, float(np.clip(pan * .55, -.8, .8)))
        t += dur
    # ---- designed hits on the picture
    fx(S0["Basement"] + 3.1, "metal", 40.02, 1.6, .09, .82, .45)                    # something in the dark
    fx(S0["Doorway"] + .6, "gurgle", .04, 1.5, .1, .7, -.2)
    fx(S0["Doorway"] + 2.2, "moan", .47, 2.0, .12, .72, .1)
    fx(S0["Listen"] + 1.3, "growl", .28, 1.4, .16, 1.15, -.2)
    fx(S0["Husky"] + .1, "growl", 1.7, 1.6, .24, 1.05, .25)
    fx(S0["Dock"] + 1.0, "gurgle", .5, 1.8, .14, .78, .3)
    fx(S0["Crawler"] + .3, "tremble", .2, 1.6, .12, .8)
    fx(S0["Scream"] + .05, "yell", .12, .8, .4, 1.06)
    fx(S0["Scream"] + .05, "screech", 0, .8, .25, .95)
    # ---- score
    # Act one: a low drone and a three-note piano call (D, E-flat, A), sparse, under the voice.
    fx(.6, "drone", 0, S0["Runners"] - .6, .2, .5, fade=2.5, bus=music)
    for when, key in [(S0["Basement"] + 1.6, 62), (S0["Basement"] + 3.6, 63), (S0["DawnDome"] + 2.4, 57),
                      (S0["Aerial"] + .6, 62), (S0["Jam"] + 2.4, 63), (S0["Doors"] + 2.0, 57), (S0["Burning"] + 1.4, 50),
                      (S0["Doorway"] + 3.4, 63), (S0["Dock"] + 2.2, 57)]:
        add(music, when, np.stack([piano(key, 4.5, rng)] * 2, 1), .07, -.15)
    add(music, S0["DawnDome"], pad((38, 45, 50, 57), S0["Doorway"] - S0["DawnDome"] + 1, rng)[:, None].repeat(2, 1), .045)
    fx(S0["Jam"] - .05, "creep", 0, 4.5, .2, .85, fade=.3, bus=music)
    fx(S0["Doorway"] - .1, "lfe", .1, 3.6, .22, .9, fade=.4, bus=music)
    fx(S0["Doorway"] + 1.6, "screechtone", .2, 2.6, .07, .7, .3, fade=.6, bus=music)
    fx(S0["Dock"] - .1, "creep", 0, 4.6, .18, .78, fade=.3, bus=music)
    # The rise into the fight: a reversed boom and a quickening low pulse.
    fx(S0["Runners"] - 2.4, "boom3", 0, 2.4, .32, .9, fade=.05, reverse=True, bus=music)
    pulse_at = list(np.arange(S0["Crawler"], S0["Runners"], .6)) + list(np.arange(S0["Runners"], S0["black#18"] - .2, .3))
    for i, p in enumerate(pulse_at):
        u = np.arange(int(.5 * RATE)) / RATE
        d = np.sin(2 * np.pi * (44 * u + 1.6 * (1 - np.exp(-40 * u)))) * np.exp(-8 * u)
        d += .05 * rng.normal(size=len(u)) * np.exp(-60 * u)
        add(music, p, np.stack([d, d], 1).astype(np.float32), .16 if p < S0["Runners"] else .26)
    for name, src, g in [("Runners", "boom2", .5), ("DogsAttack", "boom1", .45), ("Bridge", "boom2", .5)]:
        fx(S0[name] - .02, src, .1, 1.6, g, .95, bus=music)
    fx(S0["Runners"], "braam1", 0, 3.4, .36, fade=.2, bus=music)
    fx(S0["Blast"] + .02, "braam2", .2, 2.4, .3, fade=.2, bus=music)
    fx(S0["Scream"] + .55, "sweep", 0, .5, .25, bus=music)
    # Hard cut to silence. Then the light: relays clunk as each bank of floods catches, and a pad
    # in D opens under the last lines. The piano call returns, resolved, over the title.
    for k, d in enumerate([.75, 1.25, 1.6, 1.95, 2.3, 2.8, 3.2]):
        fx(S0["LightsOn"] + .1 + d, "thud", .02, .9, .2 - .015 * k, .7 + .04 * k, (-1) ** k * .3)
    add(music, S0["LightsOn"] + .8, pad((38, 50, 57, 62, 66), S0["title"] - S0["LightsOn"] + 2.5, rng, .3)[:, None].repeat(2, 1), .07)
    for i, (dt, key) in enumerate([(1.2, 62), (2.3, 64), (3.3, 69)]):
        add(music, S0["DomeNight"] + dt, np.stack([piano(key, 5, rng)] * 2, 1), .085, .1)
    fx(S0["title"] - .04, "boom1", .19, 4.2, .6, .88, fade=.05, bus=music)
    fx(S0["title"], "braam2", .1, 3.4, .24, .82, fade=.2, bus=music)
    for i, key in enumerate([74, 75, 69]):
        add(music, S0["title"] + .9 + i * .7, np.stack([piano(key, 3.4, rng)] * 2, 1), .06, .2)
    # The sting.
    fx(S0["Sting"] + .5, "exhale", .01, .4, .3, .84)
    fx(S0["Sting"] + .62, "whisper", 0, .7, .5)
    fx(S0["Sting"] + .62, "smack", .012, .33, .45, .7)
    fx(S0["Sting"] + .64, "hit", 0, 1.4, .4, bus=music)
    music += reverb(music, 2.2, 5)[:len(music)] * .22
    mix += music
    # ---- the voice: everything ducks a little under it
    duck = np.ones(len(mix), np.float32)
    subs = []
    meta = json.loads((VOICE / "narration.json").read_text())["lines"]
    voices = {name: voice(name) for _, name in LINES}
    for when, name in LINES:
        info = meta[name]
        v, onset = voices[name]
        s0, s1 = when, when + len(v) / RATE - onset - .3
        lo, hi = int(s0 * RATE), int(s1 * RATE)
        duck[max(0, lo - 4800):hi + 9600] = np.minimum(duck[max(0, lo - 4800):hi + 9600], .62)
        subs.append((s0, s1, info["text"].replace("M I T", "M.I.T.")))
    duck = np.convolve(duck, np.ones(4800) / 4800, mode="same").astype(np.float32)
    mix *= duck[:, None]
    for when, name in LINES:
        v, onset = voices[name]
        add(mix, when - onset, v, 1.0, 0.)
    mix = mix[:int(TOTAL * RATE)]
    # Bus: gentle saturation, then loudness to about -14 LUFS (RMS approximation) under a -1 dB ceiling.
    mix = np.tanh(mix * 1.15) / 1.15
    rms = np.sqrt(np.mean(mix ** 2))
    mix *= 10 ** (-14.8 / 20) / max(rms, 1e-6)
    peak = np.max(np.abs(mix))
    if peak > .89:
        mix = np.tanh(mix / .89) * .89
    with wave.open(str(MIXWAV), "wb") as w:
        w.setparams((2, 2, RATE, 0, "NONE", ""))
        w.writeframes(np.int16(np.clip(mix, -1, 1) * 32767).tobytes())
    def tc(x):
        n = round(x * 1000)
        return f"{n // 3600000:02d}:{n // 60000 % 60:02d}:{n // 1000 % 60:02d},{n % 1000:03d}"
    SRT.parent.mkdir(parents=True, exist_ok=True)
    SRT.write_text("\n".join(f"{i + 1}\n{tc(a)} --> {tc(b)}\n{text}\n" for i, (a, b, text) in enumerate(subs)), encoding="utf-8")
    print(f"mix {TOTAL:.2f} s, peak {np.max(np.abs(mix)):.3f}, rms {20 * np.log10(np.sqrt(np.mean(mix ** 2))):.1f} dBFS")


# ------------------------------------------------------------------------------------------- picture
def grade_setup():
    x = np.linspace(-1, 1, W, dtype=np.float32)[None, :]
    y = np.linspace(-1, 1, PH, dtype=np.float32)[:, None]
    vignette = (1 - .3 * np.clip(.62 * x * x + .9 * y * y - .12, 0, 1))[..., None]
    z = np.arange(256, dtype=np.float32) / 255
    return vignette, z


def grade(a, ev, rng, vignette):
    """Film look: anamorphic streaks and halation from the practicals, teal shadows, warm highlights,
    a soft shoulder, slightly lifted blacks, grain."""
    f = a.astype(np.float32) / 255
    if ev:
        f = f * 2 ** ev
    lum = f @ np.array([.114, .587, .299], np.float32)       # BGR
    # Anamorphic streak: bright points smear horizontally in a cool blue.
    hot = np.clip(lum - .82, 0, None)
    small = cv2.resize(hot, (W // 8, PH // 8), interpolation=cv2.INTER_AREA)
    streak = cv2.GaussianBlur(small, (0, 0), sigmaX=W / 8 * .07, sigmaY=.6)
    streak = cv2.resize(streak, (W, PH), interpolation=cv2.INTER_LINEAR)[..., None]
    f += streak * np.array([1.0, .55, .25], np.float32) * 1.6
    # Halation: a red-orange bloom around the brightest edges.
    halo = cv2.GaussianBlur(np.clip(lum - .6, 0, None), (0, 0), W / 320)[..., None]
    f += halo * np.array([.05, .18, .42], np.float32)
    lum = f @ np.array([.114, .587, .299], np.float32)
    # Colour: drain it a little, keep the fire; cool the shadows, warm the highlights.
    sat = .74 + .2 * np.clip(lum * 1.6 - .6, 0, 1)[..., None]
    f = lum[..., None] + (f - lum[..., None]) * sat
    shadow = np.clip(1 - lum * 3, 0, 1)[..., None]
    f += shadow * np.array([.016, .008, -.006], np.float32)
    high = np.clip(lum * 1.5 - .7, 0, 1)[..., None]
    f += high * np.array([-.02, .004, .02], np.float32)
    # Tone: soft shoulder, toe lifted to a film black.
    f = np.clip(f, 0, None)
    f = f / (1 + .35 * f)
    f = (f * 1.33) ** 1.08
    f = .007 + f * .99
    f = f * vignette
    f += rng.normal(0, .011, (PH, W, 1)).astype(np.float32)
    return np.clip(f * 255, 0, 255).astype(np.uint8)


def title_frames(n, rng):
    """LAST LIGHT: worn silver letters, a warm light passing across them, ember motes."""
    out = []
    img = Image.new("L", (W, PH))
    d = ImageDraw.Draw(img)
    big = font("Cinzel[wght].ttf", int(PH * .2))
    text = "LAST LIGHT"
    spacing = PH * .035
    widths = [d.textlength(c, font=big) for c in text]
    x = W / 2 - (sum(widths) + spacing * (len(text) - 1)) / 2
    for c, cw in zip(text, widths):
        d.text((x, PH * .48), c, font=big, fill=255, anchor="lm")
        x += cw + spacing
    ink = np.asarray(img, np.float32) / 255
    bevel = cv2.Sobel(ink, cv2.CV_32F, 0, 1) * 8
    grain = cv2.resize(rng.normal(0, 1, (40, 96)).astype(np.float32), (W, PH), interpolation=cv2.INTER_CUBIC)
    xs = np.linspace(-1, 1, W, dtype=np.float32)[None, :]
    ys = np.linspace(-1, 1, PH, dtype=np.float32)[:, None]
    motes = rng.uniform([0, 0, .6, .3], [W, PH, 2.2, 1.6], (120, 4))
    for j in range(n):
        tt = j / FPS
        fade = min(1, tt / .5) * min(1, (n - 1 - j) / (FPS * .7))
        sweep = np.exp(-10 * (xs + 1.1 - .55 * tt) ** 2)
        metal = (.62 + .06 * grain - .25 * ys + bevel * .05) * ink + sweep * ink * .5
        glow = cv2.GaussianBlur(ink, (0, 0), PH * .02) * .12
        f = np.stack([metal * .86 + glow * .3, metal * .93 + glow * .55, metal + glow], -1)
        layer = (np.clip(f, 0, 1) * 255).astype(np.float32)
        for i, (px, py, s, v) in enumerate(motes):
            p = (int(px + tt * 18 * v * W / 1920), int(py - tt * 40 * v * PH / 804))
            k = (1 + np.sin(tt * 2.5 + i)) * .35
            cv2.circle(layer, p, max(1, int(s * W / 1920)), (40 * k, 120 * k, 255 * k), -1)
        out.append(np.clip(layer * fade, 0, 255).astype(np.uint8))
    return out


class GpuGrade:
    """grade(), batched on a CUDA GPU with PyTorch (same look; about fifty times faster at 4K)."""

    def __init__(self, vignette):
        import torch
        import torch.nn.functional as F
        self.t, self.F = torch, F
        self.dev = torch.device("cuda")
        self.vig = torch.from_numpy(np.ascontiguousarray(vignette)).to(self.dev)
        self.wl = torch.tensor([.114, .587, .299], device=self.dev)
        self.k_streak = self.kernel(W / 8 * .07)
        self.k_streak_v = self.kernel(.6)
        self.k_halo = self.kernel(W / 320)
        self.c_streak = torch.tensor([1.0, .55, .25], device=self.dev) * 1.6
        self.c_halo = torch.tensor([.05, .18, .42], device=self.dev)
        self.c_shadow = torch.tensor([.016, .008, -.006], device=self.dev)
        self.c_high = torch.tensor([-.02, .004, .02], device=self.dev)

    def kernel(self, sigma):
        n = int(sigma * 8) | 1
        x = self.t.arange(n, device=self.dev, dtype=self.t.float32) - n // 2
        g = self.t.exp(-.5 * (x / sigma) ** 2)
        return g / g.sum()

    def blur(self, x, k, horizontal):
        n = k.numel()
        if horizontal:
            return self.F.conv2d(self.F.pad(x, (n // 2, n // 2, 0, 0), mode="reflect"), k.view(1, 1, 1, n))
        return self.F.conv2d(self.F.pad(x, (0, 0, n // 2, n // 2), mode="reflect"), k.view(1, 1, n, 1))

    def __call__(self, imgs, evs, seeds, mults, flashes):
        t, F, dev = self.t, self.F, self.dev
        with t.no_grad():
            x = t.from_numpy(np.stack(imgs)).to(dev).float() / 255                    # N, H, W, 3 (BGR)
            x = x * t.tensor([2.0 ** e for e in evs], device=dev).view(-1, 1, 1, 1)
            lum = (x * self.wl).sum(-1)
            # Anamorphic streak from the brightest points, and halation round the hot edges.
            small = F.interpolate((lum - .82).clamp_min(0).unsqueeze(1), size=(PH // 8, W // 8), mode="area")
            small = self.blur(self.blur(small, self.k_streak, True), self.k_streak_v, False)
            x = x + F.interpolate(small, size=(PH, W), mode="bilinear", align_corners=False)[:, 0, :, :, None] * self.c_streak
            halo = self.blur(self.blur((lum - .6).clamp_min(0).unsqueeze(1), self.k_halo, True), self.k_halo, False)
            x = x + halo[:, 0, :, :, None] * self.c_halo
            lum = (x * self.wl).sum(-1, keepdim=True)
            x = lum + (x - lum) * (.74 + .2 * (lum * 1.6 - .6).clamp(0, 1))
            x = x + (1 - lum * 3).clamp(0, 1) * self.c_shadow + (lum * 1.5 - .7).clamp(0, 1) * self.c_high
            x = x.clamp_min(0)
            x = x / (1 + .35 * x)
            x = (x * 1.33) ** 1.08
            x = (.007 + x * .99) * self.vig
            gen = t.Generator(device=dev)
            x = x + t.stack([t.randn(PH, W, 1, generator=gen.manual_seed(int(sd)), device=dev) for sd in seeds]) * .011
            y = (x.clamp(0, 1) * 255 + t.tensor(flashes, device=dev).view(-1, 1, 1, 1)).clamp(0, 255)
            y = y * t.tensor(mults, device=dev).view(-1, 1, 1, 1)
            return y.to(t.uint8).cpu().numpy()


def picture(cues):
    import concurrent.futures as cf
    cv2.setNumThreads(4)
    vignette, _ = grade_setup()
    frames = timeline(cues)
    rng0 = np.random.default_rng(26)
    seeds = rng0.integers(0, 2 ** 31, len(frames))
    titles = {}
    def load(k):
        """Read and frame one output frame. Shots come back ungraded with their grade settings."""
        kind, src, si, j, n = frames[k]
        name, a, dur, o = CUT[si]
        if kind == "shot":
            img = cv2.imread(str(TAKES / f"f_{src:05d}.png"), cv2.IMREAD_COLOR)
            if img is None:
                raise FileNotFoundError(src)
            h, w = img.shape[:2]
            push = o.get("push", 1.0)
            z = 1 + (push - 1) * (j / max(1, n - 1))
            cw, ch = int(w / z), int(w / z / 2.39)
            ch = min(ch, h)
            x0, y0 = (w - cw) // 2, (h - ch) // 2
            img = cv2.resize(img[y0:y0 + ch, x0:x0 + cw], (W, PH), interpolation=cv2.INTER_AREA if cw > W else cv2.INTER_CUBIC)
            fi, fo = o.get("fade_in", 0), o.get("fade_out", 0)
            tt = j / FPS
            m = 1.
            if fi: m *= min(1, tt / fi)
            if fo: m *= min(1, (dur - tt) / fo)
            flash = 170 * (1 - j / o["flash"]) if o.get("flash") and j < o["flash"] else 0.
            return ("shot", img, o.get("ev", 0), seeds[k], m, flash)
        if kind == "title":
            return ("done", titles[si][j])
        return ("done", np.zeros((PH, W, 3), np.uint8))

    def render(k):
        """The CPU path: load and grade one frame."""
        r = load(k)
        if r[0] == "done":
            return r[1]
        _, img, ev, seed, m, flash = r
        g = grade(img, ev, np.random.default_rng(seed), vignette).astype(np.float32)
        return (np.clip(g + flash, 0, 255) * m).astype(np.uint8)

    for si, (name, a, dur, o) in enumerate(CUT):
        if name == "title":
            titles[si] = title_frames(int(round(dur * FPS)), np.random.default_rng(226))
    bar = (H - PH) // 2
    # Grade on the GPU and encode with NVENC when CUDA is available; otherwise grade and encode on the CPU.
    gpu = None
    if "--cpu" not in sys.argv:
        try:
            import torch
            if torch.cuda.is_available():
                gpu = GpuGrade(vignette)
        except ImportError:
            pass
    def nvenc_ok():
        """NVENC needs a recent enough driver for this ffmpeg build; try a one-frame encode."""
        r = subprocess.run([FFMPEG, "-loglevel", "error", "-f", "lavfi", "-i", "color=black:s=256x144", "-frames:v", "1",
                            "-c:v", "h264_nvenc", "-f", "null", "-"], capture_output=True)
        return r.returncode == 0
    nvenc = bool(gpu) and nvenc_ok()
    if nvenc:
        video = ["-c:v", "h264_nvenc", "-preset", "p7", "-tune", "hq", "-rc", "vbr", "-cq", "17" if not TEST else "21",
                 "-b:v", "0", "-spatial-aq", "1", "-temporal-aq", "1", "-profile:v", "high", "-bf", "3"]
    else:
        video = ["-c:v", "libx264", "-preset", "medium" if not TEST else "veryfast", "-crf", "17" if not TEST else "21"]
    # Cap the rate at YouTube's 4K30 upload recommendation: film grain at 4K otherwise runs past 130 Mbps.
    video += ["-maxrate", "45M", "-bufsize", "90M"]
    print("grading on", "GPU (CUDA)" if gpu else "CPU", "| encoding with", "NVENC" if nvenc else "libx264", flush=True)
    proc = subprocess.Popen([FFMPEG, "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", f"{W}x{H}",
                             "-r", str(FPS), "-i", "-", "-i", str(MIXWAV), "-i", str(SRT),
                             "-map", "0:v", "-map", "1:a", "-map", "2:s"] + video + [
                             "-pix_fmt", "yuv420p", "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
                             "-c:a", "aac", "-b:a", "320k", "-c:s", "mov_text", "-metadata:s:s:0", "language=eng",
                             "-metadata", "title=Last Light", "-movflags", "+faststart", str(OUT)], stdin=subprocess.PIPE)
    canvas = np.zeros((H, W, 3), np.uint8)
    try:
        with cf.ThreadPoolExecutor(max_workers=8) as pool:
            step = 8 if gpu else 24
            ahead = None
            for k0 in range(0, len(frames), step):
                ks = range(k0, min(len(frames), k0 + step))
                if gpu:
                    # Decode the next batch on the CPU while this one grades on the GPU.
                    batch = ahead.result() if ahead else list(pool.map(load, ks))
                    nxt = range(k0 + step, min(len(frames), k0 + 2 * step))
                    ahead = pool.submit(lambda r=nxt: list(pool.map(load, r))) if len(nxt) else None
                    shots = [r for r in batch if r[0] == "shot"]
                    graded = iter(gpu([r[1] for r in shots], [r[2] for r in shots], [r[3] for r in shots],
                                      [r[4] for r in shots], [r[5] for r in shots]) if shots else [])
                    out = [next(graded) if r[0] == "shot" else r[1] for r in batch]
                else:
                    out = pool.map(render, ks)
                for g in out:
                    canvas[bar:bar + PH] = g
                    proc.stdin.write(canvas.tobytes())
                if k0 % 240 == 0:
                    print(f"  frame {k0}/{len(frames)}", flush=True)
    finally:
        proc.stdin.close()
        if proc.wait():
            raise RuntimeError("encode failed")


if __name__ == "__main__":
    cues = load_cue()
    missing = [c[0] for c in CUT if c[0] not in ("black", "title") and c[0] not in cues]
    if missing:
        raise SystemExit(f"takes missing from {TAKES}: {missing}")
    soundtrack(cues, load_events())
    if "--audio" not in sys.argv:
        picture(cues)
        print("wrote", OUT)
