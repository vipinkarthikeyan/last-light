"""Rebuild the dogs' coat materials (M_Shepherd, M_Husky) with weathering parameters.

Run through Unreal's Python commandlet with -AllowCommandletRendering. The scanned colour, normal
and mask textures stay as imported (Tools/import_dogs.py); this adds:
  Saturation  pulls the scan's vivid colour toward a real, sun-faded coat (set per dog at runtime)
  Dirt        dust and dried mud, heaviest on the legs and belly, plus a general dullness
  Wet         darker, slicker fur after a swim (driven by FieldDog.cpp, dries over a few minutes)
  the nose    bare, dark, damp leather: found by where it sits on the unposed dog, because the scan
              caught the sky's glare on it and painted it grey
Fur is rough: the scan's roughness is floored so the coat never reads as plastic.
"""
import importlib.util
from pathlib import Path
import unreal as u

spec = importlib.util.spec_from_file_location("hero_lib", Path(__file__).with_name("hero_lib.py"))
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib = u.MaterialEditingLibrary
DEST = "/Game/Characters/Dogs"
# Tip of the nose on the unposed skin (cm), how far the leather reaches, and the colour that already counts as white fur.
NOSE = {"Shepherd": ((68.8, -2.3, 68.4), 2.9, 9.), "Husky": ((60.8, .5, 61.6), 2.9, .3)}


def coat(name):
    m = u.load_asset(f"{DEST}/M_{name}")
    lib.delete_all_material_expressions(m)
    g = hero.Graph(m)
    tex = {c: u.load_asset(f"{DEST}/T_{name}_{c}") for c in ("Color", "Normal", "Masks")}
    col = g.node(u.MaterialExpressionTextureSample, texture=tex["Color"])
    nrm = g.node(u.MaterialExpressionTextureSample, texture=tex["Normal"],
                 sampler_type=u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    msk = g.node(u.MaterialExpressionTextureSample, texture=tex["Masks"],
                 sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    wp = g.node(u.MaterialExpressionWorldPosition)
    op = g.node(u.MaterialExpressionObjectPositionWS)
    sat = g.scalar("Saturation", 1.0)
    dirt = g.scalar("Dirt", 0.0)
    wet = g.scalar("Wet", 0.0)
    at, reach, white = NOSE[name]
    rest = g.node(u.MaterialExpressionVertexInterpolator)
    assert lib.connect_material_expressions(g.node(u.MaterialExpressionPreSkinnedPosition), "", rest, "")
    nose = g.custom("Nose leather", f"""
float d = length(P - float3({at[0]}, {at[1]}, {at[2]}));
return (1 - smoothstep({reach} - .7, {reach}, d)) * (1 - smoothstep({white} * .5, {white}, dot(C.rgb, float3(.3, .59, .11))));
""", hero.F1, P=rest, C=(col, "RGBA"))
    base = g.custom("Weathered coat", """
float3 c = C.rgb;
float lum = dot(c, float3(.3, .59, .11));
c = lerp(lum.xxx, c, Sat);
// Dust and dried mud climb from the paws: the legs and belly are lowest on the body.
float low = saturate((O.z - W.z + 8) / 38);
float grain = frac(sin(dot(floor(W.xy / 3), float2(12.9898, 78.233))) * 43758.5453);
float mud = saturate(Dirt * (.35 + .9 * low) * (.75 + .5 * grain));
c = lerp(c * (1 - .25 * Dirt), float3(.17, .14, .11), mud * .55);
c /= 1 + .9 * max(c.r, max(c.g, c.b));                     // the harness and the white face keep their colour in the torch
// Wet fur darkens strongly.
c *= lerp(1, .52, Wet);
return lerp(c, .009 + .05 * lum * float3(1, .9, .85), Nose);
""", hero.F3, C=(col, "RGBA"), Sat=sat, Dirt=dirt, O=op, W=wp, Wet=wet, Nose=nose)
    rough = g.custom("Fur roughness", "return lerp(lerp(max(G, .62), .32, Wet), .42, Nose);", hero.F1, G=(msk, "G"), Wet=wet, Nose=nose)
    for prop, node, pin in (("MP_BASE_COLOR", base, ""), ("MP_ROUGHNESS", rough, ""), ("MP_NORMAL", nrm, "RGB")):
        assert lib.connect_material_property(node, pin, getattr(u.MaterialProperty, prop)), prop
    assert lib.connect_material_property(g.scalar("Specular", .32), "", u.MaterialProperty.MP_SPECULAR)
    m.set_editor_property("used_with_skeletal_mesh", True)
    lib.recompile_material(m)
    assert u.EditorAssetLibrary.save_loaded_asset(m, False)


for breed in ("Shepherd", "Husky"):
    coat(breed)
u.log("LASTLIGHT_DOG_COAT_COMPLETE")
