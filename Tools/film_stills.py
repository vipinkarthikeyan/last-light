"""Stills sheet for the narrated film: the middle frame of every shot in the final MP4, labelled.
python Tools/film_stills.py [--test]  ->  Docs/Trailer/film_stills.jpg (or Saved/Trailer/film_test_stills.jpg)"""
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).parent))
import film

src = film.OUT
dest = film.ROOT / ("Saved/Trailer/film_test_stills.jpg" if film.TEST else "Docs/Trailer/film_stills.jpg")
shots = []
t = 0.
for name, a, dur, o in film.CUT:
    if name not in ("black",):
        shots.append((name, t + dur * (.5 if name != "title" else .6)))
    t += dur
W = 640
H = round(W / 2.39)
cols = 4
rows = (len(shots) + cols - 1) // cols
sheet = Image.new("RGB", (W * cols, H * rows), (8, 8, 8))
d = ImageDraw.Draw(sheet)
bar = (film.H - film.PH) // 2
for i, (name, when) in enumerate(shots):
    raw = subprocess.run([film.FFMPEG, "-loglevel", "error", "-ss", f"{when:.3f}", "-i", str(src), "-frames:v", "1",
                          "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], capture_output=True, check=True).stdout
    img = np.frombuffer(raw, np.uint8).reshape(film.H, film.W, 3)[bar:bar + film.PH]
    tile = Image.fromarray(img).resize((W, H), Image.LANCZOS)
    sheet.paste(tile, (W * (i % cols), H * (i // cols)))
    d.text((W * (i % cols) + 8, H * (i // cols) + 6), name.upper(), fill=(235, 220, 180))
sheet.save(dest, quality=90)
print("wrote", dest)
