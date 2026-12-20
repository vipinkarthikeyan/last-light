from pathlib import Path
import unreal as u
tools = u.AssetToolsHelpers.get_asset_tools()
lib = u.MaterialEditingLibrary
dest = "/Game/Environment/Surfaces"
for family in ("Stone", "Snow"):
    material = tools.create_asset("M_"+family, dest, u.Material, u.MaterialFactoryNew())
    def node(cls, x, y):
        return lib.create_material_expression(material, cls, x, y)
    projection = node(u.MaterialExpressionTextureCoordinate,-600,0)
    projection.set_editor_property("u_tiling", 52 if family == "Snow" else 12)
    projection.set_editor_property("v_tiling", 42 if family == "Snow" else 6)
    for idx,(channel,prop) in enumerate([("diff",u.MaterialProperty.MP_BASE_COLOR),("rough",u.MaterialProperty.MP_ROUGHNESS),("nor_dx",u.MaterialProperty.MP_NORMAL)]):
        task = u.AssetImportTask()
import unreal
PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))  # the project folder
        task.filename = str((PROJECT / "SourceAssets/Surfaces")/family/(family+"_"+channel+".jpg"))
        task.destination_path = dest
        task.automated = task.save = True
        tools.import_asset_tasks([task])
        tex = u.load_asset(task.imported_object_paths[0])
        sample = node(u.MaterialExpressionTextureSample,-250,idx*200)
        if channel == "nor_dx":
            tex.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb",False)
            sample.sampler_type = u.MaterialSamplerType.SAMPLERTYPE_NORMAL
        if channel == "rough":
            tex.set_editor_property("srgb",False)
            sample.sampler_type = u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
        sample.texture=tex
        lib.connect_material_expressions(projection,"",sample,"Coordinates")
        lib.connect_material_property(sample,"R" if channel=="rough" else "RGB",prop)
        u.EditorAssetLibrary.save_loaded_asset(tex)
    lib.recompile_material(material)
    u.EditorAssetLibrary.save_loaded_asset(material)
