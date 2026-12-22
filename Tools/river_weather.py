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

def scan(g, p, folder, scale, label):
    code = folder.split("_")[-1]
    def sample(kind):
        tex = u.load_asset(f"/Game/Megascans/{folder}/T_T_{code}_4K_{kind}")
        obj = g.texobj(label + kind, tex, normal=kind == "N")
        return g.custom(label + kind, f"return Texture2DSample(Tex, TexSampler, P.xy/{scale}.0);",
                        hero.F4, Tex=obj, P=p)
    return sample("B"), sample("N"), sample("ORM")


def asphalt(g,m,p,t,rain):
    base, normal, orm = scan(g, p, "cracked_asphalt_sivodcfa", 385, "Road")
    texture = g.texobj("RoadGrain", u.load_asset("/Game/Megascans/cracked_asphalt_sivodcfa/T_T_sivodcfa_4K_B"))
    wet = g.custom("Ruts and pools", """
float2 q=P.xy;
float a=Texture2DSample(Tex,TexSampler,q/1730).g;
float b=Texture2DSample(Tex,TexSampler,float2(q.y,-q.x)/670+.18).r;
float road=step(-20000,P.x);
float axle=lerp(abs(P.y+18200),abs(P.x+16300),road);
float track=abs(frac(axle/lerp(380,505,road))-.5)*lerp(380,505,road);
float rut=1-smoothstep(8,38,abs(track-74));
float pool=smoothstep(.03,.11,.18-1.15*a-.52*b-.23*B.r+.055*rut);
return float3(Storm*pool,rut,saturate(a*4+b*2));
""",hero.F3,P=p,Tex=texture,B=base,Storm=rain)
    # Fifty winters of repairs: hot-poured seals wandering along the lane joints and across them, and squares
    # of newer asphalt cut in over old utility trenches. x = seal, y = patch, z = patch rim.
    mend = g.custom("Seals and patches", """
float road=step(-20000,P.x);
float2 q=lerp(P.xy,float2(P.y,P.x+16300),road);
float2 w=float2(sin(q.x/61+sin(q.x/143)*2.1),sin(q.y/47+sin(q.x/900)*3+sin(q.y/131)*1.8));
float foot=max(.6,length(fwidth(P.xy))*.7);
#define SEAL(d,h) (saturate(((h)-abs(d))/foot+.5)*min(1,(h)/foot))
float seal=0;
float lane=abs(abs(q.y)-505)-9;
float gate=step(.38,frac(sin(floor(q.x/2300)*41.7+step(0,q.y)*3.1)*9371.1));
seal=max(seal,gate*SEAL(lane+w.x*6,3.4));
[loop] for(int i=-1;i<=1;i++){
  float c=floor(q.x/940)+i;
  float3 r=frac(sin(float3(c*12.99,c*78.23,c*39.35)+road)*43758.5);
  float at=(c+.15+.7*r.x)*940+q.y*(r.y-.5)*.22+w.y*13;
  float lo=lerp(-1040,0,step(.5,r.z)), hi=lerp(0,1040,step(.3,r.y));
  seal=max(seal,SEAL(q.x-at,3.6)*step(lo,q.y)*step(q.y,hi+1)*step(.2,r.z));
}
float2 cell=floor(float2(q.x/2600,(q.y+1040)/1040));
float3 h=frac(sin(float3(dot(cell,float2(127.1,311.7)),dot(cell,float2(269.5,183.3)),dot(cell,float2(419.2,371.9))))*43758.5);
float2 mid=float2((cell.x+.2+.6*h.x)*2600,(cell.y+.3+.4*h.y)*1040-1040);
float2 ext=float2(90+420*h.z*h.z,70+130*h.y);
float2 dd=abs(q-mid)-ext+w*1.6;
float box=max(dd.x,dd.y);
float has=step(.42,h.y*.5+h.x*.5)*road;
return float3(seal,has*saturate(.5-box/foot),has*SEAL(box,3.2));
""",hero.F3,P=p)
    col = g.custom("Aggregate", """
float3 c=B.rgb*float3(.71,.72,.73)*(.78+.42*W.z)*(1-.16*W.y);
float g=dot(c,float3(.3,.59,.11));
c=lerp(c,g*float3(.56,.57,.6)+.004,M.y*.8);
c=lerp(c,float3(.0065,.0065,.007),max(M.x,M.z)*.93);
return c*(1-.32*Storm-.2*W.x);
""",hero.F3,B=base,W=wet,Storm=rain,M=mend)
    n = g.custom("Rain on pavement",rings+"""
float2 grit=(G.xy*2-1)*(1.15-.95*W.x)*(1-.85*max(M.x,M.z))*(1-.45*M.y);
return normalize(float3(grit+.083*ring*W.x,1));
""",hero.F3,P=p,T=t,Storm=rain,W=wet,G=normal,M=mend)
    rough = g.custom("Wet sheen","return lerp(lerp(clamp(R.g*.91+.13-.27*Storm-.08*W.y,.36,.95),.34,max(M.x,M.z)),.16,W.x);",
                     hero.F1,W=wet,Storm=rain,R=orm,M=mend)
    return dict(BASE_COLOR=col,NORMAL=n,ROUGHNESS=rough)


def paint(g,m,p,t,rain):
    # Thermoplastic worn through to the aggregate: thin where tyres cross it, chipped at the edges.
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_MASKED)
    m.set_editor_property("used_with_nanite", True)
    base, normal, orm = scan(g, p, "cracked_asphalt_sivodcfa", 385, "Road")
    grain = g.texobj("PaintGrain", u.load_asset("/Game/Megascans/cracked_asphalt_sivodcfa/T_T_sivodcfa_4K_B"))
    tint = g.vector("Color", (.62,.6,.52))
    wear = g.custom("Wear", """
float a=Texture2DSample(Tex,TexSampler,P.xy/97).g, b=Texture2DSample(Tex,TexSampler,P.yx/811+.3).g, c=Texture2DSample(Tex,TexSampler,P.xy/31+.7).g;
return a*1.1+b*2.2+c*.7;
""", hero.F1, P=p, Tex=grain)
    col = g.custom("Painted", "return Color.rgb*(.52+.75*saturate(W*1.15))*(1-.25*Storm);", hero.F3, Color=tint, W=wear, Storm=rain)
    mask = g.custom("Chips", "return saturate((W-Thr)*9+.5);", hero.F1, W=wear, Thr=g.scalar("Threshold", .30))
    n = g.custom("Grit", "return normalize(float3((G.xy*2-1)*.8,1));", hero.F3, G=normal)
    rough = g.custom("Sheen", "return .62-.3*Storm;", hero.F1, Storm=rain)
    return dict(BASE_COLOR=col, NORMAL=n, ROUGHNESS=rough, OPACITY_MASK=mask)


def lawn(g,m,p,t,rain):
    # R is the edge of the walk, G the foot traffic, B the drifting leaf litter.
    vc = g.node(u.MaterialExpressionVertexColor)
    vn = g.node(u.MaterialExpressionVertexNormalWS)
    layers = [scan(g,p,*args) for args in (
        ("concrete_pavement_wjvnbdv",300,"Walk"), ("sand_grass_pjwde0",210,"Grass"),
        ("wet_soil_ground_shqnchva",244,"Soil"), ("forest_floor_sfjmafua",308,"Leaves"))]
    mask = g.custom("Worn paths and leaf drifts", """
float noise=clamp((G.g-L.g)*1.5,-.25,.25);
float turf=smoothstep(.2,.77,V.r+noise);
float dirt=smoothstep(.15,.86,V.g+noise);
float litter=smoothstep(.23,.79,V.b-noise)*(1-dirt);
return float4(1-turf,turf*(1-dirt-litter),turf*dirt,turf*litter);
""",hero.F4,V=vc,G=layers[1][0],L=layers[3][0])
    lush = g.scalar("Lush", 0.0)      # 1: October, watered and mown (Day One); 0: six weeks untended
    def blend(label,i,expr,**more):
        a,b,c,d = [s[i] for s in layers]
        return g.custom(label,expr,hero.F3,W=mask,A=a,B=b,C=c,D=d,N=vn,Storm=rain,**more)
    col = blend("Turf",0,"""
float3 turf=B.rgb*float3(.47,.55,.38);
float g=dot(B.rgb,float3(.3,.59,.11));
turf=lerp(turf,(.35+1.3*g)*g*float3(.33,.40,.10),Lush);
float3 mix=W.x*A.rgb*float3(1.45,1.72,1.95)+W.y*turf+W.z*C.rgb*.86+W.w*D.rgb*.76;
float under=dot(W.x*A.rgb+W.y*B.rgb+W.z*C.rgb+W.w*D.rgb,float3(.3,.59,.11));      // no bald ground on a lawn somebody mows
mix=lerp(mix,(.3+1.4*under)*float3(.040,.056,.014),.88*Lush);
return mix*(1-.28*Storm);
""",Lush=lush)
    n = blend("Relief",1,"""
float2 xy=(W.x*A.xy+W.y*B.xy+W.z*C.xy+W.w*D.xy)*2-1;
return normalize(N+float3(xy*1.15,0));
""")
    orm = blend("Surface",2,"return W.x*A.rgb+W.y*B.rgb+W.z*C.rgb+W.w*D.rgb;")
    rough = g.custom("Dampness","return lerp(clamp(G.g-.24*Storm,.29,.95),1,Lush*(1-Storm));",hero.F1,G=orm,Storm=rain,Lush=lush)
    dry = g.custom("Sheen","return lerp(.5,.06,Lush);",hero.F1,Lush=lush)       # a dry lawn does not mirror the sky
    return dict(BASE_COLOR=col,NORMAL=n,ROUGHNESS=rough,SPECULAR=dry)


def drops(g,m,p,t,rain):
    m.set_editor_property("used_with_instanced_static_meshes",True)
    m.set_editor_property("blend_mode",u.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model",u.MaterialShadingModel.MSM_UNLIT)
    return dict(EMISSIVE_COLOR=g.vector("Sky",(1.5,1.76,2.0)),
                OPACITY=g.custom("Exposure","return Storm*.21;",hero.F1,Storm=rain))

surfaces = [('M_WetRoad',asphalt), ('M_RoadPaint',paint), ('M_CourtGround',lawn)]
if "SurfacesOnly" not in u.SystemLibrary.get_command_line():
    surfaces += [('M_Charles',basin), ('M_Rain',drops)]
for name,build in surfaces:
    material(name,build)
u.log("River materials saved")
