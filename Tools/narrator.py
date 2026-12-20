"""Frightened male narrator for the Last Light trailer, made entirely on this machine.

Kokoro (Saved/kokoro-v1.0.onnx) speaks every phrase with one voice: an even blend of the
am_michael and am_fenrir styles. The fear is added afterwards:
  - TD-PSOLA on Kokoro's output: a formant-preserving pitch raise, a wider pitch range,
    an irregular 4-9 Hz tremor, cycle-to-cycle jitter and shimmer, voice cracks and creaky
    phrase ends;
  - an LPC noise-excited copy of the voice: mixed in for breathiness, or replacing the voice
    for whispers (optionally letting the voicing break in and out, as in crying);
  - real male breaths sliced from the Sonniss panting recording: shaky inhales, catches,
    trembling exhales and panting;
  - a close-mic chain: air above Kokoro's 12 kHz band, warmth, de-essing, gentle compression.

Writes Saved/Trailer/Narration/n01..n11.wav (48 kHz mono 16-bit), narration.json (text, style,
duration and where the words start and end), preview.wav (every line in order), dry/ (the same
lines straight from Kokoro) and analysis/ (spectrograms, pitch and level plots).

    python Tools/narrator.py
"""
import json
import sys
import wave
from pathlib import Path

import cv2
import numpy as np
from numpy.lib.stride_tricks import sliding_window_view
from scipy import signal
from scipy.io import wavfile
from scipy.linalg import solve_toeplitz

ROOT = Path(__file__).resolve().parents[1]
SAVED = ROOT / "Saved"
OUT = SAVED / "Trailer" / "Narration"
PANT = ROOT / "SourceAssets/Sonniss/GDC2026/HMNBrth_Panting Male 02 04_SNDBTS_VH.wav"
KR = 24000          # Kokoro's rate
SR = 48000          # delivery rate
VOICE = {"am_michael": .5, "am_fenrir": .5}

# raise: semitones up, formants kept. spread: pitch-range expansion about the phrase median.
# tremor: std of the 4-9 Hz pitch wobble (semitones); amp_tremor: matching level wobble.
# jitter / shimmer: cycle-to-cycle period / amplitude std. breath: aspiration mixed into the voice.
# whisper: 0 voiced .. 1 whispered; flutter lets the voicing break in and out around that.
# fry: seconds of creaky voice on phrase ends. tilt: dB above 1.5 kHz (effort). drive: strain.
STYLES = {
    "whisper": dict(whisper=1., amp_tremor=.17, tremor=0, raise_=0, spread=1, jitter=0, shimmer=.04,
                    breath=0, fry=0, tilt=0, drive=0),
    "hushed": dict(whisper=0, raise_=1., spread=1.12, tremor=.32, amp_tremor=.07, jitter=.011, shimmer=.06,
                   breath=.42, fry=.2, tilt=0, drive=0),
    "unsteady": dict(whisper=0, raise_=.8, spread=1.1, tremor=.3, amp_tremor=.06, jitter=.012, shimmer=.06,
                     breath=.34, fry=.22, tilt=0, drive=0),
    "breaking": dict(whisper=0, raise_=1.5, spread=1.18, tremor=.5, amp_tremor=.1, jitter=.016, shimmer=.08,
                     breath=.38, fry=.26, tilt=0, drive=0),
    "tense": dict(whisper=0, raise_=.9, spread=1.15, tremor=.2, amp_tremor=.05, jitter=.008, shimmer=.05,
                  breath=.24, fry=0, tilt=1., drive=0),
    "shaky": dict(whisper=0, raise_=1.1, spread=1.12, tremor=.42, amp_tremor=.08, jitter=.013, shimmer=.07,
                  breath=.32, fry=.16, tilt=0, drive=0),
    "panic": dict(whisper=0, raise_=3., spread=1.3, tremor=.45, amp_tremor=.08, jitter=.018, shimmer=.08,
                  breath=.3, fry=0, tilt=4., drive=.5),
    "crying": dict(whisper=.72, flutter=.3, raise_=2., spread=1.15, tremor=.7, amp_tremor=.18, jitter=.02,
                   shimmer=.1, breath=.4, fry=.18, tilt=0, drive=0),
    "fragile": dict(whisper=0, raise_=.7, spread=1.08, tremor=.3, amp_tremor=.06, jitter=.01, shimmer=.06,
                    breath=.36, fry=.14, tilt=0, drive=0),
    "pleading": dict(whisper=0, raise_=1.8, spread=1.22, tremor=.5, amp_tremor=.09, jitter=.015, shimmer=.08,
                     breath=.36, fry=.2, tilt=0, drive=0),
}

# Each line is a list of events: ("in"/"out"/"hitch"/"pant", kind, gain dB), ("gap", seconds) and
# ("say", text, speed, options). Options: cracks [(seconds, semitones, width)], cut (keep fraction).
LINES = [
    ("n01", "whisper", "Is anyone... still out there?",
     [("in", "shaky", -15), ("gap", .1), ("say", "Is anyone...", .9, {}), ("gap", .5), ("hitch", "catch", -20),
      ("gap", .08), ("say", "still out there?", .86, {}), ("gap", .1), ("out", "shaky", -21)]),
    ("n02", "hushed", "Day forty-one. This is M.I.T. ...what's left of it.",
     [("in", "soft", -17), ("gap", .1), ("say", "Day forty-one.", .9, {}), ("gap", .48),
      ("say", "This is em eye tee.", .92, {}), ("gap", .55), ("in", "shaky", -22), ("gap", .06),
      ("say", "What's left of it.", .85, {})]),
    ("n03", "unsteady", "They told us to wait for the buses.",
     [("in", "soft", -17), ("gap", .09), ("say", "They told us...", .95, {}), ("gap", .26),
      ("say", "to wait for the buses.", .9, {})]),
    ("n04", "breaking", "The buses... never came.",
     [("in", "shaky", -16), ("gap", .1), ("say", "The buses...", .88, {}), ("gap", .55), ("hitch", "catch", -18),
      ("gap", .06), ("say", "never came.", .8, {"cracks": [(.05, 2.6, .05)]}), ("gap", .05), ("out", "shaky", -19)]),
    ("n05", "whisper", "They don't sleep. They just... wait.",
     [("in", "shaky", -16), ("gap", .08), ("say", "They don't sleep.", .9, {}), ("gap", .5),
      ("say", "They just...", .9, {}), ("gap", .62), ("hitch", "catch", -22), ("gap", .05),
      ("say", "wait.", .78, {})]),
    ("n06", "tense", "The dogs hear them first. Every time.",
     [("in", "quick", -16), ("gap", .07), ("say", "The dogs hear them first.", 1.08, {}), ("gap", .3),
      ("say", "Every time.", 1., {})]),
    ("n07", "shaky", "At night... they come up out of the river.",
     [("in", "soft", -17), ("gap", .09), ("say", "At night...", .9, {}), ("gap", .42),
      ("say", "they come up out of the river.", .94, {})]),
    ("n08", "panic", "There's too many... there's too many of them!",
     [("pant", 1, -9), ("gap", .02), ("say", "There's too many", 1.22, {"cut": .74}), ("gap", .07),
      ("in", "gasp", -11), ("gap", .03), ("say", "there's too many of them!", 1.18, {"cracks": [(.62, 1.6, .07)]}),
      ("gap", .04), ("pant", 2, -10)]),
    ("n09", "crying", "I'm not gonna make it.",
     [("in", "shaky", -15), ("gap", .08), ("say", "I'm not...", .85, {}), ("gap", .45), ("hitch", "sob", -17),
      ("gap", .07), ("say", "gonna make it.", .84, {"cracks": [(.18, 2.2, .06)]}), ("gap", .05),
      ("out", "shaky", -18)]),
    ("n10", "fragile", "So I'm leaving the light on.",
     [("in", "slow", -18), ("gap", .1), ("say", "So", .85, {}), ("gap", .36),
      ("say", "I'm leaving the light on.", .88, {})]),
    ("n11", "pleading", "If you can see it... please. Come find us.",
     [("in", "shaky", -16), ("gap", .08), ("say", "If you can see it...", .9, {}), ("gap", .48),
      ("say", "please.", .82, {"cracks": [(.06, 2.4, .06)]}), ("gap", .5), ("hitch", "catch", -19), ("gap", .05),
      ("say", "Come find us.", .84, {}), ("gap", .05), ("out", "shaky", -19)]),
]


# ------------------------------------------------------------------ analysis
def yin(x, sr, fmin=60, fmax=420, hop=.005, win=.032, thr=.2):
    """YIN pitch track: (f0 per hop with 0 where unvoiced, aperiodicity per hop)."""
    x = x / (np.max(np.abs(x)) + 1e-12)
    n, h = int(win * sr), int(hop * sr)
    tmax, tmin = int(sr / fmin), int(sr / fmax)
    pad = np.concatenate([x, np.zeros(n + tmax)])
    f0, ap = [], []
    for s in range(0, len(x), h):
        fr = pad[s:s + n + tmax]
        ref = fr[:n]
        lag = sliding_window_view(fr, n)[:tmax]
        d = np.sum((lag - ref) ** 2, axis=1)
        cm = np.ones_like(d)
        cm[1:] = d[1:] * np.arange(1, tmax) / np.maximum(np.cumsum(d[1:]), 1e-12)
        idx = np.where(cm[tmin:] < thr)[0]
        if np.sqrt(np.mean(ref ** 2)) < .015 or not len(idx):
            f0.append(0.)
            ap.append(float(np.min(cm[tmin:])))
            continue
        t = idx[0] + tmin
        while t + 1 < tmax and cm[t + 1] < cm[t]:
            t += 1
        a, b, c = cm[t - 1], cm[t], cm[min(t + 1, tmax - 1)]
        f0.append(sr / (t + .5 * (a - c) / (a - 2 * b + c + 1e-12)))
        ap.append(float(b))
    f0 = np.array(f0)
    # Drop isolated octave errors and voiced blips shorter than 30 ms.
    v = f0 > 0
    if v.sum() > 4:
        lf = np.log2(np.where(v, f0, np.median(f0[v])))
        med = signal.medfilt(lf, 7)
        f0[v & (np.abs(lf - med) > .5)] = 0
    v = f0 > 0
    for a, b in runs(v):
        if (b - a) * hop < .03:
            f0[a:b] = 0
    return f0, np.array(ap)


def runs(mask):
    """[start, end) index pairs of the True runs in a boolean array."""
    m = np.concatenate([[False], mask, [False]]).astype(np.int8)
    d = np.diff(m)
    return list(zip(np.where(d == 1)[0], np.where(d == -1)[0]))


def band_noise(rng, n, rate, lo, hi):
    """Unit-std noise band-limited to [lo, hi] Hz, generated at a control rate, length n samples."""
    ctrl = 200
    m = int(n / rate * ctrl) + 8
    z = signal.sosfiltfilt(signal.butter(2, [lo, hi], btype="band", fs=ctrl, output="sos"), rng.standard_normal(m + 200))[100:100 + m]
    z /= np.std(z) + 1e-12
    return np.interp(np.arange(n) / rate * ctrl, np.arange(m), z)


def envelope(x, sr, win=.01):
    k = max(1, int(win * sr))
    return np.sqrt(np.convolve(x ** 2, np.ones(k) / k, "same"))


# ------------------------------------------------------------------ voice
def psola(x, style, opts, rng):
    """Re-voice x (24 kHz) with fear: raised, wider, trembling, jittery pitch, formants kept."""
    hop = int(.005 * KR)
    f0, _ = yin(x, KR)
    v = f0 > 0
    if v.sum() < 6:
        return x
    frames = np.arange(len(f0))
    filled = np.interp(frames, frames[v], f0[v])
    n = np.arange(len(x))
    period = KR / np.interp(n / hop, frames, filled)
    st_rel = 12 * np.log2(np.interp(n / hop, frames, filled) / np.median(f0[v]))
    st = style["raise_"] + (style["spread"] - 1) * np.clip(st_rel, -8, 8)
    trem = band_noise(rng, len(x), KR, 4, 9)
    st = st + style["tremor"] * trem
    for at, height, width in opts.get("cracks", []):
        st = st + height * np.exp(-.5 * ((n / KR - at) / width) ** 2)
    amp = 1 + style["amp_tremor"] * trem + .5 * style["amp_tremor"] * band_noise(rng, len(x), KR, 2, 6)
    # Creak on the end of the phrase: the last voiced stretch slows, roughens and alternates.
    fry = np.zeros(len(x))
    vr = runs(v)
    if style["fry"] and vr:
        end = vr[-1][1] * hop
        start = max(vr[-1][0] * hop, end - int(style["fry"] * KR))
        ramp = np.clip((n - start) / (.08 * KR), 0, 1) * (n < end + hop)
        fry = ramp * (n >= start)
        st = st - 2.5 * fry
    lp = signal.sosfiltfilt(signal.butter(4, 320, fs=KR, output="sos"), x)
    out = np.zeros(len(x) + KR)
    mask = np.zeros(len(x))
    ramp_len = int(.006 * KR)
    for a, b in vr:
        s, e = a * hop, min(len(x) - 1, b * hop)
        t0 = int(period[s])
        if e - s < 3 * t0:
            continue
        marks = [s + int(np.argmax(lp[s:s + t0]))]
        while True:
            t = period[marks[-1]]
            q = marks[-1] + t
            if q >= e + .5 * t or q + 1.25 * t >= len(x):
                break
            lo, hi = int(q - .25 * t), min(int(q + .25 * t), len(x) - 1)
            if hi <= lo:
                break
            marks.append(lo + int(np.argmax(lp[lo:hi])))
        marks = np.array(marks)
        if len(marks) < 3:
            continue
        # Local period from the marks themselves, so an unshifted pass lands every pulse where it was.
        gaps = np.diff(marks).astype(float)
        local = lambda t: float(np.interp(t, (marks[:-1] + marks[1:]) / 2, gaps))
        ts, k = float(marks[0]), 0
        while ts < marks[-1]:
            i = int(np.clip(np.searchsorted(marks, ts), 1, len(marks) - 1))
            j = i if abs(marks[i] - ts) < abs(marks[i - 1] - ts) else i - 1
            m = marks[j]
            T = int(round(.5 * (gaps[max(j - 1, 0)] + gaps[min(j, len(gaps) - 1)])))
            lo, hi = max(0, m - T), min(len(x), m + T + 1)
            seg = x[lo:hi] * np.hanning(2 * T + 1)[lo - (m - T):hi - (m - T)]
            p = int(ts)
            f = 2 ** (st[p] / 12)
            g = amp[p] * (1 + style["shimmer"] * rng.standard_normal()) * (1 - .45 * fry[p] * (k % 2)) / f
            at = p - (m - lo) + int(KR / 2)
            out[at:at + len(seg)] += g * seg
            jit = style["jitter"] + .06 * fry[p]
            ts += local(ts) / f * (1 + jit * rng.standard_normal())
            k += 1
        # Hand over to the re-voiced signal one period inside each end, where its windows are whole.
        r0, r1 = int(period[marks[0]]), int(period[marks[-1]])
        if marks[-1] - marks[0] > r0 + r1:
            mask[marks[0]:marks[0] + r0] = np.maximum(mask[marks[0]:marks[0] + r0], np.linspace(0, 1, r0))
            mask[marks[0] + r0:marks[-1] - r1] = 1
            mask[marks[-1] - r1:marks[-1]] = np.maximum(mask[marks[-1] - r1:marks[-1]], np.linspace(1, 0, r1))
    out = out[KR // 2:KR // 2 + len(x)]
    win = np.hanning(2 * ramp_len + 1)
    mask = np.clip(np.convolve(mask, win / win.sum(), "same"), 0, 1)
    return out * mask + x * (1 - mask)


def lpc_noise(x, rng, order=28, frame=.02, hop=.005, pre=.95, post=.88):
    """The same words, excited by noise instead of the vocal folds: a whisper."""
    n, h = int(frame * KR), int(hop * KR)
    win = np.hanning(n)
    xe = signal.lfilter([1, -pre], [1], np.concatenate([x, np.zeros(n)]))
    y = np.zeros(len(xe) + n)
    for s in range(0, len(x), h):
        fr = xe[s:s + n] * win
        r = np.correlate(fr, fr, "full")[n - 1:n + order]
        if r[0] < 1e-9:
            continue
        r[0] *= 1.0001
        try:
            a = solve_toeplitz(r[:order], r[1:order + 1])
        except np.linalg.LinAlgError:
            continue
        noise = signal.lfilter([1], np.concatenate([[1], -a]), rng.standard_normal(n + 256))[256:] * win
        y[s:s + n] += noise * np.sqrt(np.sum(fr ** 2) / (np.sum(noise ** 2) + 1e-12))
    y = signal.lfilter([1], [1, -post], y[:len(x)]) / np.sqrt(1.5)
    # Keep the syllable rhythm of the original.
    ex, ey = envelope(x, KR, .012), envelope(y, KR, .012)
    gain = np.clip(ex / (ey + 1e-6), 0, 8)
    return y * signal.sosfiltfilt(signal.butter(2, 40, fs=KR, output="sos"), gain)


def frightened(x, style, opts, rng):
    """One phrase from Kokoro (24 kHz) to a frightened delivery (24 kHz)."""
    if opts.get("cut"):
        keep = int(len(x) * opts["cut"])
        x = x[:keep] * np.concatenate([np.ones(keep - int(.012 * KR)), np.linspace(1, 0, int(.012 * KR))])
    x = x / (np.max(np.abs(x)) + 1e-12) * .5
    w = style["whisper"]
    voiced = psola(x, style, opts, rng) if w < 1 else x
    whisper = lpc_noise(x, rng) if (w > 0 or style["breath"] > 0) else None
    if w >= 1:
        y = whisper * (1 + style["amp_tremor"] * band_noise(rng, len(x), KR, 6, 10))
        y *= 1 + style["shimmer"] * band_noise(rng, len(x), KR, 15, 40)
    else:
        aspiration = signal.sosfiltfilt(signal.butter(2, 1200, "high", fs=KR, output="sos"), whisper)
        y = voiced * (1 - .25 * style["breath"]) + style["breath"] * aspiration
        if w > 0:
            wt = np.clip(w + style.get("flutter", 0) * band_noise(rng, len(x), KR, 1.5, 4), 0, 1)
            y = np.sqrt(1 - wt) * y + np.sqrt(wt) * whisper * (1 + style["amp_tremor"] * band_noise(rng, len(x), KR, 6, 10))
    if style["tilt"]:
        y = y + (10 ** (style["tilt"] / 20) - 1) * signal.sosfiltfilt(signal.butter(2, 1500, "high", fs=KR, output="sos"), y)
    if style["drive"]:
        k = 1 + 3 * style["drive"]
        y = np.tanh(k * y / (np.max(np.abs(y)) + 1e-12)) / np.tanh(k)
    return y


# ------------------------------------------------------------------ breaths
def breath_bank():
    """Inhales and exhales sliced from the Sonniss panting take, at 48 kHz."""
    sr, x = wavfile.read(PANT)
    x = x.astype(np.float64)
    x = x.mean(1) if x.ndim > 1 else x
    x = signal.resample_poly(x / np.max(np.abs(x)), SR, sr)
    x = signal.sosfiltfilt(signal.butter(4, 14000, fs=SR, output="sos"), x)
    x = signal.sosfiltfilt(signal.butter(2, 90, "high", fs=SR, output="sos"), x)
    env = envelope(x, SR, .01)
    loud = env > np.max(env) * 10 ** (-44 / 20)
    seg = [(a, b) for a, b in runs(loud) if b - a > .15 * SR]
    # Merge splits shorter than 40 ms.
    merged = []
    for a, b in seg:
        if merged and a - merged[-1][1] < .04 * SR:
            merged[-1] = (merged[-1][0], b)
        else:
            merged.append((a, b))
    clips = []
    for a, b in merged:
        a, b = max(0, a - int(.02 * SR)), min(len(x), b + int(.03 * SR))
        c = x[a:b].copy()
        f = int(.015 * SR)
        c[:f] *= np.linspace(0, 1, f)
        c[-int(.04 * SR):] *= np.linspace(1, 0, int(.04 * SR))
        clips.append(c / np.max(np.abs(c)))
    level = [np.sqrt(np.mean(c ** 2)) for c in clips]
    # Panting alternates: the forceful 'hah' (exhale) is louder than the draw (inhale).
    cut = np.median(level)
    return ({"inhale": [c for c, l in zip(clips, level) if l <= cut], "exhale": [c for c, l in zip(clips, level) if l > cut],
             "pairs": clips})


def tremble(c, rng, rate=(9, 13), depth=.6):
    t = np.arange(len(c)) / SR
    f = rng.uniform(*rate) * (1 + .15 * band_noise(rng, len(c), SR, .5, 2))
    phase = 2 * np.pi * np.cumsum(f) / SR
    return c * (1 - depth * (.5 + .5 * np.sin(phase + rng.uniform(0, 6.28))))


def stretch(c, factor):
    """Slow a breath by resampling (also darkens it a little, like a deeper draw)."""
    return signal.resample(c, int(len(c) * factor))


def breath(bank, kind, rng):
    inh = bank["inhale"][rng.integers(len(bank["inhale"]))]
    exh = bank["exhale"][rng.integers(len(bank["exhale"]))]
    if kind == "soft":
        c = stretch(inh, 1.35)
    elif kind == "slow":
        c = stretch(inh, 1.6)
    elif kind == "shaky":
        c = tremble(stretch(inh, 1.45), rng)
    elif kind == "quick":
        c = inh[:int(.24 * SR)]
    elif kind == "gasp":
        c = stretch(inh, .85)[:int(.26 * SR)]
        c = signal.sosfiltfilt(signal.butter(2, 900, "high", fs=SR, output="sos"), c)
    elif kind == "catch":
        c = stretch(inh, 1.1)[int(.04 * SR):int(.2 * SR)]
    elif kind == "sob":
        c = tremble(stretch(inh, 1.2)[:int(.34 * SR)], rng, (6, 8), .75)
    elif kind == "exhale_shaky":
        c = tremble(stretch(exh, 1.5), rng, (7, 10), .55)
        c = signal.sosfiltfilt(signal.butter(2, 3500, fs=SR, output="sos"), c)
    else:
        raise ValueError(kind)
    f = min(len(c) // 3, int(.02 * SR))
    c = c.copy()
    c[:f] *= np.linspace(0, 1, f)
    c[-f:] *= np.linspace(1, 0, f)
    return c / (np.max(np.abs(c)) + 1e-12)


# ------------------------------------------------------------------ microphone
def shelf(x, f0, gain_db, sr=SR, kind="low"):
    """RBJ shelving biquad."""
    A = 10 ** (gain_db / 40)
    w = 2 * np.pi * f0 / sr
    cs, sn = np.cos(w), np.sin(w)
    al = sn / 2 * np.sqrt(2)
    s = 1 if kind == "low" else -1
    b = [A * ((A + 1) - s * (A - 1) * cs + 2 * np.sqrt(A) * al), s * 2 * A * ((A - 1) - s * (A + 1) * cs),
         A * ((A + 1) - s * (A - 1) * cs - 2 * np.sqrt(A) * al)]
    a = [(A + 1) + s * (A - 1) * cs + 2 * np.sqrt(A) * al, -s * 2 * ((A - 1) + s * (A + 1) * cs),
         (A + 1) + s * (A - 1) * cs - 2 * np.sqrt(A) * al]
    return signal.lfilter(b, a, x)


def smooth_gain(g, attack, release):
    out = np.empty_like(g)
    a, r = np.exp(-1 / (attack * SR)), np.exp(-1 / (release * SR))
    y = 1.
    for i, v in enumerate(g):
        c = a if v < y else r
        y = c * y + (1 - c) * v
        out[i] = y
    return out


def air(x, rng):
    """Kokoro stops at 12 kHz; let sibilants and breath carry on above it."""
    band = signal.sosfiltfilt(signal.butter(4, [5000, 11000], btype="band", fs=SR, output="sos"), x)
    env = signal.sosfiltfilt(signal.butter(2, 250, fs=SR, output="sos"), np.abs(band))
    hiss = signal.sosfiltfilt(signal.butter(4, [11500, 17500], btype="band", fs=SR, output="sos"), rng.standard_normal(len(x)))
    return x + .5 * np.clip(env, 0, None) * hiss


def mic(x):
    x = signal.sosfilt(signal.butter(2, 70, "high", fs=SR, output="sos"), x)
    x = shelf(x, 160, 2.5)
    x = shelf(x, 9000, -1.5, kind="high")
    # Split-band de-esser.
    lo = signal.sosfiltfilt(signal.butter(4, 5500, fs=SR, output="sos"), x)
    hi = x - lo
    ratio = envelope(hi, SR, .005) / (envelope(x, SR, .005) + 1e-9)
    hi *= smooth_gain(np.clip((.42 / (ratio + 1e-9)) ** .7, .35, 1), .001, .03)
    x = lo + hi
    # Gentle RMS compression, 2.5:1 above -22 dB with a soft knee.
    x /= np.max(np.abs(x)) + 1e-12
    lvl = 20 * np.log10(envelope(x, SR, .01) + 1e-9)
    over = lvl + 22
    knee = 6
    red = np.where(over <= -knee / 2, 0, np.where(over >= knee / 2, over * (1 - 1 / 2.5),
                   (1 - 1 / 2.5) * (over + knee / 2) ** 2 / (2 * knee)))
    x *= smooth_gain(10 ** (-red / 20), .005, .12)
    return x / (np.max(np.abs(x)) + 1e-12) * 10 ** (-3 / 20)


# ------------------------------------------------------------------ assembly
def save(path, x):
    with wave.open(str(path), "wb") as w:
        w.setparams((1, 2, SR, 0, "NONE", ""))
        w.writeframes(np.int16(np.clip(x, -1, 1) * 32767).tobytes())


def kokoro():
    sys.path.insert(0, str(SAVED / "VoiceTools"))
    from kokoro_onnx import Kokoro
    k = Kokoro(str(SAVED / "kokoro-v1.0.onnx"), str(SAVED / "voices-v1.0.bin"))
    style = sum(w * k.get_voice_style(v) for v, w in VOICE.items())
    return k, style


def perform(k, voice, bank, index, style_name, events):
    style = STYLES[style_name]
    rng = np.random.default_rng(4100 + 37 * index)
    n = int(30 * SR)
    speech, breaths = np.zeros(n), np.zeros(n)
    cursor = int(.15 * SR)
    for ev in events:
        kind = ev[0]
        if kind == "gap":
            cursor += int(ev[1] * rng.uniform(.88, 1.15) * SR)
        elif kind == "say":
            _, text, speed, opts = ev
            x, rate = k.create(text, voice=voice, speed=speed, lang="en-us")
            assert rate == KR
            y = signal.resample_poly(frightened(x.astype(np.float64), style, opts, rng), 2, 1)
            speech[cursor:cursor + len(y)] += y / (np.max(np.abs(y)) + 1e-12)
            cursor += len(y)
        elif kind in ("in", "hitch", "out"):
            _, what, gain = ev
            c = breath(bank, "exhale_shaky" if kind == "out" else what, rng) * 10 ** (gain / 20)
            at = cursor - int(.04 * SR) if kind == "out" else cursor
            breaths[at:at + len(c)] += c
            cursor = at + (int(len(c) * .55) if kind == "out" else len(c))
        elif kind == "pant":
            _, count, gain = ev
            for _ in range(count):
                i = rng.integers(len(bank["pairs"]) // 2) * 2
                for c in bank["pairs"][i:i + 2]:
                    c = c * 10 ** (gain / 20)
                    breaths[cursor:cursor + len(c)] += c
                    cursor += int(len(c) * .92)
    end = cursor + int(.35 * SR)
    speech, breaths = air(speech[:end], rng), breaths[:end]
    env = envelope(speech, SR, .01)
    on = np.where(env > np.max(env) * 10 ** (-40 / 20))[0]
    mix = mic(speech + breaths)
    f = int(.05 * SR)
    mix[-f:] *= np.linspace(1, 0, f)
    return mix, on[0] / SR, on[-1] / SR


# ------------------------------------------------------------------ checks
def spectrogram(x, sr, title, fmax=16000, width=1400, height=260):
    n, h = 1024, 256
    win = np.hanning(n)
    fr = np.array([np.abs(np.fft.rfft(x[i:i + n] * win)) for i in range(0, max(1, len(x) - n), h)]).T
    freqs = np.fft.rfftfreq(n, 1 / sr)
    S = 20 * np.log10(fr[freqs <= fmax] + 1e-7)
    S = np.clip((S - S.max() + 80) / 80, 0, 1)
    img = cv2.applyColorMap(cv2.resize((np.flipud(S) * 255).astype(np.uint8), (width, height), interpolation=cv2.INTER_AREA),
                            cv2.COLORMAP_MAGMA)
    cv2.putText(img, title, (8, 20), cv2.FONT_HERSHEY_SIMPLEX, .55, (255, 255, 255), 1)
    return img


def contour(tracks, width=1400, height=180, lo=70, hi=330):
    """Pitch tracks (f0 at 5 ms hops) drawn over a log-frequency grid."""
    img = np.full((height, width, 3), 18, np.uint8)
    for hz in (100, 150, 200, 300):
        y = int(height - (np.log2(hz / lo) / np.log2(hi / lo)) * height)
        cv2.line(img, (0, y), (width, y), (55, 55, 55), 1)
        cv2.putText(img, f"{hz}", (4, y - 2), cv2.FONT_HERSHEY_SIMPLEX, .35, (120, 120, 120), 1)
    for f0, colour, label in tracks:
        xs = np.linspace(0, width - 1, len(f0))
        for x, f in zip(xs, f0):
            if f > 0:
                cv2.circle(img, (int(x), int(height - (np.log2(f / lo) / np.log2(hi / lo)) * height)), 1, colour, -1)
    cv2.putText(img, "  ".join(t[2] for t in tracks), (60, 14), cv2.FONT_HERSHEY_SIMPLEX, .4, (220, 220, 220), 1)
    return img


def level_plot(x, sr, width=1400, height=90):
    img = np.full((height, width, 3), 18, np.uint8)
    db = 20 * np.log10(envelope(x, sr, .01)[::sr // 200] + 1e-6)
    xs = np.linspace(0, width - 1, len(db))
    pts = np.stack([xs, height - (np.clip(db, -60, 0) + 60) / 60 * height], 1).astype(np.int32)
    cv2.polylines(img, [pts], False, (90, 200, 255), 1)
    return img


def pitch_stats(x, sr):
    y = signal.resample_poly(x, 1, sr // 16000)
    f0, ap = yin(y, 16000)
    v = f0 > 0
    if v.sum() < 5:
        return f0, dict(voiced=float(v.mean()))
    st = 12 * np.log2(f0[v] / np.median(f0[v]))
    lf = 12 * np.log2(np.where(v, f0, 1))
    local = np.abs(lf - signal.medfilt(lf, 5))[v]
    return f0, dict(voiced=float(v.mean()), median_hz=float(np.median(f0[v])),
                    range_st=float(np.percentile(st, 95) - np.percentile(st, 5)), wobble_st=float(np.mean(local)))


def verify_shift(k, voice):
    """Request +0.5..+3 st from psola on a clean Kokoro phrase and measure the per-frame F0 ratio."""
    x, _ = k.create("They told us to wait for the buses and the dogs hear them first.", voice=voice, speed=1., lang="en-us")
    x = x.astype(np.float64)
    x = x / np.max(np.abs(x)) * .5
    f0, _ = yin(x, KR)
    res = {}
    for req in (.5, 1., 2., 3.):
        st = dict(STYLES["hushed"], raise_=req, spread=1, tremor=0, amp_tremor=0, jitter=0, shimmer=0, fry=0)
        f, _ = yin(psola(x, st, {}, np.random.default_rng(1)), KR)
        ok = (f > 0) & (f0 > 0)
        res[req] = round(float(np.median(12 * np.log2(f[ok] / f0[ok]))), 2)
        print(f"psola raise requested +{req} st, measured {res[req]:+.2f} st")
        assert abs(res[req] - req) <= .3
    return res


def main():
    for d in (OUT, OUT / "dry", OUT / "analysis"):
        d.mkdir(parents=True, exist_ok=True)
    k, voice = kokoro()
    shifts = verify_shift(k, voice)
    bank = breath_bank()
    print(f"breaths: {len(bank['inhale'])} inhales, {len(bank['exhale'])} exhales")
    manifest, preview, sheet = {}, [], []
    for i, (lid, style, text, events) in enumerate(LINES):
        mix, onset, end = perform(k, voice, bank, i, style, events)
        save(OUT / f"{lid}.wav", mix)
        dry, _ = k.create(text, voice=voice, speed=1., lang="en-us")
        dry = signal.resample_poly(dry.astype(np.float64), 2, 1)
        dry = dry / np.max(np.abs(dry)) * 10 ** (-3 / 20)
        save(OUT / "dry" / f"{lid}.wav", dry)
        manifest[lid] = dict(text=text, style=style, duration_s=round(len(mix) / SR, 3),
                             speech_onset_s=round(onset, 3), speech_end_s=round(end, 3))
        preview += [mix, np.zeros(int(1.5 * SR))]
        f0d, sd = pitch_stats(dry, SR)
        f0p, sp = pitch_stats(mix, SR)
        clipped = int(np.sum(np.abs(mix) > .999))
        print(f"{lid} {style:9s} {len(mix)/SR:5.2f}s words {onset:4.2f}-{end:4.2f}s peak {20*np.log10(np.max(np.abs(mix))):5.1f} dBFS "
              f"clipped {clipped} | dry {fmt(sd)} | out {fmt(sp)}")
        panel = np.vstack([spectrogram(dry, SR, f"{lid} dry Kokoro"), spectrogram(mix, SR, f"{lid} {style}: {text}"),
                           contour([(f0d, (140, 140, 140), "dry pitch (grey)"), (f0p, (80, 220, 255), "processed (amber)")]),
                           level_plot(mix, SR)])
        cv2.imwrite(str(OUT / "analysis" / f"{lid}.png"), panel)
        sheet.append(spectrogram(mix, SR, f"{lid} {style}", width=1400, height=150))
    save(OUT / "preview.wav", np.concatenate(preview))
    cv2.imwrite(str(OUT / "analysis" / "overview.png"), np.vstack(sheet))
    (OUT / "narration.json").write_text(json.dumps(dict(voice=VOICE, sample_rate=SR, measured_pitch_shift_st=shifts, lines=manifest), indent=2))


def fmt(s):
    if "median_hz" not in s:
        return f"voiced {s['voiced']:.2f}"
    return f"voiced {s['voiced']:.2f} F0 {s['median_hz']:5.1f} Hz range {s['range_st']:4.1f} st wobble {s['wobble_st']:.2f} st"


if __name__ == "__main__":
    main()
