"""Indiana limestone as it is laid and as it weathers, for every Bosworth wall and trim, and old window glass.
M_Limestone cuts the wall into coursed blocks in running bond. Each block has its own tone, grain and a tilt of a degree or
so, which is what breaks sunlight up across a wall that is otherwise flat; joints are recessed; rain leaves streaks below
the ledges and mud above the ground. MI_Ashlar and MI_DressedStone are instances of it (they replace those made by
build_hero_assets.py; tune_surfaces.py leaves them alone).
Run in Unreal: UnrealEditor-Cmd LastLight.uproject -run=pythonscript -script=Tools/limestone.py -AllowCommandletRendering"""
import importlib.util
from pathlib import Path
import unreal as u

PROJECT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
spec = importlib.util.spec_from_file_location("hero", PROJECT / "Tools/hero_lib.py")
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib, MP = u.MaterialEditingLibrary, u.MaterialProperty
F1, F3, F4 = hero.F1, hero.F3, hero.F4

NOISE = """
struct FN {
 float h(float2 p) { p = frac(p * float2(.1031, .1030)); float3 q = float3(p.xy, p.x); q = frac(q * 1.317 + .113); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
 float n(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f); i = i - 2048 * floor(i / 2048);
   return lerp(lerp(h(i), h(i + float2(1, 0)), f.x), lerp(h(i + float2(0, 1)), h(i + 1), f.x), f.y); }
 float f(float2 p) { return n(p) * .5 + n(p * 2.03 + 11.7) * .27 + n(p * 4.1 + 5.3) * .15 + n(p * 8.3 + 1.9) * .08; }
};
FN Q;
"""
# Along the wall, whatever way it faces; round the Dome's drums, along the curve.
SIDE = """
float3 n = normalize(N), an = abs(n);
float2 rel = WP.xy - float2(6500, 0);
bool drum = dot(rel, rel) < 2400. * 2400. && WP.z > 2350;
float side = drum ? atan2(rel.y, rel.x) * 1780 : an.x > an.y ? WP.y : WP.x;
float wall = smoothstep(.75, .5, an.z);
"""
LAY = NOISE + SIDE + """
float row = floor((WP.z + 6) / H);
float len = L * (.82 + .36 * Q.h(float2(row, 3)));
float s = side / len + .5 * frac(row * .5) * 2 + .22 * Q.h(float2(row, 9)), col = floor(s);
float2 f = float2(frac(s), frac((WP.z + 6) / H));
float2 key = float2(row * 7 + (an.x > an.y ? 1 : 3) + 512, col + 700);
float2 e = min(f, 1 - f) * float2(len, H);
float px = max(length(fwidth(WP)) * .7, .05);
"""
# x: joint, y: the block's tone, z: its second number, w: distance to the nearest edge in cm
BLOCK = LAY + """
float w = .55;
float j = (1 - smoothstep(w, w + max(px, .35), min(e.x, e.y))) * saturate(2.4 * w / px) * wall;
return float4(j, Q.h(key), Q.h(key + 91.7), min(e.x, e.y));
"""
STAIN = NOISE + SIDE + """
// Rain runs in lines that hold for metres; where the wall stays wet it goes grey, then black.
float line_ = Q.f(float2(side / 34, WP.z / 1400)) * .62 + Q.f(float2(side / 7.5, WP.z / 520 + 40)) * .38;
float where_ = Q.f(float2(side / 620 + 9, WP.z / 780));
float run = smoothstep(.5, .74, line_) * smoothstep(.34, .66, where_);
float foot = WP.z < 700 ? exp(-max(WP.z + 8, 0) / (46 + 74 * Q.f(float2(side / 90, 3)))) : 0;
float cloud = Q.f(float2(side, WP.z) / 260) - .5;
float soft = smoothstep(.42, .7, Q.f(float2(side / 150, WP.z / 900 + 17)));     // a broad grey bloom behind the runs
run = saturate(run + .38 * soft);
return float4(run * wall, saturate(foot * 1.6) * wall, cloud, wall);
"""
COLOUR = """
float3 grain = max(.25, lerp(1, G.rgb / Mean, Grain));
grain *= 1 + .5 * S.z + .3 * (Fine - .5);
float3 c = Tint * grain * (1 + Vary * (B.y - .5) * (B.y > .93 ? 2.2 : 1.));
c *= lerp(float3(1.07, 1.0, .88), float3(.93, .99, 1.08), B.z) * (1 + .34 * S.z);
c *= lerp(1, float3(.40, .405, .40), saturate(S.x * Dirt));
c *= lerp(1, float3(.42, .40, .33), saturate(S.y * Dirt * 1.15));
c *= 1 - .055 * smoothstep(7, 0, B.w) * S.w;                    // edges hold a little more dirt than the face
c = lerp(c, float3(.12, .108, .09), B.x * .82);
float top = saturate((normalize(N).z - .72) * 7);
return lerp(c, L.rgb * .9 + c * .06, top * Ledge);
"""
NORMAL = LAY + """
float3 T = an.x > an.y ? float3(0, 1, 0) : float3(1, 0, 0), U = float3(0, 0, 1);
if (drum) T = float3(-normalize(rel).y, normalize(rel).x, 0);
float near_ = saturate(1.6 / px);
// No two were ever set quite true, and none was ever sawn quite flat.
float3 r = GN + wall * (T * (Q.h(key + 17.1) - .5) + U * (Q.h(key + 53.9) - .5)) * Tilt;
float2 q = float2(side, WP.z) / 42;
r += wall * near_ * (T * (Q.f(q + .12) - Q.f(q - .12)) + U * (Q.f(q + float2(7, .2)) - Q.f(q + float2(7, -.2)))) * .16;
float bev = smoothstep(2.1, .5, min(e.x, e.y)) * near_ * wall * .5;
r += (e.x < e.y ? T * (f.x < .5 ? -1 : 1) : U * (f.y < .5 ? -1 : 1)) * bev;
return normalize(r);
"""


def limestone(g, m):
    m.set_editor_property("tangent_space_normal", False)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    stone = hero.surface_set("beige_wall_002")
    wp, vn = g.node(u.MaterialExpressionWorldPosition), g.node(u.MaterialExpressionVertexNormalWS)
    col, nrm = g.texobj("BaseColorTex", stone["color"]), g.texobj("NormalTex", stone["normal"], normal=True)
    rgh = g.texobj("RoughnessTex", stone["rough"])
    leaf = g.texobj("LedgeTex", hero.surface_set("concrete_wall_008")["color"])
    tile, sharp = g.scalar("TileSize", 190), g.scalar("BlendContrast", 6)
    high, long_ = g.scalar("CourseHeight", 61), g.scalar("BlockLength", 132)
    tint, mean = g.vector("Tint", (.43, .385, .31)), g.vector("GrainMean", (.227, .158, .092))
    vary, dirt = g.scalar("Vary", .4), g.scalar("Dirt", .95)
    grain = g.custom("Grain", hero.TRI_SAMPLE, F4, Tex=col, WP=wp, N=vn, S=tile, C=sharp)
    gn = g.custom("GrainNormal", hero.TRI_NORMAL, F3, Tex=nrm, WP=wp, N=vn, S=tile, C=sharp, K=g.scalar("NormalStrength", 1.1))
    gr = g.custom("GrainRough", hero.TRI_SAMPLE, F4, Tex=rgh, WP=wp, N=vn, S=tile, C=sharp)
    top = g.custom("Ledge", hero.TOP_SAMPLE, F4, Tex=leaf, WP=wp, S=g.scalar("LedgeTile", 240))
    block = g.custom("Block", BLOCK, F4, WP=wp, N=vn, H=high, L=long_)
    stain = g.custom("Stain", STAIN, F4, WP=wp, N=vn)
    fine = g.custom("Fine", NOISE + SIDE + "return lerp(.5, Q.f(float2(side, WP.z) / 9), saturate(2 / max(length(fwidth(WP)), .05)));", F1, WP=wp, N=vn)
    lib.connect_material_property(g.custom("Colour", COLOUR, F3, G=grain, Fine=fine, Mean=mean, Grain=g.scalar("GrainStrength", 1.4), Tint=tint, B=block, S=stain,
                                           Vary=vary, Dirt=dirt, N=vn, L=top, Ledge=g.scalar("Ledge", .8)), "", MP.MP_BASE_COLOR)
    lib.connect_material_property(g.custom("Normal", NORMAL, F3, WP=wp, N=vn, H=high, L=long_, GN=gn, Tilt=g.scalar("Tilt", .05)), "", MP.MP_NORMAL)
    lib.connect_material_property(g.custom("Rough", "return saturate(lerp(.7 + .22 * R.r, .93, saturate(S.x + S.y + B.x)) - .1 * (B.z - .5));", F1,
                                           R=gr, S=stain, B=block), "", MP.MP_ROUGHNESS)
    lib.connect_material_property(g.custom("AO", "return 1 - .55 * B.x;", F1, B=block), "", MP.MP_AMBIENT_OCCLUSION)


def glass(g, m):
    """hero_lib's glass, with the ripple of a pane that is nearly but not quite flat."""
    hero.glass(g, m)
    m.set_editor_property("tangent_space_normal", False)
    wp, vn = g.node(u.MaterialExpressionWorldPosition), g.node(u.MaterialExpressionVertexNormalWS)
    lib.connect_material_property(g.custom("Ripple", NOISE + SIDE + """
float2 p = float2(side, WP.z);
float2 q = p / 95;
float2 t = 1.6 * float2(Q.n(q + float2(.2, 0)) - Q.n(q - float2(.2, 0)), Q.n(q + float2(0, .2) + 9) - Q.n(q - float2(0, .2) + 9));
float3 T = an.x > an.y ? float3(0, 1, 0) : float3(1, 0, 0);
return normalize(n + wall * (T * t.x + float3(0, 0, 1) * t.y) * K);
""", F3, WP=wp, N=vn, K=g.scalar("Ripple", .035)), "", MP.MP_NORMAL)


master = hero.simple_material("M_Limestone", limestone)
# The walls: big sawn blocks. The dressings: longer stones, cleaner, because water leaves them quicker.
leaf = u.load_asset("/Game/Megascans/forest_floor_sfjmafua/T_T_sfjmafua_4K_B")
extra = {"LedgeTex": leaf} if leaf else {}
hero.instance("MI_Ashlar", master, extra, {}, {"Tint": (.335, .3, .245)})
hero.instance("MI_DressedStone", master, extra, {"BlockLength": 190, "Vary": .28, "Dirt": .75, "TileSize": 150}, {"Tint": (.35, .315, .255)})
hero.simple_material("M_Glass", glass)
hero.log("limestone done")
