"""Autumn foliage for Day One: SM_MapleSprig_A..C (a spray of single leaves cut from the scanned maple-leaf
decal) and M_MapleLeaf (two-sided foliage, per-tree colour, light wind). HeroScene.cpp hangs them on the court's trees.
1. python Tools/autumn_leaves.py       finds the leaves in the scan and writes Saved/Foliage/*.obj
   (reads the decal's opacity from Saved/Look/leaves; export it from the editor first)
2. UnrealEditor-Cmd LastLight.uproject -run=pythonscript -script=Tools/autumn_leaves.py -AllowCommandletRendering
The result derives from a Megascans texture, so it is written to the git-ignored /Game/Megascans/Derived/Maple."""
from pathlib import Path

NAMES = ("A", "B", "C", "Litter")      # Litter: the same leaves lying on a square metre and a half of lawn


def cut(root):
    import numpy as np
    from PIL import Image
    from scipy import ndimage
    Image.MAX_IMAGE_PIXELS = None
    a = np.asarray(Image.open(root / "Saved/Look/leaves/T_Maple_Leaves_slxobeo_4K_Opacity.png").convert("L").resize((2048, 2048)))
    lab, n = ndimage.label(a > 110)
    leaves = []
    for sl in ndimage.find_objects(lab):
        y, x = sl
        h, w = y.stop - y.start, x.stop - x.start
        if min(x.start, y.start) < 4 or max(x.stop, y.stop) > 2044 or not 75 < max(h, w) < 420 or min(h, w) < 60:
            continue
        leaves.append((x.start - 3, y.start - 3, x.stop + 3, y.stop + 3))
    print(len(leaves), "leaves")
    out = root / "Saved/Foliage"
    out.mkdir(exist_ok=True)
    rng = np.random.default_rng(1861)
    for name in NAMES:
        v, vt, vn, f = [], [], [], []
        flat = name == "Litter"
        for _ in range(46 if flat else 34):
            x0, y0, x1, y1 = leaves[rng.integers(len(leaves))]
            size = np.array([x1 - x0, y1 - y0]) / 2048 * rng.uniform(105, 150)      # cm: a leaf is 8 to 16 across
            at = np.array([*rng.uniform(-75, 75, 2), rng.uniform(1.5, 5)]) if flat else rng.normal(size=3) * (27, 27, 17)
            size *= .8 if flat else 1
            out_dir = at / (np.linalg.norm(at) + 1e-6)
            # Blades lie roughly flat and droop outward, so the crown catches the light from above.
            up = np.array([0, 0, 1.0]) + out_dir * .55 + rng.normal(size=3) * .38
            if flat: up = np.array([0, 0, 1.0]) + rng.normal(size=3) * .22
            up /= np.linalg.norm(up)
            side = np.cross(up, rng.normal(size=3)); side /= np.linalg.norm(side)
            fwd = np.cross(up, side)
            soft = up if flat else up * .55 + out_dir * .6; soft /= np.linalg.norm(soft)
            fold = size[0] * rng.uniform(.06, .2)
            first = len(v)
            for r in range(3):              # three rows and three columns: folded along the rib, curled at the tip
                for c in range(3):
                    s, t = c / 2 - .5, r / 2 - .5
                    p = at + side * s * size[0] + fwd * t * size[1] + up * ((abs(s) * 2) * fold - (t + .5) ** 2 * size[1] * .22)
                    v.append(p); vn.append(soft)
                    vt.append(((x0 + (x1 - x0) * c / 2) / 2048, 1 - (y0 + (y1 - y0) * r / 2) / 2048))
            for r in range(2):
                for c in range(2):
                    q = first + r * 3 + c + 1
                    f += [(q, q + 1, q + 4), (q, q + 4, q + 3)]
        with open(out / f"SM_MapleSprig_{name}.obj", "w") as o:
            o.write(f"o SM_MapleSprig_{name}\n")
            for p in v: o.write("v %.3f %.3f %.3f\n" % tuple(p))
            for p in vt: o.write("vt %.5f %.5f\n" % p)
            for p in vn: o.write("vn %.4f %.4f %.4f\n" % tuple(p))
            for t in f: o.write("f " + " ".join(f"{i}/{i}/{i}" for i in t) + "\n")


def build(u, root):
    import sys
    sys.path.insert(0, str(root / "Tools"))
    import hero_lib as hero
    src, dest = "/Game/Megascans/Decals/maple_leaves_slxobeo/T_Maple_Leaves_slxobeo_4K_", "/Game/Megascans/Derived/Maple"
    mats = dest + "/M_MapleLeaf"
    if hero.eal.does_asset_exist(mats):
        hero.eal.delete_asset(mats)
    m = hero.tools.create_asset("M_MapleLeaf", dest, u.Material, u.MaterialFactoryNew())
    g = hero.Graph(m)
    P = u.MaterialProperty
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_MASKED)
    m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("opacity_mask_clip_value", .4)
    for use in ("used_with_instanced_static_meshes", "used_with_nanite"):
        m.set_editor_property(use, True)

    def tex(name, kind, sampler):
        e = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name=name, texture=u.load_asset(src + kind))
        if sampler:
            e.set_editor_property("sampler_type", sampler)
        return e
    col = tex("Color", "BaseColor", None)
    op = tex("Opacity", "Opacity", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    nm = tex("Normal", "Normal", u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    rnd = g.node(u.MaterialExpressionPerInstanceRandom)
    a, b, vivid = g.vector("TintA", (1.5, 1.1, .5)), g.vector("TintB", (1.6, .5, .25)), g.scalar("Vivid", 1.35)
    # The scan is of fallen leaves: lift the browns toward the living colour, and vary spray by spray.
    c = g.custom("Col", """
float l = dot(B.rgb, float3(0.3, 0.59, 0.11));
float3 t = lerp(TA, TB, smoothstep(0.15, 0.85, R));
return saturate(max(lerp(l.xxx, B.rgb, Vivid), 0) * t * (0.8 + 0.4 * frac(R * 17.3)));
""", hero.F3, B=(col, "RGB"), R=rnd, TA=a, TB=b, Vivid=vivid)
    hero.lib.connect_material_property(c, "", P.MP_BASE_COLOR)
    glow = g.scalar("Translucency", .85)
    s = g.custom("Sub", "return C * T;", hero.F3, C=c, T=glow)
    hero.lib.connect_material_property(s, "", P.MP_SUBSURFACE_COLOR)
    hero.lib.connect_material_property(op, "R", P.MP_OPACITY_MASK)
    hero.lib.connect_material_property(nm, "RGB", P.MP_NORMAL)
    hero.lib.connect_material_property(g.scalar("Roughness", .55), "", P.MP_ROUGHNESS)
    hero.lib.connect_material_property(g.scalar("Specular", .3), "", P.MP_SPECULAR)
    wp, tm, wind = g.node(u.MaterialExpressionWorldPosition), g.node(u.MaterialExpressionTime), g.scalar("Wind", 1.0)
    w = g.custom("Sway", """
float g = sin(T * 0.7 + WP.x * 0.0011 + WP.y * 0.0007) * 0.5 + 0.5;
float3 f = float3(sin(T * 2.3 + WP.y * 0.031), sin(T * 1.9 + WP.x * 0.027), sin(T * 3.7 + (WP.x + WP.z) * 0.05));
return f * float3(2.6, 2.2, 1.6) * (0.35 + g) * K;
""", hero.F3, WP=wp, T=tm, K=wind)
    hero.lib.connect_material_property(w, "", P.MP_WORLD_POSITION_OFFSET)
    hero.lib.recompile_material(m)
    hero.eal.save_loaded_asset(m)
    for n in NAMES:
        t = u.AssetImportTask()
        t.filename = str(root / f"Saved/Foliage/SM_MapleSprig_{n}.obj")
        t.destination_path, t.destination_name = dest, f"SM_MapleSprig_{n}"
        t.automated = t.replace_existing = True
        t.save = False
        hero.tools.import_asset_tasks([t])
        mesh = u.load_asset(f"{dest}/SM_MapleSprig_{n}")
        mesh.set_material(0, m)
        ns = mesh.get_editor_property("nanite_settings")
        ns.set_editor_property("enabled", True)
        for prop, val in (("preserve_area", True), ("shape_preservation", getattr(getattr(u, "NaniteShapePreservation", None), "PRESERVE_AREA", None))):
            try:
                if val is not None: ns.set_editor_property(prop, val)
            except Exception:
                pass
        mesh.set_editor_property("nanite_settings", ns)
        hero.eal.save_loaded_asset(mesh)
        box = mesh.get_bounding_box()
        u.log(f"MAPLE {n} {box.min} {box.max}")


try:
    import unreal
except ImportError:
    cut(Path(__file__).resolve().parents[1])
else:
    build(unreal, Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())))
