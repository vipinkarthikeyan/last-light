"""Campaign voices, score cues and generator hum.
1. python Tools/story_audio.py        mixes Saved/StoryAudio/*.wav
2. UnrealEditor-Cmd LastLight.uproject -run=pythonscript -script=Tools/story_audio.py   imports /Game/Audio/Story
The voice on channel four uses the film's narration (Saved/Trailer/Narration3, Dia 1.6B); Jo, Eli and the pilot
are stock Kokoro voices. Every voice is synthetic. The score cues are synthesized with film.py's instruments.
STORY_ONLY=name,name in the environment limits both steps to those clips."""
import os
from pathlib import Path

ONLY = set(filter(None, os.environ.get("STORY_ONLY", "").split(",")))
WANT = lambda name: not ONLY or name in ONLY
ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "Saved/StoryAudio"
LOOPS = {"Generator"}
# clip: narration lines joined with a pause (seconds)
KEEPER = {"k01": ("d01", "d02"), "k03": ("d03", "d04"), "k05": ("d05", "d06"), "k07": ("d07",), "k08": ("d08",),
          "k09": ("d09",), "k10": ("d10", "d11"), "k13": ("d13",), "k14": ("d14",),
          "k15": ("d15",), "k16": ("d16", "d17")}
# clip: voice, speed, [phrases]; phrases are spoken separately so the pauses are real
KOKORO = {
    "jo01": ("af_heart", 1.04, ["The lights just came on.", "Somebody's out there.", "Please. This is Jo. Room four, Field School.",
                                "I'm with Eli. He's bleeding, and he won't stop shaking.", "Hurry. And please, be quiet."]),
    "eli01": ("am_puck", .92, ["Jo.", "There's something outside the door."]),
    "jo02": ("af_heart", .95, ["Don't open it all the way.", "Just pass the kit through."]),
    "jo03": ("af_heart", .96, ["Those dogs.", "Those are his dogs.", "The man on channel four. He used to answer me.",
                               "Three nights ago he stopped.", "Now he just says the same words. Over and over."]),
    "jo04": ("af_heart", .98, ["He worked under Memorial Drive. B two.", "If he left anything behind, it's down there."]),
    "jo_left": ("af_heart", 1.06, ["Wait.", "No. No, come back.", "I can hear you walking away."]),
    "jo05": ("af_heart", 1.08, ["Listen to me. The Dome.", "He kept it lit. Every single night.",
                                "That's what the helicopters were following.", "It went dark when he did.", "Turn it back on."]),
    "jo06": ("af_heart", 1.12, ["We can see it!", "Eli, look. Look at it!", "Don't let it go out!"]),
    "pi01": ("am_michael", 1.06, ["Station on four, this is Guard two six.", "I didn't think anyone was left down there.",
                                  "I've got fuel for one pass. Get up to the pad."]),
    "pi02": ("am_michael", 1.08, ["I can't see you. There's no light down there.", "I can't put her down in the dark.",
                                  "I'm sorry. Breaking off."]),
    "pi03": ("am_michael", 1.0, ["Two six.", "There used to be a light on that big dome. We flew home by it.",
                                 "You give me that light, and I will come back for you."]),
    # The night, extended (Docs/Story.md). Temporary: every voice is recorded again once the script is settled.
    "jo07": ("af_heart", .96, ["You can press the button, you know.", "If you can hear me.", "~1.6", "Okay.", "Just come."]),
    "jo23": ("af_heart", .92, ["And if you see a girl in a yellow coat...", "~.9", "Don't tell me."]),
    "w03": ("am_fenrir", .9, ["I saw her do it.", "The needle.", "She asked me not to write it down.", "And I looked at her, and she was so tired."]),
    "w04": ("am_fenrir", .88, ["It was one form.", "It would have taken me five minutes."]),
    "w05": ("am_fenrir", .94, ["They come to noise.", "But a light. One light, that doesn't move... they stop.", "I stood next to one for half an hour.",
                               "So. I need a bigger light."]),
    "m01": ("am_liam", .98, ["It's just a scratch.", "I'm not going to scare everybody over a scratch."]),
    "eli04": ("am_puck", .92, ["That was Sam.", "He was my roommate.", "He could have said."]),
    "pi04": ("am_michael", .98, ["Say again?", "~1.3", "I know that voice.", "I flew you out of there.", "Why would you go back?"]),
    "jo10": ("af_heart", .92, ["That was you.", "Just now. On the radio."]),
    "jo11": ("af_heart", .92, ["I know your voice.", "Everybody knows your voice.", "Every ten minutes, for three days."]),
    "jo12": ("af_heart", .86, ["Please wait where you are."]),
    "jo13": ("af_heart", .94, ["We waited.", "We waited, because you said."]),
    "eli05": ("am_puck", .78, ["Please wait where you are.", "Somebody is coming for you."]),
    "jo14": ("af_heart", .92, ["I don't know what I think about you.", "~.9", "He kept it lit every night.", "It went dark when he did."]),
    "jo15": ("af_heart", 1.0, ["So go, and turn it back on."]),
    "w06": ("am_fenrir", .86, ["Go on.", "Find somebody.", "~2.4", "Good girl."]),
    "c01": ("af_sky", 1.12, ["Is it coming?"]),
    "c02": ("bf_emma", .94, ["They said it's coming."]),
    "a04": ("am_onyx", .92, ["Attention, please.", "The six..."]),
    "a05": ("am_onyx", .86, ["The six ten bus is on its way.", "Please wait where you are."]),
    "a03": ("am_onyx", .9, ["Somebody is coming for you."]),
    "pi06": ("am_michael", 1.02, ["I've got room, and I've got about a minute.", "That light stays on as long as somebody feeds it."]),
    "pi07": ("am_michael", .96, ["Anybody else down there?"]),
    "x01": ("bm_lewis", .92, ["Hello?", "We can see a light."]),
    "x02": ("af_sky", 1.08, ["Mum, it's on."]),
    "jo16": ("af_heart", .9, ["Did you see her?"]),
    "jo17": ("af_heart", .88, ["Okay.", "~1.0", "Every night?"]),
    "jo18": ("af_heart", .92, ["Then I'll listen."]),
    "y01": ("am_onyx", .84, ["Day forty-five.", "There is no bus.", "There is a light.", "If anyone's out there...", "answer me."]),
}
DOOR = {"eli01", "jo02", "jo03", "jo_left", "jo23"}        # through a closet door
TAPE = {"w03", "w04", "w05", "m01"}
HORN = {"a03", "a04", "a05"}
OPEN = {"w06", "c01", "c02", "y01"}                         # in the room with you


def mix():
    import json
    import sys
    import wave
    sys.path[:0] = [str(ROOT / "Tools"), str(ROOT / "Saved/VoiceTools")]
    import numpy as np
    from scipy import signal
    from kokoro_onnx import Kokoro
    import film
    R = film.RATE
    OUT.mkdir(exist_ok=True)

    def write(name, x, peak=.8):
        if not WANT(name):
            return
        x = np.asarray(x, np.float32)
        x = x[:, None] if x.ndim == 1 else x
        x = x / max(1e-6, np.max(np.abs(x))) * peak
        with wave.open(str(OUT / (name + ".wav")), "wb") as w:
            w.setparams((x.shape[1], 2, R, 0, "NONE", ""))
            w.writeframes((x * 32767).astype("<i2").tobytes())
        print(name, round(len(x) / R, 2))

    def line(lid):
        with wave.open(str(film.VOICE / f"{lid}.wav")) as w:
            x = np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(np.float32) / 32768
            return signal.resample_poly(x, R, w.getframerate()).astype(np.float32)

    def on_air(x, seed, clean):
        """The radio chain with some of the plain voice kept under it, so the acting survives the channel."""
        y, lead = film.radio(x, np.random.default_rng(seed), 1.)
        n = int(lead * R)
        dry = signal.sosfilt(signal.butter(2, [160, 6500], fs=R, btype="bandpass", output="sos"), x)
        y[n:n + len(dry)] += (dry / np.max(np.abs(dry)) * clean)[:len(y) - n]
        return y

    gap = lambda s: np.zeros(int(s * R), np.float32)
    for i, (name, ids) in enumerate(KEEPER.items()):
        if not WANT(name):
            continue
        x = np.concatenate([p for lid in ids for p in (film.clarify(line(lid)), gap(.35))])
        # The last two are his tape at the Dome, heard in the open air rather than over the channel.
        write(name, x + film.reverb(x, .8, 11)[:len(x)].mean(1) * .1 if name in ("k15", "k16") else on_air(x, i, .9))
    if WANT("r01"):
        write("r01", on_air(line("r01"), 41, .35))
    talk = Kokoro(str(ROOT / "Saved/kokoro-v1.0.onnx"), str(ROOT / "Saved/voices-v1.0.bin"))
    for i, (name, (voice, speed, phrases)) in enumerate(KOKORO.items()):
        if not WANT(name):
            continue
        parts = []
        for p in phrases:
            if p[0] == "~":
                parts.append(gap(float(p[1:])))
                continue
            x, rate = talk.create(p, voice=voice, speed=speed, lang="en-us")
            parts += [signal.resample_poly(x, R, rate).astype(np.float32), gap(.28)]
        x = np.concatenate(parts)
        if name in DOOR:
            muffled = signal.sosfilt(signal.butter(3, 2600, fs=R, output="sos"), x)
            write(name, muffled + film.reverb(muffled, .5, 7)[:len(x)].mean(1) * .12)
        elif name in OPEN:
            write(name, x + film.reverb(x, .45, 5)[:len(x)].mean(1) * .07)
        elif name in TAPE:           # a pocket recorder: narrow, a little unsteady, never quite silent
            t = np.arange(len(x)) / R
            x = np.interp(t + .0011 * np.sin(2 * np.pi * .9 * t) + .00012 * np.sin(2 * np.pi * 9.3 * t), t, x)
            y = np.tanh(signal.sosfilt(signal.butter(2, [210, 4300], fs=R, btype="bandpass", output="sos"), x) * 2.2)
            hiss = signal.sosfilt(signal.butter(1, [900, 6500], fs=R, btype="bandpass", output="sos"), np.random.default_rng(i).normal(size=len(y)))
            write(name, np.concatenate([hiss[:R // 3] * .011, y + hiss * .011]))
        elif name in HORN:
            if name == "a04":        # somebody opens a door in that room, and the microphone is still live
                low, rate = talk.create("There isn't one. Keep them calm.", voice="am_eric", speed=.98, lang="en-us")
                low = signal.sosfilt(signal.butter(2, 1500, fs=R, output="sos"), signal.resample_poly(low, R, rate)) * .34
                x = np.concatenate([x, gap(.7), low, gap(1.6)])
            y = np.concatenate([np.tanh(signal.sosfilt(signal.butter(3, [380, 3600], fs=R, btype="bandpass", output="sos"), x) * 5), gap(1.6)])
            out = y.copy()
            for at, g in ((.19, .42), (.37, .24), (.71, .12)):
                d = int(at * R)
                out[d:] += signal.sosfilt(signal.butter(2, 1900, fs=R, output="sos"), y[:-d]) * g
            write(name, out, .7)
        else:
            write(name, on_air(x, 60 + i, .28 if name[0] == "p" else .5))

    rng = np.random.default_rng(3)

    def cue(name, seconds, chords, extra=(), peak=.7):
        if not WANT(name):
            return
        bus = np.zeros((int(seconds * R), 2), np.float32)
        for at, keys, vel in chords:
            film.chord(bus, at, keys, vel, rng, gain=.1)
        for at, kind, gain in extra:
            film.add(bus, at, np.stack([film.drum(kind, rng)] * 2, 1), gain)
        bus += film.reverb(bus, 2.8, 9)[:len(bus)] * .4
        r = int(1.5 * R)
        bus[-r:] *= np.linspace(1, 0, r, dtype=np.float32)[:, None]
        write(name, bus, peak)

    cue("CueOpen", 14, [(0, (26, 38, 45, 53, 57, 64), .5), (3.6, (34, 41, 57, 62, 65), .4), (7.2, (31, 38, 58, 62, 65, 69), .38)])
    cue("CueLoss", 12, [(0, (26, 38, 53, 57, 64), .42), (3.4, (31, 43, 57, 58, 62), .36)])
    cue("CueLight", 20, [(0, (38, 45, 52, 54, 61, 64), .5), (3.2, (35, 42, 57, 62, 64), .46), (6.4, (31, 38, 54, 57, 59, 66), .5),
                         (9.6, (33, 40, 50, 52, 57, 62), .5), (11.4, (49, 61), .45), (12.8, (38, 45, 54, 57, 62, 66), .55)])
    cue("CueScare", 4, [(0, (26, 27, 38, 39), .9)], [(0, "big", .9)], .85)
    # Two muffled thumps, then the rest of the beat.
    t = np.arange(int(.9 * R)) / R
    thump = lambda at, g: g * np.sin(2 * np.pi * 52 * (t - at)) * np.exp(-np.clip(t - at, 0, 9) * 26) * (t >= at)
    write("Heart", signal.sosfilt(signal.butter(2, 140, fs=R, output="sos"), thump(.02, 1) + thump(.27, .7)), .8)
    # A petrol generator: firing pulses at 30 Hz with rattle, seamless over a whole number of cycles.
    t = np.arange(4 * R) / R
    phase = (t * 30) % 1
    hum = np.exp(-phase * 7) * (1 + .15 * np.sin(2 * np.pi * 7.5 * t)) - .13
    noise = rng.normal(size=4 * R)
    spec = np.fft.rfft(noise); f = np.fft.rfftfreq(4 * R, 1 / R)
    rattle = np.fft.irfft(spec * np.exp(-((f - 900) / 700) ** 2), 4 * R)
    hum += rattle / np.std(rattle) * .1 * np.exp(-phase * 4)
    write("Generator", hum, .6)


try:
    import unreal as u
except ImportError:
    mix()
else:
    src = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "Saved/StoryAudio"
    tasks = []
    for wav in sorted(p for p in src.glob("*.wav") if WANT(p.stem)):
        t = u.AssetImportTask()
        t.filename, t.destination_path, t.destination_name = str(wav), "/Game/Audio/Story", wav.stem
        t.automated = t.replace_existing = t.save = True
        tasks.append(t)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for t in tasks:
        a = u.load_asset(f"/Game/Audio/Story/{t.destination_name}")
        a.set_editor_property("looping", t.destination_name in LOOPS)
        u.EditorAssetLibrary.save_loaded_asset(a)
    u.log(f"STORY AUDIO: {len(tasks)} imported")
