"""Last Light: the narrated film. Engine takes + a frightened survivor's voice + a recorded-sound score.

1. Render the takes (Source/LastLight/Trailer.cpp, -Film), 2.39:1 at 4K:
     UnrealEditor-Cmd LastLight.uproject /Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode -game -Trailer -Film
       -TrailerOut=Trailer/Film -RenderOffscreen -windowed -ResX=3840 -ResY=1608 -benchmark -fps=30 -unattended -nosound
   (Saved/Trailer/Film: f_*.png, shots.txt, events.txt with every sound the game made and its frame.)
2. Narration: python Tools/narrator.py   (Saved/Trailer/Narration, male Kokoro voice with fear processing)
3. python Tools/film.py [--test] [--audio]
     --test  cuts the same FinalFrames at 720p into Saved/Trailer/film_test.mp4 (quick look)
     --audio writes the mix only (Saved/Trailer/film_mix.wav)
     --remux rebuilds the sound and swaps it into the existing MP4 (picture copied, seconds not minutes)
     --stems also writes the piano alone (Saved/Trailer/film_piano.wav)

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
from make_trailer import FFMPEG, RATE, ROOT, EVENT_MAP, EVENT_GAP, BLAST_ONSETS, BARK_ONSETS, S, sound, add, font

# Extra Sonniss recordings for the film (copied by Tools/fetch_film_sounds.py).
S.update({
    "gasp": "HMNBrth_Police Officer Gasp Vocal Male Shocked Alert 1.wav",
    "backup": "VOXMale_Police Officer Custom Lines Vocal Male Emergency Shots Fired Need Backup.wav",
    "screams": "AMBPubl_Cruise Ship Walla Distant Adults Children Laughing Screaming 4_ESM_CPS.wav",
    "firefight": "AMBWar_Paintball Match Firefight Shots Walla Nearfield Full 05_ESM_CPS.wav",
    "crying": "VOXCry_Crying Female 04 05_SNDBTS_VH.wav",
    "dying": "VOXReac_British Detective Pain Vocal Female Dying High Grunt Breath_ESM_AAAGCBFD.wav",
    "switch": "MECHClik_USALightSwitch_On05_InMotionAudio_USAHotel.wav",
    "gust": "WINDDsgn_Wind, Rush, Whoosh, Long x5 01_344 Audio_Elemental Palette Designed Vol 1.wav",
    "slowwhoosh": "METLMisc_Metal, Slow Whoosh, Rattle, Pass By x4 01_344 Audio_Elemental Palette Designed Vol 1.wav",
    "tannoy": "VOXFutz_TannoyAnnouncement_MainHall08_InMotionAudio_GrandCentralStation.wav",
    "eerie": "DSGNErie_NoiseBoxHit_10_InMotionAudio_SinisterTextures4.wav",
    "hum": "AMBSubn_Electricity Hum, Lightbulb,  Coil Pickup 01_344 Audio_East Coast America.wav",
    "buzz": "ELECBuzz_Buzz27_InMotionAudio_Arc.wav",
    "glitch": "ELECMisc_Impact Electric Tonal Deep Movement Motion Hiss Glitch 01_ESM_EMWI.wav",
})

FPS = 30
TEST = "--test" in sys.argv
# The frames the cut uses (plus half-second handles), gathered in Saved/Trailer/FinalFrames: the film's own
# takes (prefix "", 2.39:1) and the original 4K trailer's renders (prefix "old:", 16:9, cropped to 2.39).
# Each folder keeps its render's cue (shots.txt) and sound events (events.txt) with the original numbering.
# --test grades the same frames down to 720p.
FINAL = ROOT / "Saved/Trailer/FinalFrames"
TAKES = FINAL / "film"
SOURCES = {"": (TAKES, TAKES / "shots.txt", TAKES / "events.txt"),
           "old:": (FINAL / "original", FINAL / "original/shots.txt", FINAL / "original/events.txt")}
# The narrator: Dia (Tools/narrator_dia.py), else Chatterbox (narrator_models.py), else Kokoro (narrator.py).
VOICE = next(ROOT / f"Saved/Trailer/{d}" for d in ("Narration3", "Narration2", "Narration")
             if (ROOT / f"Saved/Trailer/{d}/narration.json").exists() or d == "Narration")
OUT = ROOT / ("Saved/Trailer/film_test.mp4" if TEST else "Docs/Trailer/LastLight_Film.mp4")
BURN = "--burn" in sys.argv
if BURN:
    OUT = OUT.with_name(OUT.stem + "_Subtitled.mp4")
SRT = ROOT / "Docs/Trailer/LastLight_Film.srt"
MIXWAV = ROOT / "Saved/Trailer/film_mix.wav"
W, H = (1280, 720) if TEST else (3840, 2160)
PH = round(W / 2.39) // 2 * 2          # picture height inside the letterbox

# The cut: (take or "black"/"title", in s within the take, seconds, options)
#   push: digital push-in over the segment (1.0 = none), fade_in/fade_out: seconds from/to black,
#   ev: exposure trim in stops, events: gain for the game's own sounds (0 mutes), flash: white frames at the head,
#   v: vertical centre of the 2.39:1 crop for 16:9 takes, label: a name for a black segment.
# Two timelines. Day 41: a man whispering into a radio in the dark. Day 1: a sunny morning at MIT, cut
# with subliminal flashes of what is coming; the wind lifts the leaves off blood; something crawls in the
# distance; the lights die to screaming and they break out of Lobby 10. The buses, the last helicopter,
# the dogs. Day 41 again: the night, the fight in speed ramps and bullet time, silence, the light, and an
# answer on the radio.
CUT = [
    ("black", 0, 8.2, {"label": "open"}),
    ("card", 0, 1.5, {"text": "DAY 1", "label": "day1"}),
    ("old:Pavilion", 0, 3.0, {"fade_in": .5, "ev": -.15, "events": .4}),
    ("old:Charles", .1, 1.4, {"ev": -.15}),
    ("Crawler", 2.38, .17, {"label": "ff1"}),                     # flash-forward
    ("old:Charles", 1.5, 1.3, {"ev": -.15}),
    ("old:Dome", 0, 1.6, {"push": 1.03, "ev": -.2}),
    ("Doorway", 4.25, .17, {"label": "ff2"}),                     # flash-forward
    ("old:Dome", 1.77, 1.23, {"ev": -.2}),
    ("old:AerialMIT", 1.5, 2.6, {"ev": -.25}),
    ("old:Boathouse", .1, 1.1, {"ev": -.15}),
    ("Dock", 4.45, .17, {"label": "ff3"}),                        # flash-forward
    ("old:Boathouse", 1.37, 1.0, {"ev": -.15}),
    ("Leaves", .2, 3.4, {"ev": -.1}),
    ("FarCrawler", .2, 3.4, {"events": .5}),
    ("TreePeek", .3, 3.4, {"events": .6}),
    ("old:Shamblers", .4, 1.1, {"events": .8, "ev": -.3}),
    ("LightsOut", .1, 4.4, {"events": .3}),
    ("Breakout", .1, 3.0, {"events": 1}),
    ("black", 0, .3, {"label": "slam1"}),
    ("Jam", .2, 4.2, {"events": .6}),
    ("Doors", .1, 3.2, {"events": .6}),
    ("old:Helicopter", .2, 2.5, {"ev": -.2}),
    ("Burning", .2, 2.4, {"push": 1.04}),
    ("DogsDolly", .1, 3.6, {"events": .8}),
    ("old:DockDogs", 0, 1.2, {"events": 1, "v": .56}),
    ("old:DogsRun", .2, 1.9, {"events": 1}),
    ("DogFace", .1, 2.9, {"events": .8}),
    ("old:Fetch", 0, 1.5, {"events": 1}),
    ("card", 0, 1.5, {"text": "DAY 41", "label": "day41"}),
    ("Flicker", .2, 3.4, {"events": .6}),
    ("Basement", .1, 3.6, {"push": 1.04, "events": .5}),
    ("Doorway", .3, 3.6, {"events": .5}),
    ("Husky", .1, 1.6, {"events": .9}),
    ("DockHorde", .4, 3.4, {"events": .7}),                       # the horde crossing MIT Sailing
    ("Crawler", .15, 2.1, {"events": .9}),
    ("Lunge", .2, 2.0, {"events": 1, "flash": 2}),
    ("old:DogsAttack", .6, 1.4, {"events": 1, "ev": -.3}),
    ("Pistol", .2, 1.3, {"events": 1}),
    ("DogsAttack", .4, 1.5, {"events": 1}),
    ("BlastOrbit", .1, 3.5, {"events": 1}),
    ("Bridge", .3, 1.6, {"events": 1}),
    ("Sting", 0, 1.45, {"events": 1.2}),
    ("black", 0, 4.4, {"label": "silence"}),
    ("LightsOn", .1, 5.4, {"fade_in": .4, "push": 1.03}),
    ("DomeNight", .2, 5.4, {"fade_out": 1.2}),
    ("title", 0, 4.4, {}),
    ("black", 0, 5.0, {"label": "reply"}),
]
START = {}
t = 0.
for i, (name, _, dur, o) in enumerate(CUT):
    START.setdefault(o.get("label", name), t)
    t += dur
TOTAL = t
FRAMES = int(round(TOTAL * FPS))


# Narration: (when the words start, line id). Anchored on speech onset so any voice set lines up.
LINES = [
    (START["open"] + .4, "d01"),
    (START["open"] + 4.9, "d02"),                 # after the noise outside
    (START["old:Dome"] + .2, "d03"),
    (START["FarCrawler"] + .7, "d04"),
    (START["Jam"] + .6, "d05"),
    (START["Doors"] + .9, "d06"),
    (START["old:Helicopter"] + .2, "d07"),
    (START["DogsDolly"] + .7, "d08"),
    (START["DogFace"] + .5, "d09"),
    (START["Flicker"] + .7, "d10"),
    (START["Basement"] + .7, "d11"),
    (START["DockHorde"] + .5, "d12"),
    (START["Lunge"] + .2, "d13"),
    (START["BlastOrbit"] + .45, "d14"),
    (START["silence"] + 1.2, "d15"),
    (START["LightsOn"] + 1.5, "d16"),
    (START["DomeNight"] + 2.3, "d17"),
    (START["reply"] + .9, "r01"),
]
# Subtitles, as a film's SDH track: each line broken where he pauses (timed from the words themselves), a
# [speaker] where it is not obvious, italics for voices off screen, the sounds that matter in brackets.
CAPTIONS = {
    "d01": ["[man whispering into radio]\n<i>Day 41. Same channel.</i>"],
    "d02": ["<i>If anyone's out there...\nanswer me.</i>"],
    "d03": ["<i>Forty-one days ago...</i>", "<i>the worst thing on this campus\nwas a deadline.</i>"],
    "d04": ["<i>Nobody noticed. Not at first.</i>"],
    "d05": ["<i>They told us to wait for the buses.</i>"],
    "d06": ["<i>We waited.</i>"],
    "d07": ["<i>The last helicopter...\ndidn't even slow down.</i>"],
    "d08": ["<i>I'm not alone.</i>", "<i>Not completely.</i>"],
    "d09": ["<i>They hear them first. Every time.</i>"],
    "d10": ["<i>They don't sleep. They wait.</i>"],
    "d11": ["<i>They're in the walls...</i>", "<i>I can hear them breathing.</i>"],
    "d12": ["<i>At night...\nthey come up out of the river.</i>"],
    "d13": ["<i>There's too many...\nthere's too many of them!</i>"],
    "d14": ["<i>Run!</i>"],
    "d15": ["<i>I've done the math...</i>", "<i>I'm not going to make it.</i>"],
    "d16": ["<i>So every night...</i>", "<i>I turn the lights on.</i>"],
    "d17": ["<i>Not for me.\nFor whoever comes next.</i>"],
    "r01": ["[voice over radio]\n<i>We see your light... we're coming.</i>"],
}
# Sounds and other voices: (section, from, to, text). Clipped so they never sit on top of dialogue.
SOUND_CAPTIONS = [
    ("day1", .1, 2.4, "[soft piano music]"),
    ("Leaves", .4, 2.2, "[wind gusting]"),
    ("Leaves", 2.3, 4.0, "[music turns ominous]"),
    ("TreePeek", .8, 3.0, "[guttural moaning]"),
    ("LightsOut", .1, 1.6, "[electricity humming]"),
    ("LightsOut", 2.0, 3.2, "[lights clunking off]"),
    ("LightsOut", 3.25, 4.4, "[people screaming]"),
    ("Breakout", .15, 2.5, "[police radio] <i>Shots fired! Need backup!</i>"),
    ("Burning", .2, 2.4, "[fire crackling]"),
    ("old:Fetch", -.2, 1.5, "[dog panting]"),
    ("day41", .05, 1.45, "[deep boom]"),
    ("Doorway", 1.6, 3.4, "[raspy growling]"),
    ("Husky", .05, 1.6, "[dog snarling]"),
    ("DockHorde", 2.9, 5.2, "[water splashing]"),
    ("Pistol", 0, 1.3, "[gunshots]"),
    ("DogsAttack", 0, 1.5, "[dogs barking]"),
    ("BlastOrbit", 1.1, 3.3, "[explosion]"),
    ("Bridge", 0, 1.6, "[gunfire]"),
    ("Sting", .05, 1.4, "[inhuman shriek]"),
    ("silence", .2, 1.1, "[silence]"),
    ("LightsOn", .7, 1.9, "[floodlights clunking on]"),
    ("title", .1, 2.0, "[music swells]"),
    ("reply", .25, .85, "[radio squelch]"),
    ("reply", 3.7, 5.0, "[raspy breathing]"),
]


def _plain(t):
    import re
    return re.sub(r"\[[^]]*\]|<[^>]+>", " ", t)


def word_times(name):
    """Whisper word timings of a narration file (seconds into the file), cached beside it."""
    path = VOICE / (name + ".wav")
    cache_path = VOICE / "words.json"
    cache = json.loads(cache_path.read_text()) if cache_path.exists() else {}
    key = f"{name}:{int(path.stat().st_mtime)}"
    if key not in cache:
        import narrator_dia as nd
        w = nd.transcribe(path, {})
        cache[key] = [[t, s0, s1] for t, s0, s1 in nd.whisper_tokens(w["chunks"])]
        cache_path.write_text(json.dumps(cache, indent=1))
    return cache[key]


def captions(starts, ends):
    """Subtitle events (start, end, text) for the lines in LINES. starts/ends: name -> absolute speech span;
    the raw file's time 0 sits at starts[name][1]."""
    import narrator_dia as nd
    events = []
    for when, name in LINES:
        chunks = CAPTIONS.get(name)
        if not chunks or name not in starts:
            continue
        s0, base, s1 = starts[name][0], starts[name][1], ends[name]
        counts = [len(nd.script_tokens(_plain(c))) for c in chunks]
        want = [t for c in chunks for t in nd.script_tokens(_plain(c))]
        toks = word_times(name)
        i = nd.find_seq([tuple(t) for t in toks], want)
        if i < 0 and len(toks) == len(want):
            i = 0                                   # same words, misheard ("I don't sleep"): keep their timing
        k = 0
        for c, n in zip(chunks, counts):
            if i >= 0:
                a, b = base + toks[i + k][1], base + toks[i + k + n - 1][2]
            else:                                   # no timing: share the line by length
                a = s0 + (s1 - s0) * k / len(want)
                b = s0 + (s1 - s0) * (k + n) / len(want)
            events.append([a - .04, b + .35, c])
            k += n
    for sec, a, b, text in SOUND_CAPTIONS:
        events.append([START[sec] + a, START[sec] + b, text, "cue"])
    events.sort(key=lambda e: e[0])
    out = []
    for e in events:
        # A sound caption gives way to dialogue; dialogue holds at least long enough to read.
        if out and e[0] < out[-1][1] + .07:
            if len(e) > 3:
                e[0] = out[-1][1] + .07
            elif len(out[-1]) > 3:
                out[-1][1] = e[0] - .07
            else:
                out[-1][1] = max(out[-1][0] + .5, e[0] - .07)
        if len(e) > 3 and e[1] - e[0] < .7:
            continue
        if out and len(out[-1]) > 3 and out[-1][1] - out[-1][0] < .7:
            out.pop()
        out.append(e)
    for j, e in enumerate(out):
        need = .6 + len(_plain(e[2])) / 17
        nxt = out[j + 1][0] - .07 if j + 1 < len(out) else TOTAL
        e[1] = min(max(e[1], e[0] + need), nxt, TOTAL)
    return [(a, b, t) for a, b, t, *_ in out if b - a > .3]


# A real breath before each model line (Sonniss panting, sliced by Tools/narrator.py), by delivery.
BREATH = {"n01": "shaky", "n02": "soft", "n03": "slow", "n04": "catch", "n05": "shaky", "n06": "quick",
          "n07": "shaky", "n08": "gasp", "n09": "sob", "n10": "slow", "n11": "shaky"}


def load_cue():
    """Take name (with its source prefix) -> (first frame, frame count, source prefix)."""
    cues = {}
    for prefix, (_, cue, _) in SOURCES.items():
        for line in cue.read_text().split("\n"):
            if line.strip():
                n, a, c = line.split()
                cues[prefix + n] = (int(a), int(c), prefix)
    return cues


def load_events():
    """Source prefix -> {frame: [(event, gain, pitch, distance, pan)]}: every sound the game made in the render."""
    out = {}
    for prefix, (_, _, path) in SOURCES.items():
        ev = out.setdefault(prefix, {})
        if not path.exists():
            continue
        frame_of = {}
        lines = [l.split() for l in path.read_text().splitlines() if l.strip()]
        for q in lines:
            if q[1] == "@frame":
                frame_of[int(q[0])] = int(q[2])
        for q in lines:
            if q[1] != "@frame" and int(q[0]) in frame_of:
                ev.setdefault(frame_of[int(q[0])], []).append((q[1], float(q[2]), float(q[3]), float(q[4]), float(q[5])))
    return out


def timeline(cues):
    """Per output frame: (kind, take frame index or None, segment index, frame within segment, segment frames, source)."""
    out = []
    for si, (name, a, dur, o) in enumerate(CUT):
        n = int(round(dur * FPS))
        for j in range(n):
            if name in cues:
                first, count, prefix = cues[name]
                out.append(("shot", min(first + count - 1, first + int(round(a * FPS)) + j), si, j, n, prefix))
            else:
                out.append((name, None, si, j, n, None))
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


_GRAND = {}


def grand(key, vel, rng, dur=7.0):
    """A mellow grand piano note (cached per key and touch): two or three detuned strings per note with
    stiff-string inharmonicity, a hammer struck an eighth of the way along (soft touch = darker), a felt
    low-pass, two-stage decay (prompt sound, then the long aftersound), and the hammer's thump."""
    layer = int(round(vel * 4))
    k = (key, layer, dur)
    if k not in _GRAND:
        v = layer / 4
        f0 = 440 * 2 ** ((key - 69) / 12)
        n = int(dur * RATE)
        t = np.arange(n) / RATE
        B = 1.2e-4 * 2 ** ((key - 60) / 14)
        strings = 3 if key >= 46 else 2 if key >= 32 else 1
        cut = 900 + 2600 * v                              # felt: soft touch is dark
        x = np.zeros(n)
        r = np.random.default_rng(key * 7 + layer)
        for st in range(strings):
            det = 2 ** ((st - (strings - 1) / 2) * r.uniform(.5, 1.1) / 1200)
            for h in range(1, 30):
                fh = f0 * h * np.sqrt(1 + B * h * h) * det
                if fh > 9000:
                    break
                amp = abs(np.sin(np.pi * h / 8)) / h ** (1.25 - .45 * v) * np.exp(-(fh / cut) ** 1.4)
                if amp < 2e-4:
                    continue
                fast = (1.6 + fh / 700) * (.55 + key / 110)
                slow = (.22 + fh / 4200) * (.45 + key / 140)
                env = .62 * np.exp(-fast * t) + .38 * np.exp(-slow * t)
                x += amp * env * np.sin(2 * np.pi * fh * t + r.uniform(0, 6.28))
        x /= strings
        thump = signal.sosfilt(signal.butter(2, 600 + 900 * v, fs=RATE, output="sos"), r.normal(size=n)) * np.exp(-t * 70)
        x += thump * (.05 + .08 * v) * np.max(np.abs(x)) / max(1e-6, np.max(np.abs(thump)))
        x *= np.minimum(t / .003, 1) * np.clip((dur - t) / .6, 0, 1)
        _GRAND[k] = (x / max(1e-6, np.max(np.abs(x))) * (.35 + .65 * v)).astype(np.float32)
    return _GRAND[k]


def chord(bus, at, keys, vel, rng, roll=.045, gain=.075, dur=7.0):
    """Roll a chord from the bass up on the grand, a little uneven, as a player would; low notes left."""
    for i, key in enumerate(sorted(keys)):
        dv = float(np.clip(vel * rng.uniform(.88, 1.06) * (1.08 if i == len(keys) - 1 else 1), .1, 1))
        add(bus, at + i * roll * rng.uniform(.6, 1.3), np.stack([grand(key, dv, rng, dur)] * 2, 1), gain,
            float(np.clip((key - 57) / 40, -.45, .45)))


def drum(kind, rng):
    """Trailer percussion: 'big' (a huge low drum), 'taiko', 'tom': a pitch-swept membrane, skin noise, drive."""
    f0, f1, dec, lp, skin, length = {"big": (78, 33, 3.6, 700, .35, 2.2), "taiko": (105, 52, 6.5, 1000, .3, 1.3),
                                     "tom": (190, 98, 10, 2200, .28, .7)}[kind]
    t = np.arange(int(length * RATE)) / RATE
    f = f1 + (f0 - f1) * np.exp(-t * 26)
    ph = 2 * np.pi * np.cumsum(f) / RATE
    body = np.sin(ph) * np.exp(-t * dec) + .3 * np.sin(1.59 * ph) * np.exp(-t * dec * 1.8)
    noise = signal.sosfilt(signal.butter(2, lp, fs=RATE, output="sos"), rng.normal(size=len(t)))
    x = body + noise / np.max(np.abs(noise)) * skin * np.exp(-t * 48)
    x = np.tanh(x * 1.6) * np.minimum(1, t / .0015)
    return (x / np.max(np.abs(x))).astype(np.float32)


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


def radio(x, rng, level=.23):                     # +1.7 dB on the user's ask
    """A police handset across the room: key-up burst, narrow nasal band, hard levelling and clipping,
    8 kHz codec grit, carrier hiss and crackle while keyed, a squelch tail cut dead. Quiet (peak `level`).
    Returns (mono audio, seconds added before the voice)."""
    sr = RATE
    bp = lambda lo, hi, order=4: signal.butter(order, [lo, hi], fs=sr, btype="bandpass", output="sos")
    # Radio AGC: level the words to a constant loudness, without lifting the silences.
    env = np.sqrt(np.maximum(signal.sosfilt(signal.butter(2, 18, fs=sr, output="sos"), x ** 2), 1e-12))
    v = x / np.maximum(env, np.max(env) * .18)
    v = signal.sosfilt(bp(450, 2700), v)
    v = v + signal.sosfilt(bp(1300, 2000, 2), v) * 1.3                # the nasal speaker cone
    v = np.tanh(v * 4.5 / max(1e-6, np.max(np.abs(v))))               # driven into clipping
    hold = sr // 8000                                                 # cheap digital channel
    v = np.repeat(v[::hold], hold)[:len(v)]
    v = signal.sosfilt(signal.butter(4, 3300, fs=sr, output="sos"), v)
    v /= max(1e-6, np.max(np.abs(v)))
    pre, tail = int(.16 * sr), int(.24 * sr)
    n = pre + len(v) + tail
    out = np.zeros(n, np.float32)
    out[pre:pre + len(v)] = v
    # Carrier hiss with a slow flutter, and crackle, for as long as the key is down.
    hiss = signal.sosfilt(bp(600, 5200, 2), rng.normal(size=n))
    hiss = hiss / np.std(hiss) * .07 * (1 + .35 * np.sin(np.arange(n) / sr * 2 * np.pi * 3.1))
    crack = np.zeros(n)
    for k in rng.integers(0, n, int(n / sr * 30)):
        crack[k] = rng.uniform(-1, 1) * rng.uniform(.2, .7)
    crack = signal.sosfilt(bp(900, 4500, 2), crack) * 3
    keyed = hiss + crack
    burst = signal.sosfilt(bp(500, 4500, 2), rng.normal(size=int(.07 * sr)))       # key-up: the channel opens
    burst = burst / np.max(np.abs(burst)) * .5 * np.linspace(1, .2, len(burst))
    keyed[int(.03 * sr):int(.03 * sr) + len(burst)] += burst
    sq = signal.sosfilt(bp(400, 6000, 2), rng.normal(size=int(.2 * sr)))            # squelch tail, then dead air
    sq = sq / np.max(np.abs(sq)) * .55 * np.linspace(.5, 1, len(sq))
    keyed[n - tail:n - tail + len(sq)] += sq
    keyed[:int(.03 * sr)] = 0
    keyed[n - tail + len(sq):] = 0
    out = np.tanh((out + keyed) * 1.2)
    out = signal.sosfilt(signal.butter(2, 250, fs=sr, btype="highpass", output="sos"), out)
    return (out / max(1e-6, np.max(np.abs(out))) * level).astype(np.float32), pre / sr


def peq(f0, db, q):
    """RBJ peaking EQ as one second-order section."""
    a = 10 ** (db / 40)
    w = 2 * np.pi * f0 / RATE
    al = np.sin(w) / (2 * q)
    b0, b1, b2 = 1 + al * a, -2 * np.cos(w), 1 - al * a
    a0, a1, a2 = 1 + al / a, -2 * np.cos(w), 1 - al / a
    return np.array([[b0 / a0, b1 / a0, b2 / a0, 1, a1 / a0, a2 / a0]])


def clarify(x):
    """Clean and open up a Dia line: rumble out; a spectral gate against the floor between words (minimum
    statistics, smoothed so it never warbles); less box at 300 Hz, presence at 3.5 kHz, the codec fizz round
    10 kHz pulled down and the top rolled off; a light de-esser."""
    x = signal.sosfilt(signal.butter(2, 80, fs=RATE, btype="highpass", output="sos"), x)
    f, _, Z = signal.stft(x, RATE, nperseg=2048, noverlap=1536)
    P = np.abs(Z) ** 2
    noise = np.percentile(P, 10, axis=1, keepdims=True) + 1e-14
    over = np.where(f[:, None] > 6000, 3.0, 1.6)
    G = np.maximum(1 - over * noise / np.maximum(P, 1e-14), .2)
    G = signal.convolve2d(G, np.ones((3, 5)) / 15, mode="same", boundary="symm")
    _, y = signal.istft(Z * G, RATE, nperseg=2048, noverlap=1536)
    y = y[:len(x)]
    for sos in (peq(300, -3, 1.0), peq(3500, 4, .9), peq(10000, -6, 1.2),
                signal.butter(2, 14000, fs=RATE, output="sos")):
        y = signal.sosfilt(sos, y)
    # De-ess: when 5-9 kHz jumps above the rest of the voice, take that band down (up to 6 dB).
    hi = signal.sosfiltfilt(signal.butter(2, [5000, 9000], fs=RATE, btype="bandpass", output="sos"), y)
    smooth = lambda v: np.sqrt(np.convolve(v ** 2, np.ones(240) / 240, mode="same") + 1e-12)
    ratio = smooth(hi) / (smooth(y) + 1e-9)
    cut = np.clip((ratio - .35) / .35, 0, 1) * .5
    y = y - hi * cut
    return (y / max(1e-6, np.max(np.abs(y))) * np.max(np.abs(x))).astype(np.float32)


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
    if not name.startswith("r"):
        x = clarify(x)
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
    tone = tone / np.std(tone) * 10 ** (-68 / 20)
    fade = np.minimum(1, np.minimum(np.arange(len(x)), np.arange(len(x))[::-1]) / (.25 * RATE))
    y = x + tone * fade
    if name.startswith("r"):
        y, lead = radio(x, np.random.default_rng(41))
        onset += lead
        st = np.stack([y, y * .78], 1).astype(np.float32)          # the handset sits off to one side
        wet = reverb(y, .7, 11)[:len(y)] * .16                      # heard in the room, not in the ear
        return st + wet, onset
    st = np.stack([y, y], 1).astype(np.float32)
    wet = reverb(y, .9, 11)[:len(y)] * .045
    return st + wet, onset


def soundtrack(cues, events):
    global LINES
    # Lines the current voice set does not have yet (e.g. a new line) are left out of a preview mix.
    LINES = [(w, n) for w, n in LINES if (VOICE / (n + ".wav")).exists()]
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
    T_end = TOTAL

    def tick_track(times, gain):
        """A wristwatch: a dry tick and a slightly lower tock, alternating."""
        for k, at in enumerate(times):
            u = np.arange(int(.03 * RATE)) / RATE
            f = 3300 if k % 2 == 0 else 2700
            x = (np.sin(2 * np.pi * f * u) * np.exp(-u * 260) + .6 * rng.normal(size=len(u)) * np.exp(-u * 900)) * .5
            add(mix, at, np.stack([x, x], 1).astype(np.float32), gain, .25)

    def ticks(a, b, rate0, rate1=None):
        """Tick times from a to b, the rate easing from rate0 to rate1 per second."""
        rate1 = rate0 if rate1 is None else rate1
        out, t = [], a
        while t < b:
            out.append(t)
            r = rate0 + (rate1 - rate0) * (t - a) / max(.001, b - a)
            t += 1 / r
        return out

    def heartbeat(a, b, bpm0, bpm1, gain):
        t = a
        while t < b:
            for dt, g in ((0, 1), (.17, .7)):
                u = np.arange(int(.25 * RATE)) / RATE
                x = np.sin(2 * np.pi * (48 * u + 6 * (1 - np.exp(-30 * u)))) * np.exp(-u * 18) * g
                add(mix, t + dt, np.stack([x, x], 1).astype(np.float32), gain)
            bpm = bpm0 + (bpm1 - bpm0) * (t - a) / max(.001, b - a)
            t += 60 / bpm

    def shepard(a, b, gain):
        """An endlessly rising tone: octave-spaced partials gliding up under a fixed bell-shaped envelope."""
        n = int((b - a) * RATE)
        t = np.arange(n) / RATE
        y = np.zeros(n)
        cycle = 4.0
        for k in range(7):
            pos = (k + t / cycle) % 7                         # octave position, 0..7
            f = 55 * 2 ** pos
            phase = 2 * np.pi * np.cumsum(f) / RATE
            env = np.exp(-.5 * ((pos - 3.5) / 1.3) ** 2)
            y += np.sin(phase) * env
        y *= np.minimum(1, t / 1.5) * np.minimum(1, (t[::-1]) / .05)
        y = y / np.max(np.abs(y))
        add(music, a, np.stack([y, y], 1).astype(np.float32), gain)

    # ---- the clock and the heart
    tick_track(ticks(S0["open"] + .2, S0["open"] + 4.3, 1.0), .05)                  # stops: a sound nearby
    tick_track(ticks(S0["old:Pavilion"], S0["Leaves"] + 1.9, 1.0), .035)          # Day 1; stops dead at the blood
    tick_track(ticks(S0["FarCrawler"] + .4, S0["LightsOut"], 1.2, 1.6), .04)
    tick_track(ticks(S0["LightsOut"], S0["slam1"], 1.6, 4.0), .05)                # racing into the breakout
    tick_track(ticks(S0["Jam"], S0["DogsDolly"], 1.0), .03)
    heartbeat(S0["Flicker"], S0["Lunge"], 62, 104, .22)
    tick_track(ticks(S0["Lunge"], S0["Sting"], 4.0, 6.0), .045)
    shepard(S0["Crawler"] - 1.0, S0["Sting"] + .05, .2)

    # ---- beds: the place you are in
    fx(S0["open"], "static", 3.4, 8.4, .05, fade=.25)                                   # the radio, in the dark
    fx(S0["open"] + .4, "pant", .3, 7.4, .04, .9, .1)                                    # his breathing, close
    fx(S0["open"] + 4.35, "metal", 40.04, 1.0, .1, .7, .6)                                # something outside
    fx(S0["old:Pavilion"] - .3, "lake", 2, S0["old:Dome"] - S0["old:Pavilion"] + .5, .2, fade=1.)
    fx(S0["old:Pavilion"], "dawn", 4, S0["FarCrawler"] - S0["old:Pavilion"], .13, fade=1.2)
    fx(S0["old:Dome"] - .2, "trees", 30, S0["Leaves"] - S0["old:Dome"] + .4, .08, fade=.6)
    fx(S0["old:Boathouse"] - .1, "lake", 9, S0["Leaves"] - S0["old:Boathouse"] + .2, .16, fade=.4)
    fx(S0["Leaves"] + .4, "gust", 0, 3.4, .32, fade=.4)
    fx(S0["Leaves"], "trees", 50, 3.6, .1, fade=.3)
    fx(S0["FarCrawler"], "wind", 12, S0["LightsOut"] - S0["FarCrawler"], .08, fade=1.)
    L0 = S0["LightsOut"]
    fx(L0, "hum", 2, 1.9, .14, fade=.2)
    fx(L0 + 1.45, "buzz", 0, .9, .16, fade=.05)
    fx(L0 + 1.55, "glitch", 0, 1.2, .3)
    for k, d in enumerate([2.05, 2.3, 2.5, 2.75, 2.95, 3.2]):
        fx(L0 + d, "switch", 0, .25, .18 - .015 * k, .7 + .05 * k, (-1) ** k * .4)
    fx(L0 + 1.9, "screams", 4, 4.6, .22, .92, -.3, fade=.6)
    fx(L0 + 2.6, "tannoy", 0, 2.4, .05, .9, .5, fade=.4)
    fx(L0 + 3.0, "crying", 0, 2.0, .07, 1, .3, fade=.3)
    B0 = S0["Breakout"]
    fx(B0 - .2, "firefight", 6, 3.4, .22, fade=.3)
    fx(B0 + .1, "backup", 0, 2.6, .22, 1, -.5, fade=.05)
    fx(B0 + .8, "slowwhoosh", 0, 1.4, .3, .8)
    fx(S0["Jam"] - .1, "wind", 12, S0["DogsDolly"] - S0["Jam"] + .3, .12, fade=.6)
    fx(S0["Jam"], "burn", 1, S0["old:Helicopter"] - S0["Jam"], .11, fade=.5)
    fx(S0["old:Helicopter"], "@Rotor", 0, 2.6, .35, fade=.3)
    fx(S0["Burning"], "fire", 3, S0["DogsDolly"] - S0["Burning"] + .1, .2, fade=.15)
    fx(S0["DogsDolly"], "trees", 50, S0["day41"] - S0["DogsDolly"], .06, fade=.6)
    fx(S0["DogsDolly"] + .3, "pant", .38, 2.0, .07, 1.05, .25)
    fx(S0["Flicker"], "hum", 5, 3.4, .1, fade=.2)
    for d in (.5, 1.25, 1.9, 2.8):
        fx(S0["Flicker"] + d, "buzz", d, .35, .13, 1.0 + .1 * d, fade=.03)
    fx(S0["Basement"] - .1, "rumble", 2, S0["Doorway"] - S0["Basement"] + .3, .17, .8, fade=.4)
    fx(S0["Basement"], "rattle", 3, S0["Doorway"] - S0["Basement"], .05, .7, -.3, fade=.6)
    fx(S0["Doorway"] - .1, "storm", 2, S0["Husky"] - S0["Doorway"] + .3, .045, fade=.4)
    fx(S0["Husky"], "fire", 20, S0["DockHorde"] - S0["Husky"], .1, fade=.3)
    fx(S0["DockHorde"] - .2, "lake", 7, S0["Lunge"] - S0["DockHorde"] + .2, .2, fade=.4)
    fx(S0["DockHorde"], "@Flare", 0, None, .18)
    fx(S0["Crawler"], "@Flare", 0, None, .22)
    fx(S0["LightsOn"], "wind", 60, S0["title"] - S0["LightsOn"], .07, fade=1.2)
    # The answer, over black: static, the voice (in the line list), then a breath right at the mic.
    fx(S0["reply"] + .2, "static", 1.7, 3.2, .06, fade=.2)
    fx(S0["reply"] + 3.75, "exhale", .01, .6, .3, .62, .05)
    fx(S0["reply"] + 3.8, "gurgle", .04, .9, .12, .55)
    # ---- the game's own sounds, on the frames they happened
    t = 0.
    last = {}
    for si, (name, a, dur, o) in enumerate(CUT):
        eg = o.get("events", 0)
        if name in cues and eg > 0:
            first, count, prefix = cues[name]
            for j in range(int(round(dur * FPS))):
                f = min(first + count - 1, first + int(round(a * FPS)) + j)
                for ev, gain, pitch, dist, pan in events.get(prefix, {}).get(f, []):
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
    for ff in ("ff1", "ff2", "ff3"):                                                     # the flash-forwards
        fx(S0[ff] - .01, "boom2", .1, .9, .4, .8, fade=.02)
        fx(S0[ff], "glitch", 0, .4, .18, 1.2)
    fx(S0["day41"] + .05, "boom1", .19, 2.4, .45, .85, fade=.05)                        # Day 1 opens on the piano
    fx(S0["Leaves"] + 2.3, "eerie", 0, 2.4, .3, fade=.2)                                 # the blood
    fx(S0["FarCrawler"] + 1.0, "gurgle", .5, 2.0, .07, .7, -.3)
    fx(S0["TreePeek"] + .9, "moan", .47, 2.0, .14, .72, .2)
    fx(S0["old:Shamblers"] + .1, "growl", .28, 1.0, .12, .9)
    fx(S0["slam1"], "hit", 0, 1.2, .4)
    fx(S0["old:DockDogs"] + .1, "pant", .38, 1.2, .1, 1.05, .2)
    fx(S0["old:Fetch"] + .2, "dogmove", .4, .9, .08, 1, -.2)
    fx(S0["DogFace"] + 1.4, "growl", .28, 1.2, .12, 1.2, -.2)
    fx(S0["Flicker"] + 2.0, "moan", .47, 1.6, .1, .68, -.1)
    fx(S0["Basement"] + 2.6, "metal", 40.02, 1.6, .09, .82, .45)
    fx(S0["Doorway"] + .6, "gurgle", .04, 1.5, .1, .7, -.2)
    fx(S0["Doorway"] + 2.2, "moan", .47, 2.0, .12, .72, .1)
    fx(S0["Husky"] + .1, "growl", 1.7, 1.6, .24, 1.05, .25)
    fx(S0["DockHorde"] + 1.0, "gurgle", .5, 1.8, .14, .78, .3)
    fx(S0["Crawler"] + .3, "tremble", .2, 1.6, .12, .8)
    fx(S0["Lunge"] + .2, "yell", .12, 1.2, .42, 1.0)
    fx(S0["Lunge"] + 1.2, "slowwhoosh", 0, 1.2, .3, .7)
    fx(S0["old:DogsAttack"] + .2, "growl", .28, 1.0, .3, 1.2, -.2)
    fx(S0["BlastOrbit"] + .3, "slowwhoosh", 0, 3.0, .35, .5, fade=.4)
    fx(S0["BlastOrbit"] + 3.1, "boom3", 0, 1.2, .4, 1.1)
    fx(S0["Sting"] + .05, "yell", .12, .9, .45, 1.06)                                    # the screamer
    fx(S0["Sting"] + .05, "screech", 0, .9, .3, .95)
    fx(S0["Sting"] + .6, "smack", .012, .33, .45, .7)
    # ---- score
    # A mellow grand carries the story. Day 1 is warm D major, coloured with sus4s, 7ths and 9ths, rolled on
    # each picture change; the blood under the leaves turns it minor. The dogs get the relative major. Night is
    # the low drones, braams and the heart, with the D / E-flat / A call low on the piano. When the light comes
    # on, the Day 1 chords return, and the title twists them back to D minor.
    keys_bus = np.zeros_like(music)
    D1 = [  # Day 1
        ("day1", .05, (38, 45, 52, 54, 61, 64), .5),           # Dmaj9
        ("old:Pavilion", 1.3, (35, 42, 57, 62, 64), .46),      # Bm11
        ("old:Charles", 0, (31, 38, 54, 57, 59, 66), .48),     # Gmaj7(add9)
        ("old:Dome", 0, (33, 40, 50, 52, 57, 62), .48),        # Asus4 ...
        ("old:Dome", 1.0, (49, 61), .42),                      # ... and it resolves to A
        ("old:AerialMIT", 0, (42, 50, 57, 61, 66), .47),       # Dmaj7/F#
        ("old:AerialMIT", 1.4, (40, 47, 55, 59, 62, 66), .44), # Em9
        ("old:Boathouse", 0, (31, 38, 57, 59, 66, 69), .47),   # Gmaj9
        ("old:Boathouse", 1.27, (33, 40, 50, 52, 57, 64), .42),  # Asus4, left hanging over the leaves
        # the blood: minor
        ("Leaves", 2.3, (26, 38, 45, 53, 57, 64), .56),        # Dm(add9)
        ("FarCrawler", .3, (34, 41, 57, 62, 65), .4),          # Bbmaj7
        ("TreePeek", 0, (31, 38, 58, 62, 65, 69), .38),        # Gm9
        ("old:Shamblers", 0, (33, 40, 55, 62, 64), .42),       # A7sus4, dies with the lights
        # the buses, the helicopter: low and sparse
        ("Jam", .3, (26, 38, 53, 57, 64), .34),                # Dm(add9)
        ("Doors", .4, (34, 41, 57, 62, 64), .33),              # Bbmaj7(#11)
        ("old:Helicopter", .2, (31, 43, 57, 58, 62), .33),     # Gm(add9)
        ("Burning", .2, (33, 45, 50, 52, 57), .32),            # Asus4
        # the dogs: the relative major
        ("DogsDolly", .1, (29, 41, 52, 55, 57, 60), .42),      # Fmaj9
        ("old:DockDogs", 0, (34, 41, 57, 62, 65), .4),         # Bbmaj7
        ("old:DogsRun", .2, (36, 43, 50, 55, 60, 62), .4),     # Csus2
        ("DogFace", .3, (33, 40, 55, 60, 64), .38),            # Am7
        ("old:Fetch", 0, (26, 38, 53, 57, 64), .36),           # Dm(add9)
        # the light comes on: Day 1 again
        ("LightsOn", .8, (38, 45, 52, 54, 61, 64), .45),       # Dmaj9
        ("LightsOn", 3.3, (35, 42, 57, 62, 64), .42),          # Bm11
        ("DomeNight", .3, (31, 38, 54, 57, 59, 66), .45),      # Gmaj7(add9)
        ("DomeNight", 2.8, (33, 40, 50, 52, 57, 62), .45),     # Asus4 ... that never resolves:
        ("title", 0, (26, 38, 45, 53, 57, 64), .62),           # Dm(add9) under the title
    ]
    for sec, dt, notes, vel in D1:
        chord(keys_bus, S0[sec] + dt, notes, vel, rng)
    for sec, dt, key in [("Flicker", .6, 38), ("Basement", .4, 39), ("Doorway", .4, 33), ("DockHorde", .5, 38)]:
        chord(keys_bus, S0[sec] + dt, (key, key + 12), .42, rng, roll=.012, gain=.085)   # the call, low
    for i, key in enumerate([74, 75, 69]):
        chord(keys_bus, S0["title"] + .9 + i * .7, (key,), .38, rng, gain=.05)
    keys_bus += reverb(keys_bus, 2.8, 9)[:len(keys_bus)] * .3
    music += keys_bus
    if "--stems" in sys.argv:                                   # the piano alone, for listening to the score
        with wave.open(str(MIXWAV.with_name("film_piano.wav")), "wb") as w:
            w.setparams((2, 2, RATE, 0, "NONE", ""))
            w.writeframes(np.int16(np.clip(keys_bus / max(1e-6, np.max(np.abs(keys_bus))) * .8, -1, 1) * 32767).tobytes())
    add(music, S0["old:Pavilion"], pad((50, 57, 62, 66), S0["Leaves"] - S0["old:Pavilion"] + 1, rng, .2)[:, None].repeat(2, 1), .022)
    fx(S0["Leaves"] + 1.6, "drone", 0, S0["Lunge"] - S0["Leaves"] - 1.6, .2, .5, fade=2., bus=music)
    add(music, S0["FarCrawler"], pad((38, 45, 50, 57), S0["LightsOut"] - S0["FarCrawler"] + 1, rng)[:, None].repeat(2, 1), .04)
    fx(S0["TreePeek"] + .7, "creep", 0, 4.5, .2, .85, fade=.3, bus=music)
    fx(S0["Breakout"] - .02, "braam1", 0, 3.4, .34, fade=.2, bus=music)
    fx(S0["Breakout"] - .02, "boom2", .1, 1.6, .45, .95, bus=music)
    add(music, S0["Jam"], pad((38, 45, 50, 57), S0["DogsDolly"] - S0["Jam"] + 1, rng)[:, None].repeat(2, 1), .04)
    add(music, S0["DogsDolly"], pad((41, 48, 53, 57), S0["day41"] - S0["DogsDolly"] + .3, rng, .3)[:, None].repeat(2, 1), .03)
    fx(S0["Flicker"] - .1, "lfe", .1, 3.6, .2, .9, fade=.4, bus=music)
    fx(S0["Doorway"] + 1.2, "screechtone", .2, 2.6, .07, .7, .3, fade=.6, bus=music)
    fx(S0["DockHorde"] - .1, "creep", 0, 4.6, .18, .78, fade=.3, bus=music)
    for name, src, g in [("Lunge", "boom2", .5), ("old:DogsAttack", "boom3", .4), ("DogsAttack", "boom1", .45),
                         ("Bridge", "boom2", .5), ("Sting", "boom1", .55)]:
        fx(S0[name] - .02, src, .1, 1.6, g, .95, bus=music)
    fx(S0["Lunge"], "braam1", 0, 3.4, .38, fade=.2, bus=music)
    fx(S0["BlastOrbit"] + .02, "braam2", .2, 2.4, .32, fade=.2, bus=music)
    for k, d in enumerate([.75, 1.25, 1.6, 1.95, 2.3, 2.8, 3.2]):
        fx(S0["LightsOn"] + .1 + d, "thud", .02, .9, .2 - .015 * k, .7 + .04 * k, (-1) ** k * .3)
    add(music, S0["LightsOn"] + .8, pad((38, 50, 57, 62, 66), S0["title"] - S0["LightsOn"] - .5, rng, .3)[:, None].repeat(2, 1), .06)
    fx(S0["title"] - .04, "boom1", .19, 4.2, .6, .88, fade=.05, bus=music)
    fx(S0["title"], "braam2", .1, 3.4, .24, .82, fade=.2, bus=music)

    # ---- percussion: builds, drops and the fight
    def hit(t, kind, gain, pan=0.):
        add(music, t, np.stack([drum(kind, rng)] * 2, 1), gain, pan)

    def swell(t, length, gain, src="hit"):
        """A reversed impact rising into t."""
        fx(t - length, src, 0, length, gain, reverse=True, fade=.02, bus=music)

    def roll(a, b, rate0, rate1, kind, g0, g1):
        """Strokes from a to b, the rate and the force rising."""
        t = a
        while t < b:
            u = (t - a) / max(1e-6, b - a)
            hit(t, kind, g0 + (g1 - g0) * u ** 1.5, (-1) ** int(t * 37) * .2)
            t += 1 / (rate0 + (rate1 - rate0) * u ** 1.3)

    def groove(a, b, bpm, gain):
        """A trailer pattern: big drum on one, taiko answers, toms through the bar."""
        beat = 60 / bpm
        pattern = [(0, "big", 1), (1.5, "taiko", .7), (2, "taiko", .85), (2.75, "tom", .5), (3, "taiko", .7),
                   (3.5, "tom", .55), (3.75, "tom", .6)]
        t = a
        while t < b:
            for off, kind, g in pattern:
                if t + off * beat < b:
                    hit(t + off * beat, kind, gain * g, .25 if kind == "tom" else 0.)
            t += 4 * beat

    for ff in ("ff1", "ff2", "ff3"):
        swell(S0[ff], .55, .16)
    roll(S0["LightsOut"] + 2.2, S0["Breakout"] - .05, 2, 9, "taiko", .1, .34)          # the breakout comes
    swell(S0["Breakout"], 1.8, .3)
    hit(S0["Breakout"], "big", .55)
    fx(S0["Breakout"], "drop", 0, 2.0, .35, bus=music)
    hit(S0["slam1"], "big", .4)
    swell(S0["day41"] + .05, 1.4, .26)
    hit(S0["day41"] + .05, "big", .45)
    roll(S0["DockHorde"] + 1.2, S0["Lunge"] - .05, 1.6, 10, "taiko", .08, .32)          # into the fight
    swell(S0["Lunge"], 1.6, .32)
    hit(S0["Lunge"], "big", .6)
    fx(S0["Lunge"], "drop", 0, 2.0, .38, bus=music)
    groove(S0["Lunge"] + .45, S0["BlastOrbit"] - .05, 128, .32)
    hit(S0["BlastOrbit"] + .1, "big", .6)                                                # the drum goes up
    fx(S0["BlastOrbit"] + .3, "downer", 0, 2.8, .34, fade=.3, bus=music)                # bullet time: it all sinks
    swell(S0["BlastOrbit"] + 3.12, .9, .3)
    hit(S0["BlastOrbit"] + 3.12, "big", .5)
    groove(S0["Bridge"], S0["Sting"] - .5, 150, .36)
    roll(S0["Sting"] - .5, S0["Sting"] - .03, 10, 16, "tom", .2, .4)
    hit(S0["Sting"], "big", .65)
    fx(S0["Sting"], "drop", 0, 1.6, .4, bus=music)
    hit(S0["title"], "big", .55)
    music += reverb(music, 2.2, 5)[:len(music)] * .22
    # The silence is silence: the music stops dead when the picture goes black.
    q = int((S0["silence"] + .12) * RATE)
    music[q:q + int(.2 * RATE)] *= np.linspace(1, 0, int(.2 * RATE), dtype=np.float32)[:, None]
    music[q + int(.2 * RATE):int((S0["LightsOn"] - .1) * RATE)] = 0
    mix += music
    # ---- the voice: everything ducks a little under it
    duck = np.ones(len(mix), np.float32)
    spans, span_end = {}, {}
    meta = json.loads((VOICE / "narration.json").read_text())["lines"]
    voices = {name: voice(name) for _, name in LINES}
    for when, name in LINES:
        info = meta[name]
        v, onset = voices[name]
        s0, s1 = when, when + len(v) / RATE - onset - .3
        lo, hi = int(s0 * RATE), int(s1 * RATE)
        duck[max(0, lo - 4800):hi + 9600] = np.minimum(duck[max(0, lo - 4800):hi + 9600], .5)
        spans[name] = (when, when - info["speech_onset_s"])
        span_end[name] = when + info["speech_end_s"] - info["speech_onset_s"]
    duck = np.convolve(duck, np.ones(4800) / 4800, mode="same").astype(np.float32)
    mix *= duck[:, None]
    words = signal.sosfiltfilt(signal.butter(2, [1000, 5000], fs=RATE, btype="bandpass", output="sos"), mix, axis=0)
    mix -= words * ((1 - duck) / .5 * .45)[:, None]                  # about -5 dB in that band under each line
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
    subs = captions(spans, span_end)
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


def card_frames(text, n):
    """A time card: spaced white capitals on black, in on the hit and out fast."""
    img = Image.new("L", (W, PH))
    d = ImageDraw.Draw(img)
    face = font("BebasNeue-Regular.ttf", int(PH * .13))
    spacing = PH * .03
    widths = [d.textlength(c, font=face) for c in text]
    x = W / 2 - (sum(widths) + spacing * (len(text) - 1)) / 2
    for c, cw in zip(text, widths):
        d.text((x, PH * .5), c, font=face, fill=235, anchor="lm")
        x += cw + spacing
    ink = np.asarray(img, np.float32)
    out = []
    for j in range(n):
        a = min(1, j / 2) * min(1, (n - 1 - j) / 6)
        g = (ink * a).astype(np.uint8)
        out.append(np.stack([g, g, g], -1))
    return out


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
        kind, src, si, j, n, prefix = frames[k]
        name, a, dur, o = CUT[si]
        if kind == "shot":
            img = cv2.imread(str(SOURCES[prefix][0] / f"f_{src:05d}.png"), cv2.IMREAD_COLOR)
            if img is None:
                raise FileNotFoundError(src)
            h, w = img.shape[:2]
            push = o.get("push", 1.0)
            z = 1 + (push - 1) * (j / max(1, n - 1))
            cw, ch = int(w / z), int(w / z / 2.39)
            ch = min(ch, h)
            x0 = (w - cw) // 2
            y0 = int(np.clip(o.get("v", .5) * h - ch / 2, 0, h - ch))
            img = cv2.resize(img[y0:y0 + ch, x0:x0 + cw], (W, PH), interpolation=cv2.INTER_AREA if cw > W else cv2.INTER_CUBIC)
            fi, fo = o.get("fade_in", 0), o.get("fade_out", 0)
            tt = j / FPS
            m = 1.
            if fi: m *= min(1, tt / fi)
            if fo: m *= min(1, (dur - tt) / fo)
            flash = 170 * (1 - j / o["flash"]) if o.get("flash") and j < o["flash"] else 0.
            return ("shot", img, o.get("ev", 0), seeds[k], m, flash)
        if kind in ("title", "card"):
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
        if name == "card":
            titles[si] = card_frames(o["text"], int(round(dur * FPS)))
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
    subs = SRT.exists() and SRT.stat().st_size > 0          # no captions until the voice set has lines
    cmd = [FFMPEG, "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", f"{W}x{H}",
           "-r", str(FPS), "-i", "-", "-i", str(MIXWAV)] + (["-i", str(SRT)] if subs else []) +           ["-map", "0:v", "-map", "1:a"] + (["-map", "2:s"] if subs else []) + video + [
           "-pix_fmt", "yuv420p", "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
           "-c:a", "aac", "-b:a", "320k"] + (["-c:s", "mov_text", "-metadata:s:s:0", "language=eng"] if subs else []) + [
           "-metadata", "title=Last Light", "-movflags", "+faststart", str(OUT)]
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    canvas = np.zeros((H, W, 3), np.uint8)
    burn = burned_subtitles(H - bar - PH) if BURN else None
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
                for kk, g in zip(ks, out):
                    canvas[bar:bar + PH] = g
                    if burn is not None:
                        canvas[bar + PH:] = 0
                        sub = burn(kk / FPS)
                        if sub is not None:
                            canvas[bar + PH:] = sub
                    proc.stdin.write(canvas.tobytes())
                if k0 % 240 == 0:
                    print(f"  frame {k0}/{len(frames)}", flush=True)
    finally:
        proc.stdin.close()
        if proc.wait():
            raise RuntimeError("encode failed")


def burned_subtitles(height):
    """Subtitles drawn into the black bar under the scope picture: white, italics as in the SRT."""
    import re
    from PIL import ImageFont
    size = round(height * .25)
    def face(italic):
        for n in (("ariali.ttf", "DejaVuSans-Oblique.ttf") if italic else ("arial.ttf", "DejaVuSans.ttf")):
            try:
                return ImageFont.truetype(n, size)
            except OSError:
                pass
        return ImageFont.load_default()
    faces = {False: face(False), True: face(True)}
    events = []
    for block in SRT.read_text(encoding="utf-8").strip().split("\n\n"):
        rows = block.splitlines()
        a, b = [sum(float(x) * m for x, m in zip(re.split("[:,]", t.strip())[:3], (3600, 60, 1))) +
                int(t.strip()[-3:]) / 1000 for t in rows[1].split("-->")]
        events.append((a, b, "\n".join(rows[2:])))
    cache = {}
    def draw(text):
        img = Image.new("L", (W, height))
        d = ImageDraw.Draw(img)
        lines = text.split("\n")
        step = size * 1.28
        y = (height - step * len(lines)) / 2 + size * .08
        italic = False
        for line in lines:
            runs, pos = [], 0
            for m in re.finditer(r"</?i>", line):
                runs.append((line[pos:m.start()], italic)); italic = m.group() == "<i>"; pos = m.end()
            runs.append((line[pos:], italic))
            runs = [(t, it) for t, it in runs if t]
            width = sum(d.textlength(t, font=faces[it]) for t, it in runs)
            x = (W - width) / 2
            for t, it in runs:
                d.text((x, y), t, font=faces[it], fill=236)
                x += d.textlength(t, font=faces[it])
            y += step
        g = np.asarray(img)
        return np.repeat(g[:, :, None], 3, 2)
    def at(t):
        for a, b, text in events:
            if a <= t < b:
                if text not in cache:
                    cache[text] = draw(text)
                return cache[text]
        return None
    return at


if __name__ == "__main__":
    cues = load_cue()
    missing = [c[0] for c in CUT if c[0] not in ("black", "title", "card") and c[0] not in cues]
    if missing:
        raise SystemExit(f"takes missing from {TAKES}: {missing}")
    soundtrack(cues, load_events())
    if "--remux" in sys.argv and OUT.exists():
        # Sound-only revision: the new mix and captions into the existing cut, picture copied untouched.
        subs = SRT.exists() and SRT.stat().st_size > 0
        tmp = OUT.with_name(OUT.stem + ".remux.mp4")
        subprocess.run([FFMPEG, "-loglevel", "error", "-y", "-i", str(OUT), "-i", str(MIXWAV)] + (["-i", str(SRT)] if subs else []) +
                       ["-map", "0:v", "-map", "1:a"] + (["-map", "2:s"] if subs else []) + ["-c:v", "copy", "-c:a", "aac", "-b:a", "320k"] +
                       (["-c:s", "mov_text", "-metadata:s:s:0", "language=eng"] if subs else []) +
                       ["-metadata", "title=Last Light", "-movflags", "+faststart", str(tmp)], check=True)
        tmp.replace(OUT)
        print("remuxed", OUT)
    elif "--audio" not in sys.argv:
        picture(cues)
        print("wrote", OUT)
