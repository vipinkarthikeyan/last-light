"""A contact sheet of graded 4K stills from the trailer render, one per shot (Docs/Trailer/stills.jpg).

python Tools/trailer_stills.py   (after the render; uses make_trailer's grade)
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).parent))
import make_trailer as mt

PICKS = [("AerialMIT", .55, "Campus aerial: limestone group, rooftop plant"), ("Dome", .6, "The Great Dome rebuilt to photographs"),
         ("Jam", .5, "Day 3: the evacuation jam on Memorial Drive"), ("Pavilion", .5, "Day 41: MIT Sailing Pavilion at dawn"),
         ("Boathouse", .7, "The boathouse"), ("FireClose", .5, "Fire: procedural flames, embers, smoke"),
         ("Crowd", .55, "The infected: builds, ages, skin tones, dyed clothes"), ("DockInfected", .7, "Crawler, brute, walkers on the dock"),
         ("DogsFight", .8, "The stand-off"), ("DogsAttack", .55, "The shepherd's takedown"), ("DockDogs", .45, "The gallop"),
         ("BlastPOV", .7, "Fuel drum: the blast"), ("BlastWide", .6, "Slow motion: the jam goes up"),
         ("Bridge", .6, "Harvard Bridge in the storm"), ("DomeNight", .8, "The last light")]


def main():
    cues = {}
    for line in mt.CUE.read_text().splitlines():
        n, f, c = line.split()
        cues[n] = (int(f), int(c))
    W, H = 960, 404
    rows = [p for p in PICKS if p[0] in cues]
    sheet = Image.new("RGB", (W * 3, H * ((len(rows) + 2) // 3)), (8, 8, 8))
    mt.VIGNETTE = None
    font = ImageFont.truetype(str(mt.FONTS / "BebasNeue-Regular.ttf"), 30)
    rng = np.random.default_rng(1)
    for k, (name, at, caption) in enumerate(rows):
        first, count = cues[name]
        img = Image.open(mt.FRAMES / f"f_{first + int((count - 1) * at):05d}.png").convert("RGB")
        a = np.asarray(img)
        h, w = a.shape[:2]
        if mt.VIGNETTE is None or mt.VIGNETTE.shape != (h, w):
            yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
            mt.VIGNETTE = 1 - .24 * np.clip(((xx - w / 2) / (w / 2)) ** 2 + ((yy - h / 2) / (h / 2)) ** 2 - .3, 0, 1)
        g = mt.grade(a, rng)
        bar = int(round((h - w / 2.39) / 2))
        tile = Image.fromarray(g[bar:h - bar]).resize((W, H), Image.LANCZOS)
        d = ImageDraw.Draw(tile)
        d.text((16, H - 44), caption.upper(), font=font, fill=(235, 230, 220))
        sheet.paste(tile, ((k % 3) * W, (k // 3) * H))
    out = mt.ROOT / "Docs/Trailer/stills.jpg"
    sheet.save(out, quality=90)
    print("wrote", out)


if __name__ == "__main__":
    main()
