"""Shared helpers for the hero asset scripts (texture import, material graphs, glTF props)."""
import json
from pathlib import Path
import unreal as u

import unreal
PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))  # the project folder
ROOT = PROJECT
SRC = ROOT / "SourceAssets/PolyHaven"
DEST = "/Game/Environment/Hero"
TEX = DEST + "/Textures"
tools = u.AssetToolsHelpers.get_asset_tools()
lib = u.MaterialEditingLibrary
eal = u.EditorAssetLibrary


def log(msg):
    u.log("HERO: " + msg)


# ---------------------------------------------------------------- textures
def import_texture(path, kind):
    name = "T_" + path.stem
    obj = TEX + "/" + name
    if not eal.does_asset_exist(obj):
        t = u.AssetImportTask()
        t.filename = str(path)
        t.destination_path = TEX
        t.destination_name = name
        t.automated = True
        t.replace_existing = True
        t.save = False
        tools.import_asset_tasks([t])
    tex = u.load_asset(obj)
    if tex is None:
        raise RuntimeError("texture import failed: " + str(path))
    if kind == "normal":
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", "_nor_gl" in path.stem)
    elif kind == "mask":
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    eal.save_loaded_asset(tex)
    return tex


def surface_set(asset_id):
    folder = SRC / asset_id
    def find(tag):
        hits = sorted(folder.glob(f"{asset_id}_{tag}_*"))
        return hits[0] if hits else None
    normal = find("nor_dx") or find("nor_gl")
    return {
        "color": import_texture(find("Diffuse"), "color"),
        "normal": import_texture(normal, "normal"),
        "rough": import_texture(find("Rough"), "mask"),
        "ao": import_texture(find("AO"), "mask"),
        "height": import_texture(find("Displacement"), "mask"),
    }


# ---------------------------------------------------------------- material helpers
class Graph:
    def __init__(self, material):
        self.m = material
        self.y = 0

    def node(self, cls, x=-900, **props):
        e = lib.create_material_expression(self.m, cls, x, self.y)
        self.y += 140
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def scalar(self, name, value):
        return self.node(u.MaterialExpressionScalarParameter, -1400, parameter_name=name, default_value=value)

    def vector(self, name, rgb):
        return self.node(u.MaterialExpressionVectorParameter, -1400, parameter_name=name,
                         default_value=u.LinearColor(rgb[0], rgb[1], rgb[2], 1))

    def texobj(self, name, tex, normal=False):
        e = self.node(u.MaterialExpressionTextureObjectParameter, -1400, parameter_name=name, texture=tex)
        e.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal
                              else (u.MaterialSamplerType.SAMPLERTYPE_COLOR if tex.get_editor_property("srgb")
                                    else u.MaterialSamplerType.SAMPLERTYPE_MASKS))
        return e

    def custom(self, desc, code, out, **inputs):
        c = self.node(u.MaterialExpressionCustom, -500)
        c.set_editor_property("description", desc)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out)
        ins = []
        for name in inputs:
            ci = u.CustomInput()
            ci.set_editor_property("input_name", name)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        for name, src in inputs.items():
            expr, pin = src if isinstance(src, tuple) else (src, "")
            if not lib.connect_material_expressions(expr, pin, c, name):
                raise RuntimeError(f"connect failed: {desc}.{name}")
        return c


F1, F3, F4 = (u.CustomMaterialOutputType.CMOT_FLOAT1, u.CustomMaterialOutputType.CMOT_FLOAT3,
              u.CustomMaterialOutputType.CMOT_FLOAT4)

TRI_SAMPLE = """
float3 n = normalize(N);
float3 w = pow(abs(n), C); w /= (w.x + w.y + w.z);
return Texture2DSample(Tex, TexSampler, WP.yz / S) * w.x
     + Texture2DSample(Tex, TexSampler, WP.xz / S + 0.33) * w.y
     + Texture2DSample(Tex, TexSampler, WP.xy / S + 0.67) * w.z;
"""
TRI_NORMAL = """
float3 n = normalize(N);
float3 w = pow(abs(n), C); w /= (w.x + w.y + w.z);
float2 a = (Texture2DSample(Tex, TexSampler, WP.yz / S).xy * 2 - 1) * K;
float2 b = (Texture2DSample(Tex, TexSampler, WP.xz / S + 0.33).xy * 2 - 1) * K;
float2 c = (Texture2DSample(Tex, TexSampler, WP.xy / S + 0.67).xy * 2 - 1) * K;
float3 tx = float3(a + n.yz, sqrt(saturate(1 - dot(a, a))) * abs(n.x));
float3 ty = float3(b + n.xz, sqrt(saturate(1 - dot(b, b))) * abs(n.y));
float3 tz = float3(c + n.xy, sqrt(saturate(1 - dot(c, c))) * abs(n.z));
float3 r = float3(tx.z * (n.x < 0 ? -1 : 1), tx.x, tx.y) * w.x
         + float3(ty.x, ty.z * (n.y < 0 ? -1 : 1), ty.y) * w.y
         + float3(tz.x, tz.y, tz.z * (n.z < 0 ? -1 : 1)) * w.z;
return normalize(r);
"""
TOP_SAMPLE = "return Texture2DSample(Tex, TexSampler, WP.xy / S);"
TOP_NORMAL = """
float3 n = normalize(N);
float2 c = (Texture2DSample(Tex, TexSampler, WP.xy / S).xy * 2 - 1) * K;
float3 t = float3(c + n.xy, sqrt(saturate(1 - dot(c, c))) * abs(n.z));
return normalize(float3(t.x, t.y, t.z * (n.z < 0 ? -1 : 1)));
"""
SNOW_MASK = """
float up = normalize(N).z;
float h = H.r - 0.5;
float m = saturate((up - Thr) * Sharp + h * Breakup) * Amount;
float v = saturate((VC - 0.5 + h * 0.7) * 5 + 0.5);
return lerp(m, v, UseVC);
"""
BASE_COLOR = """
float lum = dot(Macro.rgb, float3(0.3, 0.59, 0.11));
float macro = 1 + (lum - 0.45) * MacroStrength * 2;
return lerp(Base.rgb * Tint * macro, Snow.rgb * SnowTint, Mask);
"""


def build_master(snow):
    path = DEST + "/M_Surface"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    m = tools.create_asset("M_Surface", DEST, u.Material, u.MaterialFactoryNew())
    m.set_editor_property("tangent_space_normal", False)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    g = Graph(m)
    wp = g.node(u.MaterialExpressionWorldPosition)
    vn = g.node(u.MaterialExpressionVertexNormalWS)
    vc = g.node(u.MaterialExpressionVertexColor)
    placeholder = snow
    t_col = g.texobj("BaseColorTex", placeholder["color"])
    t_nrm = g.texobj("NormalTex", placeholder["normal"], normal=True)
    t_rgh = g.texobj("RoughnessTex", placeholder["rough"])
    t_ao = g.texobj("AOTex", placeholder["ao"])
    s_col = g.texobj("SnowColorTex", snow["color"])
    s_nrm = g.texobj("SnowNormalTex", snow["normal"], normal=True)
    s_rgh = g.texobj("SnowRoughnessTex", snow["rough"])
    s_h = g.texobj("SnowHeightTex", snow["height"])
    tile = g.scalar("TileSize", 300.0)
    contrast = g.scalar("BlendContrast", 4.0)
    nstr = g.scalar("NormalStrength", 1.0)
    macro_size = g.scalar("MacroSize", 2300.0)
    macro_str = g.scalar("MacroStrength", 0.25)
    tint = g.vector("Tint", (1, 1, 1))
    rmul = g.scalar("RoughnessScale", 1.0)
    radd = g.scalar("RoughnessOffset", 0.0)
    aos = g.scalar("AOStrength", 1.0)
    s_tile = g.scalar("SnowTileSize", 260.0)
    s_amt = g.scalar("SnowAmount", 0.0)
    s_thr = g.scalar("SnowThreshold", 0.55)
    s_sharp = g.scalar("SnowSharpness", 6.0)
    s_brk = g.scalar("SnowBreakup", 2.0)
    s_tint = g.vector("SnowTint", (0.93, 0.95, 1.0))
    s_rough = g.scalar("SnowRoughnessScale", 1.0)
    use_vc = g.scalar("UseVertexColorSnow", 0.0)

    base = g.custom("TriColor", TRI_SAMPLE, F4, Tex=t_col, WP=wp, N=vn, S=tile, C=contrast)
    macro = g.custom("TriMacro", TRI_SAMPLE, F4, Tex=t_col, WP=wp, N=vn, S=macro_size, C=contrast)
    rough = g.custom("TriRough", TRI_SAMPLE, F4, Tex=t_rgh, WP=wp, N=vn, S=tile, C=contrast)
    ao = g.custom("TriAO", TRI_SAMPLE, F4, Tex=t_ao, WP=wp, N=vn, S=tile, C=contrast)
    nrm = g.custom("TriNormal", TRI_NORMAL, F3, Tex=t_nrm, WP=wp, N=vn, S=tile, C=contrast, K=nstr)
    snow_c = g.custom("SnowColor", TOP_SAMPLE, F4, Tex=s_col, WP=wp, S=s_tile)
    snow_r = g.custom("SnowRough", TOP_SAMPLE, F4, Tex=s_rgh, WP=wp, S=s_tile)
    snow_h = g.custom("SnowHeight", TOP_SAMPLE, F4, Tex=s_h, WP=wp, S=s_tile)
    snow_n = g.custom("SnowNormal", TOP_NORMAL, F3, Tex=s_nrm, WP=wp, N=vn, S=s_tile, K=nstr)
    mask = g.custom("SnowMask", SNOW_MASK, F1, N=vn, H=snow_h, Thr=s_thr, Sharp=s_sharp, Breakup=s_brk,
                    Amount=s_amt, VC=(vc, "R"), UseVC=use_vc)
    color = g.custom("BaseColor", BASE_COLOR, F3, Base=base, Macro=macro, MacroStrength=macro_str, Tint=tint,
                     Snow=snow_c, SnowTint=s_tint, Mask=mask)
    # PackedORM: Megascans surfaces ship an ORM map (R = AO, G = roughness); 0 = separate roughness map.
    packed = g.scalar("PackedORM", 0.0)
    s_packed = g.scalar("SnowPackedORM", 0.0)
    out_r = g.custom("Roughness", "return lerp(saturate(lerp(R.r, R.g, P) * RM + RA), saturate(lerp(SR.r, SR.g, SP) * SRM), Mask);", F1,
                     R=rough, RM=rmul, RA=radd, SR=snow_r, SRM=s_rough, Mask=mask, P=packed, SP=s_packed)
    out_n = g.custom("Normal", "return normalize(lerp(BN, SN, Mask));", F3, BN=nrm, SN=snow_n, Mask=mask)
    out_ao = g.custom("AO", "return lerp(pow(saturate(A.r), AS), 1, Mask);", F1, A=ao, AS=aos, Mask=mask)
    lib.connect_material_property(color, "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(out_r, "", u.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(out_n, "", u.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(out_ao, "", u.MaterialProperty.MP_AMBIENT_OCCLUSION)
    lib.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def instance(name, parent, textures=None, scalars=None, vectors=None):
    path = DEST + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = tools.create_asset(name, DEST, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(mi, parent)
    for k, v in (textures or {}).items():
        lib.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in (scalars or {}).items():
        lib.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        lib.set_material_instance_vector_parameter_value(mi, k, u.LinearColor(v[0], v[1], v[2], 1))
    lib.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def tex_params(s):
    return {"BaseColorTex": s["color"], "NormalTex": s["normal"], "RoughnessTex": s["rough"], "AOTex": s["ao"]}


def simple_material(name, build):
    path = DEST + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    m = tools.create_asset(name, DEST, u.Material, u.MaterialFactoryNew())
    g = Graph(m)
    build(g, m)
    lib.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def glass(g, m):
    base = g.vector("Color", (0.012, 0.014, 0.018))
    rough = g.scalar("Roughness", 0.04)
    spec = g.scalar("Specular", 0.9)
    warm = g.vector("InteriorColor", (1.0, 0.58, 0.28))
    lit = g.scalar("Interior", 0.0)
    vc = g.node(u.MaterialExpressionVertexColor)
    # Vertex colour R = per-window light level, G = slight colour shift (cooler fluorescents).
    emis = g.custom("Interior", "return lerp(C, float3(0.75, 0.85, 1.0), V.g) * L * V.r;", F3, C=warm, L=lit,
                    V=vc)
    lib.connect_material_property(base, "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(spec, "", u.MaterialProperty.MP_SPECULAR)
    lib.connect_material_property(emis, "", u.MaterialProperty.MP_EMISSIVE_COLOR)


def paint(g, m):
    m.set_editor_property("used_with_instanced_static_meshes", True)
    lib.connect_material_property(g.vector("Color", (0.05, 0.05, 0.05)), "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(g.scalar("Metallic", 0.0), "", u.MaterialProperty.MP_METALLIC)
    lib.connect_material_property(g.scalar("Roughness", 0.5), "", u.MaterialProperty.MP_ROUGHNESS)


def light(g, m):
    m.set_editor_property("used_with_instanced_static_meshes", True)
    c = g.vector("Color", (1.0, 0.6, 0.25))
    k = g.scalar("Intensity", 20.0)
    lib.connect_material_property(g.vector("Base", (0, 0, 0)), "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(g.custom("Emit", "return C * K;", F3, C=c, K=k), "",
                                  u.MaterialProperty.MP_EMISSIVE_COLOR)


# ---------------------------------------------------------------- props
def import_prop(name, keep_nodes=None, force=False):
    """Imports a glTF as one combined static mesh. keep_nodes trims a multi-object file.
    Skips props that already exist unless force=True."""
    if not force and eal.does_asset_exist(f"/Game/Props/{name}/SM_{name}"):
        return []
    src = SRC / name / (name + ".gltf")
    if keep_nodes is not None:
        data = json.loads(src.read_text())
        data["scenes"][0]["nodes"] = keep_nodes
        trimmed = src.with_name(name + "_single.gltf")
        trimmed.write_text(json.dumps(data))
        src = trimmed
    dest = "/Game/Props/" + name
    if eal.does_directory_exist(dest):
        eal.delete_directory(dest)
    pipe_path = "/Game/Props/HeroImportPipeline"
    if not eal.does_asset_exist(pipe_path):
        base = u.load_asset("/Interchange/Pipelines/DefaultAssetsPipeline")
        eal.duplicate_loaded_asset(base, pipe_path)
    pipe = u.load_asset(pipe_path)
    mesh_pipe = pipe.get_editor_property("mesh_pipeline")
    behavior = mesh_pipe.get_editor_property("combine_static_meshes_behavior")
    mesh_pipe.set_editor_property("combine_static_meshes_behavior", type(behavior).ALL)
    mesh_pipe.set_editor_property("import_skeletal_meshes", False)
    eal.save_loaded_asset(pipe)
    params = u.ImportAssetParameters()
    params.is_automated = True
    params.override_pipelines.append(u.SoftObjectPath(pipe_path + ".HeroImportPipeline"))
    mgr = u.InterchangeManager.get_interchange_manager_scripted()
    mgr.import_asset(dest, u.InterchangeManager.create_source_data(str(src)), params)
    meshes = [a for a in eal.list_assets(dest, recursive=True)
              if isinstance(u.load_asset(a), u.StaticMesh)]
    for a in eal.list_assets(dest, recursive=True):
        eal.save_asset(a, only_if_is_dirty=False)
    log(f"prop {name}: {len(meshes)} static mesh(es) {meshes}")
    if len(meshes) == 1:
        target = dest + "/SM_" + name
        if meshes[0].split(".")[0] != target:
            eal.rename_asset(meshes[0].split(".")[0], target)
    return meshes


