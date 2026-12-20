"""Import the skinned dog meshes and their original Grab3D material maps."""
from pathlib import Path
import unreal

SOURCE = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())) / "DogRig"
DEST = "/Game/Characters/Dogs"
tools = unreal.AssetToolsHelpers.get_asset_tools()
assets = unreal.EditorAssetLibrary
lib = unreal.MaterialEditingLibrary
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")


def load(name, options=None):
    task = unreal.AssetImportTask()
    task.filename = str(SOURCE / (name + (".fbx" if options else ".jpg")))
    task.destination_path = DEST
    task.destination_name = name
    task.automated = task.replace_existing = task.save = True
    if options:
        task.options = options
        task.factory = unreal.FbxFactory()
    tools.import_asset_tasks([task])
    kind = unreal.SkeletalMesh if options else unreal.Texture2D
    result = next(a for a in task.get_objects() if isinstance(a, kind))
    if result.get_name() != name:
        if not assets.rename_asset(result.get_path_name(), DEST+"/"+name):
            raise RuntimeError("Could not rename " + result.get_path_name())
    return result


def import_dog(name):
    ui = unreal.FbxImportUI()
    for key, value in dict(automated_import_should_detect_type=False,
            mesh_type_to_import=unreal.FBXImportType.FBXIT_SKELETAL_MESH,
            import_as_skeletal=True, import_mesh=True, import_animations=False,
            import_materials=False, import_textures=False, create_physics_asset=False).items():
        ui.set_editor_property(key, value)
    mesh = load("SK_"+name, ui)
    if not mesh.get_editor_property("skeleton"):
        raise RuntimeError("No skeleton for " + name)
    mat_name = "M_" + name
    mat = (assets.load_asset(DEST+"/"+mat_name) if assets.does_asset_exist(DEST+"/"+mat_name)
           else tools.create_asset(mat_name, DEST, unreal.Material, unreal.MaterialFactoryNew()))
    lib.delete_all_material_expressions(mat)
    for i, channel in enumerate(("Color", "Normal", "Masks")):
        tex = load("T_"+name+"_"+channel)
        sample = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -400, 250*i)
        sample.texture = tex
        if channel == "Color":
            lib.connect_material_property(sample, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
        elif channel == "Normal":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
            tex.set_editor_property("flip_green_channel", True)
            sample.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
            lib.connect_material_property(sample, "RGB", unreal.MaterialProperty.MP_NORMAL)
        else:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            tex.set_editor_property("srgb", False)
            sample.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
            lib.connect_material_property(sample, "G", unreal.MaterialProperty.MP_ROUGHNESS)
        assets.save_loaded_asset(tex)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    lib.recompile_material(mat)
    mesh.modify()
    slots = list(mesh.get_editor_property("materials"))
    if not slots:
        raise RuntimeError("No material slot for " + name)
    for slot in slots:
        slot.set_editor_property("material_interface", mat)
    mesh.set_editor_property("materials", slots)
    assets.save_loaded_asset(mat, False)
    assets.save_loaded_asset(mesh, False)


for breed in ("Shepherd", "Husky"):
    import_dog(breed)
assets.save_directory(DEST)
unreal.log("LASTLIGHT_DOG_IMPORT_COMPLETE")
