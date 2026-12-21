"""Make a seamless vertical-grain door-wood set from the Megascans wooden planks scan.
Crops the clean plank block, turns the grain vertical and mirror-tiles it (2048x4096), rotating the
normal map's vectors with the pixels. Output stays beside the scan (git-ignored, Fab licence):
  SourceAssets/Megascans/wooden_planks_vkbhceaqx/Derived/DoorWood_{Color,Normal,Rough}.png
Then run Tools/interior_material.py in Unreal to import them and build M_Interior."""
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "SourceAssets/Megascans/wooden_planks_vkbhceaqx"
OUT = SRC / "Derived"
BOX = (160, 120, 2480, 1480)          # the clean, horizontal plank block of the 4K atlas
HALF = (1024, 2048)                    # one quarter of the mirrored tile (w, h)


def load(name):
    return np.asarray(Image.open(SRC / f"Wooden_Planks_vkbhceaqx_High_4K_{name}.jpg").convert("RGB").crop(BOX), dtype=np.float32) / 255


def fit(a):
    return np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).resize(HALF, Image.LANCZOS), dtype=np.float32) / 255


def mirror(a, normal=False):
    """2x2 mirror tile. Flipping u negates the normal's u component, flipping v its v component."""
    def flip(x, axis):
        y = np.flip(x, axis).copy()
        if normal:
            ch = 0 if axis == 1 else 1
            y[..., ch] = 1 - y[..., ch]
        return y
    top = np.concatenate([a, flip(a, 1)], 1)
    return np.concatenate([top, flip(top, 0)], 0)


def save(a, name):
    Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(OUT / f"DoorWood_{name}.png")


OUT.mkdir(exist_ok=True)
color = np.rot90(load("BaseColor"))
rough = np.rot90(load("Roughness"))
n = load("Normal")
# np.rot90 (counter-clockwise): new u = old v, new v = -old u (image axes, DirectX green).
nu, nv = n[..., 0] * 2 - 1, n[..., 1] * 2 - 1
n = np.stack([(nv + 1) / 2, (1 - nu) / 2, n[..., 2]], -1)
n = np.rot90(n)
save(mirror(fit(color)), "Color")
save(mirror(fit(rough)), "Rough")
save(mirror(fit(n), normal=True), "Normal")
print("door wood:", OUT)
