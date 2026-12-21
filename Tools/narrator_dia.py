"""Frightened male narrator for the Last Light trailer, made with Dia 1.6B and checked with Whisper.

Pipeline (all resumable; everything lands in Saved/Trailer/Narration3):
  cast    generate frightened ~10 s casting takes from many seeds (no prompt), verify with Whisper,
          keep male voices (median voiced F0 85-165 Hz), rank by expressiveness, pick one -> casting/
  gen     generate passages that group neighbouring lines, every take cloned from the casting take
          (audio prompt + its exact transcript prepended) -> takes/
  select  Whisper (word timestamps) -> split passages into lines -> exact-word check ->
          objective fear ranking -> d01..d17.wav, r01.wav, alts/, narration.json, preview.wav
  all     cast + gen + select

Usage (PowerShell, from anywhere; PY is a Python 3.10 with torch + CUDA, Dia in Saved/TTSTools/dia):
  & PY Tools/narrator_dia.py cast --seeds 14
  & PY Tools/narrator_dia.py gen --takes 8            # [--passages p1,p2] [--first 0]
  & PY Tools/narrator_dia.py select
Needs only: Dia-1.6B-0626 weights and openai/whisper-small.en in HF_HOME (= Saved/TTSModels).

Why the first attempt ran away (10-16 s of non-speech): it fed single sentences of ~3 s (Dia is
documented to be unstable under ~5 s), used temperature 1.8 / top_p 0.9 (far outside the 1.2-1.4 range),
put the cloning transcript and the new text both under [S1] separated by a newline, never ended with the
documented trailing speaker tag, and capped max_tokens at 1500 (17 s). Dia stops only when the model
emits an EOS token; if it does not, it fills max_tokens. Here every call gets a tight max_tokens
(prompt tokens + expected speech seconds * 86 * margin) so a runaway is bounded and then rejected by
Whisper / the checks.
"""
import argparse, difflib, json, os, re, sys, time
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly, medfilt

ROOT = Path(__file__).resolve().parents[1]
SAVED = ROOT / "Saved"
OUT = SAVED / "Trailer" / "Narration3"
CAST = OUT / "casting"
TAKES = OUT / "takes"
ALTS = OUT / "alts"
os.environ.setdefault("HF_HOME", str(SAVED / "TTSModels"))
sys.path.insert(0, str(SAVED / "TTSTools" / "dia"))
DIA_SR = 44100
OUT_SR = 48000
TOKENS_PER_S = 86

# ------------------------------------------------------------------------------------ script
LINES = {
    "d01": ("whisper, very close to the mic", "Day forty-one... same channel."),
    "d02": ("whisper, shaking", "If anyone's out there... answer me."),
    "d03": ("haunted, quiet memory", "Forty-one days ago... the worst thing on this campus was a deadline."),
    "d04": ("whisper", "Nobody noticed. Not at first."),
    "d05": ("bitter, unsteady", "They told us to wait for the buses."),
    "d06": ("flat, breaking", "We waited."),
    "d07": ("bitter", "The last helicopter... didn't even slow down."),
    "d08": ("soft, tired", "I'm not alone. Not completely."),
    "d09": ("tense whisper", "They hear them first. Every time."),
    "d10": ("terrified whisper", "They don't sleep. They wait."),
    "d11": ("terrified whisper, breathing", "They're in the walls... I can hear them breathing."),
    "d12": ("shaking", "At night... they come up out of the river."),
    "d13": ("panic, near-shouting", "There's too many... there's too many of them!"),
    "d14": ("screamed", "Run!"),
    "d15": ("whispered, close to tears", "I've done the math... I'm not going to make it."),
    "d16": ("fragile", "So every night... I turn the lights on."),
    "d17": ("quiet resolve", "Not for me. For whoever comes next."),
    "r01": ("second speaker [S2], calm but urgent rescuer on a radio", "We see your light... we're coming."),
}
IDS = list(LINES)
SECOND = {"r01"}     # not the narrator: no voice-range check

CAST_TEXT = ("[S1] (inhales) I don't... I don't know how long the batteries will last. "
             "(breathes) If you're hearing this, please... please answer.")
CAST_WORDS = "I don't... I don't know how long the batteries will last. If you're hearing this, please... please answer."

# passage name -> (dia text after the clone transcript, [line ids], expected speech seconds)
# p* = first round (old wording) generated earlier; only lines whose text is unchanged are reused (ids below).
# q* = the current script. Only Dia-supported nonverbal tags are used.
PASSAGES = {
    "p1a": ("[S1] (inhales) Is anyone... still out there? (breathes) Day forty-one. This is M.I.T. ...what's left of it.", [], 9.0),
    "p1b": ("[S1] (inhales) Is anyone... still out there? (breathes) Day forty-one. This is MIT ...what's left of it.", [], 9.0),
    "p1c": ("[S1] (inhales) Is anyone... still out there? (breathes) Day forty-one. This is M I T ...what's left of it.", [], 9.0),
    "p2": ("[S1] (sighs) They told us to wait for the buses. (exhales) The buses... never came. "
           "(breathes) The last helicopter... left without us.", ["d05"], 13.0),
    "p3": ("[S1] (inhales) They don't sleep. They just... wait. The dogs hear them first. Every time. "
           "(breathes) At night... they come up out of the river.", ["d12"], 13.0),
    "p4": ("[S1] (gasps) Oh god, no, no... (inhales) There's too many... there's too many of them! "
           "Go, go, go!", ["d13"], 9.0),
    "p5": ("[S1] (exhales) I'm not gonna make it. (sighs) So I'm leaving the light on. "
           "(inhales) If you can see it... please. Come find us.", [], 13.0),
    "q1": ("[S1] (inhales) Day forty-one... same channel. (exhales) If anyone's out there... answer me.", ["d01", "d02"], 9.0),
    "q2": ("[S1] Forty-one days ago... the worst thing on this campus was a deadline. (sighs) Nobody noticed. Not at first.", ["d03", "d04"], 11.0),
    "q3": ("[S1] They told us to wait for the buses. (exhales) We waited. (sighs) The last helicopter... didn't even slow down.", ["d05", "d06", "d07"], 12.0),
    "q4": ("[S1] (sighs) I'm not alone. Not completely. (inhales) They hear them first. Every time.", ["d08", "d09"], 9.0),
    "q5": ("[S1] (inhales) They don't sleep. They wait. (gasps) They're in the walls... I can hear them breathing. "
           "(exhales) At night... they come up out of the river.", ["d10", "d11", "d12"], 15.0),
    "q6a": ("[S1] (gasps) There's too many... there's too many of them! Run!", ["d13", "d14"], 8.0),
    "q6b": ("[S1] (gasps) There's too many... there's too many of them! (screams) Run!", ["d13", "d14"], 8.0),
    "q7": ("[S1] (exhales) I've done the math... I'm not going to make it. (sighs) So every night... I turn the lights on. "
           "(inhales) Not for me. For whoever comes next.", ["d15", "d16", "d17"], 14.0),
    # second speaker: S2 answers; the text ends with the other tag [S1] (the usual trailing-tag trick)
    "r1": ("[S2] We see your light... we're coming.", ["r01"], 5.0),
}
# the trailing-speaker-tag trick: end the text with the *other* speaker tag
TRAIL = " [S2]"

# ------------------------------------------------------------------------------------ audio utils
def read_wav(p):
    sr, x = wavfile.read(str(p))
    if x.dtype == np.int16:
        x = x.astype(np.float64) / 32768
    else:
        x = x.astype(np.float64)
    if x.ndim > 1:
        x = x.mean(1)
    return x, sr


def write_wav16(p, x, sr):
    wavfile.write(str(p), sr, np.round(np.clip(x, -1, 1) * 32767).astype(np.int16))


def write_wav_f32(p, x, sr):
    wavfile.write(str(p), sr, x.astype(np.float32))


def resample(x, a, b):
    from math import gcd
    g = gcd(a, b)
    return resample_poly(x, b // g, a // g)


def yin(x, sr, fmin=60.0, fmax=400.0, hop_s=0.01, win_s=0.04, thr=0.2):
    """YIN pitch tracker. Returns per-frame (f0, periodicity r = 1 - d'min, rms)."""
    sr_a = 22050
    if sr != sr_a:
        x = resample(x, sr, sr_a)
    sr = sr_a
    W = int(win_s * sr)
    tmax = int(sr / fmin) + 1
    tmin = max(2, int(sr / fmax))
    hop = int(hop_s * sr)
    L = W + tmax
    n = max(0, (len(x) - L) // hop + 1)
    if n == 0:
        return np.zeros(0), np.zeros(0), np.zeros(0)
    idx = np.arange(L)[None, :] + hop * np.arange(n)[:, None]
    fr = x[idx]
    nfft = 1 << int(np.ceil(np.log2(L + W)))
    A = np.fft.rfft(fr[:, :W], nfft, axis=1)
    B = np.fft.rfft(fr, nfft, axis=1)
    r = np.fft.irfft(np.conj(A) * B, nfft, axis=1)[:, :tmax]
    sq = np.concatenate([np.zeros((n, 1)), np.cumsum(fr ** 2, axis=1)], axis=1)
    e0 = sq[:, W] - sq[:, 0]
    et = sq[:, W:W + tmax] - sq[:, 0:tmax]
    d = e0[:, None] + et - 2 * r
    d[:, 0] = 0
    taus = np.arange(tmax)[None, :]
    cm = np.cumsum(d[:, 1:], axis=1)
    cmnd = np.ones_like(d)
    cmnd[:, 1:] = d[:, 1:] * taus[:, 1:] / np.maximum(cm, 1e-12)
    f0 = np.zeros(n); per = np.zeros(n)
    rms = np.sqrt(e0 / W)
    for i in range(n):
        c = cmnd[i]
        seg = c[tmin:tmax - 1]
        below = np.where(seg < thr)[0]
        if len(below):
            t = below[0] + tmin
            while t + 1 < tmax - 1 and c[t + 1] < c[t]:
                t += 1
        else:
            t = int(np.argmin(seg)) + tmin
        if 1 <= t < tmax - 1:
            a, b, cc = c[t - 1], c[t], c[t + 1]
            den = a - 2 * b + cc
            tt = t + (0.5 * (a - cc) / den if abs(den) > 1e-12 else 0)
        else:
            tt = t
        f0[i] = sr / tt
        per[i] = 1 - c[t]
    return f0, per, rms


def analyse(x, sr):
    """Objective expressiveness proxies on a mono float signal."""
    f0, per, rms = yin(x, sr)
    if len(rms) < 5:
        return dict(f0_median=None, f0_std_st=0, energy_std_db=0, hnr_db=0, voiced_frac=0, rms_db=-120, breath_s=0, voiced_n=0)
    db = 20 * np.log10(rms + 1e-9)
    p95 = np.percentile(db, 95)
    active = db > p95 - 35
    voiced = active & (per > 0.75) & (f0 > 60) & (f0 < 400)
    f0m = f0.copy(); f0m[~voiced] = 0
    # drop isolated frames and octave jumps
    keep = voiced.copy()
    v = f0[voiced]
    med = float(np.median(v)) if len(v) >= 5 else None
    if med:
        keep &= (f0 > med * 0.6) & (f0 < med * 1.7)
    v = f0[keep]
    out = dict(voiced_n=int(keep.sum()), voiced_frac=float(keep.sum() / max(1, active.sum())))
    if len(v) >= 5:
        st = 12 * np.log2(v / np.median(v))
        out.update(f0_median=float(np.median(v)), f0_std_st=float(np.std(st)))
        p = np.clip(per[keep], 0.01, 0.99)
        out["hnr_db"] = float(np.mean(10 * np.log10(p / (1 - p))))
    else:
        out.update(f0_median=None, f0_std_st=0.0, hnr_db=0.0)
    out["energy_std_db"] = float(np.std(db[active])) if active.sum() > 3 else 0.0
    out["rms_db"] = float(np.mean(db[active])) if active.sum() else -120.0
    # breath proxy: active but unvoiced frames with noise-like (flat, bright) spectrum, runs 0.1-0.8 s
    out["breath_s"] = breath_seconds(x, sr, db, active, keep)
    return out


def breath_seconds(x, sr, db, active, voiced):
    sr2 = 22050
    y = resample(x, sr, sr2) if sr != sr2 else x
    hop = int(0.01 * sr2); W = int(0.04 * sr2)
    n = len(db)
    ok = np.zeros(n, bool)
    win = np.hanning(W)
    for i in range(n):
        s = i * hop
        fr = y[s:s + W]
        if len(fr) < W:
            break
        S = np.abs(np.fft.rfft(fr * win)) ** 2 + 1e-12
        fl = np.exp(np.mean(np.log(S))) / np.mean(S)
        cen = (S * np.arange(len(S))).sum() / S.sum() * sr2 / W / 1.0 / 2
        ok[i] = fl > 0.02 and cen > 1500
    cand = active & ~voiced & ok
    tot = 0; run = 0
    for c in list(cand) + [False]:
        if c:
            run += 1
        else:
            if 10 <= run <= 80:
                tot += run
            run = 0
    return tot * 0.01


def frame_db(x, sr, win_s=0.03, hop_s=0.01):
    W = int(win_s * sr); hop = int(hop_s * sr)
    n = max(1, (len(x) - W) // hop + 1)
    idx = np.arange(W)[None, :] + hop * np.arange(n)[:, None]
    idx = np.minimum(idx, len(x) - 1)
    return 20 * np.log10(np.sqrt(np.mean(x[idx] ** 2, axis=1)) + 1e-9)


# ------------------------------------------------------------------------------------ text norm
ONES = "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen".split()
TENS = "_ _ twenty thirty forty fifty sixty seventy eighty ninety".split()


def _num(n):
    if n < 20:
        return [ONES[n]]
    t, o = divmod(n, 10)
    return [TENS[t]] + ([ONES[o]] if o else [])


def norm_word(w):
    """One whisper/script word -> list of normalised tokens."""
    w = w.lower().replace("’", "'").strip()
    if re.fullmatch(r"\d{1,2}", w.strip(".,!?")):
        return _num(int(w.strip(".,!?")))
    w = w.replace("'", "")
    w = re.sub(r"[^a-z0-9\s]", " ", w)
    out = []
    for t in w.split():
        if t == "gonna":
            out += ["going", "to"]
        elif t.isdigit() and len(t) <= 2:
            out += _num(int(t))
        else:
            out.append(t)
    return out


def merge_mit(tok_times):
    """tok_times: list of (token, start, end). Merge 'm i t' into 'mit'."""
    out = []; i = 0
    while i < len(tok_times):
        if i + 2 < len(tok_times) and [tok_times[i][0], tok_times[i + 1][0], tok_times[i + 2][0]] == ["m", "i", "t"]:
            out.append(("mit", tok_times[i][1], tok_times[i + 2][2])); i += 3
        else:
            out.append(tok_times[i]); i += 1
    return out


def script_tokens(text):
    tt = []
    for w in re.sub(r"\.\.\.|\.\s*\.\s*\.", " ", text).replace("M.I.T.", "MIT").split():
        for t in norm_word(w):
            tt.append((t, 0, 0))
    return [t for t, _, _ in merge_mit(tt)]


def whisper_tokens(chunks):
    tt = []
    for c in chunks:
        s, e = c["timestamp"]
        for t in norm_word(c["text"]):
            tt.append((t, float(s or 0), float(e if e is not None else (s or 0) + 0.3)))
    return merge_mit(tt)


def find_seq(tokens, want):
    n = len(want)
    for i in range(len(tokens) - n + 1):
        if [t for t, _, _ in tokens[i:i + n]] == want:
            return i
    return -1


# ------------------------------------------------------------------------------------ models
_dia = None
_asr = None


def get_dia():
    global _dia
    if _dia is None:
        import torch
        from dia.model import Dia
        _dia = Dia.from_pretrained("nari-labs/Dia-1.6B-0626", compute_dtype=os.environ.get("DIA_DTYPE", "float32"))
    return _dia


def get_asr():
    global _asr
    if _asr is None:
        import torch
        from transformers import pipeline
        _asr = pipeline("automatic-speech-recognition", model="openai/whisper-small.en",
                        device=0 if torch.cuda.is_available() else -1,
                        dtype=torch.float16 if torch.cuda.is_available() else torch.float32)
    return _asr


def seed_all(s):
    import torch, random
    random.seed(s); np.random.seed(s); torch.manual_seed(s); torch.cuda.manual_seed_all(s)


def with_retry(fn, tries=6):
    import torch
    for k in range(tries):
        try:
            return fn()
        except torch.cuda.OutOfMemoryError:
            print("CUDA OOM, waiting 30 s (GPU is shared)", flush=True)
            torch.cuda.empty_cache(); time.sleep(30)
    raise RuntimeError("persistent CUDA OOM")


def transcribe(path, cache):
    """Whisper with word timestamps; cached by file name + mtime."""
    key = f"{path.name}:{int(path.stat().st_mtime)}"
    if key in cache:
        return cache[key]
    x, sr = read_wav(path)
    x16 = resample(x, sr, 16000).astype(np.float32)
    r = get_asr()({"raw": x16, "sampling_rate": 16000}, return_timestamps="word")
    res = dict(text=r["text"].strip(), chunks=[dict(text=c["text"], timestamp=list(c["timestamp"])) for c in r.get("chunks", [])])
    cache[key] = res
    return res


def load_json(p, default):
    return json.loads(p.read_text()) if p.exists() else default


def save_json(p, d):
    p.write_text(json.dumps(d, indent=1))


# ------------------------------------------------------------------------------------ cast
def cmd_cast(args):
    import torch
    CAST.mkdir(parents=True, exist_ok=True)
    man_p = CAST / "takes.json"
    man = load_json(man_p, {})
    dia = get_dia()
    text = CAST_TEXT + TRAIL
    exp_s = 12.0
    for k in range(args.seeds):
        seed = args.seed0 + k
        name = f"cast_{seed:04d}"
        p = CAST / f"{name}.wav"
        if p.exists():
            continue
        seed_all(seed)
        t0 = time.time()
        a = with_retry(lambda: dia.generate(text, max_tokens=int(exp_s * TOKENS_PER_S * 1.5), cfg_scale=3.0,
                                            temperature=1.3, top_p=0.95, cfg_filter_top_k=45, use_torch_compile=False))
        if a is None:
            print(name, "nothing generated"); continue
        x = np.asarray(a, dtype=np.float64).squeeze()
        write_wav_f32(p, x, DIA_SR)
        man[name] = dict(seed=seed, text=text, temperature=1.3, cfg_scale=3.0, top_p=0.95)
        print(name, f"{len(x)/DIA_SR:.1f}s", f"{time.time()-t0:.0f}s wall", flush=True)
        save_json(man_p, man)
    cast_pick(args)


def cast_pick(args):
    man = load_json(CAST / "takes.json", {})
    cache = load_json(CAST / "whisper.json", {})
    want = script_tokens(CAST_WORDS)
    rows = []
    for name, m in sorted(man.items()):
        p = CAST / f"{name}.wav"
        if not p.exists():
            continue
        w = transcribe(p, cache)
        toks = whisper_tokens(w["chunks"])
        i = find_seq(toks, want)
        x, sr = read_wav(p)
        row = dict(name=name, seed=m["seed"], whisper=w["text"], words_ok=i >= 0, duration_s=round(len(x) / sr, 2))
        if i >= 0:
            t0, t1 = toks[i][1], toks[i + len(want) - 1][2]
            row.update(speech_start=round(t0, 2), speech_end=round(t1, 2))
            seg = x[int(max(0, t0 - 0.6) * sr):int((t1 + 0.3) * sr)]
            row["trim"] = [round(max(0, t0 - 0.6), 3), round(min(len(x) / sr, t1 + 0.3), 3)]
            row.update({k: (round(v, 3) if isinstance(v, float) else v) for k, v in analyse(seg, sr).items()})
            med = row.get("f0_median")
            row["male"] = bool(med and 85 <= med <= 165)
            row["clip"] = bool(np.max(np.abs(x)) >= 0.999)
        rows.append(row)
    save_json(CAST / "whisper.json", cache)
    good = [r for r in rows if r["words_ok"] and r.get("male") and not r.get("clip") and r.get("voiced_n", 0) >= 30]
    def mm(k, inv=False):
        v = np.array([r[k] for r in good], float)
        z = (v - v.min()) / (np.ptp(v) + 1e-9)
        return 1 - z if inv else z
    if good:
        score = 0.4 * mm("f0_std_st") + 0.25 * mm("energy_std_db") + 0.2 * mm("hnr_db", inv=True) + 0.15 * mm("breath_s")
        for r, s in zip(good, score):
            r["score"] = round(float(s), 3)
        best = max(good, key=lambda r: r["score"])
    else:
        best = None
    save_json(CAST / "casting.json", dict(transcript_words=CAST_WORDS, text=CAST_TEXT, candidates=rows,
                                          chosen=best["name"] if best else None,
                                          criteria="male = median voiced F0 85-165 Hz; whisper exact words; rank = 0.4 f0 std + 0.25 energy std + 0.2 breathiness + 0.15 breath"))
    print(f"casting: {len(rows)} takes, {sum(r['words_ok'] for r in rows)} words ok, {len(good)} male+ok; chosen={best['name'] if best else None}")
    for r in sorted(rows, key=lambda r: -r.get("score", -1)):
        print(" ", r["name"], "ok" if r["words_ok"] else "xx", r.get("f0_median"), r.get("f0_std_st"), r.get("score"), "|", r["whisper"][:80])
    if best:
        sel = CAST / "chosen_prompt.wav"
        x, sr = read_wav(CAST / f"{best['name']}.wav")
        a, b = best["trim"]
        seg = x[int(a * sr):int(b * sr)]
        n = int(0.02 * sr); seg[:n] *= np.linspace(0, 1, n); seg[-n * 3:] *= np.linspace(1, 0, n * 3)
        write_wav_f32(sel, seg, sr)
        (CAST / "chosen_prompt.txt").write_text("[S1] " + CAST_WORDS)


# ------------------------------------------------------------------------------------ gen
def cmd_gen(args):
    import torch
    TAKES.mkdir(parents=True, exist_ok=True)
    man_p = TAKES / "takes.json"
    man = load_json(man_p, {})
    prompt_wav = CAST / "chosen_prompt.wav"
    if not prompt_wav.exists():
        sys.exit("no casting yet: run `cast` first")
    prompt_text = (CAST / "chosen_prompt.txt").read_text().strip()
    dia = get_dia()
    _px, _psr = read_wav(prompt_wav)   # torchaudio.load needs torchcodec (not installed): encode via scipy instead
    assert _psr == DIA_SR
    codes = dia._encode(torch.from_numpy(_px.astype(np.float32))[None].to(dia.device))
    prompt_tokens = int(codes.shape[0])
    print("prompt tokens", prompt_tokens, f"({prompt_tokens/TOKENS_PER_S:.1f}s)")
    names = args.passages.split(",") if args.passages else list(PASSAGES)
    temps = [1.2, 1.3, 1.4, 1.25, 1.35, 1.3, 1.2, 1.4]
    cfgs = [3.0, 3.0, 2.6, 3.4, 3.0, 2.8, 3.2, 3.0]
    for pn in names:
        text, ids, exp = PASSAGES[pn]
        if text.startswith("[S1] "):
            full = prompt_text + " " + text[5:] + TRAIL      # one continuous [S1] turn (no duplicated tag), then the trailing-tag trick
        else:                                                 # second speaker answers, text ends with the narrator tag
            full = prompt_text + " " + text + " [S1]"
        mt = prompt_tokens + int(exp * TOKENS_PER_S * 1.45) + 40
        todo = [k for k in range(args.first, args.first + args.takes) if f"{pn}_{k}" not in man]
        for b in range(0, len(todo), args.batch):
            ks = todo[b:b + args.batch]
            seed = 7000 + 131 * int(re.sub(r"\D", "", pn.replace("p", "").replace("a", "1").replace("b", "2").replace("c", "3")) or 0) + ks[0] * 17
            seed_all(seed)
            t0 = time.time()
            # sampling settings differ per batch (first take of the batch decides), 1.2-1.4 / cfg 2.6-3.4
            temp, cfg = temps[ks[0] % 8], cfgs[ks[0] % 8]
            res = with_retry(lambda: dia.generate([full] * len(ks), audio_prompt=[codes] * len(ks), max_tokens=mt,
                                                  cfg_scale=cfg, temperature=temp, top_p=0.95, cfg_filter_top_k=45,
                                                  use_torch_compile=False))
            if len(ks) == 1:
                res = [res]
            for k, a in zip(ks, res):
                if a is None:
                    continue
                x = np.asarray(a, dtype=np.float64).squeeze()
                write_wav_f32(TAKES / f"{pn}_{k}.wav", x, DIA_SR)
                man[f"{pn}_{k}"] = dict(passage=pn, seed=seed, text=full, temperature=temp, cfg_scale=cfg, top_p=0.95,
                                        max_tokens=mt, seconds=round(len(x) / DIA_SR, 2))
                print(f"{pn}_{k}", f"{len(x)/DIA_SR:.1f}s (cap {(mt - prompt_tokens)/TOKENS_PER_S:.1f}s)", flush=True)
            print(f"  batch {pn} {ks} {time.time()-t0:.0f}s wall", flush=True)
            save_json(man_p, man)


# ------------------------------------------------------------------------------------ select
def smooth_min(x, sr, lo, hi):
    """Time of the lowest-energy point in [lo, hi] seconds."""
    lo = max(0.0, lo); hi = max(lo + 0.01, hi)
    db = frame_db(x, sr)
    i0, i1 = int(lo / 0.01), max(int(lo / 0.01) + 1, int(hi / 0.01))
    seg = db[i0:i1]
    if len(seg) == 0:
        return lo
    return (i0 + int(np.argmin(seg))) * 0.01 + 0.015


def line_candidate(x, sr, toks, i, want, lid, passage_ids):
    """Cut one line out of a take; returns (clip44, info) or (None, reason)."""
    s0, s1 = toks[i][1], toks[i + len(want) - 1][2]
    dur = len(x) / sr
    prev_end = toks[i - 1][2] if i > 0 else 0.0
    next_start = toks[i + len(want)][1] if i + len(want) < len(toks) else dur
    lead_t = s0 - 0.35
    if i > 0 and prev_end > lead_t:
        cs = smooth_min(x, sr, prev_end, s0 - 0.08)
    else:
        cs = max(0.0, lead_t)
    tail_t = s1 + 0.4
    if next_start < tail_t:
        ce = smooth_min(x, sr, s1 + 0.05, next_start - 0.03)
    else:
        ce = min(dur, tail_t)
    ce = min(ce, dur)
    if ce - cs < 0.5:
        return None, "too short"
    clip = x[int(cs * sr):int(ce * sr)].copy()
    # Whisper stretches word ends across silence: trim to the real signal, 0.35 s after the last active frame
    # (and at most 0.3 s before the first one), but never inside the verified words.
    d0 = frame_db(clip, sr)
    act0 = np.where(d0 > np.percentile(d0, 95) - 32)[0]
    if len(act0):
        t_first = cs + act0[0] * 0.01
        t_last = cs + act0[-1] * 0.01 + 0.03
        cs2 = max(cs, min(t_first - 0.3, s0 - 0.05))
        ce2 = min(ce, max(t_last + 0.35, s0 + 0.3))
        if ce2 - cs2 >= 0.4:
            cs, ce = cs2, ce2
            clip = x[int(cs * sr):int(ce * sr)].copy()
    s1 = min(s1, ce)
    reasons = []
    if np.sum(np.abs(clip) >= 0.999) > 3:
        reasons.append("clipping")
    db = frame_db(clip, sr)
    p95 = np.percentile(db, 95)
    # internal silence > 1 s between the line's first and last word
    a, b = int((s0 - cs) / 0.01), int((s1 - cs) / 0.01)
    sil = db < p95 - 50
    run = mx = 0
    for v in sil[max(0, a):b]:
        run = run + 1 if v else 0; mx = max(mx, run)
    if mx * 0.01 > 1.0:
        reasons.append(f"silence {mx*0.01:.1f}s")
    # unexpected non-speech > 0.6 s: active audio away from any whisper word of this line
    word_spans = [(t[1] - 0.15, t[2] + 0.15) for t in toks[i:i + len(want)]]
    act = db > p95 - 30
    t_arr = cs + np.arange(len(db)) * 0.01
    inside = np.zeros(len(db), bool)
    for (u, v) in word_spans:
        inside |= (t_arr >= u) & (t_arr <= v)
    # also allow the gap between consecutive words up to 0.3 s (ellipses are breathy)
    run = mx = 0
    for v_act, v_in in zip(act, inside):
        run = run + 1 if (v_act and not v_in) else 0; mx = max(mx, run)
    if mx * 0.01 > 0.6:
        reasons.append(f"non-speech {mx*0.01:.1f}s")
    info = dict(cut=[round(cs, 3), round(ce, 3)], word_start=round(s0 - cs, 3), word_end=round(s1 - cs, 3),
                nwords=len(want), reasons=reasons)
    return clip, info


def cmd_select(args):
    ALTS.mkdir(parents=True, exist_ok=True)
    for old in list(OUT.glob('n[0-9][0-9].wav')) + list(ALTS.glob('n[0-9][0-9]_*.wav')):
        old.unlink()          # first-round script picks, superseded
    cache = load_json(TAKES / "whisper.json", {})
    man = load_json(TAKES / "takes.json", {})
    cands = {i: [] for i in IDS}
    stats = {i: dict(tried=0, ok=0) for i in IDS}
    for name in sorted(man):
        m = man[name]
        p = TAKES / f"{name}.wav"
        if not p.exists():
            continue
        pn = m["passage"]
        ids = PASSAGES[pn][1]
        if not ids:
            continue
        w = transcribe(p, cache)
        toks = whisper_tokens(w["chunks"])
        x, sr = read_wav(p)
        m["whisper"] = w["text"]
        for lid in ids:
            want = script_tokens(LINES[lid][1])
            stats[lid]["tried"] += 1
            i = find_seq(toks, want)
            if i < 0:
                continue
            clip, info = line_candidate(x, sr, toks, i, want, lid, ids)
            if clip is None:
                continue
            an = analyse(clip, sr)
            info.update(an)
            info["take"] = name
            info["wps"] = len(want) / max(0.1, info["word_end"] - info["word_start"])
            if lid not in SECOND and an["f0_median"] and not (80 <= an["f0_median"] <= 190) and an["voiced_n"] >= 15:
                info["reasons"].append(f"f0 {an['f0_median']:.0f} off-voice")
            if not info["reasons"]:
                stats[lid]["ok"] += 1
                info["_clip"] = clip
                info["whisper_text"] = " ".join(c["text"].strip() for c in w["chunks"]
                                                if info["cut"][0] - 0.1 <= (c["timestamp"][0] or 0) <= info["cut"][1] + 0.1)
                cands[lid].append(info)
            else:
                info["rejected"] = True
    save_json(TAKES / "whisper.json", cache)
    save_json(TAKES / "takes.json", man)
    picks = {}
    lines_out = {}
    for lid in IDS:
        cs = cands[lid]
        print(lid, f"{stats[lid]['ok']}/{stats[lid]['tried']} passing")
        if not cs:
            continue
        def z(k, sign=1):
            v = np.array([c.get(k) or 0.0 for c in cs], float)
            return sign * (v - v.min()) / (np.ptp(v) + 1e-9)
        def lo(k):
            return 1 - z(k)
        whisper_line = lid in ("d01", "d02", "d04", "d09", "d10", "d11", "d15")
        if lid in ("d13", "d14"):            # panic / scream: loud, high, fast, strained
            prof = "panic: high rms, high f0, fast pace, f0/energy swing"
            sc = 0.3 * z("rms_db") + 0.25 * z("f0_median") + 0.25 * z("wps") + 0.1 * z("f0_std_st") + 0.1 * z("energy_std_db")
        elif lid in ("d06", "d17") or lid == "d15":   # broken / close to tears: pitch wobble and pauses
            prof = "broken: high f0 std, low voiced fraction (pauses), energy swing, breath"
            sc = 0.4 * z("f0_std_st") + 0.2 * lo("voiced_frac") + 0.2 * z("energy_std_db") + 0.1 * z("breath_s") + 0.1 * lo("hnr_db") + (0.15 * lo("rms_db") if lid == "d15" else 0)
        elif whisper_line:                   # quiet, breathy, close to the mic, slow
            prof = "whisper: low rms, low hnr (breathy), slow pace, breath, some wobble"
            sc = 0.3 * lo("rms_db") + 0.25 * lo("hnr_db") + 0.2 * lo("wps") + 0.15 * z("breath_s") + 0.1 * z("f0_std_st")
        elif lid in ("d03", "d08"):          # haunted / tired: quiet, even
            prof = "haunted: low rms, even (low f0 and energy std), slow, a little breath"
            sc = 0.35 * lo("rms_db") + 0.25 * lo("f0_std_st") + 0.15 * lo("energy_std_db") + 0.15 * lo("wps") + 0.1 * z("breath_s")
        elif lid == "r01":                   # rescuer: steady and calm, not frightened
            prof = "calm: low f0 std, low energy std, little breath, moderate rms"
            sc = 0.4 * lo("f0_std_st") + 0.3 * lo("energy_std_db") + 0.2 * lo("breath_s") + 0.1 * z("hnr_db")
        else:                                # shaky / bitter / unsteady
            prof = "shaken: f0 std, energy std, breath, breathy"
            sc = 0.4 * z("f0_std_st") + 0.25 * z("energy_std_db") + 0.2 * z("breath_s") + 0.15 * lo("hnr_db")
        for c in cs:
            c["profile"] = prof
        # long dead air inside a line (the casting prompt has a 4 s gap that Dia imitates): penalise spans over 0.8 s/word + 0.8 s
        for i_c, c in enumerate(cs):
            span = c["word_end"] - c["word_start"]
            limit = 0.8 * c["nwords"] + 0.8
            sc[i_c] = sc[i_c] - 1.5 * max(0.0, span / limit - 1.0)
            c["span_s"] = round(span, 2)
        for c, s in zip(cs, sc):
            c["score"] = round(float(s), 3)
        cs.sort(key=lambda c: -c["score"])
        for rank, c in enumerate(cs[:4]):
            y = resample(c["_clip"], DIA_SR, OUT_SR)
            n = int(0.015 * OUT_SR); y[:n] *= np.linspace(0, 1, n)
            n = int(0.12 * OUT_SR); y[-n:] *= np.linspace(1, 0, n) ** 1.5
            y -= np.mean(y)
            y *= 10 ** (-3 / 20) / max(1e-9, np.max(np.abs(y)))
            if rank == 0:
                path = OUT / f"{lid}.wav"
            else:
                path = ALTS / f"{lid}_{rank}.wav"
            write_wav16(path, y, OUT_SR)
            c["_final"] = y
            c["_path"] = path.name
        for stale in ALTS.glob(f"{lid}_*.wav"):
            if int(stale.stem.split("_")[1]) >= min(4, len(cs)):
                stale.unlink()
        b = cs[0]
        picks[lid] = b["_final"]
        dur = len(b["_final"]) / OUT_SR
        lines_out[lid] = dict(
            text=LINES[lid][1], style=LINES[lid][0], duration_s=round(dur, 3),
            speech_onset_s=round(b["word_start"], 3), speech_end_s=round(b["word_end"], 3),
            whisper_text=b["whisper_text"], take=b["take"], f0_median=round(b["f0_median"], 1) if b["f0_median"] else None,
            metrics={k: round(float(b[k]), 3) for k in ("f0_std_st", "energy_std_db", "hnr_db", "breath_s", "rms_db", "voiced_frac", "wps", "score")},
            emotion_profile=b["profile"],
            passing_candidates=len(cs), takes_tried=stats[lid]["tried"],
            alts=[dict(file=f"alts/{c['_path']}", take=c["take"], score=c["score"], whisper_text=c["whisper_text"]) for c in cs[1:4]],
        )
    cast = load_json(CAST / "casting.json", {})
    ch = next((r for r in cast.get("candidates", []) if r["name"] == cast.get("chosen")), {})
    narr = dict(
        model="dia-1.6B-0626", sample_rate=OUT_SR,
        voice=dict(casting_take=cast.get("chosen"), seed=ch.get("seed"), f0_median=ch.get("f0_median"),
                   f0_std_st=ch.get("f0_std_st"), prompt_transcript="[S1] " + CAST_WORDS,
                   notes="All lines are Dia continuations of the casting take (audio prompt + exact transcript prepended), "
                         "temperature 1.2-1.4, cfg 2.6-3.4, top_p 0.95. Whisper small.en confirmed exact words per line. "
                         "Unprocessed apart from cut, 15 ms/120 ms fades, DC removal and peak normalisation to -3 dBFS."),
        lines=lines_out)
    save_json(OUT / "narration.json", narr)
    if len(picks) == len(IDS):
        gap = np.zeros(int(1.5 * OUT_SR))
        seq = []
        for i in IDS:
            seq += [picks[i], gap]
        write_wav16(OUT / "preview.wav", np.concatenate(seq[:-1]), OUT_SR)
    else:
        print("MISSING lines:", [i for i in IDS if i not in picks])
    for lid in IDS:
        if lid in lines_out:
            l = lines_out[lid]
            print(lid, l["take"], f"{l['duration_s']}s", f"f0={l['f0_median']}", f"cands={l['passing_candidates']}/{l['takes_tried']}", "|", l["whisper_text"])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="cmd", required=True)
    c = sp.add_parser("cast"); c.add_argument("--seeds", type=int, default=14); c.add_argument("--seed0", type=int, default=100)
    c = sp.add_parser("castpick")
    g = sp.add_parser("gen"); g.add_argument("--takes", type=int, default=8); g.add_argument("--first", type=int, default=0)
    g.add_argument("--passages", default=""); g.add_argument("--batch", type=int, default=4)
    sp.add_parser("select")
    a = sp.add_parser("all"); a.add_argument("--seeds", type=int, default=14); a.add_argument("--seed0", type=int, default=100)
    a.add_argument("--takes", type=int, default=8); a.add_argument("--first", type=int, default=0)
    a.add_argument("--passages", default=""); a.add_argument("--batch", type=int, default=4)
    args = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    if args.cmd == "cast": cmd_cast(args)
    elif args.cmd == "castpick": cast_pick(args)
    elif args.cmd == "gen": cmd_gen(args)
    elif args.cmd == "select": cmd_select(args)
    else:
        cmd_cast(args); cmd_gen(args); cmd_select(args)


if __name__ == "__main__":
    main()
