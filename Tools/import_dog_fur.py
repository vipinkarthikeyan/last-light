"""Editor half of dog_fur.py: Saved/DogRig/v2/<Name>.fur -> /Game/Characters/Dogs/GR_<Name>Fur, its binding to SK_<Name>Dog, and M_DogFur."""
import importlib.util
import os
from pathlib import Path
import unreal as u

spec = importlib.util.spec_from_file_location("hero_lib", Path(__file__).with_name("hero_lib.py"))
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib, E = u.MaterialEditingLibrary, u.EditorAssetLibrary
DEST = "/Game/Characters/Dogs"
SRC = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / "DogRig" / "v2"
WHO = os.environ.get("DOG_WHO", "Shepherd,Husky").split(",")

if os.environ.get("FUR_MATERIAL", "1") == "1":
    m = u.load_asset(f"{DEST}/M_DogFur") or u.AssetToolsHelpers.get_asset_tools().create_asset("M_DogFur", DEST, u.Material, u.MaterialFactoryNew())
    lib.delete_all_material_expressions(m)
    m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_HAIR)
    m.set_editor_property("used_with_hair_strands", True)
    g = hero.Graph(m)
    hair = g.node(u.MaterialExpressionHairAttributes)
    wp, op = g.node(u.MaterialExpressionWorldPosition), g.node(u.MaterialExpressionObjectPositionWS)
    dirt, wet = g.scalar("Dirt", 0.0), g.scalar("Wet", 0.0)
    base = g.custom("Coat", """
float low = saturate((O.z - W.z + 8) / 38);
float mud = saturate(Dirt * (.05 + .9 * low) * (.6 + .8 * S));
// Light bounces from hair to hair and lifts dark pigment most, so the pigment has to be deeper than the coat looks.
float lum = max(dot(C, float3(.3, .59, .11)), 1e-4);
float3 pigment = lum * pow(max(C / lum, 1e-3), 1.35) * pow(lum, Curve - 1);
float3 c = lerp(pigment * (1 - .2 * Dirt), float3(.05, .037, .026), mud * .4);
c /= 1 + 1.1 * dot(c, float3(.3, .59, .11));               // white fur in a torch beam still shows its hairs
return c * lerp(1, .45, Wet) * Ink;
""", hero.F3, C=(hair, "BaseColor"), S=(hair, "Seed"), O=op, W=wp, Dirt=dirt, Wet=wet, Ink=g.scalar("Ink", 1.0), Curve=g.scalar("Curve", 1.9))
    rough = g.custom("Sheen", "return lerp(.52 + .2 * S, .24, Wet);", hero.F1, S=(hair, "Seed"), Wet=wet)
    for prop, node in (("MP_BASE_COLOR", base), ("MP_ROUGHNESS", rough), ("MP_SPECULAR", g.scalar("Specular", .07)), ("MP_METALLIC", g.scalar("Scatter", .1))):
        assert lib.connect_material_property(node, "", getattr(u.MaterialProperty, prop)), prop
    lib.recompile_material(m)
    E.save_loaded_asset(m, False)
fur = u.load_asset(f"{DEST}/M_DogFur")

for name in [w for w in WHO if w]:
    groom = u.FurImport.grow(str(SRC / f"{name}.fur"), f"{DEST}/GR_{name}Fur", fur, .034, [1., .5, .22, .08], [1., 1.35, 2.1, 3.6], [1., .32, .15, .07])
    assert groom, name
    E.save_loaded_asset(groom, False)
    path = f"{DEST}/GR_{name}Fur_Binding"
    bind = u.GroomLibrary.create_new_groom_binding_asset_with_path(path, groom, u.load_asset(f"{DEST}/SK_{name}Dog"), 100, None, 0)
    u.log(f"FUR {name}: {groom.get_path_name()} bound {bind and bind.get_path_name()} saved {bind and E.save_loaded_asset(bind, False)}")
