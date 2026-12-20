"""Builds the Killian Court hero-view assets from the CC0 Poly Haven sources.

Run headless:
  UnrealEditor-Cmd.exe LastLight.uproject -run=pythonscript -script=Tools/build_hero_assets.py -unattended -nosound

Creates, under /Game/Environment/Hero:
  Textures/   imported PBR maps (normal maps flagged, masks linear)
  M_Surface   master material: world-aligned (triplanar) PBR, tiling breakup,
              automatic snow on upward faces, optional vertex-colour snow mask
  MI_*        one instance per surface
  M_Glass, M_Paint, M_Light
and imports the glTF props into /Game/Props/<name> as single combined meshes.
"""
import importlib.util
from pathlib import Path

_spec = importlib.util.spec_from_file_location("hero_lib", Path(__file__).with_name("hero_lib.py"))
_lib = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_lib)
globals().update({k: v for k, v in vars(_lib).items() if not k.startswith("__")})

# ---------------------------------------------------------------- run
# Late fall, weeks after the outbreak: no snow. The "snow" layer of M_Surface now carries Megascans
# leaf litter and grime, which settles on ledges, cornices and lawns.
snow = surface_set("snow_02")
sets = {k: surface_set(k) for k in ("sandstone_blocks_08", "beige_wall_002", "asphalt_snow",
                                    "bark_platanus", "granite_tile")}
master = build_master(snow)


def mega(asset, code):
    sid = asset.split("_")[-1]
    tex = u.load_asset(f"/Game/Megascans/{asset}/T_T_{sid}_4K_{code}")
    if tex is None:
        raise RuntimeError(f"missing Megascans texture {asset} {code} (run import_megascans.py first)")
    return tex


def mega_base(asset):
    return {"BaseColorTex": mega(asset, "B"), "NormalTex": mega(asset, "N"),
            "RoughnessTex": mega(asset, "ORM"), "AOTex": mega(asset, "ORM")}


LEAF = "forest_floor_sfjmafua"
litter = {"SnowColorTex": mega(LEAF, "B"), "SnowNormalTex": mega(LEAF, "N"),
          "SnowRoughnessTex": mega(LEAF, "ORM"), "SnowHeightTex": mega(LEAF, "H")}
litter_s = {"SnowPackedORM": 1.0, "SnowTileSize": 240}
litter_v = {"SnowTint": (1.0, 1.0, 1.0)}


def with_litter(textures, scalars, vectors=None):
    return dict(textures, **litter), dict(litter_s, **scalars), dict(litter_v, **(vectors or {}))


instance("MI_Ashlar", master, *with_litter(tex_params(sets["sandstone_blocks_08"]),
         {"TileSize": 420, "MacroStrength": 0.3, "SnowAmount": 0.85, "SnowThreshold": 0.8, "SnowSharpness": 10},
         {"Tint": (0.93, 0.95, 1.0)}))  # neutralise the scan yellow toward pale Indiana limestone
instance("MI_DressedStone", master, *with_litter(tex_params(sets["beige_wall_002"]),
         {"TileSize": 240, "MacroStrength": 0.35, "SnowAmount": 0.85, "SnowThreshold": 0.8, "SnowSharpness": 10},
         {"Tint": (1.0, 1.0, 1.04)}))
instance("MI_Granite", master, *with_litter(tex_params(sets["granite_tile"]),
         {"TileSize": 200, "SnowAmount": 0.7, "SnowThreshold": 0.85, "SnowSharpness": 8}))
instance("MI_Bark", master, tex_params(sets["bark_platanus"]),
         {"TileSize": 140, "BlendContrast": 8, "MacroStrength": 0.15, "SnowAmount": 0.0})
# Walks and roads: Megascans concrete pavement; lawns (vertex colour R = 1): leaf litter.
instance("MI_Ground", master, *with_litter(mega_base("concrete_pavement_wjvnbdv"),
         {"TileSize": 300, "PackedORM": 1.0, "UseVertexColorSnow": 1.0, "MacroStrength": 0.25}))
# Generic open ground (base plate, far bank): leaf litter over soil.
instance("MI_Snow", master, mega_base(LEAF),
         {"TileSize": 240, "PackedORM": 1.0, "SnowAmount": 0.0, "MacroStrength": 0.3})
instance("MI_Asphalt", master, mega_base("cracked_asphalt_sivodcfa"),
         {"TileSize": 350, "PackedORM": 1.0, "SnowAmount": 0.0, "MacroStrength": 0.25, "RoughnessScale": 0.8})
instance("MI_Mud", master, mega_base("wet_soil_ground_shqnchva"),
         {"TileSize": 260, "PackedORM": 1.0, "SnowAmount": 0.0, "MacroStrength": 0.2})
instance("MI_RustyMetal", master, mega_base("rusty_metal_vmghfhro"),
         {"TileSize": 180, "PackedORM": 1.0, "SnowAmount": 0.0})
simple_material("M_Glass", glass)
simple_material("M_Paint", paint)
simple_material("M_Light", light)
import_prop("street_lamp_01")
import_prop("modular_street_seating", keep_nodes=[0, 1, 2, 3, 5, 6, 7, 8, 9, 10])  # one backed bench
import_prop("vintage_suitcase", keep_nodes=[0, 1, 2, 3])
log("done")
