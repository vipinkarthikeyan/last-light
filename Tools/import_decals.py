"""Imports Megascans decals (SourceAssets/Megascans/Decals) as deferred-decal material instances:
/Game/Megascans/Decals/<name>/MI_<name>, parented to M_MegaDecal.
Run: UnrealEditor-Cmd.exe LastLight.uproject -ExecutePythonScript=Tools/import_decals.py -unattended -nosplash
"""
import importlib.util
import re
from pathlib import Path
import unreal as u

import unreal
PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))  # the project folder
spec = importlib.util.spec_from_file_location("hero", (PROJECT / "Tools/hero_lib.py"))
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib = u.MaterialEditingLibrary
eal = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
SRC = (PROJECT / "SourceAssets/Megascans/Decals")
DEST = "/Game/Megascans/Decals"
FLAT = u.load_asset("/Engine/EngineMaterials/FlatNormal")
WHITE = None   # set below to a real linear mask texture (an sRGB placeholder breaks the mask samplers)


def texture(path, folder, kind):
    name = "T_" + re.sub(r"[^A-Za-z0-9_]", "_", path.stem)
    obj = f"{folder}/{name}"
    if not eal.does_asset_exist(obj):
        t = u.AssetImportTask()
        t.filename = str(path)
        t.destination_path = folder
        t.destination_name = name
        t.automated = True
        t.replace_existing = True
        t.save = False
        tools.import_asset_tasks([t])
    tex = u.load_asset(obj)
    if kind == "normal":
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif kind == "mask":
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    eal.save_loaded_asset(tex)
    return tex


def master():
    path = f"{DEST}/M_MegaDecal"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    m = tools.create_asset("M_MegaDecal", DEST, u.Material, u.MaterialFactoryNew())
    m.set_editor_property("material_domain", u.MaterialDomain.MD_DEFERRED_DECAL)
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
    g = hero.Graph(m)
    bc = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="BaseColor")
    op = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Opacity", texture=WHITE)
    op.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    nm = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Normal", texture=FLAT)
    nm.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    rg = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Roughness", texture=ROUGH_DEFAULT)
    rg.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    fade = g.scalar("Fade", 1.0)
    rmul = g.scalar("RoughnessScale", 1.0)
    tint = g.vector("Tint", (1, 1, 1))
    col = g.custom("Col", "return B.rgb * T;", hero.F3, B=(bc, "RGB"), T=tint)
    opa = g.custom("Opa", "return saturate(O * F);", hero.F1, O=(op, "R"), F=fade)
    rough = g.custom("Rough", "return saturate(R * M);", hero.F1, R=(rg, "R"), M=rmul)
    lib.connect_material_property(col, "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(opa, "", u.MaterialProperty.MP_OPACITY)
    lib.connect_material_property(nm, "RGB", u.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def find(folder, tag):
    hits = sorted(folder.glob(f"*_{tag}.jpg"))
    return hits[0] if hits else None


MASK_DEFAULT = texture(find(SRC / "fallen_leaves_sksrbch", "Opacity"), f"{DEST}/fallen_leaves_sksrbch", "mask")
ROUGH_DEFAULT = texture(find(SRC / "fallen_leaves_sksrbch", "Roughness"), f"{DEST}/fallen_leaves_sksrbch", "mask")
WHITE = MASK_DEFAULT
parent = master()
for folder in sorted(p for p in SRC.iterdir() if p.is_dir()):
    name = folder.name
    dest = f"{DEST}/{name}"
    params = {"BaseColor": texture(find(folder, "BaseColor"), dest, "color"),
              "Opacity": texture(find(folder, "Opacity"), dest, "mask")}
    if find(folder, "Normal"):
        params["Normal"] = texture(find(folder, "Normal"), dest, "normal")
    if find(folder, "Roughness"):
        params["Roughness"] = texture(find(folder, "Roughness"), dest, "mask")
    mi_path = f"{dest}/MI_{name}"
    if eal.does_asset_exist(mi_path):
        eal.delete_asset(mi_path)
    mi = tools.create_asset(f"MI_{name}", dest, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(mi, parent)
    for k, v in params.items():
        lib.set_material_instance_texture_parameter_value(mi, k, v)
    if "Roughness" not in params:
        lib.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", 0.75)
    lib.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    hero.log(f"decal {name}: {sorted(params)}")
eal.save_directory(DEST)
hero.log("decals done")
u.SystemLibrary.quit_editor()
