"""Facade material for the wider campus/city (Cambridge GIS massing): scanned wall texture, world-aligned
window grid with frames, dark glass and a few lit rooms. Instances: limestone (MIT main group), brick
(dorms, Cambridge row houses), modern (concrete labs/garages)."""
import importlib.util
from pathlib import Path
import unreal as u

import unreal
PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))  # the project folder
spec = importlib.util.spec_from_file_location("hero", (PROJECT / "Tools/hero_lib.py"))
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib = u.MaterialEditingLibrary
F1, F3, F4 = hero.F1, hero.F3, hero.F4
F2 = u.CustomMaterialOutputType.CMOT_FLOAT2

GRID = """
float3 n = normalize(N);
float side = abs(n.x) > abs(n.y) ? WP.y : WP.x;
float2 q = float2(side / Sp.x, (WP.z + 20) / Sp.y);
float2 cell = floor(q), f = frac(q);
float wall = step(abs(n.z), 0.4) * step(0.6, cell.y);
float2 d = abs(f - 0.5);
float inner = wall * step(d.x, Size.x * 0.5) * step(d.y, Size.y * 0.5);
float outer = wall * step(d.x, Size.x * 0.5 + 0.035) * step(d.y, Size.y * 0.5 + 0.03);
float h = frac(sin(dot(cell + floor(WP.xy / 3000) * 17.0, float2(12.9898, 78.233))) * 43758.5453);
return float4(inner, inner * step(h, Lit), h, outer - inner);
"""


def facade(g, m):
    m.set_editor_property("tangent_space_normal", False)
    snow = hero.surface_set("snow_02")
    wall = hero.surface_set("sandstone_blocks_08")
    wp = g.node(u.MaterialExpressionWorldPosition)
    vn = g.node(u.MaterialExpressionVertexNormalWS)
    t_col = g.texobj("BaseColorTex", wall["color"])
    t_nrm = g.texobj("NormalTex", wall["normal"], normal=True)
    t_rgh = g.texobj("RoughnessTex", wall["rough"])
    tile = g.scalar("TileSize", 400.0)
    contrast = g.scalar("BlendContrast", 4.0)
    nstr = g.scalar("NormalStrength", 1.0)
    tint = g.vector("Tint", (1, 1, 1))
    frame_c = g.vector("FrameColor", (0.05, 0.05, 0.05))
    glass_c = g.vector("GlassColor", (0.012, 0.015, 0.02))
    warm = g.vector("LitColor", (1.0, 0.68, 0.4))
    k = g.scalar("LitIntensity", 3.0)
    lit = g.scalar("LitFraction", 0.06)
    sx = g.scalar("SpacingX", 340.0)
    sz = g.scalar("SpacingZ", 420.0)
    wx = g.scalar("WindowWidth", 0.5)
    wz = g.scalar("WindowHeight", 0.58)
    sp = g.custom("Spacing", "return float2(A, B);", F2, A=sx, B=sz)
    size = g.custom("Size", "return float2(A, B);", F2, A=wx, B=wz)
    base = g.custom("TriColor", hero.TRI_SAMPLE, F4, Tex=t_col, WP=wp, N=vn, S=tile, C=contrast)
    rough = g.custom("TriRough", hero.TRI_SAMPLE, F4, Tex=t_rgh, WP=wp, N=vn, S=tile, C=contrast)
    nrm = g.custom("TriNormal", hero.TRI_NORMAL, F3, Tex=t_nrm, WP=wp, N=vn, S=tile, C=contrast, K=nstr)
    grid = g.custom("WindowGrid", GRID, F4, WP=wp, N=vn, Sp=sp, Size=size, Lit=lit)
    col = g.custom("Color", """
float grime = saturate(1 - WP.z / 1800) * 0.22;   // rain-splash and soot near the ground
float3 w = B.rgb * T * (1 - grime);
return lerp(lerp(w, Fr, G.w), Gl, G.x);
""", F3, B=base, T=tint, Fr=frame_c, Gl=glass_c, G=grid, WP=wp)
    out_r = g.custom("Rough", "return lerp(lerp(R.r, 0.55, G.w), 0.05, G.x);", F1, R=rough, G=grid)
    out_n = g.custom("Normal", "return normalize(lerp(BN, normalize(N), saturate(G.x + G.w)));", F3, BN=nrm, N=vn, G=grid)
    emis = g.custom("Emit", "return Warm * K * G.y * (0.5 + G.z);", F3, Warm=warm, K=k, G=grid)
    lib.connect_material_property(col, "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(out_r, "", u.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(out_n, "", u.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(emis, "", u.MaterialProperty.MP_EMISSIVE_COLOR)


master = hero.simple_material("M_BuildingFacade", facade)
sets = {k: hero.surface_set(k) for k in ("sandstone_blocks_08", "red_brick_03", "concrete_wall_008")}


def tex(s):
    return {"BaseColorTex": s["color"], "NormalTex": s["normal"], "RoughnessTex": s["rough"]}


hero.instance("MI_FacadeLimestone", master, tex(sets["sandstone_blocks_08"]),
              {"TileSize": 420, "SpacingX": 340, "SpacingZ": 430, "WindowWidth": 0.5, "WindowHeight": 0.58},
              {"Tint": (0.93, 0.95, 1.0), "FrameColor": (0.36, 0.34, 0.31)})
hero.instance("MI_FacadeBrick", master, tex(sets["red_brick_03"]),
              {"TileSize": 230, "SpacingX": 300, "SpacingZ": 330, "WindowWidth": 0.42, "WindowHeight": 0.55, "LitFraction": 0.08},
              {"FrameColor": (0.55, 0.53, 0.5)})
hero.instance("MI_FacadeModern", master, tex(sets["concrete_wall_008"]),
              {"TileSize": 300, "SpacingX": 260, "SpacingZ": 380, "WindowWidth": 0.86, "WindowHeight": 0.72, "LitFraction": 0.04},
              {"FrameColor": (0.06, 0.065, 0.07), "GlassColor": (0.02, 0.028, 0.035)})
hero.log("world facades done")
