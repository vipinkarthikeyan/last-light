"""Draws the chest prints of the Day One clothes, two rows of four, white on black -> Saved/Cloth/prints.png.

All of them are made up: invented clubs, runs and shops, nobody's crest or logo.
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
N = 1024
page = Image.new("L", (4 * N, 2 * N), 0)


def face(name, size):
    return ImageFont.truetype(str(ROOT / "SourceAssets/Fonts" / name), size)


BEBAS, CINZEL = "BebasNeue-Regular.ttf", "Cinzel[wght].ttf"


def text(d, y, s, size, font=BEBAS, wide=900, fill=255):
    while d.textlength(s, face(font, size)) > wide:
        size -= 6
    f = face(font, size)
    d.text((N // 2, y), s, font=f, fill=fill, anchor="mm")
    return size


def sheet(k, draw):
    im = Image.new("L", (N, N), 0)
    draw(ImageDraw.Draw(im))
    page.paste(im, (k % 4 * N, k // 4 * N))


def rowing(d):
    text(d, 130, "HEAD OF THE RIVER", 150)
    for s in (-1, 1):
        d.line((512 - s * 330, 740, 512 + s * 330, 370), fill=255, width=26)
        x, y = 512 + s * 330, 380
        d.polygon([(x - s * 90, y - 40), (x + s * 60, y - 120), (x + s * 110, y - 30), (x - s * 40, y + 50)], fill=255)
    text(d, 830, "NOVICE EIGHTS", 170)


def run(d):
    text(d, 200, "FROZEN TOES", 330)
    d.rectangle((80, 370, 944, 384), fill=255)
    text(d, 620, "10K", 560)
    text(d, 900, "CHARLES RIVER / JANUARY", 120)


def stripes(d):
    for k in range(7):
        d.rectangle((90, 330 + k * 48, 934, 330 + k * 48 + 34 - 4 * k), fill=255)
    d.ellipse((300, 90, 724, 514), fill=255)
    for k in range(5):
        d.rectangle((280, 330 + k * 40, 744, 336 + k * 40 + 2 * k), fill=0)
    text(d, 800, "NIGHT SWIM", 260)


def shop(d):
    d.ellipse((92, 92, 932, 932), outline=255, width=26)
    d.ellipse((140, 140, 884, 884), outline=255, width=8)
    text(d, 360, "SAL'S", 250)
    text(d, 540, "BICYCLES", 210, wide=640)
    text(d, 690, "FIXED WHILE YOU CRY", 80, wide=560)


def number(d):
    text(d, 180, "WALDEN", 260)
    text(d, 610, "41", 760)


def lab(d):
    pts = [(440, 120), (584, 120), (584, 340), (800, 720), (740, 800), (284, 800), (224, 720), (440, 340)]
    d.line(pts + [pts[0], pts[1]], fill=255, width=26, joint="curve")
    d.polygon([(338, 560), (686, 560), (770, 715), (725, 770), (299, 770), (254, 715)], fill=255)
    for x, y, r in ((430, 640, 34), (560, 700, 46), (610, 610, 22)):
        d.ellipse((x - r, y - r, x + r, y + r), fill=0)
    text(d, 900, "IT WORKED ONCE", 160)


def band(d):
    text(d, 260, "THE", 130, CINZEL)
    text(d, 440, "SNOWPLOWS", 260, CINZEL)
    d.polygon([(100, 580), (512, 700), (924, 580), (924, 610), (512, 740), (100, 610)], fill=255)
    text(d, 840, "BASEMENT TOUR", 120, CINZEL)


def library(d):
    for k, (w, h) in enumerate(((90, 420), (60, 480), (110, 380), (70, 460), (100, 430), (60, 400), (120, 470))):
        x = 150 + k * 105
        d.rectangle((x, 640 - h, x + w - 8, 640), outline=255, width=14)
        d.rectangle((x + 16, 640 - h + 60, x + w - 24, 640 - h + 84), fill=255)
    d.rectangle((110, 646, 914, 672), fill=255)
    text(d, 800, "QUIET, PLEASE", 250)


for k, f in enumerate((rowing, run, stripes, shop, number, lab, band, library)):
    sheet(k, f)
(ROOT / "Saved/Cloth").mkdir(parents=True, exist_ok=True)
page.save(ROOT / "Saved/Cloth/prints.png")
