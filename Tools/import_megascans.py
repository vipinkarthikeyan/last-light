"""Imports the Megascans set in SourceAssets/Megascans (see CREDITS.txt there).

  Props   -> /Game/Megascans/<asset>/SM_<asset>   Nanite, simple collision, MI of M_MegaProp
  Plants  -> /Game/Megascans/<asset>/SM_<asset>_<Var>  (LOD0 of each variant), MI of M_MegaFoliage
  Surfaces-> /Game/Megascans/<asset>/T_<asset>_{B,ORM,N,H}  textures for the world-aligned M_Surface

Run: UnrealEditor-Cmd.exe LastLight.uproject -ExecutePythonScript=Tools/import_megascans.py -unattended -nosplash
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
SRC = (PROJECT / "SourceAssets/Megascans")
DEST = "/Game/Megascans"
PLANTS = {"curbside_weeds_uldlfcwja", "grass_clumps_qmbr2", "english_ivy_rkeit", "dead_leaves_rbtpo"}
u.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")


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


def masters():
    # Defaults: real textures of the right colour space for each sampler (a missing default fails compilation).
    rub = SRC / "cement_rubble_rinet"
    grs = SRC / "grass_clumps_qmbr2"
    d_col = texture(find(rub, "BaseColor"), f"{DEST}/cement_rubble_rinet", "color")
    d_nrm = texture(find(rub, "Normal"), f"{DEST}/cement_rubble_rinet", "normal")
    d_rgh = texture(find(rub, "Roughness"), f"{DEST}/cement_rubble_rinet", "mask")
    d_ao = texture(find(rub, "AO"), f"{DEST}/cement_rubble_rinet", "mask")
    f_col = texture(find(grs, "BaseColor"), f"{DEST}/grass_clumps_qmbr2", "color")
    f_nrm = texture(find(grs, "Normal"), f"{DEST}/grass_clumps_qmbr2", "normal")
    f_rgh = texture(find(grs, "Roughness"), f"{DEST}/grass_clumps_qmbr2", "mask")
    f_op = texture(find(grs, "Opacity"), f"{DEST}/grass_clumps_qmbr2", "mask")
    f_tr = texture(find(grs, "Translucency"), f"{DEST}/grass_clumps_qmbr2", "color")

    def prop(g, m):
        m.set_editor_property("used_with_instanced_static_meshes", True)
        m.set_editor_property("used_with_nanite", True)
        bc = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="BaseColor", texture=d_col)
        nm = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Normal", texture=d_nrm)
        nm.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        rg = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Roughness", texture=d_rgh)
        rg.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
        ao = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="AO", texture=d_ao)
        ao.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
        tint = g.vector("Tint", (1, 1, 1))
        wet = g.scalar("Wet", 0.0)
        char = g.scalar("Char", 0.0)
        col = g.custom("Col", "float3 c = B.rgb * T; c = lerp(c, c * 0.55, W); return lerp(c, float3(0.02,0.018,0.016), C);",
                       hero.F3, B=(bc, "RGB"), T=tint, W=wet, C=char)
        rough = g.custom("Rough", "return saturate(lerp(R, R * 0.35, W));", hero.F1, R=(rg, "R"), W=wet)
        lib.connect_material_property(col, "", u.MaterialProperty.MP_BASE_COLOR)
        lib.connect_material_property(nm, "RGB", u.MaterialProperty.MP_NORMAL)
        lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
        lib.connect_material_property(ao, "R", u.MaterialProperty.MP_AMBIENT_OCCLUSION)

    def foliage(g, m):
        m.set_editor_property("blend_mode", u.BlendMode.BLEND_MASKED)
        m.set_editor_property("two_sided", True)
        m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        m.set_editor_property("used_with_instanced_static_meshes", True)
        m.set_editor_property("used_with_nanite", True)
        m.set_editor_property("max_world_position_offset_displacement", 14.0)
        bc = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="BaseColor", texture=f_col)
        nm = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Normal", texture=f_nrm)
        nm.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        rg = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Roughness", texture=f_rgh)
        rg.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
        op = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Opacity", texture=f_op)
        op.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
        tr = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Translucency", texture=f_tr)
        tint = g.vector("Tint", (1, 1, 1))
        dry = g.vector("Dry", (0, 0, 0))        # straw in the blade, for turf at the end of November
        col = g.custom("Col", "return B.rgb * T + D * (.55 + 6 * dot(B.rgb, .33));", hero.F3, B=(bc, "RGB"), T=tint, D=dry)
        sss = g.custom("Sss", "return saturate(Tr.rgb * (B.rgb * T + D) * 1.7);", hero.F3, Tr=(tr, "RGB"), B=(bc, "RGB"), T=tint, D=dry)
        lib.connect_material_property(col, "", u.MaterialProperty.MP_BASE_COLOR)
        # Turf is lit like the ground it grows from: blades lean their normals toward the sky.
        sky = g.node(u.MaterialExpressionTransform)
        sky.set_editor_property("transform_source_type", u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
        sky.set_editor_property("transform_type", u.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
        up = g.node(u.MaterialExpressionConstant3Vector, constant=u.LinearColor(0, 0, 1, 0))
        lib.connect_material_expressions(up, "", sky, "")
        nrm = g.custom("Nrm", "return normalize(lerp(N, S, Up));", hero.F3, N=(nm, "RGB"), S=sky, Up=g.scalar("Up", 0.0))
        lib.connect_material_property(nrm, "", u.MaterialProperty.MP_NORMAL)
        lib.connect_material_property(rg, "R", u.MaterialProperty.MP_ROUGHNESS)
        lib.connect_material_property(op, "R", u.MaterialProperty.MP_OPACITY_MASK)
        lib.connect_material_property(sss, "", u.MaterialProperty.MP_SUBSURFACE_COLOR)
        # Wind: gusts travel across the lawn, blades bend from the root.
        wp = g.node(u.MaterialExpressionWorldPosition)
        lp = g.node(u.MaterialExpressionLocalPosition)
        sway = g.custom("Wind", """
float h = saturate(L.z / 45); h *= h;
float gust = .35 + .65 * saturate(sin(dot(P.xy, float2(.0011, .0008)) - T * .9) * .5 + .5);
float a = sin(T * 2.3 + dot(P.xy, float2(.021, .017))) + .5 * sin(T * 5.1 + P.x * .053);
return float3(.83, .56, -.18) * (a * .5 + .6) * gust * h * 9 * Wind;
""", hero.F3, P=wp, L=lp, T=g.node(u.MaterialExpressionTime), Wind=g.scalar("Wind", 0.0))
        lib.connect_material_property(sway, "", u.MaterialProperty.MP_WORLD_POSITION_OFFSET)

    for name, build in (("M_MegaProp", prop), ("M_MegaFoliage", foliage)):
        path = f"{DEST}/{name}"
        m = u.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, DEST, u.Material, u.MaterialFactoryNew())
        lib.delete_all_material_expressions(m)
        g = hero.Graph(m)
        build(g, m)
        lib.recompile_material(m)
        eal.save_loaded_asset(m)
    return u.load_asset(f"{DEST}/M_MegaProp"), u.load_asset(f"{DEST}/M_MegaFoliage")


def find(folder, tag):
    hits = sorted(p for p in folder.glob(f"*_{tag}.jpg") if "Billboard" not in p.name)
    return hits[0] if hits else None


def import_fbx(fbx, folder, name, nanite, collision):
    ui = u.FbxImportUI()
    ui.set_editor_property("automated_import_should_detect_type", False)
    ui.set_editor_property("mesh_type_to_import", u.FBXImportType.FBXIT_STATIC_MESH)
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    sm = ui.get_editor_property("static_mesh_import_data")
    sm.set_editor_property("combine_meshes", True)
    sm.set_editor_property("auto_generate_collision", collision)
    sm.set_editor_property("build_nanite", nanite)
    t = u.AssetImportTask()
    t.filename = str(fbx)
    t.destination_path = folder
    t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = False
    t.options = ui
    t.factory = u.FbxFactory()
    tools.import_asset_tasks([t])
    mesh = u.load_asset(f"{folder}/{name}")
    if mesh is None:
        raise RuntimeError("mesh import failed: " + str(fbx))
    return mesh


def instance(name, folder, parent, textures):
    path = f"{folder}/{name}"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = tools.create_asset(name, folder, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(mi, parent)
    for k, v in textures.items():
        if v:
            lib.set_material_instance_texture_parameter_value(mi, k, v)
    lib.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


prop_master, foliage_master = masters()
for folder in [] if "MastersOnly" in u.SystemLibrary.get_command_line() else sorted(p for p in SRC.iterdir() if p.is_dir() and p.name != "Decals"):
    asset = folder.name
    dest = f"{DEST}/{asset}"
    gltf = list(folder.glob("*.gltf"))
    if gltf:  # surface: textures only
        for tex in sorted((folder / "Textures").glob("*.png")):
            kind = "normal" if tex.stem.endswith("_N") else ("color" if tex.stem.endswith("_B") else "mask")
            texture(tex, dest, kind)
        hero.log(f"surface {asset}")
        continue
    plant = asset in PLANTS
    tex = {
        "BaseColor": texture(find(folder, "BaseColor"), dest, "color"),
        "Normal": texture(find(folder, "Normal"), dest, "normal"),
        "Roughness": texture(find(folder, "Roughness"), dest, "mask"),
    }
    if plant:
        tex["Opacity"] = texture(find(folder, "Opacity"), dest, "mask")
        tr = find(folder, "Translucency")
        tex["Translucency"] = texture(tr, dest, "color") if tr else None
        mi = instance(f"MI_{asset}", dest, foliage_master, tex)
        variants = sorted(folder.glob("*_LOD0.fbx"))
        for fbx in variants:
            var = re.search(r"_(Var[A-Z0-9]+|Ivy)_LOD0", fbx.name)
            name = f"SM_{asset}_{var.group(1) if var else fbx.stem}"
            mesh = u.load_asset(f"{dest}/{name}") if eal.does_asset_exist(f"{dest}/{name}") else import_fbx(fbx, dest, name, nanite=False, collision=False)
            mesh.set_material(0, mi)
            eal.save_loaded_asset(mesh)
        hero.log(f"plant {asset}: {len(variants)} variants")
    else:
        ao = find(folder, "AO")
        tex["AO"] = texture(ao, dest, "mask") if ao else None
        mi = instance(f"MI_{asset}", dest, prop_master, tex)
        name = f"SM_{asset}"
        fbx = sorted(folder.glob("*_High.fbx"))[0]
        if not eal.does_asset_exist(f"{dest}/{name}"):
            mesh = import_fbx(fbx, dest, name, nanite=True, collision=True)
        else:
            mesh = u.load_asset(f"{dest}/{name}")
        for i in range(mesh.get_num_sections(0)):
            mesh.set_material(i, mi)
        eal.save_loaded_asset(mesh)
        box = mesh.get_bounding_box()
        hero.log(f"prop {asset}: size {box.max - box.min}")
eal.save_directory(DEST)
hero.log("megascans done")
u.SystemLibrary.quit_editor()
