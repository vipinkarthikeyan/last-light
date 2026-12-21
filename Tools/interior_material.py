"""M_Interior: world-triplanar painted plaster, wood and worn metal for the procedural interiors (no UVs).
Adds what M_Surface lacks: metallic, desaturation, soft grime blotches and a scuffed band above the floor.
Defaults are the CC0 Poly Haven beige_wall_002 (paint) and concrete_wall_008 (grime); the game swaps in
Megascans sets at runtime when they are installed. Also imports the door wood made by Tools/door_wood_prep.py
into /Game/Megascans/Derived (git-ignored, Fab licence). Run inside Unreal:
  UnrealEditor-Cmd <project>/LastLight.uproject -run=pythonscript -script=<project>/Tools/interior_material.py -AllowCommandletRendering"""
import sys
from pathlib import Path
import unreal as u
PROJECT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
sys.path.insert(0, str(PROJECT / "Tools"))
import hero_lib as hero

TEX = hero.TEX
WOOD_SRC = PROJECT / "SourceAssets/Megascans/wooden_planks_vkbhceaqx/Derived"
WOOD_DEST = "/Game/Megascans/Derived/DoorWood"


def import_wood():
    if not WOOD_SRC.exists():
        u.log_warning("INTERIOR: no door wood; run Tools/door_wood_prep.py first")
        return
    for name, kind in (("Color", "color"), ("Normal", "normal"), ("Rough", "mask")):
        path = WOOD_SRC / f"DoorWood_{name}.png"
        t = u.AssetImportTask()
        t.filename = str(path)
        t.destination_path = WOOD_DEST
        t.destination_name = f"T_DoorWood_{name}"
        t.automated = True
        t.replace_existing = True
        t.save = False
        hero.tools.import_asset_tasks([t])
        tex = u.load_asset(f"{WOOD_DEST}/T_DoorWood_{name}")
        if kind == "normal":
            tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
        elif kind == "mask":
            tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_MASKS)
            tex.set_editor_property("srgb", False)
        hero.eal.save_loaded_asset(tex)
    u.log("INTERIOR: door wood imported")


TRI_BIAS = """
float3 n = normalize(N);
float3 w = pow(abs(n), C); w /= (w.x + w.y + w.z);
return Texture2DSampleBias(Tex, TexSampler, WP.yz / S, B) * w.x
     + Texture2DSampleBias(Tex, TexSampler, WP.xz / S + 0.33, B) * w.y
     + Texture2DSampleBias(Tex, TexSampler, WP.xy / S + 0.67, B) * w.z;
"""
GRIME = """
float g = dot(G.rgb, float3(0.3, 0.59, 0.11));
float blot = saturate((Mid - g) * Gain * 0.5 + 0.5);
float h = WP.z - FloorZ;
float kick = (1 - smoothstep(0, KickHeight, h)) * (0.5 + blot);
return float2(saturate(1 - Strength * blot) * saturate(1 - KickStrength * kick), blot);
"""
COLOR = """
float3 b = Base.rgb;
float l = dot(b, float3(0.3, 0.59, 0.11));
return lerp(b, l.xxx, Desat) * Tint * Dirt.x;
"""


def interior(g, m):
    m.set_editor_property("tangent_space_normal", False)
    wp = g.node(u.MaterialExpressionWorldPosition)
    vn = g.node(u.MaterialExpressionVertexNormalWS)
    load = lambda n: u.load_asset(f"{TEX}/{n}")
    t_col = g.texobj("BaseColorTex", load("T_beige_wall_002_Diffuse_2k"))
    t_nrm = g.texobj("NormalTex", load("T_beige_wall_002_nor_gl_2k"), normal=True)
    t_rgh = g.texobj("RoughnessTex", load("T_beige_wall_002_Rough_2k"))
    t_grm = g.texobj("GrimeTex", load("T_concrete_wall_008_Diffuse_2k"))
    tile = g.scalar("TileSize", 200.0)
    contrast = g.scalar("BlendContrast", 4.0)
    nstr = g.scalar("NormalStrength", 1.0)
    tint = g.vector("Tint", (1, 1, 1))
    desat = g.scalar("Desaturate", 0.0)
    metal = g.scalar("Metallic", 0.0)
    rmul = g.scalar("RoughnessScale", 1.0)
    radd = g.scalar("RoughnessOffset", 0.0)
    packed = g.scalar("PackedORM", 0.0)
    g_tile = g.scalar("GrimeTile", 700.0)
    g_bias = g.scalar("GrimeBlur", 3.0)
    g_mid = g.scalar("GrimeMid", 0.24)
    g_gain = g.scalar("GrimeGain", 25.0)
    g_str = g.scalar("GrimeStrength", 0.3)
    g_rough = g.scalar("GrimeRoughness", 0.15)
    floor_z = g.scalar("FloorZ", 0.0)
    kick_h = g.scalar("KickHeight", 45.0)
    kick_s = g.scalar("KickStrength", 0.3)

    base = g.custom("TriColor", hero.TRI_SAMPLE, hero.F4, Tex=t_col, WP=wp, N=vn, S=tile, C=contrast)
    rough = g.custom("TriRough", hero.TRI_SAMPLE, hero.F4, Tex=t_rgh, WP=wp, N=vn, S=tile, C=contrast)
    nrm = g.custom("TriNormal", hero.TRI_NORMAL, hero.F3, Tex=t_nrm, WP=wp, N=vn, S=tile, C=contrast, K=nstr)
    grime = g.custom("TriGrime", TRI_BIAS, hero.F4, Tex=t_grm, WP=wp, N=vn, S=g_tile, C=contrast, B=g_bias)
    dirt = g.custom("Dirt", GRIME, u.CustomMaterialOutputType.CMOT_FLOAT2, G=grime, WP=wp, Mid=g_mid, Gain=g_gain,
                    Strength=g_str, FloorZ=floor_z, KickHeight=kick_h, KickStrength=kick_s)
    color = g.custom("BaseColor", COLOR, hero.F3, Base=base, Desat=desat, Tint=tint, Dirt=dirt)
    out_r = g.custom("Roughness", "return saturate(lerp(R.r, R.g, P) * RM + RA + GR * Dirt.y);", hero.F1,
                     R=rough, P=packed, RM=rmul, RA=radd, GR=g_rough, Dirt=dirt)
    hero.lib.connect_material_property(color, "", u.MaterialProperty.MP_BASE_COLOR)
    hero.lib.connect_material_property(out_r, "", u.MaterialProperty.MP_ROUGHNESS)
    hero.lib.connect_material_property(nrm, "", u.MaterialProperty.MP_NORMAL)
    hero.lib.connect_material_property(metal, "", u.MaterialProperty.MP_METALLIC)


import_wood()
hero.simple_material("M_Interior", interior)
u.log("INTERIOR: built")
