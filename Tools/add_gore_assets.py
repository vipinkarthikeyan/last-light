"""Gore and lighting assets:
  - M_Light rebuilt with the instanced-mesh usage flag (bridge lamps, string lights)
  - M_BloodDecal: procedural deferred-decal blood splatter (per-decal Seed, Fade, Wet)
  - M_Blood: glossy blood for droplets
  - SK_Zombie_PhysicsAsset: ragdoll bodies for the zombie rig

Needs editor subsystems, so run it in the full editor process:
  UnrealEditor-Cmd.exe LastLight.uproject -ExecutePythonScript=Tools/add_gore_assets.py -unattended -nosplash -nosound
"""
import importlib.util
from pathlib import Path
import unreal as u

import unreal
PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))  # the project folder
spec = importlib.util.spec_from_file_location("hero", (PROJECT / "Tools/hero_lib.py"))
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib = u.MaterialEditingLibrary
F1, F3 = hero.F1, hero.F3

hero.simple_material("M_Light", hero.light)

SPLAT = """
float2 p = UV * 2 - 1;
float r = length(p);
float a = atan2(p.y, p.x);
float edge = 0.52 + 0.10 * sin(a * 3 + Seed) + 0.07 * sin(a * 7 + Seed * 2.3) + 0.05 * sin(a * 13 + Seed * 4.1)
           + 0.03 * sin(a * 29 + Seed * 7.7);
float body = smoothstep(edge, edge - 0.04, r);
// Satellite droplets thrown off the main splat.
float2 q = p * 7 + Seed * 3.1;
float2 cell = floor(q), f = frac(q) - 0.5;
float h = frac(sin(dot(cell, float2(12.9898, 78.233)) + Seed) * 43758.5453);
float drop = step(0.8, h) * smoothstep(0.32 * h, 0.22 * h, length(f)) * step(r, 0.97);
// Streaks radiating outward (direction of spray).
float streak = smoothstep(0.92, 1.0, sin(a * 5 + Seed * 1.7) * 0.5 + 0.5) * smoothstep(1.0, 0.4, r) * step(edge - 0.05, r);
return saturate(body + drop + streak * 0.8) * Fade;
"""


def blood_decal(g, m):
    m.set_editor_property("material_domain", u.MaterialDomain.MD_DEFERRED_DECAL)
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
    uv = g.node(u.MaterialExpressionTextureCoordinate)
    seed = g.scalar("Seed", 0.0)
    fade = g.scalar("Fade", 1.0)
    wet = g.scalar("Wet", 1.0)
    mask = g.custom("Splat", SPLAT, F1, UV=uv, Seed=seed, Fade=fade)
    col = g.custom("BloodColor", "float r = length(UV * 2 - 1); return lerp(float3(0.036, 0.0016, 0.0012), float3(0.016, 0.0009, 0.0007), saturate(r * 1.2));",
                   F3, UV=uv)
    rough = g.custom("BloodRough", "return lerp(0.75, 0.38, W);", F1, W=wet)
    lib.connect_material_property(col, "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(g.scalar("Specular", 0.3), "", u.MaterialProperty.MP_SPECULAR)
    lib.connect_material_property(mask, "", u.MaterialProperty.MP_OPACITY)


def blood(g, m):
    m.set_editor_property("used_with_instanced_static_meshes", True)
    lib.connect_material_property(g.vector("Color", (0.09, 0.001, 0.001)), "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(g.scalar("Roughness", 0.1), "", u.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(g.scalar("Specular", 0.6), "", u.MaterialProperty.MP_SPECULAR)


hero.simple_material("M_BloodDecal", blood_decal)
hero.simple_material("M_Blood", blood)

# ------------------------------------------------------------------ ragdoll
ZDEST = "/Game/Characters/Zombie"
mesh = u.load_asset(ZDEST + "/SK_Zombie")
existing = mesh.get_editor_property("physics_asset")
if existing:
    hero.log(f"physics asset already present: {existing.get_path_name()}")
else:
    made = None
    try:
        sub = u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem)
        if sub and hasattr(sub, "create_physics_asset"):
            made = sub.create_physics_asset(mesh)
            hero.log("physics asset via SkeletalMeshEditorSubsystem")
    except Exception as e:  # noqa: BLE001 - try the next route
        hero.log(f"subsystem route failed: {e}")
    if not made:
        try:
            factory = u.PhysicsAssetFactory()
            factory.set_editor_property("target_skeletal_mesh", mesh)
            made = u.AssetToolsHelpers.get_asset_tools().create_asset("SK_Zombie_PhysicsAsset", ZDEST, u.PhysicsAsset, factory)
            if made:
                mesh.set_editor_property("physics_asset", made)
                hero.log("physics asset via PhysicsAssetFactory")
        except Exception as e:  # noqa: BLE001
            hero.log(f"factory route failed: {e}")
    if made:
        u.EditorAssetLibrary.save_loaded_asset(made)
        u.EditorAssetLibrary.save_loaded_asset(mesh)
        hero.log(f"ragdoll ready: {made.get_path_name()}")
    else:
        hero.log("NO RAGDOLL: physics asset could not be created")

# Report bone names so the game can find head/neck/pelvis.
skel = mesh.get_editor_property("skeleton")
names = []
try:
    names = [str(n) for n in u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem).get_bone_names(mesh)]
except Exception as e:  # noqa: BLE001
    hero.log(f"bone listing failed: {e}")
hero.log(f"physics asset on mesh: {mesh.get_editor_property('physics_asset')}")
hero.log("bones: " + ", ".join(names[:80]))
hero.log("gore assets done")
u.SystemLibrary.quit_editor()
