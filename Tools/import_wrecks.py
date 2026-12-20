"""Import the cleaned wreck scans from Tools/wreck_prep.py as Nanite static meshes with simple collision.

  /Game/Vehicles/Wrecks/<Name>/SM_Wreck_<Name>     (pivot on the road under the car, nose along +X)
  /Game/Vehicles/Wrecks/M_WreckScan                 two-sided, lit; roughness from the scan colour
  /Game/Vehicles/Wrecks/<Name>/MI_Wreck_<Name>_<n>  one per scan texture tile

UnrealEditor-Cmd <project>/LastLight.uproject -run=pythonscript -script=<project>/Tools/import_wrecks.py
Scans: Renafox (Destroyed Car 1, Destroyed Car 03, Gutted Car) and Sircher (Wrecked 2003 BMW M5), CC BY 4.0.
"""
import os
import sys
from pathlib import Path
import unreal
PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))  # the project folder
sys.path.insert(0, str(PROJECT / "Tools"))
import unreal as u
import hero_lib as hero

ROOT = str(PROJECT / "Saved/Wrecks/clean")
DEST = "/Game/Vehicles/Wrecks"
CARS = ["Coupe", "Crushed", "Shell", "Saloon"]
eal, lib, tools = hero.eal, hero.lib, hero.tools


def log(msg):
    u.log("WRECKS: " + msg)


def master():
    path = DEST + "/M_WreckScan"
    m = u.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset("M_WreckScan", DEST, u.Material, u.MaterialFactoryNew())
    lib.delete_all_material_expressions(m)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("used_with_nanite", True)
    g = hero.Graph(m)
    bc = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="BaseColor",
                texture=u.load_asset("/Engine/EngineResources/DefaultTexture"))
    tint = g.vector("Tint", (1, 1, 1))
    char = g.scalar("Char", 0.0)
    wet = g.scalar("Wet", 0.0)
    # The scans carry their daylight shading; pull the brightest highlights down a little so the
    # paint reads under Unreal's own light, and let dark grime and rust go rough.
    vn = g.node(u.MaterialExpressionVertexNormalWS)
    # Photogrammetry bakes the bright overcast sky into roofs and hoods as pale grey sheen (it reads as
    # snow in the game's light). Pull bright, unsaturated, upward-facing texels down toward the paint.
    col = g.custom("Col", "float3 c = B.rgb * T; float l = dot(c, float3(.3,.59,.11));"
                   " float s = (max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b))) / max(l, .03);"
                   " float glare = saturate((l - .2) * 3.2) * saturate(1 - s * 2.2) * saturate(N.z * 1.4 + .25);"
                   " c = lerp(c, c * .34, glare);"
                   " c = c * lerp(1, .78, saturate((l - .35) * 2)); c = lerp(c, c * .6, W);"
                   " return lerp(c, float3(.018,.016,.014) + c * .12, C);", hero.F3, B=(bc, "RGB"), T=tint, C=char, W=wet, N=vn)
    rough = g.custom("Rough", "float l = dot(B.rgb, float3(.3,.59,.11));"
                     " float r = lerp(.86, .48, saturate(l * 1.8)); r = lerp(r, .95, C); return lerp(r, r * .4, W);",
                     hero.F1, B=(bc, "RGB"), C=char, W=wet)
    spec = g.custom("Spec", "return lerp(.38, .2, C);", hero.F1, C=char)
    lib.connect_material_property(col, "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(spec, "", u.MaterialProperty.MP_SPECULAR)
    lib.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def pipeline():
    path = DEST + "/WreckImportPipeline"
    if not eal.does_asset_exist(path):
        eal.duplicate_loaded_asset(u.load_asset("/Interchange/Pipelines/DefaultAssetsPipeline"), path)
    pipe = u.load_asset(path)
    mesh = pipe.get_editor_property("mesh_pipeline")
    mesh.set_editor_property("combine_static_meshes_behavior", type(mesh.get_editor_property("combine_static_meshes_behavior")).ALL)
    mesh.set_editor_property("import_skeletal_meshes", False)
    eal.save_loaded_asset(pipe)
    return path + ".WreckImportPipeline"


def texture_of(mat):
    if isinstance(mat, u.MaterialInstanceConstant):
        for p in mat.get_editor_property("texture_parameter_values"):
            tex = p.get_editor_property("parameter_value")
            info = p.get_editor_property("parameter_info")
            if tex and "base" in str(info.get_editor_property("name")).lower():
                return tex
        for p in mat.get_editor_property("texture_parameter_values"):
            if p.get_editor_property("parameter_value"):
                return p.get_editor_property("parameter_value")
    return None


def image_of(name):
    """glTF material name -> image name (Interchange names the textures after the images)."""
    import json
    import struct
    data = open(f"{ROOT}/{name}.glb", "rb").read()
    size = struct.unpack_from("<I", data, 12)[0]
    gl = json.loads(data[20:20 + size])
    out = {}
    for i, m in enumerate(gl["materials"]):
        t = m.get("pbrMetallicRoughness", {}).get("baseColorTexture")
        if t:
            img = gl["images"][gl["textures"][t["index"]]["source"]]
            out[m.get("name", f"material_{i}")] = img.get("name", f"Image_{t['index']}")
    return out


def import_car(name, parent, pipe):
    dest = f"{DEST}/{name}"
    if eal.does_directory_exist(dest):
        eal.delete_directory(dest)
    params = u.ImportAssetParameters()
    params.is_automated = True
    params.override_pipelines.append(u.SoftObjectPath(pipe))
    mgr = u.InterchangeManager.get_interchange_manager_scripted()
    mgr.import_asset(dest, u.InterchangeManager.create_source_data(f"{ROOT}/{name}.glb"), params)
    assets = eal.list_assets(dest, recursive=True)
    meshes = [a for a in assets if isinstance(u.load_asset(a), u.StaticMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"{name}: expected one mesh, got {meshes}")
    target = f"{dest}/SM_Wreck_{name}"
    if meshes[0].split(".")[0] != target:
        eal.rename_asset(meshes[0].split(".")[0], target)
    mesh = u.load_asset(target)
    sub = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    # Lit, two-sided scan materials in place of the imported ones, keeping each tile's colour texture.
    mats = mesh.get_editor_property("static_materials")
    textures = {u.load_asset(a).get_name(): u.load_asset(a) for a in eal.list_assets(dest, recursive=True)
                if isinstance(u.load_asset(a), u.Texture2D)}
    for a in eal.list_assets(dest, recursive=True):
        log(f"  {name} asset {a} {type(u.load_asset(a)).__name__}")
    for i, slot in enumerate(mats):
        mat = slot.get_editor_property("material_interface")
        slot_name = str(slot.get_editor_property("material_slot_name"))
        log(f"  slot {i} {slot_name} {type(mat).__name__} {mat.get_path_name() if mat else None}")
        tex = texture_of(mat) or textures.get(image_of(name).get(slot_name, ""))
        if tex is None:
            raise RuntimeError(f"{name}: no colour texture on slot {i}")
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("max_texture_size", 4096)
        eal.save_loaded_asset(tex)
        mi_name = f"MI_Wreck_{name}_{i}"
        mi = tools.create_asset(mi_name, dest, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
        lib.set_material_instance_parent(mi, parent)
        lib.set_material_instance_texture_parameter_value(mi, "BaseColor", tex)
        lib.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        mesh.set_material(i, mi)
    ns = mesh.get_editor_property("nanite_settings")
    ns.set_editor_property("enabled", True)
    ns.set_editor_property("keep_percent_triangles", 1.0)
    mesh.set_editor_property("nanite_settings", ns)
    meshlib = sub or getattr(u, "EditorStaticMeshLibrary", None)
    meshlib.remove_collisions(mesh)
    meshlib.add_simple_collisions(mesh, u.ScriptCollisionShapeType.NDOP18)
    body = mesh.get_editor_property("body_setup")
    if body:
        body.set_editor_property("collision_trace_flag", u.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    # Remove the importer's own materials now that nothing uses them.
    for a in eal.list_assets(dest, recursive=True):
        obj = u.load_asset(a)
        if isinstance(obj, (u.MaterialInstanceConstant, u.Material)) and not obj.get_name().startswith("MI_Wreck_"):
            eal.delete_asset(a)
    for a in eal.list_assets(dest, recursive=True):
        eal.save_asset(a, only_if_is_dirty=False)
    b = mesh.get_bounds()
    log(f"{name}: {len(mats)} materials, bounds origin {b.origin} extent {b.box_extent}")


def main():
    if not eal.does_directory_exist(DEST):
        eal.make_directory(DEST)
    parent = master()
    if os.environ.get("WRECKS_MATERIAL_ONLY"):
        log("material rebuilt")
        return
    pipe = pipeline()
    names = [a for a in sys.argv[1:] if a in CARS] or CARS
    for name in names:
        import_car(name, parent, pipe)
    log("done")


main()
