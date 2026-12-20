"""Contact sheets for a rendered take folder: start, middle and end frame of every shot, labelled.
python Tools/film_sheet.py Saved/Trailer/FilmTest [shot names...]  ->  <folder>/sheet_<n>.jpg"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw

folder = Path(sys.argv[1])
only = set(sys.argv[2:])
shots = [l.split() for l in (folder / "shots.txt").read_text().splitlines() if l.strip()]
shots = [(n, int(a), int(c)) for n, a, c in shots if not only or n in only]
W = 480
rows = []
for name, first, count in shots:
    tiles = []
    for f in (first + 2, first + count // 2, first + count - 2):
        im = Image.open(folder / f"f_{f:05d}.png").convert("RGB")
        tiles.append(im.resize((W, round(im.height * W / im.width))))
    rows.append((name, tiles))
h = rows[0][1][0].height
per = 8
for k in range(0, len(rows), per):
    chunk = rows[k:k + per]
    sheet = Image.new("RGB", (W * 3, h * len(chunk)))
    d = ImageDraw.Draw(sheet)
    for r, (name, tiles) in enumerate(chunk):
        for c, t in enumerate(tiles):
            sheet.paste(t, (W * c, h * r))
        d.text((6, h * r + 4), name, fill=(255, 255, 0))
    sheet.save(folder / f"sheet_{k // per}.jpg", quality=88)
print(len(rows), "shots")
