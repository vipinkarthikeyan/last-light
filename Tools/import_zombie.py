"""Import the licensed zombie mesh, textures and compatible animation clips."""
from pathlib import Path
import json
import struct
import unreal

PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))  # the project folder
ROOT = PROJECT
SOURCE = ROOT / "SourceAssets/Zombies/ScaryZombie"
DEST = "/Game/Characters/Zombie"
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")

def task(filename, name, options=None, factory=None):
    t = unreal.AssetImportTask()
    t.filename = str(filename)
    t.destination_path = DEST
    t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = True
    if options:
        t.options = options
    if factory:
        t.factory = factory
    TOOLS.import_asset_tasks([t])
    assets = [unreal.load_asset(p) for p in t.imported_object_paths]
    if not assets:
        raise RuntimeError("No assets imported: " + str(filename))
    return assets

# Extract embedded PBR textures without changing the original source files.
glb = (SOURCE / "zombi.glb").read_bytes()
length, _ = struct.unpack_from("<II", glb, 12)
gltf = json.loads(glb[20:20+length])
binary_start = 20 + length + 8
texture_files = []
for index, image in enumerate(gltf["images"]):
    view = gltf["bufferViews"][image["bufferView"]]
    offset = binary_start + view.get("byteOffset", 0)
    suffix = ".jpg" if image["mimeType"] == "image/jpeg" else ".png"
    filename = SOURCE / (("Zombie_BaseColor" if index == 0 else "Zombie_Normal") + suffix)
    filename.write_bytes(glb[offset:offset + view["byteLength"]])
    texture_files.append(filename)

ui = unreal.FbxImportUI()
ui.set_editor_property("automated_import_should_detect_type", False)
ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
ui.set_editor_property("import_as_skeletal", True)
ui.set_editor_property("import_mesh", True)
ui.set_editor_property("import_animations", False)
ui.set_editor_property("import_materials", False)
ui.set_editor_property("import_textures", False)
ui.set_editor_property("create_physics_asset", True)
mesh = next(a for a in task(SOURCE / "zombi_OBJ_Textures.fbx", "SK_Zombie", ui, unreal.FbxFactory())
            if isinstance(a, unreal.SkeletalMesh))
if mesh.get_name() != "SK_Zombie":
    unreal.EditorAssetLibrary.rename_asset(mesh.get_path_name(), DEST + "/SK_Zombie")
    mesh = unreal.load_asset(DEST + "/SK_Zombie")
skeleton = mesh.get_editor_property("skeleton")
if not skeleton:
    raise RuntimeError("Character has no skeleton")

base = next(a for a in task(texture_files[0], "T_Zombie_BaseColor") if isinstance(a, unreal.Texture2D))
normal = next(a for a in task(texture_files[1], "T_Zombie_Normal") if isinstance(a, unreal.Texture2D))
normal.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
normal.set_editor_property("srgb", False)
normal.set_editor_property("flip_green_channel", True)

material = unreal.load_asset(DEST + "/M_Zombie")
if not material:
    material = TOOLS.create_asset("M_Zombie", DEST, unreal.Material, unreal.MaterialFactoryNew())
lib = unreal.MaterialEditingLibrary
lib.delete_all_material_expressions(material)
color_node = lib.create_material_expression(material, unreal.MaterialExpressionTextureSample, -400, 0)
color_node.texture = base
normal_node = lib.create_material_expression(material, unreal.MaterialExpressionTextureSample, -400, 220)
normal_node.texture = normal
normal_node.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
rough_node = lib.create_material_expression(material, unreal.MaterialExpressionConstant, -200, 450)
rough_node.r = 0.85
lib.connect_material_property(color_node, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
lib.connect_material_property(normal_node, "RGB", unreal.MaterialProperty.MP_NORMAL)
lib.connect_material_property(rough_node, "", unreal.MaterialProperty.MP_ROUGHNESS)
lib.recompile_material(material)
slots = mesh.get_editor_property("materials")
for slot in slots:
    slot.set_editor_property("material_interface", material)
mesh.set_editor_property("materials", slots)

clips = {}
for source_name, asset_name in [
    ("zombie idle.fbx", "A_Zombie_Idle"),
    ("zombie walk.fbx", "A_Zombie_Walk"),
    ("zombie attack.fbx", "A_Zombie_Attack"),
    ("zombie dying.fbx", "A_Zombie_Death"),
]:
    settings = unreal.FbxImportUI()
    settings.set_editor_property("automated_import_should_detect_type", False)
    settings.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    settings.set_editor_property("import_mesh", False)
    settings.set_editor_property("import_animations", True)
    settings.set_editor_property("skeleton", skeleton)
    settings.set_editor_property("import_materials", False)
    settings.set_editor_property("import_textures", False)
    imported = task(SOURCE / source_name, asset_name, settings, unreal.FbxFactory())
    clip = next(a for a in imported if isinstance(a, unreal.AnimSequence))
    if clip.get_name() != asset_name:
        unreal.EditorAssetLibrary.rename_asset(clip.get_path_name(), DEST + "/" + asset_name)
        clip = unreal.load_asset(DEST + "/" + asset_name)
    clip.set_editor_property("enable_root_motion", False)
    clip.set_editor_property("force_root_lock", True)
    unreal.EditorAssetLibrary.save_loaded_asset(clip)
    clips[asset_name] = clip.get_path_name()

for asset in (base, normal, material, mesh, skeleton):
    unreal.EditorAssetLibrary.save_loaded_asset(asset)
unreal.EditorAssetLibrary.save_directory(DEST)
report = {"mesh": mesh.get_path_name(), "skeleton": skeleton.get_path_name(), "clips": clips,
          "source": "https://rrrpromex.itch.io/stylized-girl-scary-zombie-3d-pack",
          "license": "CC0 1.0 as supplied by creator; see SourceAssets/Zombies/ScaryZombie/readme.txt"}
(ROOT / "SourceAssets/Zombies/import_report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
unreal.log("LASTLIGHT_ZOMBIE_IMPORT_COMPLETE " + json.dumps(report))
