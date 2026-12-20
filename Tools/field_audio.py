"""Run with Python to mix the local Sonniss library, then in Unreal to import it."""
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "Saved/FieldAudio"
DEST = "/Game/Audio/Field"
LOOPS = {"Wind", "Downpour", "Waves", "Fire"}


def mix():
    import numpy as np
    import wave
    from make_trailer import RATE, sound

    OUT.mkdir(exist_ok=True)
    names = []

    def write(name, seconds, *layers):
        stereo = name in LOOPS - {"Fire"} or name == "Thunder"
        overlap = int(.65 * RATE) if name in LOOPS else 0
        count = round(seconds * RATE) + overlap
        buf = np.zeros((count, 2 if stereo else 1), np.float32)
        for source, start, gain, pitch, duration in layers:
            x = sound(source, start, duration, pitch)[:count].copy()
            if not stereo:
                x = x.mean(axis=1, keepdims=True)
            peak = np.max(abs(x))
            assert peak > .0001, (name, source)
            buf[:len(x)] += x * (gain / peak)
        if overlap:
            # Cut inside the take and crossfade its tail into its head at equal power.
            t = np.linspace(0, np.pi / 2, overlap)[:, None]
            buf[:overlap] = buf[-overlap:] * np.cos(t) + buf[:overlap] * np.sin(t)
            buf = buf[:-overlap]
        else:
            buf[-2400:] *= np.linspace(1, 0, 2400)[:, None]
        buf = np.tanh(buf)
        rms = np.sqrt(np.mean(buf ** 2))
        target = .13 if overlap else .16
        buf *= min(.85 / np.max(abs(buf)), target / rms)
        assert np.isfinite(buf).all() and np.max(abs(buf)) < .86
        assert np.max(abs(buf[:RATE // 5])) > .01, name
        with wave.open(str(OUT / (name + ".wav")), "wb") as out:
            out.setparams((buf.shape[1], 2, RATE, 0, "NONE", ""))
            out.writeframes((buf * 32767).astype("<i2").tobytes())
        names.append(name)

    write("Wind", 24, ("trees", 5, .8, 1, 26), ("wind", 1, .35, 1, 26))
    write("Downpour", 21, ("rain", 1, .72, 1, 23), ("storm", 2, .5, 1, 23))
    write("Waves", 23, ("lake", 1, .8, 1, 25), ("slosh", 1, .6, 1, 25))
    write("Fire", 10, ("burn", .2, .85, 1, 11), ("fire", 10, .45, 1, 11))
    write("Thunder", 7, ("thunder", 3.03, 1, 1, 7), ("rumble", 2.52, .58, 1, 7))
    for i, (a, b) in enumerate(zip((.24, 1.57, 3.45, 4.82), (4.2, 5.35, 6.53, 9.05))):
        write(f"DogBark{i}", .68, ("bark", a, 1, 1, .68))
        write(f"Pistol{i}", 1, ("@Pistol", 0, .6, 1, 1), ("crack", .15, .53, 1.3, .32),
              ("blasts", b, .7, 1.4, .6))
        write(f"Carbine{i}", .72, ("@Carbine", 0, .75, 1, .72), ("crack", .15, .44, 1.55, .24),
              ("blasts", b, .55, 1.65, .43))
        write(f"Impact{i}", .56, ("punch", (.17, 1.11, 2.15, 3.16)[i], .8, 1, .5),
              ("flesh" if i % 2 else "gore", 0, .62, .85 + .06*i, .5))
    for i in range(3):
        write(f"Rasp{i}", 1.4, ("gurgle", i*.73, .54, .83, 1.4), ("moan", .94*i, .42, .69, 1.4))
        write(f"Cry{i}", 1.9, (("yell", "attack", "grim")[i], 0, .85, .93, 1.9),
              ("screech", 0, .36, .91, 1.1))
        write(f"Snap{i}", .55, ("exhale", 0, .82, .85+i*.07, .55), ("gurgle", .6*i, .42, 1, .5))
        write(f"Swing{i}", .55, ("blade", .01, .8, .9+i*.12, .55), ("swing", i*3, .34, 1, .48))
        write(f"DogGrowl{i}", 1.5, ("growl", .12+i*1.1, .64, 1.2, 1.5), ("dogmove", .38, .3, 1, .95))
        write(f"Stroke{i}", .84, ("slosh", (1.8, 3.4, 5.18)[i], .82, 1.1, .84), ("@Stroke", 0, .38, 1, .75))
    write("DogPant", 1.65, ("@DogPant", 0, .7, 1, 1.65), ("dogmove", .35, .35, 1, 1.65))
    write("Splash", 1.5, ("splash", 0, .87, 1.05, 1.5), ("slosh", 1.83, .56, 1, 1.5))
    write("Explosion", 4, ("blasts", 5.35, .85, .65, 1.5), ("boom1", .22, .92, .95, 3.8),
          ("debris", .1, .48, .9, 2.4), ("burn", 0, .22, 1, 4))
    write("Flare", 1.4, ("@Flare", 0, .8, 1, 1.4), ("fire", 18.38, .45, 1, 1.4))
    (OUT / "clips.txt").write_text("\n".join(names))
    print(f"Validated {len(names)} clips at {RATE} Hz")


def import_clips(u):
    names = (OUT / "clips.txt").read_text().splitlines()
    for name in names:
        task = u.AssetImportTask()
        task.filename = str(OUT / (name + ".wav"))
        task.destination_path = DEST
        task.automated = task.replace_existing = True
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        assert task.imported_object_paths, name
        clip = u.load_asset(DEST + "/" + name)
        clip.set_editor_property("looping", name in LOOPS)
        assert u.EditorAssetLibrary.save_loaded_asset(clip, False)
    u.log(f"Field audio imported {len(names)} clips")


try:
    import unreal
except ImportError:
    mix()
else:
    import_clips(unreal)
