"""Water (Charles River, with ice) and procedural lit-window facade materials for the far view."""
import importlib.util
from pathlib import Path
import unreal as u

import unreal
PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))  # the project folder
spec = importlib.util.spec_from_file_location("hero", (PROJECT / "Tools/hero_lib.py"))
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib = u.MaterialEditingLibrary
F1, F3, F4 = hero.F1, hero.F3, hero.F4

WAVES = """
float2 p = WP.xy;
float2 g = 0;
const float2 D[6] = { float2(1, .28), float2(-.42, 1), float2(.71, -.7), float2(.15, .99), float2(.93, .37), float2(-.8, -.6) };
const float  F[6] = { .0021, .0034, .0057, .0093, .016, .027 };
const float  A[6] = { 9, 5, 3, 1.6, .8, .4 };
[unroll] for (int i = 0; i < 6; i++)
{
    float2 d = normalize(D[i]);
    g += d * F[i] * A[i] * cos(dot(d, p) * F[i] + T * (0.6 + i * 0.35));
}
float ice = saturate((VC - 0.5) * 6);
g *= Chop * (1 - ice * 0.92);
return normalize(float3(-g.x, -g.y, 1));
"""


def water(g, m):
    m.set_editor_property("tangent_space_normal", False)
    wp = g.node(u.MaterialExpressionWorldPosition)
    t = g.node(u.MaterialExpressionTime)
    vc = g.node(u.MaterialExpressionVertexColor)
    chop = g.scalar("Choppiness", 1.0)
    deep = g.vector("WaterColor", (0.006, 0.014, 0.018))
    ice_c = g.vector("IceColor", (0.55, 0.62, 0.68))
    n = g.custom("Waves", WAVES, F3, WP=wp, T=t, VC=(vc, "R"), Chop=chop)
    ice = g.custom("Ice", "return saturate((VC - 0.5) * 6);", F1, VC=(vc, "R"))
    col = g.custom("Color", "return lerp(W, I, M);", F3, W=deep, I=ice_c, M=ice)
    rough = g.custom("Rough", "return lerp(0.035, 0.42, M);", F1, M=ice)
    spec = g.custom("Spec", "return lerp(0.5, 0.35, M);", F1, M=ice)
    lib.connect_material_property(col, "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(spec, "", u.MaterialProperty.MP_SPECULAR)
    lib.connect_material_property(n, "", u.MaterialProperty.MP_NORMAL)


GRID = """
float3 n = normalize(N);
float side = abs(n.x) > abs(n.y) ? WP.y : WP.x;
float2 q = float2(side / Sp.x, (WP.z - Base) / Sp.y);
float2 cell = floor(q), f = frac(q);
float wall = step(abs(n.z), 0.5) * step(0.5, cell.y);                       // no windows on roofs or at street level
float win = wall * step(abs(f.x - 0.5), Size.x * 0.5) * step(abs(f.y - 0.5), Size.y * 0.5);
float h = frac(sin(dot(cell + floor(WP.xy / 4000) * 17.0, float2(12.9898, 78.233))) * 43758.5453);
float lit = win * step(h, Lit);
return float4(win, lit, h, wall);
"""


def facade(g, m):
    m.set_editor_property("used_with_instanced_static_meshes", True)
    wp = g.node(u.MaterialExpressionWorldPosition)
    vn = g.node(u.MaterialExpressionVertexNormalWS)
    spacing = g.node(u.MaterialExpressionConstant2Vector, r=330.0, g=360.0)
    size = g.node(u.MaterialExpressionConstant2Vector, r=0.55, g=0.58)
    base = g.scalar("GroundZ", 0.0)
    lit = g.scalar("LitFraction", 0.38)
    wall_c = g.vector("WallColor", (0.32, 0.30, 0.28))
    glass_c = g.vector("GlassColor", (0.015, 0.018, 0.022))
    warm = g.vector("LitColor", (1.0, 0.66, 0.36))
    k = g.scalar("LitIntensity", 6.0)
    cell = g.custom("WindowGrid", GRID, F4, WP=wp, N=vn, Sp=spacing, Size=size, Base=base, Lit=lit)
    col = g.custom("Color", "float grime = saturate(1 - (WP.z - B) / 2500) * 0.25; return lerp(Wall * (1 - grime), Glass, C.x);",
                   F3, Wall=wall_c, Glass=glass_c, C=cell, WP=wp, B=base)
    emit = g.custom("Emit", "return Warm * K * C.y * (0.45 + 1.1 * C.z) * lerp(float3(1,1,1), float3(.8,.9,1.15), step(.8, C.z));",
                    F3, Warm=warm, K=k, C=cell)
    rough = g.custom("Rough", "return lerp(0.82, 0.08, C.x);", F1, C=cell)
    lib.connect_material_property(col, "", u.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(emit, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)


hero.simple_material("M_Water", water)
hero.simple_material("M_Facade", facade)
hero.log("world materials done")
