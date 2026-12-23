"""Day One: temporary voices (stock Kokoro), the shapes their mouths make, the park, the panic and two score cues.
1. python Tools/day_audio.py      writes Saved/DayAudio/*.wav and Content/Data/Mouths.bin
2. UnrealEditor-Cmd LastLight.uproject -run=pythonscript -script=Tools/day_audio.py   imports them
Voices and score go to /Game/Audio/Story. Anything cut from the licensed Sonniss recordings goes to /Game/Audio/Field,
which is not in the repository. Every voice is synthetic."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "Saved/DayAudio"
LOOPS = {"Park", "Chatter"}
FIELD = {"Park", "Panic", "DoorShut"}
# clip: voice, speed, phrases (spoken apart, so the pauses are real)
LINES = {
    "s01": ("af_sarah", 1.0, ["I have an exam at two.", "I have opened the book."]),
    "s02": ("am_liam", 1.02, ["Which page?"]),
    "s01b": ("af_sarah", 1.05, ["I said I'd opened it."]),
    "s03": ("am_echo", 1.03, ["No, Mum, I'm eating.", "I'm eating outside.", "It's beautiful. You'd love it."]),
    "s04": ("af_jessica", 1.02, ["If I get the extension, I'll sleep.", "If I don't get it, I'll also sleep."]),
    "eli10": ("am_puck", 1.04, ["Two midterms and a problem set.", "Same day.", "That's not a schedule. That's a threat."]),
    "jo20": ("af_heart", 1.02, ["You've had three weeks."]),
    "eli11": ("am_puck", 1.04, ["I've had three weeks of other deadlines."]),
    "n02": ("af_nova", .94, ["I made mine.", "Nine o'clock.", "One minute to spare."]),
    "jo21": ("af_heart", 1.0, ["What did you do to your hand?"]),
    "n03": ("af_nova", .88, ["Needle.", "It's nothing.", "Is it bright?", "It's really bright."]),
    "jo22": ("af_heart", 1.02, ["Nina.", "You're boiling."]),
    "n04": ("af_nova", .78, ["I just need to...", "I just need to finish the..."]),
    "g01": ("am_echo", 1.15, ["Give her room!", "Give her some room!"]),
    "g02": ("af_sarah", 1.18, ["Somebody call someone!"]),
    "w02": ("am_fenrir", 1.16, ["Don't hold her!", "Don't!"]),
    "a01": ("am_onyx", .92, ["Attention, please.", "The six ten bus is on its way.", "Please wait where you are.", "Somebody is coming for you."]),
}


def mix():
    import struct
    import sys
    import wave
    sys.path[:0] = [str(ROOT / "Tools"), str(ROOT / "Saved/VoiceTools")]
    import numpy as np
    from scipy import signal
    from kokoro_onnx import Kokoro
    import film
    R = film.RATE
    OUT.mkdir(exist_ok=True)
    talk = Kokoro(str(ROOT / "Saved/kokoro-v1.0.onnx"), str(ROOT / "Saved/voices-v1.0.bin"))
    gap = lambda s: np.zeros(int(s * R), np.float32)
    rng = np.random.default_rng(5)

    def write(name, x, peak=.8):
        x = np.asarray(x, np.float32)
        x = x[:, None] if x.ndim == 1 else x
        x = x / max(1e-6, np.max(np.abs(x))) * peak
        with wave.open(str(OUT / (name + ".wav")), "wb") as w:
            w.setparams((x.shape[1], 2, R, 0, "NONE", ""))
            w.writeframes((x * 32767).astype("<i2").tobytes())
        print(name, round(len(x) / R, 2), flush=True)

    def say(voice, speed, phrases, pause=.24):
        parts = [gap(.08)]
        for p in phrases:
            x, rate = talk.create(p, voice=voice, speed=speed, lang="en-us")
            parts += [signal.resample_poly(x, R, rate).astype(np.float32), gap(pause)]
        return np.concatenate(parts)

    def mouth(x, fps=50):
        """Three tracks a frame: how far the jaw drops, how wide the lips are drawn, how far they are pushed out."""
        band = lambda lo, hi: signal.sosfiltfilt(signal.butter(2, [lo, hi], fs=R, btype="bandpass", output="sos"), x)
        hop, n = R // fps, len(x) * fps // R
        level = lambda y: np.array([np.sqrt(np.mean(y[max(0, k * hop - hop // 2):k * hop + hop] ** 2) + 1e-12) for k in range(n)])
        full, low, mid, high = level(x), level(band(200, 480)), level(band(560, 1150)), level(band(1900, 3600))
        loud = np.clip(full / np.percentile(full, 92), 0, 1.15)
        open_ = loud ** .8 * np.clip(.35 + 1.1 * mid / (mid + low + 1e-9), 0, 1.1)
        wide = np.clip(loud * 2, 0, 1) * np.clip(2.1 * high / (high + low + mid + 1e-9) - .1, 0, 1)
        pout = np.clip(loud * 2, 0, 1) * np.clip(1.7 * low / (low + mid + 3 * high + 1e-9) - .75, 0, 1)
        k = np.array([.25, .5, .25])
        return np.stack([np.convolve(np.clip(t, 0, 1), k, "same") for t in (open_, wide, pout)], 1)

    shapes = {}
    for name, (voice, speed, phrases) in LINES.items():
        x = say(voice, speed, phrases)
        if name == "a01":            # a horn on a pole, and the front of the building answering it
            y = np.tanh(signal.sosfilt(signal.butter(3, [380, 3600], fs=R, btype="bandpass", output="sos"), x) * 5)
            y = np.concatenate([y, gap(1.6)])
            out = y.copy()
            for at, g in ((.19, .42), (.37, .24), (.71, .12)):
                d = int(at * R)
                out[d:] += signal.sosfilt(signal.butter(2, 1900, fs=R, output="sos"), y[:-d]) * g
            write(name, out, .7)
        else:
            shapes[name] = mouth(x)
            write(name, x)
    with open(ROOT / "Content/Data/Mouths.bin", "wb") as f:
        f.write(struct.pack("<II", 0x31485445, len(shapes)))
        for name, s in shapes.items():
            f.write(name.encode().ljust(8, b"\0") + struct.pack("<I", len(s)) + (s * 255).round().astype(np.uint8).tobytes())
    print("mouths", len(shapes), {k: s.max(0).round(2).tolist() for k, s in shapes.items()})

    # A lawn full of people a little way off: scraps of talk laid over each other until no word is left.
    scraps = ["Did you get the notes from Tuesday?", "I think it's due on Friday.", "No, I'm telling you, it was the other room.", "Are you going tonight?",
              "She said the lab was closed.", "That's what I said!", "I can't believe it's October.", "Wait, who has the ball?", "Two coffees, please.", "It's only ten percent of the grade."]
    voices = ["af_alloy", "af_bella", "af_kore", "af_river", "am_adam", "am_eric", "am_michael", "bf_emma", "bm_lewis", "af_sky"]
    n = 24 * R
    far = np.zeros((n, 2), np.float32)
    for k in range(44):
        x = say(voices[int(rng.integers(10))], float(rng.uniform(.95, 1.15)), [scraps[int(rng.integers(10))]])
        at, pan, g = int(rng.integers(n)), rng.uniform(.15, .85), rng.uniform(.2, .8)
        i = (at + np.arange(len(x))) % n
        far[i, 0] += x * g * (1 - pan)
        far[i, 1] += x * g * pan
    far = signal.sosfiltfilt(signal.butter(2, [180, 2300], fs=R, btype="bandpass", output="sos"), far, axis=0)
    write("Chatter", far, .5)

    source = ROOT / "SourceAssets/Sonniss/GDC2026"

    def take(part, start, seconds):
        path = next(p for p in source.glob("*.wav") if part in p.name)
        with wave.open(str(path)) as w:
            rate, ch, width = w.getframerate(), w.getnchannels(), w.getsampwidth()
            w.setpos(int(start * rate))
            raw = w.readframes(int(seconds * rate))
        if width == 3:
            b = np.frombuffer(raw, np.uint8).reshape(-1, 3)
            x = ((b[:, 0].astype(np.int32) << 8 | b[:, 1].astype(np.int32) << 16 | b[:, 2].astype(np.int32) << 24) >> 8) / 2 ** 23
        else:
            x = np.frombuffer(raw, {2: "<i2", 4: "<i4"}[width]) / 2. ** (width * 8 - 1)
        x = x.reshape(-1, ch)[:, :2].astype(np.float32)
        x = np.repeat(x, 2, 1) if x.shape[1] == 1 else x
        g = np.gcd(rate, R)
        return signal.resample_poly(x, R // g, rate // g, axis=0).astype(np.float32)

    def loop(x, over=1.5):
        o = int(over * R)
        t = np.linspace(0, np.pi / 2, o)[:, None]
        x[:o] = x[-o:] * np.cos(t) + x[:o] * np.sin(t)
        return x[:-o]

    birds = take("Forest Crickets, Birds, Connecticut", 4, 26)
    trees = take("Strong Wind On Trees", 6, 26)
    m = min(len(birds), len(trees))
    write("Park", loop(birds[:m] / np.std(birds) * .7 + trees[:m] / np.std(trees) * .35), .45)
    crowd = take("Cruise Ship Walla", 3, 15)
    crowd = crowd / np.max(np.abs(crowd))
    crowd[:int(.25 * R)] *= np.linspace(0, 1, int(.25 * R))[:, None]
    crowd[-3 * R:] *= np.linspace(1, 0, 3 * R)[:, None]
    write("Panic", crowd, .8)
    slam = take("Metal Bangs, Metal Hits", 0, 6).mean(1)
    hit = int(np.argmax(np.abs(slam)))
    slam = slam[max(0, hit - R // 50):hit + int(1.6 * R)].copy()
    slam *= np.exp(-np.arange(len(slam)) / R * 2.2)
    write("DoorShut", slam + film.reverb(slam, .9, 4)[:len(slam)].mean(1) * .3, .9)

    def cue(name, seconds, chords, extra=(), peak=.6):
        bus = np.zeros((int(seconds * R), 2), np.float32)
        for at, keys, vel in chords:
            film.chord(bus, at, keys, vel, rng, gain=.1)
        for at, kind, gain in extra:
            film.add(bus, at, np.stack([film.drum(kind, rng)] * 2, 1), gain)
        bus += film.reverb(bus, 2.8, 9)[:len(bus)] * .4
        r = int(2 * R)
        bus[-r:] *= np.linspace(1, 0, r, dtype=np.float32)[:, None]
        write(name, bus, peak)

    # D major with the sevenths and ninths left ringing: nothing in it says what is coming.
    cue("CueDay", 34, [(0, (38, 45, 54, 57, 61, 64), .34), (4.2, (43, 50, 57, 59, 62, 66), .32), (8.4, (35, 42, 54, 57, 62, 66), .32), (12.6, (33, 40, 52, 57, 59, 64), .34),
                       (16.8, (38, 45, 54, 57, 61, 69), .33), (21., (31, 38, 54, 57, 59, 62), .3), (25.2, (38, 45, 52, 57, 62, 66), .3)])
    # The same chords, turned over, one to a card.
    cue("CueCards", 36, [(0, (26, 38, 53, 57, 64), .44), (8.6, (34, 41, 53, 57, 62), .42), (17.2, (31, 43, 50, 58, 62, 69), .42), (25.2, (38, 45, 54, 57, 62), .4), (29.4, (26, 38, 45, 53, 57, 64), .5)],
        [(0, "big", .3), (29.4, "big", .5)])


try:
    import unreal as u
except ImportError:
    mix()
else:
    src = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "Saved/DayAudio"
    tasks = []
    for wav in sorted(src.glob("*.wav")):
        t = u.AssetImportTask()
        t.filename, t.destination_name = str(wav), wav.stem
        t.destination_path = "/Game/Audio/Field" if wav.stem in FIELD else "/Game/Audio/Story"
        t.automated = t.replace_existing = t.save = True
        tasks.append(t)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for t in tasks:
        a = u.load_asset(f"{t.destination_path}/{t.destination_name}")
        a.set_editor_property("looping", t.destination_name in LOOPS)
        u.EditorAssetLibrary.save_loaded_asset(a)
    u.log(f"DAY AUDIO: {len(tasks)} imported")
