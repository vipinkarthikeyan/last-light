"""Build animated Charles water, rain and wet asphalt in Unreal via -run=pythonscript."""
import importlib.util
from pathlib import Path
import unreal as u

spec = importlib.util.spec_from_file_location('hero',Path(__file__).with_name('hero_lib.py'))
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib = u.MaterialEditingLibrary

def material(name, build):
    loc = hero.DEST+'/'+name
    m = (u.load_asset(loc) if hero.eal.does_asset_exist(loc)
         else hero.tools.create_asset(name,hero.DEST,u.Material,u.MaterialFactoryNew()))
    lib.delete_all_material_expressions(m)
    g = hero.Graph(m)
    m.set_editor_property("tangent_space_normal",False)
    outs = build(g, m, g.node(u.MaterialExpressionWorldPosition), g.node(u.MaterialExpressionTime),
                 g.scalar("Storm",0.0))
    for prop, node in outs.items():
        assert lib.connect_material_property(node, "", getattr(u.MaterialProperty,"MP_"+prop))
    lib.recompile_material(m)
    assert hero.eal.save_loaded_asset(m,False)

# Derivative of expanding capillary rings around independent raindrop impacts.
rings = """
float2 q = P.xy / 28;
float2 cell = floor(q);
float3 h = frac(float3(cell.xyx)*float3(.1031,.1030,.0973));
h += dot(h,h.yzx+33.33);
float3 rnd = frac((h.xxy+h.yzz)*h.zyx);
float age = frac(T*1.78+rnd.z);
float2 v = frac(q)-.5+(rnd.xy-.5)*.27;
float d = length(v);
float x = d-.33*age;
float2 ring = v/max(d,.001) * cos(x*112) * exp(-520*x*x) * (1-age) * Storm;
"""

# KEEP IN SYNC with Source/LastLight/CharlesWaves.h: gameplay samples the same Gerstner waves.
WAVES = [(.83, .56, 2200., 4.0, .55), (.30, .95, 1450., 2.6, .50), (.97, -.24, 930., 1.8, .45), (.62, .78, 3400., 5.5, .40)]

def gerstner_code(slopes):
    """HLSL for the shared waves: displacement (slopes=False) or surface slope (slopes=True)."""
    lines = ["float3 d = 0; float2 s = 0; float amp = 1 + 3.2*Storm;"]
    for i, (dx, dy, length, a, steep) in enumerate(WAVES):
        lines.append(f"""{{ float k = {6.283185307/length!r}; float w = sqrt(981*k); float a = {a!r}*amp;
  float th = k*dot(P.xy, float2({dx!r},{dy!r})) - w*T + {1.7*i!r};
  float h = min({steep!r}*a, .9/(k*4));
  d.xy += h*float2({dx!r},{dy!r})*cos(th); d.z += a*sin(th);
  s += a*k*float2({dx!r},{dy!r})*cos(th); }}""")
    lines.append("return float3(s, 0);" if slopes else "return d;")
    return chr(10).join(lines)

def basin(g,m,p,t,rain):
    # Single Layer Water: light is absorbed and scattered through the murky basin instead of the
    # surface acting as a dark mirror; Lumen still supplies the reflections.
    swell = g.custom("Shared Gerstner swell", gerstner_code(False), hero.F3, P=p, T=t, Storm=rain)
    slope = g.custom("Shared Gerstner slope", gerstner_code(True), hero.F3, P=p, T=t, Storm=rain)
    n = g.custom("Wind chop over swell",rings+"""
float2 slope = S.xy + .069*ring;
float2 dir = float2(.83,.56);
float k=.0021;
float footprint = max(length(ddx(P.xy)),length(ddy(P.xy)));
float chop = .75 + 1.1*Storm;
[unroll] for(int i=0;i<14;i++){
  float fade = 1-smoothstep(.55,2.6,k*footprint);
  float phase=dot(P.xy,dir)*k - T*sqrt(981*k) + sin(P.y*.0013+T*.48+i)*.61 + i*2.1;
  slope += dir*(.0115+.0009*i)*chop*cos(phase)*fade;
  dir = mul(float2x2(.638,-.770,.770,.638),dir);
  k*=1.47;
}
// Far away the chop averages out into a softer, rougher sheen rather than aliasing.
slope *= lerp(1, .45, saturate(footprint/900));
return normalize(float3(-slope,1));
""",hero.F3,P=p,T=t,Storm=rain,S=slope)
    foam = g.custom("Foam","""
float bank = min(abs(P.x+20000),abs(P.x+73500));
float lap = (1-smoothstep(20,230,bank)) * saturate(.55+.45*sin(P.y*.021+T*1.3+sin(P.y*.0047)*4));
float crest = saturate((D.z/(9*(1+3.2*Storm)) - .55)*3) * smoothstep(.25,.8,Storm);
float grain = frac(sin(dot(floor(P.xy/9),float2(12.9898,78.233)))*43758.5453);
return saturate((lap*.8 + crest) * (.55+.45*grain));
""",hero.F1,P=p,T=t,D=swell,Storm=rain)
    col = g.custom("Surface (foam only)","return lerp(float3(0,0,0), float3(.72,.74,.7), F);",hero.F3,F=foam)
    rough = g.custom("Sheen","""
float footprint = max(length(ddx(P.xy)),length(ddy(P.xy)));
return saturate(.055 + .06*Storm + .05*saturate(footprint/600) + .55*F);
""",hero.F1,P=p,F=foam,Storm=rain)
    out = g.node(u.MaterialExpressionSingleLayerWaterMaterialOutput, 200)
    # Coefficients per metre: the Charles is turbid, tea-green with sediment; red and blue die fast.
    scatter = g.vector("Scattering", (.2, .26, .15))
    absorb = g.vector("Absorption", (.6, .32, .78))
    phase = g.scalar("PhaseG", .25)
    for src, names in ((scatter, ("ScatteringCoefficients", "Scattering Coefficients")),
                       (absorb, ("AbsorptionCoefficients", "Absorption Coefficients")),
                       (phase, ("PhaseG", "Phase G"))):
        if not any(lib.connect_material_expressions(src, "", out, nm) for nm in names):
            raise RuntimeError("could not wire Single Layer Water output: " + names[0])
    # Switch the shading model only once the water output node exists (it is required to compile).
    m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    return dict(NORMAL=n,BASE_COLOR=col,WORLD_POSITION_OFFSET=swell,ROUGHNESS=rough,
                SPECULAR=g.scalar("Specular",.5))

def asphalt(g,m,p,t,rain):
    tex = g.texobj("RoadGrain",u.load_asset(hero.DEST+"/Textures/T_asphalt_snow_Diffuse_2k"))
    grain = g.custom("Aggregate","""
float3 c=Texture2DSample(Tex,TexSampler,P.xy/355).rgb;
float macro=Texture2DSample(Tex,TexSampler,P.xy/1550).g;
return saturate((c.r*.65+macro*.35)*7);
""",hero.F1,P=p,Tex=tex)
    wet = g.custom("Puddles","""
float2 v=P.xy*.009;
float lo=sin(v.x*.29+cos(v.y*.86))*.19 + cos(v.y*.77+sin(v.x))*.18 + .5;
return Storm*smoothstep(.25,.68,lo+.16*sin(v.x*2.5+v.y*1.8)-G*.22);
""",hero.F1,P=p,G=grain,Storm=rain)
    col = g.custom("Wet aggregate","return (.048+.12*G)*float3(.85,.88,.91)*(1-.43*Storm-.29*W);",hero.F3,G=grain,W=wet,Storm=rain)
    n = g.custom("Rain on pavement",rings+"return normalize(float3(.063*ring*W,1));",hero.F3,P=p,T=t,Storm=rain,W=wet)
    rough = g.custom("Wet sheen","return lerp(.78-.32*Storm,.13,W);",hero.F1,W=wet,Storm=rain)
    return dict(BASE_COLOR=col,NORMAL=n,ROUGHNESS=rough)

def drops(g,m,p,t,rain):
    m.set_editor_property("used_with_instanced_static_meshes",True)
    m.set_editor_property("blend_mode",u.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model",u.MaterialShadingModel.MSM_UNLIT)
    return dict(EMISSIVE_COLOR=g.vector("Sky",(1.5,1.76,2.0)),
                OPACITY=g.custom("Exposure","return Storm*.21;",hero.F1,Storm=rain))

for name,build in [('M_Charles',basin),('M_WetRoad',asphalt),('M_Rain',drops)]:
    material(name,build)
u.log("River materials saved")
