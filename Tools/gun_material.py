"""Worn gunmetal for the pistol and carbine (the template meshes ship in white plastic).

Run: UnrealEditor-Cmd LastLight.uproject -run=pythonscript -script=Tools/gun_material.py -AllowCommandletRendering
Writes /Game/Environment/Hero/M_Gunmetal and one instance per gun.
"""
import unreal

A = unreal.AssetToolsHelpers.get_asset_tools()
E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
P = unreal.MaterialProperty
DIR = '/Game/Environment/Hero'

path = DIR + '/M_Gunmetal'
mat = E.load_asset(path) if E.does_asset_exist(path) else A.create_asset(
    'M_Gunmetal', DIR, unreal.Material, unreal.MaterialFactoryNew())
M.delete_all_material_expressions(mat)
mat.set_editor_property('used_with_skeletal_mesh', True)


def node(cls, **props):
    n = M.create_material_expression(mat, getattr(unreal, 'MaterialExpression' + cls))
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def tex(name, default, sampler):
    return node('TextureSampleParameter2D', parameter_name=name, texture=E.load_asset(default), sampler_type=sampler)


albedo = tex('Albedo', '/Game/Weapons/Rifle/Textures/T_Rifle_BC', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
normal = tex('Normal', '/Game/Weapons/Rifle/Textures/T_Rifle_N', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
uv = node('TextureCoordinate')


def custom(code, out, **inputs):
    c = node('Custom', code=code, output_type=getattr(unreal.CustomMaterialOutputType, 'CMOT_FLOAT%d' % out))
    pins = []
    for k in inputs:
        i = unreal.CustomInput()
        i.set_editor_property('input_name', k)
        pins.append(i)
    c.set_editor_property('inputs', pins)
    for k, v in inputs.items():
        src, pin = v if isinstance(v, tuple) else (v, '')
        M.connect_material_expressions(src, pin, c, k)
    return c


def noise(scale, levels):
    at = custom('return float3(UV * %.1f, 0);' % scale, 3, UV=uv)
    n = node('Noise', scale=1.0, levels=levels, output_min=0.0, output_max=1.0, turbulence=False, quality=1)
    M.connect_material_expressions(at, '', n, 'Position')
    return n


blotch, fine = noise(9, 4), noise(95, 3)
low = node('ScalarParameter', parameter_name='PanelLow', default_value=.2)
high = node('ScalarParameter', parameter_name='PanelHigh', default_value=.32)
masks = custom('''
float Panel = smoothstep(Low, High, dot(Base, float3(.3, .59, .11)));
float Edge = saturate((1 - N.z) * 5);
float Wear = saturate(Edge * smoothstep(.45, .75, Blotch) * smoothstep(.3, .6, Fine)) * .7;
return float3(Panel, Wear, Blotch);''', 3, Base=(albedo, 'RGB'), N=(normal, 'RGB'), Low=low, High=high, Blotch=blotch, Fine=fine)
color = custom('''
float3 Steel = float3(.050, .052, .056) * lerp(.85, 1.15, K.z);
float3 Polymer = float3(.014, .014, .015);
float3 C = lerp(Polymer, Steel, K.x);
C = lerp(C, float3(.30, .29, .27), K.y * lerp(.18, .85, K.x));
float Dust = smoothstep(.3, 1.0, 1 - K.z) * .22;
return lerp(C, float3(.075, .058, .040), Dust);''', 3, K=masks)
rough = custom('return saturate(lerp(.62, .43, K.x) + (Fine - .5) * .22 - K.y * .12 + smoothstep(.3, 1.0, 1 - K.z) * .18);', 1, K=masks, Fine=fine)
metal = custom('return saturate(lerp(.0, .85, K.x) + K.y * .5) * (1 - smoothstep(.3, 1.0, 1 - K.z) * .3);', 1, K=masks)
M.connect_material_property(color, '', P.MP_BASE_COLOR)
M.connect_material_property(rough, '', P.MP_ROUGHNESS)
M.connect_material_property(metal, '', P.MP_METALLIC)
M.connect_material_property(normal, 'RGB', P.MP_NORMAL)
M.recompile_material(mat)
E.save_asset(path)

for name, base, nrm, lo, hi in (
        ('MI_Gun_Pistol', 'Pistol/Textures/T_Pistol_D', 'Pistol/Textures/T_Pistol_N', .2, .5),
        ('MI_Gun_Rifle', 'Rifle/Textures/T_Rifle_BC', 'Rifle/Textures/T_Rifle_N', .12, .3)):
    p = DIR + '/' + name
    mi = E.load_asset(p) if E.does_asset_exist(p) else A.create_asset(
        name, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(mi, mat)
    M.set_material_instance_texture_parameter_value(mi, 'Albedo', E.load_asset('/Game/Weapons/' + base))
    M.set_material_instance_texture_parameter_value(mi, 'Normal', E.load_asset('/Game/Weapons/' + nrm))
    M.set_material_instance_scalar_parameter_value(mi, 'PanelLow', lo)
    M.set_material_instance_scalar_parameter_value(mi, 'PanelHigh', hi)
    M.update_material_instance(mi)
    E.save_asset(p)
unreal.log('Gun materials written')
