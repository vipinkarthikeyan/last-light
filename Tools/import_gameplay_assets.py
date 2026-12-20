"""Imports gameplay assets: weapon/pickup props (CC0 Poly Haven), extra zombie animations
(CC0 Scary Zombie pack) and a subsurface zombie skin material with per-zombie variation.

  UnrealEditor-Cmd.exe LastLight.uproject -run=pythonscript -script=Tools/import_gameplay_assets.py -unattended
"""
import importlib.util
from pathlib import Path
import unreal as u

import unreal
PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))  # the project folder
ROOT = PROJECT
spec = importlib.util.spec_from_file_location("hero", ROOT / "Tools/hero_lib.py")
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)

# ------------------------------------------------------------------ props
for name, nodes in [("crowbar_01", None), ("baseball_bat", None), ("machete", None), ("wooden_axe", None),
                    ("service_pistol", [0, 1, 5, 6]), ("ammo_box", None), ("medical_box", None)]:
    hero.import_prop(name, nodes)

# ------------------------------------------------------------------ zombie animations
ZDEST = "/Game/Characters/Zombie"
ZSRC = ROOT / "SourceAssets/Zombies/ScaryZombie"
tools = u.AssetToolsHelpers.get_asset_tools()
u.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
mesh = u.load_asset(ZDEST + "/SK_Zombie")
skeleton = mesh.get_editor_property("skeleton")
for source, asset in [("zombie run.fbx", "A_Zombie_Run"), ("zombie scream.fbx", "A_Zombie_Scream"),
                      ("zombie crawl.fbx", "A_Zombie_Crawl"), ("running crawl.fbx", "A_Zombie_CrawlRun"),
                      ("zombie biting.fbx", "A_Zombie_Bite"), ("zombie neck bite.fbx", "A_Zombie_NeckBite"),
                      ("zombie death.fbx", "A_Zombie_Death2")]:
    if u.EditorAssetLibrary.does_asset_exist(ZDEST + "/" + asset):
        continue
    ui = u.FbxImportUI()
    ui.set_editor_property("automated_import_should_detect_type", False)
    ui.set_editor_property("mesh_type_to_import", u.FBXImportType.FBXIT_ANIMATION)
    ui.set_editor_property("import_mesh", False)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("skeleton", skeleton)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    t = u.AssetImportTask()
    t.filename = str(ZSRC / source)
    t.destination_path = ZDEST
    t.destination_name = asset
    t.automated = True
    t.replace_existing = True
    t.save = True
    t.options = ui
    t.factory = u.FbxFactory()
    tools.import_asset_tasks([t])
    clip = next((x for x in (u.load_asset(p) for p in t.imported_object_paths) if isinstance(x, u.AnimSequence)), None)
    if clip is None:
        raise RuntimeError("animation import failed: " + source)
    if clip.get_name() != asset:
        u.EditorAssetLibrary.rename_asset(clip.get_path_name(), ZDEST + "/" + asset)
        clip = u.load_asset(ZDEST + "/" + asset)
    clip.set_editor_property("enable_root_motion", False)
    clip.set_editor_property("force_root_lock", True)
    u.EditorAssetLibrary.save_loaded_asset(clip)
    hero.log(f"anim {asset} length={clip.get_play_length():.2f}s")

# ------------------------------------------------------------------ zombie skin
lib = u.MaterialEditingLibrary
path = ZDEST + "/M_ZombieSkin"
if u.EditorAssetLibrary.does_asset_exist(path):
    u.EditorAssetLibrary.delete_asset(path)
m = tools.create_asset("M_ZombieSkin", ZDEST, u.Material, u.MaterialFactoryNew())
m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_SUBSURFACE)
m.set_editor_property("used_with_skeletal_mesh", True)
g = hero.Graph(m)
base_tex = u.load_asset(ZDEST + "/T_Zombie_BaseColor")
normal_tex = u.load_asset(ZDEST + "/T_Zombie_Normal")
uv = g.node(u.MaterialExpressionTextureCoordinate)
col = g.node(u.MaterialExpressionTextureSample, texture=base_tex)
nrm = g.node(u.MaterialExpressionTextureSample, texture=normal_tex)
nrm.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
lib.connect_material_expressions(uv, "", col, "UVs")
lib.connect_material_expressions(uv, "", nrm, "UVs")
tint = g.vector("Tint", (1, 1, 1))
pallor = g.scalar("Pallor", 0.35)
blood = g.scalar("Blood", 0.0)
grime = g.scalar("Grime", 0.25)
F1, F3 = hero.F1, hero.F3
skin = g.custom("Skin", """
float3 c = C.rgb * Lift;                                             // the scan is very dark (avg sRGB ~60)
float lum = dot(c, float3(0.3, 0.59, 0.11));
c = lerp(c, lum * float3(0.80, 0.86, 0.78), Pallor) * T;           // grey-green, bloodless skin
c *= 1 - Grime * saturate(0.7 - lum) ;                              // grime settles in dark crevices
float wound = saturate((C.r - max(C.g, C.b) * 1.35) * 6);           // only strongly red texels: painted wounds
float b = saturate(Blood * (0.4 + 0.6 * (1 - lum)) + wound * 0.25);
return lerp(c, float3(0.16, 0.012, 0.01), b);
""", F3, C=col, T=tint, Pallor=pallor, Blood=blood, Grime=grime, Lift=g.scalar("Lift", 1.7))
rough = g.custom("Rough", """
float wound = saturate((C.r - max(C.g, C.b) * 1.35) * 6);
float b = saturate(Blood * (0.4 + 0.6 * (1 - dot(C.rgb, float3(0.3, 0.59, 0.11)))) + wound * 0.25);
return lerp(0.68, 0.22, b);                                           // fresh blood reads wet
""", F1, C=col, Blood=blood)
sss = g.vector("SubsurfaceColor", (0.45, 0.07, 0.05))
opacity = g.scalar("SubsurfaceAmount", 0.35)
lib.connect_material_property(skin, "", u.MaterialProperty.MP_BASE_COLOR)
lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
lib.connect_material_property(nrm, "RGB", u.MaterialProperty.MP_NORMAL)
lib.connect_material_property(sss, "", u.MaterialProperty.MP_SUBSURFACE_COLOR)
lib.connect_material_property(opacity, "", u.MaterialProperty.MP_OPACITY)
lib.recompile_material(m)
u.EditorAssetLibrary.save_loaded_asset(m)
slots = mesh.get_editor_property("materials")
for slot in slots:
    slot.set_editor_property("material_interface", m)
mesh.set_editor_property("materials", slots)
u.EditorAssetLibrary.save_loaded_asset(mesh)
hero.log("gameplay assets done")
