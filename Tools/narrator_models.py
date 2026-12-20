"""Expressive male-survivor narration for the Last Light trailer (Chatterbox and Dia).

Everything is isolated: nothing is installed into the system Python. Each model lives in
its own `--target` directory that is put first on sys.path only for that model's run.
Weights go to HF_HOME=<project>/Saved/TTSModels. Only official sources are used
(Hugging Face ResembleAI/chatterbox and nari-labs/Dia-1.6B*, PyPI, github.com/nari-labs/dia).

Install (PowerShell, from the project folder; PY = a Python 3.10 with torch):

  # Chatterbox (MIT). Never installs torch; torchaudio 2.11.0 is used over system torch.
  PY -m pip install --target Saved/TTSTools/chatterbox --no-deps chatterbox-tts
  PY -m pip install --target Saved/TTSTools/chatterbox --no-deps librosa==0.11.0 s3tokenizer \\
      diffusers==0.29.0 resemble-perth conformer==0.3.2 spacy-pkuseg pykakasi==2.3.0 pyloudnorm \\
      omegaconf einops soundfile torchaudio==2.11.0
  # then the small leftovers the import chain asks for, each with --no-deps into the same dir:
  #   lazy_loader soxr onnx ml_dtypes numba llvmlite decorator msgpack pooch platformdirs ...
  #   (re-run `PY Tools/narrator_models.py check-chatterbox` until it prints ok)

  # Dia (Apache 2.0)
  PY -m pip install --target Saved/TTSTools/dia --no-deps git+https://github.com/nari-labs/dia.git descript-audio-codec
  #   plus missing small deps as above (`check-dia`).

Usage:
  PY Tools/narrator_models.py check-chatterbox | check-dia
  PY Tools/narrator_models.py gen-chatterbox [--voice default|ref] [--takes 4] [--lines n01,n02]
  PY Tools/narrator_models.py gen-dia [--takes 4] [--prompt wav] [--tag s1]
  PY Tools/narrator_models.py select [--model chatterbox|dia]   # analysis, picks, narration.json, preview
Voice references are synthetic only: the dry Kokoro male takes in Saved/Trailer/Narration/dry.
"""
import argparse, json, math, os, sys, time
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

ROOT = Path(__file__).resolve().parents[1]
SAVED = ROOT / "Saved"
OUT = SAVED / "Trailer" / "Narration2"
TAKES = OUT / "takes"
DRY = SAVED / "Trailer" / "Narration" / "dry"
TOOLS = SAVED / "TTSTools"
os.environ.setdefault("HF_HOME", str(SAVED / "TTSModels"))

# id: (style, json text, chatterbox text, dia text, (exaggeration, cfg_weight, temperature), whisper?)
LINES = {
    "n01": ("whispered, trembling, very close", "Is anyone... still out there?",
            "Is anyone... still out there?", "(inhales) Is anyone... still out there?", (0.9, 0.3, 0.8), True),
    "n02": ("hushed, shaky", "Day forty-one. This is M.I.T. ...what's left of it.",
            "Day forty-one. This is M I T... what's left of it.",
            "Day forty-one. This is M I T... (sighs) what's left of it.", (0.8, 0.3, 0.8), False),
    "n03": ("quiet, bitter, unsteady", "They told us to wait for the buses.",
            "They told us to wait... for the buses.", "They told us to wait for the buses.", (0.8, 0.3, 0.8), False),
    "n04": ("voice breaking", "The buses... never came.",
            "The buses... never came.", "The buses... (breathes) never came.", (1.1, 0.25, 0.85), False),
    "n05": ("terrified whisper", "They don't sleep. They just... wait.",
            "They don't sleep. They just... wait.", "They don't sleep. They just... wait.", (1.1, 0.25, 0.85), True),
    "n06": ("low, tense, quick", "The dogs hear them first. Every time.",
            "The dogs hear them first. Every time.", "The dogs hear them first. Every time.", (0.9, 0.35, 0.8), False),
    "n07": ("shaky", "At night... they come up out of the river.",
            "At night... they come up out of the river.", "At night... they come up out of the river.", (1.0, 0.3, 0.85), False),
    "n08": ("panic, breathless, near-shouting", "There's too many... there's too many of them!",
            "There's too many... there's too many of them!", "(gasps) There's too many... there's too many of them!", (1.3, 0.2, 0.9), False),
    "n09": ("whispered, close to crying", "I'm not gonna make it.",
            "I'm not gonna make it.", "(whimpers) I'm not gonna make it.", (1.2, 0.25, 0.85), True),
    "n10": ("fragile resolve, still scared", "So I'm leaving the light on.",
            "So I'm leaving the light on.", "(exhales) So I'm leaving the light on.", (1.0, 0.3, 0.8), False),
    "n11": ("pleading, broken", "If you can see it... please. Come find us.",
            "If you can see it... please. Come find us.", "If you can see it... please. (breathes) Come find us.", (1.2, 0.25, 0.85), False),
}
IDS = list(LINES)


# ----------------------------------------------------------------------------- audio helpers
def read_wav(path):
    sr, x = wavfile.read(str(path))
    if x.dtype == np.int16: x = x / 32768.0
    elif x.dtype == np.int32: x = x / 2147483648.0
    x = x.astype(np.float64)
    if x.ndim > 1: x = x.mean(axis=1)
    return x, sr


def write_wav(path, x, sr):
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    wavfile.write(str(path), sr, np.clip(np.round(np.asarray(x) * 32767), -32768, 32767).astype(np.int16))


def resample(x, sr, to):
    if sr == to: return x
    g = math.gcd(int(sr), int(to))
    return resample_poly(x, to // g, sr // g)


def yin_f0(x, sr, fmin=65.0, fmax=400.0, frame_s=0.04, hop_s=0.01, thresh=0.2):
    """YIN pitch tracker. Returns (times, f0 or nan, rms) per hop."""
    if sr != 16000:
        x = resample(x, sr, 16000); sr = 16000
    n = int(frame_s * sr); hop = int(hop_s * sr)
    tau_max = int(sr / fmin); tau_min = int(sr / fmax)
    nfr = max(0, (len(x) - n - tau_max) // hop)
    f0 = np.full(nfr, np.nan); rms = np.zeros(nfr)
    for i in range(nfr):
        a = x[i * hop: i * hop + n + tau_max]
        w = a[:n]
        rms[i] = math.sqrt(np.mean(w * w) + 1e-12)
        if rms[i] < 0.01: continue
        nfft = 1 << int(math.ceil(math.log2(len(a) + n)))
        fa = np.fft.rfft(a, nfft); fw = np.fft.rfft(w, nfft)
        r = np.fft.irfft(fa * np.conj(fw), nfft)[:tau_max]
        cs = np.concatenate([[0], np.cumsum(a * a)])
        e_w = cs[n] - cs[0]
        e_t = cs[n:n + tau_max] - cs[0:tau_max]
        d = e_w + e_t - 2 * r
        d[0] = 0
        cm = np.ones_like(d)
        cm[1:] = d[1:] * np.arange(1, tau_max) / np.maximum(np.cumsum(d[1:]), 1e-12)
        cand = np.where(cm[tau_min:] < thresh)[0]
        if len(cand) == 0: continue
        t = cand[0] + tau_min
        while t + 1 < tau_max and cm[t + 1] < cm[t]: t += 1
        if t > 1 and t + 1 < tau_max:
            s0, s1, s2 = cm[t - 1], cm[t], cm[t + 1]
            den = s0 - 2 * s1 + s2
            if abs(den) > 1e-12: t = t + 0.5 * (s0 - s2) / den
        f0[i] = sr / t
    return np.arange(nfr) * hop_s, f0, rms


def envelope(x, sr, win_s=0.02):
    n = int(win_s * sr)
    return np.sqrt(np.convolve(x * x, np.ones(n) / n, mode="same") + 1e-14)


def speech_span(x, sr, rel_db=-38.0):
    e = envelope(x, sr)
    ref = np.percentile(e, 95)
    act = e > ref * 10 ** (rel_db / 20)
    idx = np.where(act)[0]
    if len(idx) == 0: return 0.0, len(x) / sr, act
    return idx[0] / sr, idx[-1] / sr, act


def analyse(x, sr):
    x = x / max(np.max(np.abs(x)), 1e-9) * 0.5  # level-normalise so absolute thresholds are fair
    on, end, act = speech_span(x, sr)
    t, f0, rms = yin_f0(x, sr)
    sel = (t >= on) & (t <= end)
    v = f0[sel]; vv = v[~np.isnan(v)]
    nfr = max(1, sel.sum())
    out = dict(onset=on, end=end, span=end - on, total=len(x) / sr, voiced_frac=float(len(vv) / nfr),
               f0_median=float(np.median(vv)) if len(vv) >= 5 else None,
               f0_range_st=float(12 * math.log2(np.percentile(vv, 92) / np.percentile(vv, 8))) if len(vv) >= 10 else 0.0)
    env = envelope(x, sr, 0.05)
    e = env[int(on * sr):int(end * sr) + 1]
    out["energy_var_db"] = float(np.std(20 * np.log10(e + 1e-6))) if len(e) else 0.0
    ref = np.percentile(envelope(x, sr), 95)
    quiet = envelope(x, sr)[int(on * sr):int(end * sr) + 1] < ref * 10 ** (-45 / 20)
    longest = run = 0
    for q in quiet:
        run = run + 1 if q else 0
        longest = max(longest, run)
    out["max_gap_s"] = longest / sr
    out["pauses"] = int(np.sum(np.diff(quiet.astype(int)) == 1)) if len(quiet) else 0
    return out


def clip_frac(x):
    return float(np.mean(np.abs(x) >= 0.999))


def dry_reference():
    return {i: analyse(*read_wav(DRY / f"{i}.wav")) for i in IDS}


def make_ref_wav(path):
    """~10 s synthetic male reference built from dry Kokoro takes (no real person)."""
    parts = []; sr0 = None
    for i in ("n03", "n06", "n07", "n10"):
        x, sr = read_wav(DRY / f"{i}.wav"); sr0 = sr
        on, end, _ = speech_span(x, sr)
        parts += [x[int(max(0, on - 0.05) * sr): int((end + 0.1) * sr)], np.zeros(int(0.25 * sr))]
        if sum(len(p) for p in parts) / sr > 10: break
    x = np.concatenate(parts)
    write_wav(path, resample(x, sr0, 24000), 24000)
    return path


# ----------------------------------------------------------------------------- generation
def _need_dir(name):
    sys.path.insert(0, str(TOOLS / name))


def _vram_free_mb():
    import subprocess
    try:
        o = subprocess.check_output(["nvidia-smi", "--query-gpu=memory.free", "--format=csv,noheader,nounits"], text=True)
        return int(o.strip().splitlines()[0])
    except Exception:
        return 0


def _seed(s):
    import torch, random
    random.seed(s); np.random.seed(s); torch.manual_seed(s); torch.cuda.manual_seed_all(s)


def gen_chatterbox(args):
    _need_dir("chatterbox")
    import torch
    from chatterbox.tts import ChatterboxTTS
    dev = "cuda" if (torch.cuda.is_available() and _vram_free_mb() > 5000) else "cpu"
    print("device", dev, "free MB", _vram_free_mb(), flush=True)
    model = ChatterboxTTS.from_pretrained(dev)
    outdir = TAKES / "chatterbox"; outdir.mkdir(parents=True, exist_ok=True)
    if args.voice == "ref":
        model.prepare_conditionals(str(make_ref_wav(OUT / "kokoro_ref.wav")), exaggeration=0.7)
    manifest_p = outdir / "manifest.json"
    manifest = json.loads(manifest_p.read_text()) if manifest_p.exists() else {}
    ids = args.lines.split(",") if args.lines else IDS
    for i in ids:
        style, _, text, _, (ex, cfg, temp), _ = LINES[i]
        for k in range(args.first, args.first + args.takes):
            name = f"{i}_{args.voice}_{k}"
            seed = 1000 + 37 * k + int(i[1:])
            _seed(seed)
            ex_k = float(np.clip((args.ex if args.ex else ex) + (-0.1, 0.0, 0.1, 0.2, -0.2, 0.15)[k % 6], 0.4, 1.5))
            cfg_k = float(np.clip((args.cfg if args.cfg else cfg) + (0.0, 0.05, -0.05, 0.1, 0.0, -0.05)[k % 6], 0.1, 0.6))
            t0 = time.time()
            try:
                wav = model.generate(text, exaggeration=ex_k, cfg_weight=cfg_k, temperature=temp)
            except Exception as e:
                print("FAIL", name, repr(e), flush=True); continue
            x = wav.squeeze().detach().cpu().numpy().astype(np.float64)
            write_wav(outdir / f"{name}.wav", x, model.sr)
            manifest[name] = dict(seed=seed, exaggeration=ex_k, cfg_weight=cfg_k, temperature=temp, voice=args.voice, text=text)
            print(name, f"{len(x)/model.sr:.2f}s", f"{time.time()-t0:.1f}s wall", flush=True)
            manifest_p.write_text(json.dumps(manifest, indent=1))


def check(name, mod):
    _need_dir(name)
    __import__(mod)
    print("ok")


def gen_dia(args):
    _need_dir("dia")
    import torch
    from dia.model import Dia
    model = Dia.from_pretrained(args.repo, compute_dtype="float16" if torch.cuda.is_available() else "float32")
    outdir = TAKES / "dia"; outdir.mkdir(parents=True, exist_ok=True)
    manifest_p = outdir / "manifest.json"
    manifest = json.loads(manifest_p.read_text()) if manifest_p.exists() else {}
    prompt = args.prompt or None
    prompt_text = Path(prompt).with_suffix(".txt").read_text().strip() if prompt else ""
    ids = args.lines.split(",") if args.lines else IDS
    for i in ids:
        text = LINES[i][3]
        for k in range(args.takes):
            name = f"{i}_{args.tag}_{k}"
            seed = args.seed + 101 * k + int(i[1:])
            _seed(seed)
            full = ("[S1] " + prompt_text + "\n[S1] " + text) if prompt else "[S1] " + text
            t0 = time.time()
            try:
                audio = model.generate(full, audio_prompt=prompt, use_torch_compile=False, cfg_scale=3.0,
                                       temperature=1.8, top_p=0.9, cfg_filter_top_k=50, max_tokens=1500, verbose=False)
            except Exception as e:
                print("FAIL", name, repr(e), flush=True); continue
            x = np.asarray(audio, dtype=np.float64).squeeze()
            write_wav(outdir / f"{name}.wav", x, 44100)
            manifest[name] = dict(seed=seed, text=full, prompt=prompt, repo=args.repo)
            print(name, f"{len(x)/44100:.2f}s", f"{time.time()-t0:.1f}s", flush=True)
            manifest_p.write_text(json.dumps(manifest, indent=1))


# ----------------------------------------------------------------------------- selection
def evaluate(model_dir, dry):
    res = {}
    for f in sorted(model_dir.glob("n??_*.wav")):
        i = f.name[:3]
        x, sr = read_wav(f)
        a = analyse(x, sr)
        ratio = a["span"] / max(dry[i]["span"], 0.1)
        whisper = LINES[i][5]
        a["ratio"] = ratio
        reasons = []
        med = a["f0_median"]
        if a["voiced_frac"] < 0.2 and not whisper: reasons.append("mostly unvoiced")
        if med is not None and med > 175 and not (whisper and a["voiced_frac"] < 0.15): reasons.append(f"f0 {med:.0f}>175")
        if med is not None and med < 70: reasons.append("f0<70")
        if not 0.5 <= ratio <= 2.0: reasons.append(f"dur x{ratio:.2f}")
        if a["max_gap_s"] > 1.2: reasons.append(f"gap {a['max_gap_s']:.1f}s")
        if clip_frac(x) > 0.001: reasons.append("clipping")
        if a["total"] - a["end"] > 1.5: reasons.append("runaway tail")
        if a["span"] < 0.4: reasons.append("too short")
        a["reasons"] = reasons
        a["score"] = (min(a["f0_range_st"], 14) * 1.0 + min(a["energy_var_db"], 12) * 0.5
                      + min(a["pauses"], 3) * 1.0 - abs(math.log(max(ratio, 1e-3) / 1.3)) * 3.0)
        res[f.stem] = a
    return res


def postprocess(x, sr):
    on, end, _ = speech_span(x, sr, -40.0)
    pad = int(0.25 * sr)
    a = int(on * sr); b = int(end * sr)
    s = max(0, a - pad); e = min(len(x), b + pad)
    y = x[s:e]
    if a - s < pad: y = np.concatenate([np.zeros(pad - (a - s)), y])
    if e - b < pad: y = np.concatenate([y, np.zeros(pad - (e - b))])
    y = resample(y, sr, 48000)
    y = y - np.mean(y)
    return y * (10 ** (-3 / 20) / max(np.max(np.abs(y)), 1e-9)), 48000


def select(args):
    dry = dry_reference()
    results = {}; summary = {}
    for m in ("chatterbox", "dia"):
        d = TAKES / m
        if not d.exists(): continue
        r = evaluate(d, dry); results[m] = r
        lines_ok = {i for i in IDS if any(k.startswith(i) and not v["reasons"] for k, v in r.items())}
        npass = sum(1 for v in r.values() if not v["reasons"])
        summary[m] = dict(passing_takes=npass, total=len(r), lines_with_pass=len(lines_ok))
        print(m, summary[m])
    model = args.model or max(summary, key=lambda m: (summary[m]["lines_with_pass"], summary[m]["passing_takes"] / max(1, summary[m]["total"])))
    print("chosen model:", model)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "analysis.json").write_text(json.dumps({"summary": summary, "results": results}, indent=1))
    lines = {}; chosen = []
    for i in IDS:
        order = [model] + [x for x in results if x != model]
        own = [(k, v, model) for k, v in results[model].items() if k.startswith(i) and not v["reasons"]]
        other = [(k, v, m) for m in order[1:] for k, v in results[m].items() if k.startswith(i) and not v["reasons"]]
        pool = own or other
        if not pool:
            print("NO PASSING TAKE for", i, "- best by score from chosen model")
            pool = [(k, v, model) for k, v in results[model].items() if k.startswith(i)]
        k, v, m = max(pool, key=lambda c: c[1]["score"])
        x, sr = read_wav(TAKES / m / f"{k}.wav")
        y, osr = postprocess(x, sr)
        write_wav(OUT / f"{i}.wav", y, osr)
        dur = len(y) / osr
        lines[i] = dict(text=LINES[i][1], style=LINES[i][0], duration_s=round(dur, 3), speech_onset_s=0.25,
                        speech_end_s=round(dur - 0.25, 3), take=f"{m}/{k}",
                        f0_median=None if v["f0_median"] is None else round(v["f0_median"], 1),
                        voiced_frac=round(v["voiced_frac"], 2), model=m, rejected_reasons_if_fallback=v["reasons"])
        chosen.append(y)
        print(i, k, "f0", lines[i]["f0_median"], "dur", lines[i]["duration_s"], v["reasons"])
    gap = np.zeros(int(1.5 * 48000))
    write_wav(OUT / "preview.wav", np.concatenate([p for y in chosen for p in (y, gap)][:-1]), 48000)
    (OUT / "narration.json").write_text(json.dumps(dict(model=model, voice=args.voice_note, sample_rate=48000, lines=lines), indent=2))


def main():
    p = argparse.ArgumentParser()
    sp = p.add_subparsers(dest="cmd", required=True)
    sp.add_parser("check-chatterbox"); sp.add_parser("check-dia")
    g = sp.add_parser("gen-chatterbox"); g.add_argument("--voice", default="default"); g.add_argument("--takes", type=int, default=4); g.add_argument("--lines", default="")
    g.add_argument("--first", type=int, default=0); g.add_argument("--ex", type=float, default=0.0); g.add_argument("--cfg", type=float, default=0.0)
    d =  sp.add_parser("gen-dia"); d.add_argument("--takes", type=int, default=4); d.add_argument("--lines", default="")
    d.add_argument("--repo", default="nari-labs/Dia-1.6B-0626"); d.add_argument("--prompt", default=""); d.add_argument("--tag", default="s1"); d.add_argument("--seed", type=int, default=7)
    s = sp.add_parser("select"); s.add_argument("--model", default=""); s.add_argument("--voice-note", default="")
    a = p.parse_args()
    {"check-chatterbox": lambda: check("chatterbox", "chatterbox.tts"), "check-dia": lambda: check("dia", "dia.model"),
     "gen-chatterbox": lambda: gen_chatterbox(a), "gen-dia": lambda: gen_dia(a), "select": lambda: select(a)}[a.cmd]()


if __name__ == "__main__":
    main()
