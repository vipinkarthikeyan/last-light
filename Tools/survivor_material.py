"""M_Survivor: what the player wears in first person. Work gloves below the wrist, a waxed canvas sleeve above,
mapped in the reference pose so it stays put as the arm bends. Procedural weave and grain; normals from the mesh.
UnrealEditor-Cmd LastLight.uproject -run=pythonscript -script=Tools/survivor_material.py -AllowCommandletRendering"""
import sys
from pathlib import Path
import unreal as u
sys.path.insert(0, str(Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "Tools"))
import hero_lib as hero

NOISE = """
struct Noise3 {
  float h(float3 p) { p = frac(p * .3183099 + .1); p *= 17; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }
  float n(float3 x) { float3 i = floor(x), f = frac(x); f = f * f * (3 - 2 * f);
    return lerp(lerp(lerp(h(i), h(i + float3(1,0,0)), f.x), lerp(h(i + float3(0,1,0)), h(i + float3(1,1,0)), f.x), f.y),
                lerp(lerp(h(i + float3(0,0,1)), h(i + float3(1,0,1)), f.x), lerp(h(i + float3(0,1,1)), h(i + float3(1,1,1)), f.x), f.y), f.z); }
  float f(float3 p) { return .5 * n(p) + .25 * n(p * 2.1) + .15 * n(p * 4.3) + .1 * n(p * 9.1); }
};
Noise3 nz;
float glove = smoothstep(Wrist + .5, Wrist - .5, P.z + .6 * (nz.n(P * 1.3) - .5));
float cuff = smoothstep(1.6, .0, abs(P.z - Wrist - 1.2));
float along = P.z, girth = atan2(P.y, abs(P.x) - 48) * 9;
float weave = .5 + .25 * sin(along * 42) * sin(girth * 42);
float grime = nz.f(P * .42), grain = nz.f(P * 6), wear = smoothstep(.58, .8, nz.f(P * 1.1 + 7));
"""
COLOR = NOISE + """
float3 canvas = float3(.052, .055, .036) * (.6 + .7 * weave) * (.45 + 1.1 * grime);
canvas = lerp(canvas, float3(.12, .105, .075), wear * .45);
float3 leather = lerp(float3(.075, .043, .022), float3(.022, .015, .011), grime) * (.65 + .7 * grain);
leather = lerp(leather, float3(.17, .105, .06), wear * .5);
float blood = smoothstep(.62, .7, nz.f(P * .75 + 21));
float3 c = lerp(canvas, leather, glove) * (1 - .55 * cuff);
return lerp(c, float3(.045, .003, .002), blood * .75);
"""
ROUGH = NOISE + "return lerp(.86 - .1 * weave, lerp(.62, .38, wear) + .2 * (grain - .5), glove);"
BUMP = NOISE + "return float3(0, 0, 1) + float3(nz.f(P * 7 + 3) - .5, nz.f(P * 7 + 11) - .5, 0) * lerp(.22, .55, glove) + float3(cos(along * 42), cos(girth * 42), 0) * .09 * (1 - glove);"


def survivor(g, m):
    m.set_editor_property("used_with_skeletal_mesh", True)
    rest = g.node(u.MaterialExpressionPreSkinnedPosition)
    p = g.node(u.MaterialExpressionVertexInterpolator)
    hero.lib.connect_material_expressions(rest, "", p, "")
    wrist = g.scalar("Wrist", 104)
    L, P = hero.lib, u.MaterialProperty
    L.connect_material_property(g.custom("Colour", COLOR, hero.F3, P=p, Wrist=wrist), "", P.MP_BASE_COLOR)
    L.connect_material_property(g.custom("Rough", ROUGH, hero.F1, P=p, Wrist=wrist), "", P.MP_ROUGHNESS)
    L.connect_material_property(g.custom("Bump", BUMP, hero.F3, P=p, Wrist=wrist), "", P.MP_NORMAL)


hero.simple_material("M_Survivor", survivor)
u.log("SURVIVOR: built")
