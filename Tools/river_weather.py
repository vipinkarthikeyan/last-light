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
WAVES = [(0.9877, 0.1564, 4600.0, 3.0, 0.35, 0.0), (0.6157, 0.788, 3500.0, 2.4, 0.4, 2.1), (0.8988, 0.4384, 2700.0, 1.9, 0.45, 4.4), (0.2756, 0.9613, 2100.0, 1.55, 0.45, 1.3), (0.7771, 0.6293, 1650.0, 1.2, 0.5, 5.2), (0.9976, -0.0698, 1300.0, 0.95, 0.5, 3.3), (0.4848, 0.8746, 1050.0, 0.8, 0.55, 0.7), (0.9455, 0.3256, 900.0, 0.65, 0.55, 2.8)]

def gerstner_code(slopes):
    """HLSL for the shared waves: displacement (slopes=False) or surface slope (slopes=True)."""
    lines = ["float3 d = 0; float2 s = 0; float amp = 1 + 3.2*Storm;"]
    for i, (dx, dy, length, a, steep, ph) in enumerate(WAVES):
        lines.append(f"""{{ float k = {6.283185307/length!r}; float w = sqrt(981*k); float a = {a!r}*amp;
  float th = k*dot(P.xy, float2({dx!r},{dy!r})) - w*T + {ph!r};
  float h = min({steep!r}*a, .9/(k*{len(WAVES)}));
  d.xy += h*float2({dx!r},{dy!r})*cos(th); d.z += a*sin(th);
  s += a*k*float2({dx!r},{dy!r})*cos(th); }}""")
    lines.append("return float3(s, 0);" if slopes else "return d;")
    return chr(10).join(lines)

RING = """{ float4 R = %s; float age = T - R.z;
  if (R.w > 0 && age > 0 && age < 7) {
    float2 v = P.xy - R.xy; float r = length(v) + .01;
    float front = 4 + 38*age, width = 6 + 16*age, x = r - front;
    float env = exp(-x*x/(width*width)) * R.w * exp(-.75*age) * 18/(18 + front*.25);
    float fine = 1 - smoothstep(.45, 2.2, .6*footprint), broad = 1 - smoothstep(.45, 2.2, .16*footprint);
    slope += (v/r) * env * (.45*cos(x*.6)*fine + .3*cos(x*.16)*broad);
  }
}
"""

def basin(g,m,p,t,rain):
    # Single Layer Water: light is absorbed and scattered through the murky basin instead of the
    # surface acting as a dark mirror; Lumen still supplies the reflections.
    swell = g.custom("Shared Gerstner swell", gerstner_code(False), hero.F3, P=p, T=t, Storm=rain)
    slope = g.custom("Shared Gerstner slope", gerstner_code(True), hero.F3, P=p, T=t, Storm=rain)
    # Up to 12 disturbances (splashes, strokes, bodies, boats) as expanding ring packets, fed by C++
    # through RippleN = (x, y, start time, strength).
    ripples = {f"R{i}": (g.vector(f"Ripple{i}", (0, 0, -1000)), "RGBA") for i in range(12)}
    rip_sum = "".join(RING % f"R{i}" for i in range(12))
    n = g.custom("Wind sea, capillaries and ripples", rings + """
float2 slope = S.xy + .069*ring;
float footprint = max(length(ddx(P.xy)),length(ddy(P.xy)));
// 48 wind-wave components from 16 m down to 12 cm: directions spread around the wind, amplitude
// proportional to wavelength (constant steepness), gravity-capillary dispersion. Nothing repeats.
float wind = atan2(.56,.83);
float L = 1600;
float chop = 1 + 1.4*Storm;
[loop] for (int i=0;i<48;i++){
  float h1 = frac(sin(i*12.9898+.31)*43758.5453);
  float h2 = frac(sin(i*78.233+1.7)*12543.1373);
  float ang = wind + (h1-.5)*2.6;
  float2 d = float2(cos(ang), sin(ang));
  float k = 6.2831853/L;
  float w = sqrt(981*k + 74*k*k*k);
  float spread = pow(saturate(cos(ang-wind)*.5+.5), 2.0);
  float a = L*(.0016*spread + .00025)*(.6+.8*h2);
  float fade = 1 - smoothstep(.45, 2.2, k*footprint);
  slope += d*(a*k)*cos(k*dot(P.xy,d) - w*T + h2*6.2831853)*fade*chop;
  L *= .9;
}
""" + rip_sum + """
// Far away the facets average out into a softer sheen rather than aliasing.
slope *= lerp(1, .5, saturate(footprint/900));
return normalize(float3(-slope,1));
""", hero.F3, P=p, T=t, Storm=rain, S=slope, **ripples)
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
