"""Procedural fire, smoke and explosion materials (M_Fire, M_Smoke, M_Blast, M_Puff).

Run through Unreal's Python commandlet with -AllowCommandletRendering. All four are unlit,
two-sided translucent materials drawn on camera-facing cards (the engine Plane mesh, UVs 0-1) that
AFireFX (Source/LastLight/Fire.cpp) turns toward the lens every frame. They share a 3D value-noise
fbm whose third axis is time, so the shapes boil and evolve instead of sliding across the card.

  M_Fire   additive flame: domain-warped tongues rising with buoyancy, torn into detached licks
           near the tip, coloured by a black-body ramp. Brightness, Seed, Tint (flares burn red).
  M_Smoke  rising smoke column, lit from below by the fire at its base. Density, Seed, Color, Glow.
  M_Blast  explosion fireball: a billowing white-hot ball that cools to orange and red and tears
           apart as Age goes 0 -> 1. Brightness, Seed.
  M_Puff   a billowing smoke/dust ball that grows and fades with Age. Density, Seed, Color, Glow.
"""
import importlib.util
from pathlib import Path
import unreal as u

spec = importlib.util.spec_from_file_location("hero_lib", Path(__file__).with_name("hero_lib.py"))
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib = u.MaterialEditingLibrary

# 3D value noise and fbm, defined as a local struct so a custom node can call it repeatedly.
NOISE = """
struct FNoise3
{
    float H(float3 c) { return frac(sin(dot(c, float3(127.1, 311.7, 74.7))) * 43758.5453); }
    float N(float3 p)
    {
        float3 c = floor(p), f = frac(p);
        f = f * f * (3 - 2 * f);
        float a = lerp(lerp(H(c), H(c + float3(1, 0, 0)), f.x), lerp(H(c + float3(0, 1, 0)), H(c + float3(1, 1, 0)), f.x), f.y);
        float b = lerp(lerp(H(c + float3(0, 0, 1)), H(c + float3(1, 0, 1)), f.x), lerp(H(c + float3(0, 1, 1)), H(c + float3(1, 1, 1)), f.x), f.y);
        return lerp(a, b, f.z);
    }
    float Fbm(float3 p)
    {
        float t = 0, a = .5;
        for (int i = 0; i < 5; i++) { t += a * N(p); p = p * 2.03 + float3(1.7, 9.2, 3.1); a *= .5; }
        return t;
    }
};
FNoise3 Ns;
"""

# Black-body ramp from a 0..1 temperature: dull red embers -> orange -> yellow -> near white.
RAMP = """
float3 c = float3(.5, .035, 0) * saturate(temp * 3);
c = lerp(c, float3(1, .3, .025), saturate(temp * 2.2 - .35));
c = lerp(c, float3(1, .6, .16), saturate(temp * 2.0 - .9));
c = lerp(c, float3(1, .76, .45), saturate(temp * 2.5 - 1.85));
"""


def material(name, setup):
    path = f"{hero.DEST}/{name}"
    m = (u.load_asset(path) if hero.eal.does_asset_exist(path)
         else hero.tools.create_asset(name, hero.DEST, u.Material, u.MaterialFactoryNew()))
    lib.delete_all_material_expressions(m)
    m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    setup(hero.Graph(m), m)
    lib.recompile_material(m)
    assert hero.eal.save_loaded_asset(m, False)


def fire(g, m):
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_ADDITIVE)
    uv = g.node(u.MaterialExpressionTextureCoordinate)
    t = g.node(u.MaterialExpressionTime)
    b = g.scalar("Brightness", 2.6)
    s = g.scalar("Seed", 0.0)
    tint = g.vector("Tint", (1, 1, 1))
    flame = g.custom("Flame", NOISE + """
float x = UV.x * 2 - 1;
float y = 1 - UV.y;                                   // 0 at the base, 1 at the top
float t = T + S * 13.7;
// Large slow eddies warp a finer boiling layer; features rise faster with height (buoyancy).
float w = Ns.Fbm(float3(x * 1.5 + S, y * 1.9 - t * 1.7, t * .3 + S));
float n = Ns.Fbm(float3(x * 2.6 + (w - .5) * 1.5, pow(y, 1.25) * 3.1 - t * 2.6, t * .55 + S * 2));
float sway = (w - .5) * .6 * y + sin(t * 1.9 + S) * .05 * y;
// Broad at the coals; above them the sheet splits into two or three tongues that lean and overtake each other.
float split = Ns.N(float3(x * 3.4 + S * 3, y * 1.3 - t * 1.6, t * .4));
float width = lerp(.86, .34, saturate(y * 1.15)) * (.6 + .8 * Ns.N(float3(x * 2.2 + S, y * 2.4 - t * 2.1, S)));
float env = saturate(1 - abs(x - sway) / width);
env = env * env * (3 - 2 * env);
// Noise eats the envelope harder toward the tip: separate licks tear away and burn out.
float d = env * 1.3 - y * .42 - (1 - n) * lerp(.3, 1.15, y) - (.62 - split) * 1.25 * smoothstep(.12, .6, y);
d = saturate(d * 2.7) * saturate(y * 12) * saturate((1 - y) * 4);
float temp = saturate(d * (1.2 - y * .65));
""" + RAMP + """
float flick = .9 + .1 * sin(t * 17 + S * 3) * sin(t * 7.3);
return c * Tint * pow(temp, 1.5) * B * flick;
""", hero.F3, UV=uv, T=t, B=b, S=s, Tint=tint)
    assert lib.connect_material_property(flame, "", u.MaterialProperty.MP_EMISSIVE_COLOR)


def smoke(g, m):
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
    uv = g.node(u.MaterialExpressionTextureCoordinate)
    t = g.node(u.MaterialExpressionTime)
    d = g.scalar("Density", .6)
    s = g.scalar("Seed", 0.0)
    glow = g.scalar("Glow", .3)
    color = g.vector("Color", (.06, .055, .05))
    alpha = g.custom("Smoke", NOISE + """
float x = UV.x * 2 - 1;
float y = 1 - UV.y;
float t = T + S * 7.1;
float w = Ns.Fbm(float3(x * 1.2 + S, y * 1.3 - t * .36, t * .1 + S));
float n = Ns.Fbm(float3(x * 2.2 + (w - .5) * 1.3, y * 2.3 - t * .5, t * .17 + S * 3));
float drift = y * y * .32 * sin(t * .23 + S) + (w - .5) * .45 * y;
float width = lerp(.16, .95, pow(saturate(y), .6));
float plume = saturate(1 - abs(x - drift) / width);
float a = plume * saturate(n * 2.1 - .6);
return a * saturate(y * 5) * saturate((1 - y) * 2) * D;
""", hero.F1, UV=uv, T=t, D=d, S=s)
    emis = g.custom("SmokeLight", """
float y = 1 - UV.y;
return C + float3(1, .42, .12) * G * pow(saturate(1 - y * 2.6), 2);
""", hero.F3, UV=uv, C=color, G=glow)
    assert lib.connect_material_property(emis, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert lib.connect_material_property(alpha, "", u.MaterialProperty.MP_OPACITY)


def blast(g, m):
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
    uv = g.node(u.MaterialExpressionTextureCoordinate)
    age = g.scalar("Age", 0.0)
    b = g.scalar("Brightness", 4.0)
    s = g.scalar("Seed", 0.0)
    ball = g.custom("Fireball", NOISE + """
float2 p = UV * 2 - 1;
float r = length(p);
float t = A;
float w = Ns.Fbm(float3(p * 1.6 + S, t * 2.2 + S));
float n = Ns.Fbm(float3(p * 3.0 + (w - .5) * 1.8, t * 3.4 + S * 2));
// A billowing ball: bumpy edge, rolling inner cells; it cools and tears open as it ages.
// Cauliflower billows: a hard, lumpy edge and rolling cells inside it.
float n2 = Ns.Fbm(float3(p * 6.5 + (n - .5) * 2.2, t * 4.1 + S * 3));
float edge = .82 * (.58 + .52 * n);
float d = saturate((edge - r) * 10);
float cool = smoothstep(.02, .75, t);
// Hot where the cells are thick and young; soot takes over from the outside in as it burns.
float temp = saturate(1.2 - cool * 1.2 - r * (.55 + cool) + (n2 - .5) * 1.6);
temp *= d;
""" + RAMP + """
float flash = 1 + 1.2 * saturate(1 - t * 12);
float3 soot = float3(.025, .022, .02) * (.6 + n2);
return c * pow(temp, 1.25) * B * flash + soot * (1 - temp);
""", hero.F3, UV=uv, A=age, B=b, S=s)
    assert lib.connect_material_property(ball, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    opacity = g.custom("FireballOpacity", NOISE + """
float2 p = UV * 2 - 1;
float r = length(p);
float w = Ns.Fbm(float3(p * 1.6 + S, A * 2.2 + S));
float n = Ns.Fbm(float3(p * 3.0 + (w - .5) * 1.8, A * 3.4 + S * 2));
float edge = .82 * (.58 + .52 * n);
return saturate((edge - r) * 10) * (1 - smoothstep(.7, 1, A)) * .97;
""", hero.F1, UV=uv, A=age, S=s)
    assert lib.connect_material_property(opacity, "", u.MaterialProperty.MP_OPACITY)


def puff(g, m):
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
    uv = g.node(u.MaterialExpressionTextureCoordinate)
    age = g.scalar("Age", 0.0)
    d = g.scalar("Density", .85)
    s = g.scalar("Seed", 0.0)
    glow = g.scalar("Glow", 0.0)
    color = g.vector("Color", (.05, .045, .04))
    alpha = g.custom("Puff", NOISE + """
float2 p = UV * 2 - 1;
float r = length(p);
float w = Ns.Fbm(float3(p * 1.4 + S, A * 1.2 + S));
float n = Ns.Fbm(float3(p * 2.6 + (w - .5) * 1.6, A * 1.8 + S * 3));
float edge = .78 * (.65 + .45 * n);
float a = saturate((edge - r) * 3.2) * saturate(n * 1.9 - .3);
return a * D * smoothstep(0, .06, A) * (1 - smoothstep(.55, 1, A));
""", hero.F1, UV=uv, A=age, D=d, S=s)
    emis = g.custom("PuffLight", """
float2 p = UV * 2 - 1;
return C + float3(1, .4, .1) * G * saturate(1 - length(p));
""", hero.F3, UV=uv, C=color, G=glow)
    assert lib.connect_material_property(emis, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert lib.connect_material_property(alpha, "", u.MaterialProperty.MP_OPACITY)


material("M_Fire", fire)
material("M_Smoke", smoke)
material("M_Blast", blast)
material("M_Puff", puff)
u.log("LASTLIGHT_FX_MATERIALS_COMPLETE")
