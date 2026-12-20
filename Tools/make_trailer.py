"""Cut the Last Light trailer: engine frames + titles + a sound-effects-only mix.

1. Render the game footage (Source/LastLight/Trailer.cpp), 4K:
   UnrealEditor-Cmd LastLight.uproject /Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode -game -Trailer
     -RenderOffscreen -windowed -ResX=3840 -ResY=2160 -benchmark -fps=30 -unattended -nosound
   It writes the frames, Saved/Trailer/shots.txt (the cue) and Saved/Trailer/events.txt: every sound
   the game played during the render, with its engine frame, gain, distance from the lens and pan.
2. python Tools/make_trailer.py   (numpy, scipy, Pillow, imageio-ffmpeg)

Story first, then action. A prologue tells the outbreak in day stamps over the city (the first cases,
the jam on Memorial Drive, the last flight out, Day 41 at the sailing pavilion, the silent Dome, a
barrel someone still feeds), then the reveal, the fight in speed ramps, the dogs, the blasts, a
flash-cut montage, a reversed-boom riser, and the title on the hit.

Sound: no music. Every gunshot, impact, bark, growl, blast and thunderclap lands on the frame the
game made it, panned and attenuated by its distance from the lens, using real recordings (Sonniss
GDC 2026 bundle, SourceAssets/Sonniss, licensed for use but not redistributed, so kept out of git)
layered with the game's own gunfire. Ambience beds, braams and booms are placed by the edit.
Fonts: Cinzel and Bebas Neue, SIL Open Font License (SourceAssets/Fonts).
Writes Docs/Trailer/LastLight_Trailer.mp4 (2.39:1 inside 16:9, H.264 + AAC).
"""
import subprocess
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
import imageio_ffmpeg

ROOT = Path(__file__).resolve().parents[1]
FRAMES = ROOT / "Saved/Trailer/Frames"
CUE = ROOT / "Saved/Trailer/shots.txt"
EVENTS = ROOT / "Saved/Trailer/events.txt"
OUT = ROOT / "Docs/Trailer/LastLight_Trailer.mp4"
FONTS = ROOT / "SourceAssets/Fonts"
GAME_SFX = ROOT / "SourceAssets/Audio"
REAL_SFX = ROOT / "SourceAssets/Sonniss/GDC2026"
FPS, RATE = 30, 48000
FFMPEG = imageio_ffmpeg.get_ffmpeg_exe()

# Sound library: short names for the recordings used.
S = {
    "birds": "AMBSwmp_Meadow Pipits calling many Insects humming Wind blowing through Grass_JSE_HoN_Stereo.wav",
    "dawn": "AMBSubn_Ambience, Forest Crickets, Birds, Connecticut 02_344 Audio_East Coast America.wav",
    "wind": "WINDDsgn_EXT, Eye Of The Storm_344 Audio_Extreme Winds Vol 1.wav",
    "gusts": "WINDTonl_Wind Strong Gusts Hurricane Vents Rattle 06_The Noisery_City Rain.wav",
    "trees": "AMBPark_Berlin City Humboldthain Park Strong Wind On Trees Foliage Traffic Wash 03_ESM_CPS.wav",
    "rattle": "WINDInt_Wind Strong Metal Rattle_The Noisery_City Rain.wav",
    "lake": "WATRLap_Summer Tennessee Lake Dock Water Ripples Wake Wave Gentle 05 Distant_ESM_CPS.wav",
    "slosh": "WATRLap_Small Waves sloshing onto Rock Slabs at huge Glacial Lake _JSE_HoN_Quad.wav",
    "storm": "STORM_StormAmbience11_InMotionAudio_BackGardenStorm.wav",
    "rain": "RAINConc_Rain Medium Exterior Splatter City Traffic 6_The Noisery_City Rain.wav",
    "thunder": "STORM_Texas Rain Thunder Initial Crash Boom Storm 01 Clap Lightning_ESM_CPS.wav",
    "rumble": "THUN_Interior Thunder Rumble_JF_INT Storm_01.wav",
    "fire": "24 Campfire, Dropping Fresh Pine Branches in Fire, Crackling, Sizzling Strong, Close 02.wav",
    "burn": "FIREBurn_Loop Elements Fire Crackling Crunchy Flame Burn 03_ESM_SNLS.wav",
    "bells": "25 Church Bells, Far Distance, Rural Soundscape Distant, Hills Ridge, Spring 02.wav",
    "static": "COMStatic_Radio Ham Loop Static Hum Active Powered On Garbled Noise 01_ESM_FA.wav",
    "alarm": "EffectiveTrailer_Alarms_Vol2_WholeNotes_011.wav",
    "drone": "magic, drone, tension, spellbound, evanescence-002.wav",
    "lfe": "DSGNTonl_Metal Scrape Low Tonal LFE 4_The Noisery_Moaning Metal.wav",
    "screechtone": "DSGNTonl_Designed Metal Bowed Screech Tonal Reverb 7_The Noisery_Moaning Metal.wav",
    "metal": "METLImpt_Metal Bangs, Metal Hits, Banging On Doors_344 Audio_Haunting Ambiences Vol 3.wav",
    "bark": "ANMLDog_Dog Barks, Multiple, Indoors, Perspective,_344 Audio_Dog Vocalisations_02.wav",
    "dogmove": "ANMLDog_Dog Shuffle, Grunt, Movement, Lying Down_344 Audio_Dog Vocalisations.wav",
    "growl": "CREABeast_Creature Werewolf Growl Menacing Monstrous 06_ESM_HALG.wav",
    "attack": "CREAHmn_Designed Orc Male Attack Long Heavy Hit Charged Up 03_ESM_HC4.wav",
    "yell": "CREAMnstr_Designed Sea Beast Creature Pain Intense Yell Long 04_ESM_HC4.wav",
    "screech": "HMNBrth_Construction Kit Male Screeching Breath Inhale Weak Squeal 05_ESM_HC4.wav",
    "moan": "VOXReac_Construction Kit Male Flutter Death Vocal Stuttered Long 05_ESM_HC4.wav",
    "exhale": "CREAHmn_Violent Humanoid Creature Exhale Short 4_SNDBTS_VB-SE.wav",
    "grim": "CREAEthr_Ethereal Entity Grim Pain Long 4_SNDBTS_VB-SE.wav",
    "gurgle": "CREAAqua_Aquatic Creature Gurgling 2_SNDBTS_VB-SE.wav",
    "tremble": "CREAInsc_Insectoid Creature Tremble Attack Long 1_SNDBTS_VB-SE.wav",
    "whisper": "DSGNEthr_Jumpscare Vocal Aggressive Whisper Harsh Distortion 02_ESM_HALG.wav",
    "pant": "HMNBrth_Panting Male 02 04_SNDBTS_VH.wav",
    "swing": "SWSH_SWING IMPACTS Quick Heavy Weapon Swing To Thud Impact Var 01_DDUMAIS_MWP2.wav",
    "blade": "METLFric_SWING SCRAPE Swift Melee Weapon Swing With A Long Blade 14_DDUMAIS_MWP2.wav",
    "punch": "FGHTImpt_4 x Punch, Body 02_344 Audio_Cinematic Fight Vol 1.wav",
    "smack": "FGHTImpt_Combat Punch Impact Light Hit Delay Crunchy Vintage Quick Smack 05_ESM_AG.wav",
    "flesh": "WOODImpt_Hit Blood Spill Splat Wood Impact Light Hit Squelch Small Thump 03_ESM_TDG.wav",
    "gore": "GORESplt_Gore Designed Transient Heavy Impact Smash 01_ESM_HALG.wav",
    "crack": "WEAPWhip_WHIP Snap Crack 05_DDUMAIS_MWP2.wav",
    "blasts": "13 Fireworks_powerful explosions_multiples in a row_near.wav",
    "debris": "Woosh Debris.wav",
    "splash": "WATRImpt_Impact Water Deep Submerge Bubble Drown Ship Hit 05_ESM_EMWI.wav",
    "boom1": "EffectiveTrailer_Booms_Vol2_214.wav",
    "boom2": "EffectiveTrailer_Booms_Vol2_011.wav",
    "boom3": "EffectiveTrailer_Booms_Vol2_075.wav",
    "braam1": "DSGNBram____Cinematic Horn Braam, Epic, Cinematic, Dark, Instrument, Huge-32.wav",
    "braam2": "DSGNBram____Cinematic Horn Braam, Epic, Cinematic, Dark, Instrument, Huge-67.wav",
    "creep": "Transition Braam Slow Dark Creepy.wav",
    "hit": "Impact Hit Rapid Chord Reverb.wav",
    "sweep": "Impact Cut Sweep.wav",
    "downer": "DSGNBass_Bass Drop & Downer Slow 10_344 Audio_Bass Drops & Downers.wav",
    "drop": "DSGNBass_Bass Drop & Downer Fast 16_344 Audio_Bass Drops & Downers.wav",
    "thud": "DSGNImpt_Metal Hit Thud Thump Low Ring Geofon 1_The Noisery_Moaning Metal.wav",
}
BLAST_ONSETS = [4.35, 5.5, 6.6, 8.0, 9.1, 10.1, 11.25, 12.45, 15.15, 16.45, 18.3]
BARK_ONSETS = [.2, 1.6, 3.4, 4.85]

# The cut. Shot segments: ("shot", name, in s, out s, options). Options:
#   dissolve  frames of dissolve from the previous segment
#   fx        "shake", "flash@<s>"
#   sounds    [(at s within the segment, name, source offset s, length s or None, gain, pitch, reverse)]
#   beds      [(name, source offset s, gain)]: continuous across consecutive segments with the same bed
#   text      (in s, out s, big line, small line)  a day stamp / caption over the picture
#   events    gain for the game's own sound events (0 mutes them)
# Card / black / title / end segments: (kind, text or None, seconds, options).
D = dict


def shot(name, a, b, **o):
    return ("shot", name, a, b, o)


def card(text, sec, **o):
    return ("card", text, sec, o)


CUT = [
    # ---- Prologue: the outbreak in day stamps. Slow, dissolved, near-silent.
    ("black", None, 1.4, D(sounds=[(0, "static", 2.0, 1.6, .22, 1, False)], text=(.25, 1.3, "", "CAMBRIDGE, MASSACHUSETTS"),
                           beds=[("drone", 6, .32)])),
    shot("AerialMIT", .2, 4.6, dissolve=10, text=(.5, 4.0, "DAY 1", "THE FIRST CASES REACH BOSTON"),
         beds=[("dawn", 10, 3.0), ("wind", 30, .18), ("drone", 6, .32)], events=0,
         sounds=[(0, "static", 6.0, .9, .12, 1, False)]),
    shot("Jam", .3, 3.6, dissolve=8, text=(.3, 3.0, "DAY 3", "THE CITY TRIES TO LEAVE"),
         beds=[("trees", 40, .32), ("drone", 6, .32)], events=.5,
         sounds=[(.2, "alarm", 3.0, 3.2, .06, 1, False), (1.6, "metal", 41.0, 1.6, .16, .8, False)]),
    shot("Helicopter", .4, 2.5, dissolve=6, text=(.2, 2.0, "DAY 9", "THE LAST EVACUATION FLIGHT"),
         beds=[("@Rotor", 0, .7), ("wind", 60, .15), ("drone", 6, .32)], events=0),
    shot("Charles", .4, 2.6, dissolve=8, beds=[("slosh", 12, .7), ("wind", 75, .14), ("drone", 6, .32)], events=0),
    shot("Pavilion", .3, 2.5, dissolve=8, text=(.25, 2.15, "DAY 41", ""),
         beds=[("lake", 40, .9), ("birds", 55, .45), ("drone", 6, .32)], events=0,
         sounds=[(.25, "braam1", .1, 4.0, .42, 1, False)]),
    shot("Boathouse", .5, 2.1, dissolve=6, beds=[("lake", 40, .9), ("birds", 55, .45)], events=0),
    shot("Dome", .2, 2.6, dissolve=8, text=(.4, 2.3, "", "MIT HAS GONE QUIET"),
         beds=[("trees", 70, .28), ("bells", 8, 2.2)], events=0),
    shot("FireClose", .1, 1.9, dissolve=6, text=(.2, 1.7, "", "BUT NOT EVERYONE LEFT"),
         beds=[("fire", 20, .9), ("rattle", 10, .2)], events=0),
    # ---- The reveal.
    shot("Crowd", 1.7, 3.35, dissolve=4, beds=[("trees", 90, .26), ("lfe", 0, .4)], events=.9,
         sounds=[(0, "creep", 0, 3.0, .55, 1, False), (.3, "moan", 0, 1.3, .35, .8, False), (1.0, "whisper", .1, .6, .45, 1, False)]),
    shot("DockInfected", .2, 1.5, beds=[("lake", 70, .45), ("lfe", 0, .4)], events=.9,
         sounds=[(0, "gurgle", .2, 1.3, .35, .8, False)]),
    shot("Shamblers", .35, 1.5, beds=[("trees", 110, .26), ("lfe", 0, .4)], events=.9,
         sounds=[(.4, "tremble", 0, 1.0, .3, .85, False)]),
    card("THEY NEVER LEFT", 1.2, sounds=[(0, "boom1", .2, 2.5, 1.0, 1, False)]),
    # ---- The fight, in speed ramps.
    shot("Runners", .6, 1.95, beds=[("gusts", 40, .22)], events=1,
         sounds=[(0, "yell", .2, 1.6, .55, 1, False), (.55, "sweep", 0, 1.2, .35, 1, False)]),
    shot("Pistol", .2, 1.4, fx="shake", beds=[("gusts", 40, .22)], events=1),
    shot("Axe", .35, 1.45, fx="flash@.25", beds=[("gusts", 40, .22)], events=1,
         sounds=[(.2, "gore", .3, 1.2, .55, .8, False)]),
    shot("Bridge", .3, 2.2, beds=[("storm", 60, .55), ("rain", 30, .4)], events=1),
    card("YOU WON'T SURVIVE ALONE", 1.6, sounds=[(0, "yell", 1.0, .9, .75, 1.05, False), (0, "grim", 0, .7, .4, 1, False),
                                                  (.15, "downer", 0, 1.6, .7, 1, False)]),
    # ---- The dogs.
    shot("DogsRun", .5, 2.2, beds=[("trees", 120, .22)], events=1,
         sounds=[(0, "pant", .5, 1.7, .25, 1, False), (.3, "bark", BARK_ONSETS[0], .55, .7, 1, False), (1.2, "bark", BARK_ONSETS[2], .5, .55, 1, False)]),
    shot("DockDogs", .05, 1.15, beds=[("lake", 88, .4)], events=1,
         sounds=[(0, "dogmove", 2.0, 1.1, .5, 1, False), (.5, "bark", BARK_ONSETS[1], .5, .75, 1, False)]),
    shot("DogsFight", .2, 1.9, beds=[("trees", 130, .2)], events=.8,
         sounds=[(0, "growl", .3, 1.7, .55, 1.12, False), (.4, "growl", 1.6, 1.3, .3, 1.25, False),
                 (1.25, "bark", BARK_ONSETS[2], .5, .85, 1, False)]),
    shot("DogsAttack", .3, 2.3, beds=[("trees", 140, .2)], events=1,
         sounds=[(.1, "growl", 2.2, 1.2, .5, 1.2, False), (.75, "smack", 0, .6, .5, .9, False)]),
    shot("Fetch", .3, 1.4, beds=[("trees", 150, .2)], events=.8, sounds=[(0, "dogmove", 0, 1.1, .6, 1, False)]),
    card("HOLD THE LINE", 1.1, sounds=[(0, "boom2", .2, 2.0, .9, 1, False)]),
    # ---- The blasts, the last stand.
    shot("BlastPOV", .2, 1.7, beds=[("gusts", 80, .15)], events=1),
    shot("BlastWide", .2, 2.5, beds=[("burn", 0, .35)], events=1, sounds=[(.25, "braam2", .1, 3.2, .35, 1, False)]),
    shot("LastStand", .15, .6, events=1),
    # Flash-cut montage: a hit on every cut.
    shot("Bridge", 1.6, 1.9, fx="flash@0", events=1, sounds=[(0, "hit", 0, .4, .35, 1, False)]),
    shot("DogsAttack", 1.1, 1.4, events=1, sounds=[(0, "bark", BARK_ONSETS[3], .3, .8, 1, False)]),
    shot("Flare", .1, .4, fx="flash@0", events=1),
    shot("BlastWide", 1.2, 1.5, events=.6, sounds=[(0, "punch", .15, .3, .6, 1, False)]),
    shot("Pistol", 1.2, 1.45, events=1),
    shot("LastStand", .45, .8, fx="flash@0", events=1, sounds=[(0, "yell", 2.4, .4, .5, 1, False)]),
    ("black", None, .6, D(sounds=[(-1.7, "boom2", .2, 2.0, .9, 1, True)])),          # reversed boom: the riser
    ("title", "DomeNight", 4.4, D(sounds=[(0, "boom3", .2, 4.0, 1.0, 1, False), (0, "braam2", .1, 4.5, .5, 1, False)],
                                  beds=[("wind", 140, .14)], src=(.1, 4.5))),
    ("end", None, 2.4, D(beds=[("wind", 140, .12)])),
]

# Game sound events -> real recordings. Each entry: list of layers (name, offset(s) or callable, length,
# gain, pitch range). The game's own synthesized gunfire stays in as the low body of the shot.
EVENT_MAP = {
    "Pistol": [("@Pistol", 0, None, .55, (.97, 1.03)), ("crack", .0, .22, .5, (1.2, 1.45)), ("blasts", "blast", .45, .55, (1.35, 1.6))],
    "Carbine": [("@Carbine", 0, None, .45, (.97, 1.03)), ("crack", .0, .18, .35, (1.3, 1.6)), ("blasts", "blast", .32, .38, (1.5, 1.8))],
    "Impact": [("flesh", 0, None, .7, (.85, 1.15)), ("smack", 0, .4, .35, (.8, 1.0))],
    "Swing": [("blade", .1, .7, .5, (.9, 1.1))],
    "Explosion": [("blasts", "blast", 2.6, 1.0, (.62, .72)), ("boom1", .2, 3.0, .7, (.9, 1.0)), ("gore", .3, 1.4, .35, (.7, .8)),
                  ("debris", 0, 2.4, .45, (.9, 1.1)), ("burn", 0, 6.0, .25, (1, 1))],
    "DogBark": [("bark", "bark", .5, .7, (.95, 1.05))],
    "DogGrowl": [("growl", .4, 1.2, .35, (1.1, 1.25))],
    "Cry": [("yell", .2, 1.4, .3, (.9, 1.1)), ("screech", 0, None, .2, (.9, 1.1))],
    "Snap": [("exhale", 0, None, .45, (.8, 1.0))],
    "Rasp": [("gurgle", "rand", .9, .15, (.75, .95))],
    "Flare": [("@Flare", 0, .5, .5, (1, 1))],
    "Splash": [("splash", 0, 1.2, .4, (.9, 1.1))],
    "Thunder": [("thunder", 3.25, 3.0, .9, (.95, 1.05)), ("rumble", 0, 4.0, .4, (1, 1))],
}
EVENT_GAP = {"Rasp": .8, "Cry": .6, "Snap": .3, "DogGrowl": .9, "DogBark": .2, "Impact": .06, "Swing": .2}
OVERLAYS = {}


@lru_cache(maxsize=None)
def decode(path, start, length, pitch, reverse):
    """Stereo float32 at RATE from any source format; pitch < 1 slows and lowers it (tape-style)."""
    cmd = [FFMPEG, "-loglevel", "error", "-ss", f"{max(0.0, start):.3f}"]
    if length:
        cmd += ["-t", f"{length / pitch:.3f}"]
    af = f"aresample={RATE},asetrate={int(RATE * pitch)},aresample={RATE}"
    if reverse:
        af += ",areverse"
    cmd += ["-i", str(path), "-map", "0:a:0", "-af", af, "-ac", "2", "-f", "f32le", "-"]
    data = np.frombuffer(subprocess.run(cmd, capture_output=True, check=True).stdout, np.float32)
    return data.reshape(-1, 2)


def sound(name, start=0, length=None, pitch=1.0, reverse=False):
    path = GAME_SFX / f"{name[1:]}.wav" if name.startswith("@") else REAL_SFX / S[name]
    x = decode(str(path), float(start), float(length) if length else 0.0, float(pitch), bool(reverse))
    if length:
        x = x[:int(length * RATE)]
    fade = min(len(x) // 4, int(.012 * RATE))
    if fade > 0:
        x = x.copy()
        x[:fade] *= np.linspace(0, 1, fade)[:, None]
        x[-fade:] *= np.linspace(1, 0, fade)[:, None]
    return x


def add(mix, at, x, gain, pan=0.0):
    p = int(at * RATE)
    if p < 0:
        x, p = x[-p:], 0
    end = min(len(mix), p + len(x))
    if end > p:
        g = np.array([np.sqrt((1 - pan) / 2) * 1.414, np.sqrt((1 + pan) / 2) * 1.414], np.float32) * gain
        mix[p:end] += x[:end - p] * g


def font(name, size):
    return ImageFont.truetype(str(FONTS / name), size)


def text_layer(size, text, fnt, spacing, y_frac, alpha, glow=True):
    w, h = size
    layer = Image.new("RGBA", size, (0, 0, 0, 0))
    if not text:
        return layer
    d = ImageDraw.Draw(layer)
    widths = [d.textlength(c, font=fnt) for c in text]
    x = w / 2 - (sum(widths) + spacing * (len(text) - 1)) / 2
    for c, cw in zip(text, widths):
        d.text((x, h * y_frac), c, font=fnt, fill=(232, 228, 218, int(255 * max(0, min(1, alpha)))), anchor="lm")
        x += cw + spacing
    if glow:
        layer = Image.alpha_composite(layer.filter(ImageFilter.GaussianBlur(radius=max(2, fnt.size // 9))), layer)
    return layer


def grade(a, rng):
    """Dark, desaturated, high-contrast look: cool steel shadows, warm highlights kept for fire,
    a firm S-curve, fine grain, vignette, 2.39:1."""
    a = a.astype(np.float32) / 255.0
    lum = a @ np.array([.299, .587, .114], np.float32)
    hot = np.clip(lum * 2.0 - 1.0, 0, 1)[..., None]
    a = lum[..., None] + (a - lum[..., None]) * (.72 + .22 * hot)          # drain colour, keep the fire
    a += np.clip(1 - lum * 2.4, 0, 1)[..., None] * np.array([-.012, .002, .02], np.float32)
    a += np.clip(lum * 1.7 - .65, 0, 1)[..., None] * np.array([.018, .006, -.014], np.float32)
    a = np.clip(a, 0, 1)
    a = np.clip((a - .02) / .98, 0, 1)
    a = a * a * (3 - 2 * a) * .34 + a * .66
    h, w = lum.shape
    a *= VIGNETTE[..., None]
    a += rng.normal(0, .007, size=(h, w, 1)).astype(np.float32)
    bar = int(round((h - w / 2.39) / 2))
    a[:bar] = 0
    a[h - bar:] = 0
    return (np.clip(a, 0, 1) * 255).astype(np.uint8)


def load_events():
    """events.txt -> {source frame: [(name, gain, pitch, dist, pan)]}."""
    if not EVENTS.exists():
        return {}
    frame_of, pending, out = {}, [], {}
    lines = [l.split() for l in EVENTS.read_text().splitlines() if l.strip()]
    for parts in lines:
        if parts[1] == "@frame":
            frame_of[int(parts[0])] = int(parts[2])
    for parts in lines:
        if parts[1] == "@frame":
            continue
        g = int(parts[0])
        if g in frame_of:
            out.setdefault(frame_of[g], []).append((parts[1], float(parts[2]), float(parts[3]), float(parts[4]), float(parts[5])))
    return out


def main():
    global VIGNETTE
    audio_only = "--audio" in sys.argv
    cues = {}
    if audio_only:
        lengths = dict(AerialMIT=5, Charles=3, Dome=3, Shamblers=1.5, Runners=2, Pistol=1.5, Axe=1.6, Bridge=2.4, Scream=.7,
                       DogsRun=2.5, DogsFight=2, Fetch=1.7, Helicopter=2.7, FireHorde=1.4, Flare=.7, LastStand=.9,
                       Pavilion=3, DockInfected=1.6, DockDogs=1.4, Boathouse=2.6, Crowd=3.5, FireClose=2, Jam=4,
                       BlastPOV=1.7, BlastWide=2.6, DogsAttack=2.4, DomeNight=4.5)
        first = 0
        for name, sec in lengths.items():
            cues[name] = (first, int(round(sec * FPS)))
            first += cues[name][1]
        W, H = 1920, 1080
    else:
        partials = sorted(CUE.parent.glob("shots_partial_*.txt"), key=lambda p: p.stat().st_mtime)
        for cue in [CUE] + partials:
            for line in cue.read_text().splitlines():
                name, first, count = line.split()
                cues[name] = (int(first), int(count))
        W, H = Image.open(FRAMES / f"f_{cues['AerialMIT'][0]:05d}.png").size
    events = {} if audio_only else load_events()
    k = H / 1080.0
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    VIGNETTE = 1 - .24 * np.clip(((xx - W / 2) / (W / 2)) ** 2 + ((yy - H / 2) / (H / 2)) ** 2 - .3, 0, 1)
    stamp = font("BebasNeue-Regular.ttf", int(92 * k))
    caption = font("BebasNeue-Regular.ttf", int(40 * k))
    solo = font("BebasNeue-Regular.ttf", int(64 * k))
    card_font = font("BebasNeue-Regular.ttf", int(96 * k))
    title = font("Cinzel[wght].ttf", int(160 * k))
    sub = font("BebasNeue-Regular.ttf", int(42 * k))
    small = font("BebasNeue-Regular.ttf", int(26 * k))
    rng = np.random.default_rng(41)
    srng = np.random.default_rng(7)

    # ---------------------------------------------------------------- timeline
    frames = []
    sfx, seg_start, seg_beds = [], [], []
    for seg in CUT:
        start = len(frames) / FPS
        seg_start.append(start)
        if seg[0] == "shot":
            _, name, a, b, o = seg
            first, count = cues[name]
            idx = [min(first + count - 1, first + int(round(s * FPS))) for s in np.arange(a, b - 1e-6, 1 / FPS)]
            for j, i in enumerate(idx):
                frames.append(("shot", name, i, j / FPS, o, j))
            # The game's own sounds, on the frames they happened.
            eg = o.get("events", 0)
            if eg > 0:
                last = {}
                for j, i in enumerate(idx):
                    if j and i == idx[j - 1]:
                        continue
                    for ev, gain, pitch, dist, pan in events.get(i, []):
                        if ev not in EVENT_MAP:
                            continue
                        t = start + j / FPS
                        if t - last.get(ev, -9) < EVENT_GAP.get(ev, 0):
                            continue
                        last[ev] = t
                        att = 1 / (1 + max(0.0, dist - 150) / 900)
                        if ev in ("Explosion", "Thunder"):
                            att = max(att, .6)
                        for snd, off, length, lg, pr in EVENT_MAP[ev]:
                            if off == "blast":
                                off = BLAST_ONSETS[srng.integers(len(BLAST_ONSETS))] - .015
                            elif off == "bark":
                                off = BARK_ONSETS[srng.integers(len(BARK_ONSETS))]
                            elif off == "rand":
                                off = float(srng.uniform(0, 2.5))
                            p = float(srng.uniform(*pr))
                            sfx.append((t, snd, off, length, lg * gain * att * eg * (1.4 if ev in ("Pistol", "Carbine") else 1),
                                        p, False, float(np.clip(pan * .55, -.8, .8))))
        else:
            kind, text, dur, o = seg
            for j in range(int(round(dur * FPS))):
                frames.append((kind, text, j / FPS, dur, o))
        for at, name, src, length, gain, pitch, rev in o.get("sounds", []):
            sfx.append((start + at, name, src, length, gain, pitch, rev, 0.0))
        seg_beds.append(o.get("beds", []))
    total = len(frames) / FPS
    print(f"trailer {total:.1f} s, {len(frames)} frames at {W}x{H}, {sum(len(v) for v in events.values())} game sound events")

    # ---------------------------------------------------------------- sound
    mix = np.zeros((int((total + .5) * RATE), 2), np.float32)
    seg_end = seg_start[1:] + [total]
    # Beds: a bed runs unbroken across consecutive segments that list it.
    open_beds = {}
    spans = []
    for i, beds in enumerate(seg_beds + [[]]):
        names = {b[0]: b for b in beds}
        for n in list(open_beds):
            if n not in names:
                spans.append((open_beds.pop(n), seg_start[i] if i < len(seg_start) else total))
        for n, b in names.items():
            if n not in open_beds:
                open_beds[n] = (seg_start[i], b)
    for (a, (name, src, gain)), b in spans:
        x = sound(name, src, b - a + .8)
        x = x.copy()
        ramp = min(len(x) // 3, int(.45 * RATE))
        x[:ramp] *= np.linspace(0, 1, ramp)[:, None]
        x[-ramp:] *= np.linspace(1, 0, ramp)[:, None]
        add(mix, a, x, gain)
    for at, name, src, length, gain, pitch, rev, pan in sfx:
        add(mix, at, sound(name, src, length, pitch, rev), gain, pan)
    mix = mix[:int(total * RATE)]
    mix /= max(1e-6, np.abs(mix).max()) / .95
    mix = np.tanh(mix * 1.3) / np.tanh(1.3)
    wav = ROOT / "Saved/Trailer/mix.wav"
    import scipy.io.wavfile as wf
    wf.write(wav, RATE, (mix * 32767).astype(np.int16))
    if audio_only:
        for i, st in enumerate(seg_start):
            print(f"  {st:6.2f}s  {CUT[i][0]} {CUT[i][1] or ''}")
        print("wrote", wav)
        return 0

    # ---------------------------------------------------------------- picture
    OUT.parent.mkdir(parents=True, exist_ok=True)
    enc = subprocess.Popen([FFMPEG, "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}",
                            "-r", str(FPS), "-i", "-", "-i", str(wav), "-c:v", "libx264", "-preset", "medium", "-crf", "15",
                            "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "320k", "-shortest", "-movflags", "+faststart",
                            str(OUT)], stdin=subprocess.PIPE)
    black = np.zeros((H, W, 3), np.uint8)
    prev = None
    load = lambda i: np.asarray(Image.open(FRAMES / f"f_{i:05d}.png").convert("RGB"))

    def caption_over(out, local, spec):
        a, b, big, line = spec
        if not (a <= local <= b):
            return out
        alpha = min(1, (local - a) / .35, (b - local) / .35)
        layer = Image.fromarray(out).convert("RGBA")
        if big:
            layer = Image.alpha_composite(layer, text_layer((W, H), big, stamp, 18 * k, .66 if line else .7, alpha))
        if line and not big:
            band = Image.new("RGBA", (W, H), (0, 0, 0, 0))
            bd = ImageDraw.Draw(band)
            y0, y1 = int(H * .735), int(H * .805)
            bd.rectangle((0, y0, W, y1), fill=(0, 0, 0, int(120 * alpha)))
            layer = Image.alpha_composite(layer, band.filter(ImageFilter.GaussianBlur(radius=int(18 * k))))
            layer = Image.alpha_composite(layer, text_layer((W, H), line, solo, 14 * k, .77, alpha, glow=False))
        elif line:
            layer = Image.alpha_composite(layer, text_layer((W, H), line, caption, 9 * k, .73, alpha * .92, glow=False))
        return np.asarray(layer.convert("RGB"))

    for n, f in enumerate(frames):
        kind = f[0]
        if kind == "shot":
            _, name, i, local, o, j = f
            img = load(i)
            fx = o.get("fx", "")
            if "shake" in fx and j < 6:
                dx, dy = rng.integers(-14, 15) * k * (6 - j) / 6, rng.integers(-10, 11) * k * (6 - j) / 6
                img = np.roll(np.roll(img, int(dy), 0), int(dx), 1)
            out = grade(img, rng)
            dissolve = o.get("dissolve", 0)
            if dissolve and j < dissolve and prev is not None:
                out = (out * ((j + 1) / (dissolve + 1)) + prev * (1 - (j + 1) / (dissolve + 1))).astype(np.uint8)
            if "flash@" in fx:
                at = float(fx.split("flash@")[1].split()[0])
                d = local - at
                if 0 <= d < 3 / FPS:
                    out = (out * .4 + 255 * .6 * (1 - d * FPS / 3)).clip(0, 255).astype(np.uint8)
                    bar = int(round((H - W / 2.39) / 2))
                    out[:bar] = 0; out[H - bar:] = 0
            if "text" in o:
                out = caption_over(out, local, o["text"])
        elif kind == "card":
            _, text, local, dur, o = f
            alpha = min(1, local / .12, (dur - local) / .25)
            out = np.asarray(Image.alpha_composite(Image.new("RGBA", (W, H), (0, 0, 0, 255)),
                             text_layer((W, H), text, card_font, 22 * k, .5, alpha)).convert("RGB"))
        elif kind == "black":
            _, _, local, dur, o = f
            out = caption_over(black.copy(), local, o["text"]) if "text" in o else black
        elif kind == "title":
            _, shot_name, local, dur, o = f
            if shot_name and shot_name in cues:
                # The lit Dome behind the title: fade up from black, darkened under the lettering.
                first, count = cues[shot_name]
                a0, b0 = o.get("src", (0, dur))
                i = min(first + count - 1, first + int(round((a0 + (b0 - a0) * local / dur) * FPS)))
                bg = grade(load(i), rng).astype(np.float32) * min(1, local / .6) * .78
                layer = Image.fromarray(bg.astype(np.uint8)).convert("RGBA")
            else:
                layer = Image.new("RGBA", (W, H), (0, 0, 0, 255))
            a = min(1, local / .25, (dur - local) / .3)
            layer = Image.alpha_composite(layer, text_layer((W, H), "LAST LIGHT", title, 34 * k, .47, a))
            layer = Image.alpha_composite(layer, text_layer((W, H), "KILLIAN COURT", sub, 28 * k, .6,
                                                            min(a, max(0, (local - .6) / .5)), glow=False))
            out = np.asarray(layer.convert("RGB"))
            if local < 3 / FPS:
                out = (out * .5 + 255 * .5 * (1 - local * FPS / 3)).clip(0, 255).astype(np.uint8)
            bar = int(round((H - W / 2.39) / 2))
            out = out.copy(); out[:bar] = 0; out[H - bar:] = 0
        else:
            _, _, local, dur, o = f
            alpha = min(1, local / .4, (dur - local) / .4)
            layer = Image.new("RGBA", (W, H), (0, 0, 0, 255))
            layer = Image.alpha_composite(layer, text_layer((W, H), "LAST LIGHT", sub, 22 * k, .45, alpha, glow=False))
            layer = Image.alpha_composite(layer, text_layer((W, H), "NOT AFFILIATED WITH OR ENDORSED BY THE MASSACHUSETTS INSTITUTE OF TECHNOLOGY",
                                                            small, 3 * k, .6, alpha * .75, glow=False))
            out = np.asarray(layer.convert("RGB"))
        enc.stdin.write(np.ascontiguousarray(out).tobytes())
        prev = out
        if n % 90 == 0:
            print(f"  frame {n}/{len(frames)}", flush=True)
    enc.stdin.close()
    enc.wait()
    print("wrote", OUT, f"{OUT.stat().st_size / 1e6:.1f} MB")
    return enc.returncode


if __name__ == "__main__":
    sys.exit(main())
