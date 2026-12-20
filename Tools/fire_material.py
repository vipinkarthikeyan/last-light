"""Procedural fire and smoke materials for the burn barrels (M_Fire, M_Smoke).

Run through Unreal's Python commandlet with -AllowCommandletRendering. Both are unlit, two-sided
translucent materials meant for crossed vertical planes (the engine Plane mesh, UVs 0-1):
  M_Fire   additive flame: turbulent tongues rising from the base, deep red at the edges to a
           yellow-white core, flickering; Brightness scales it.
  M_Smoke  soft grey-brown smoke billowing upward and thinning out; Density scales it.
Each instance desynchronises from the others by its world position.
"""
import importlib.util
from pathlib import Path
import unreal as u

spec = importlib.util.spec_from_file_location("hero_lib", Path(__file__).with_name("hero_lib.py"))
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib = u.MaterialEditingLibrary

NOISE = """
float hash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
"""

FBM = """
float2 p = Q;
float total = 0, amp = .5;
[unroll] for (int i = 0; i < 5; i++)
{
    float2 c = floor(p), f = frac(p);
    f = f * f * (3 - 2 * f);
    float a = frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453);
    float b = frac(sin(dot(c + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);
    float d = frac(sin(dot(c + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);
    float e = frac(sin(dot(c + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);
    total += amp * lerp(lerp(a, b, f.x), lerp(d, e, f.x), f.y);
    p = p * 2.03 + 17.1;
    amp *= .5;
}
"""


def material(name, setup):
    path = f"{hero.DEST}/{name}"
    m = (u.load_asset(path) if hero.eal.does_asset_exist(path)
         else hero.tools.create_asset(name, hero.DEST, u.Material, u.MaterialFactoryNew()))
    lib.delete_all_material_expressions(m)
    m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    g = hero.Graph(m)
    setup(g, m)
    lib.recompile_material(m)
    assert hero.eal.save_loaded_asset(m, False)


def fire(g, m):
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_ADDITIVE)
    uv = g.node(u.MaterialExpressionTextureCoordinate)
    t = g.node(u.MaterialExpressionTime)
    op = g.node(u.MaterialExpressionObjectPositionWS)
    bright = g.scalar("Brightness", 5.0)
    flame = g.custom("Flame", """
float seed = frac(dot(O.xy, float2(.0137, .0219))) * 40;
float x = UV.x * 2 - 1;
float y = 1 - UV.y;                       // 0 at the base, 1 at the top
float2 Q = float2(x * 1.7 + seed, y * 2.3 - T * 2.1);
""" + FBM + """
float n = total;
float2 Q2 = float2(x * 3.6 - seed, y * 4.8 - T * 3.4);
p = Q2; float total2 = 0; amp = .5;
[unroll] for (int j = 0; j < 4; j++)
{
    float2 c = floor(p), f = frac(p);
    f = f * f * (3 - 2 * f);
    float a = frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453);
    float b = frac(sin(dot(c + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);
    float d = frac(sin(dot(c + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);
    float e = frac(sin(dot(c + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);
    total2 += amp * lerp(lerp(a, b, f.x), lerp(d, e, f.x), f.y);
    p = p * 2.07 + 3.3; amp *= .5;
}
// Tongues: a body that narrows with height, torn by turbulence that grows toward the tip.
float sway = (n - .5) * .9 * y + sin(T * 7.3 + seed) * .04 * y;
float width = lerp(.92, .1, pow(y, .65));
float body = saturate(1 - abs(x + sway) / width);
float heat = saturate(body * 2.3 - y * 1.05 + (total2 - .5) * 1.25 + .3);
heat *= saturate(y * 9);                   // soft base
heat *= saturate((1 - y) * 3);             // nothing above the top edge
float flicker = .85 + .15 * sin(T * 13 + seed) * sin(T * 5.1 + seed * 2);
// Black-body ramp: deep red embers -> orange -> yellow-white core.
float3 c = lerp(float3(.6, .05, 0), float3(1, .38, .05), saturate(heat * 2));
c = lerp(c, float3(1, .74, .36), saturate(heat * 2 - 1));
return c * heat * heat * B * flicker;
""", hero.F3, UV=uv, T=t, O=op, B=bright)
    assert lib.connect_material_property(flame, "", u.MaterialProperty.MP_EMISSIVE_COLOR)


def smoke(g, m):
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
    uv = g.node(u.MaterialExpressionTextureCoordinate)
    t = g.node(u.MaterialExpressionTime)
    op = g.node(u.MaterialExpressionObjectPositionWS)
    dens = g.scalar("Density", .55)
    alpha = g.custom("Smoke", """
float seed = frac(dot(O.xy, float2(.0137, .0219))) * 40;
float x = UV.x * 2 - 1;
float y = 1 - UV.y;
float drift = y * y * .35 * sin(T * .3 + seed);
float2 Q = float2((x - drift) * 1.4 + seed, y * 1.6 - T * .45);
""" + FBM + """
float width = lerp(.25, .95, pow(y, .7));
float plume = saturate(1 - abs(x - drift) / width);
float a = plume * saturate(total * 1.9 - .45);
a *= saturate(y * 6) * saturate((1 - y) * 2.2);   // rises from the flame, thins out above
return a * D;
""", hero.F1, UV=uv, T=t, O=op, D=dens)
    color = g.vector("Color", (.08, .075, .07))
    assert lib.connect_material_property(color, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert lib.connect_material_property(alpha, "", u.MaterialProperty.MP_OPACITY)


material("M_Fire", fire)
material("M_Smoke", smoke)
u.log("LASTLIGHT_FIRE_MATERIALS_COMPLETE")
