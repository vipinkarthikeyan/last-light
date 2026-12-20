"""Generate original mono effects. Run with Python, numpy and scipy, then run
this same file via Unreal's Python commandlet to import the resulting WAVs.
"""
from pathlib import Path

folder = Path(__file__).resolve().parents[1] / "SourceAssets" / "Audio"
names = ["Rasp", "Cry", "Snap", "Step", "Impact", "Pistol", "Carbine", "Swing", "Flare", "Supply", "Splash", "Stroke"]

def generate():
    import numpy as np
    from scipy import signal
    from scipy.io import wavfile
    folder.mkdir(exist_ok=True)
    rate = 44100
    rng = np.random.default_rng(19)
    for name, seconds in zip(names, [1.55,1.8,.55,.28,.45,1.1,.78,.36,1.4,.42,1.5,.75]):
        t = np.arange(round(rate*seconds))/rate
        def band(x, a, b):
            y = signal.sosfilt(signal.butter(2, [a,b], fs=rate, btype="bandpass", output="sos"), x)
            return y/y.std()
        def noise(a,b):
            return band(rng.normal(size=t.size),a,b)
        def tone(f):
            return np.sin(np.cumsum(np.broadcast_to(f,t.shape))*2*np.pi/rate)
        def decay(tau):
            return np.exp(-t/tau)
        if name in ("Rasp","Cry","Snap"):
            rise = np.sin(np.pi*(t/seconds)**.68)
            f = {"Rasp":47+18*rise, "Cry":72+135*rise, "Snap":98-51*t/seconds}[name]
            phase = np.cumsum(f*(1+.055*noise(5,22)+.023*noise(50,110)))/rate
            throat = signal.sawtooth(2*np.pi*phase,.82) * (.8+.36*noise(9,32)) + .26*noise(90,3200)
            x = (band(throat,80,340)+.86*band(throat,460,680)+.6*band(throat,980,1330)
                 +.31*band(throat,2260,3200)+.24*noise(2000,6000))
            x = np.tanh(x*.76) * rise**.72 * (.72+.18*np.sin(24*t)+.1*np.sin(53*t))
        elif name in ("Pistol","Carbine"):
            x = noise(380,12000)*decay(.032) + 1.6*noise(95,1200)*decay(.062)
            x += 2.6*tone(57+205*decay(.021))*decay(.09) + .49*noise(80,600)*decay(.24)
            x = np.tanh(x*.86)
            for delay, gain in [(.076,.24),(.131,.15),(.24,.11)]:
                x += np.pad(x,(int(delay*rate),0))[:len(x)]*gain
        elif name in ("Impact","Step"):
            x = noise(60,225)*decay(.068) + .49*noise(570,5700)*decay(.042)
            x += tone(55+135*decay(.023))*decay(.085)
            x += .22*noise(1100,4800)*np.exp(-((t-.11)/.048)**2)
            if name == "Impact":
                x = np.tanh(x + 1.2*noise(300,800)*decay(.064))
        elif name in ("Splash", "Stroke"):
            # Water: a broadband crash and plunge, then a tail of resonant bubbles (Minnaert pings).
            if name == "Splash":
                x = 1.4*noise(180,9000)*decay(.075) + 2.2*tone(78-38*(1-decay(.05)))*decay(.13)
                x += .55*noise(2200,9500)*decay(.38)
                count, spread, start = 70, .9, .04
            else:
                x = noise(250,2600)*np.exp(-((t-.24)/.11)**2) + .4*noise(1800,7000)*np.exp(-((t-.3)/.09)**2)
                count, spread, start = 14, .45, .12
            for _ in range(count):
                at = start + spread*rng.random()**1.6
                f0 = rng.uniform(380, 1600)
                life = rng.uniform(.008, .03)
                env = (t>=at)*np.exp(-np.maximum(t-at,0)/life)
                x += rng.uniform(.25,.7)*env*np.sin(2*np.pi*f0*(1+2.2*np.maximum(t-at,0)/life*.02)*np.maximum(t-at,0))
            x = np.tanh(x*.8)
        elif name == "Supply":
            x = tone(740)*decay(.088) + (t>.11)*tone(1108)*np.exp(-abs(t-.11)/.082)
        else:
            x = noise(190,740) + .38*noise(900,7500)
            if name == "Flare":
                x = x*decay(.44) + noise(3500,10200)*decay(.82)
            else:
                x *= np.exp(-((t-.147)/.061)**2)
        x *= np.minimum(1,t*1200)*np.minimum(1,(seconds-t)*40)
        wavfile.write(folder/(name+".wav"), rate, np.int16(30000*x/np.max(np.abs(x))))

try:
    import unreal as u
except ImportError:
    generate()
else:
    for name in names:
        task = u.AssetImportTask()
        task.filename = str(folder/(name+".wav"))
        task.destination_path = "/Game/Audio/Court"
        task.automated = task.replace_existing = task.save = True
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        assert task.imported_object_paths, name
    u.log("Court audio imported")
