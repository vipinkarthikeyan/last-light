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

def basin(g,m,p,t,rain):
    n = g.custom("Crossing wind chop",rings+"""
float2 slope = .069*ring;
float2 dir = float2(.83,.56);
float k=.0026;
float footprint = max(length(ddx(P.xy)),length(ddy(P.xy)));
[unroll] for(int i=0;i<13;i++){
  float fade = 1-smoothstep(.65,3.,k*footprint);
  float phase=dot(P.xy,dir)*k - T*sqrt(981*k) + sin(P.y*.0013+T*.48+i)*.61;
  slope += dir*(.012+.001*i)*cos(phase)*fade;
  dir = mul(float2x2(.638,-.770,.770,.638),dir);
  k*=1.517;
}
return normalize(float3(-slope*(1+Storm*.9),1));
""",hero.F3,P=p,T=t,Storm=rain)
    height = g.custom("Long swell","""
float z = 2.7*sin(dot(P.xy,float2(.0021,.0012))-T*1.54)
 + 1.85*sin(dot(P.xy,float2(-.0009,.0036))-T*1.91)
 + .86*sin(dot(P.xy,float2(.0051,.0006))-T*2.24);
return float3(0,0,z*(1+Storm));
""",hero.F3,P=p,T=t,Storm=rain)
    edge = g.custom("Shallow edge","""
float s = min(abs(P.x+20000),abs(P.x+73500));
float shoal = (1-smoothstep(10,650,s))*(.6+.4*sin(P.y*.007+T+N.x*9));
return lerp(float3(.006,.029,.037),float3(.058,.106,.086),shoal);
""",hero.F3,P=p,N=n,T=t)
    return dict(NORMAL=n,BASE_COLOR=edge,WORLD_POSITION_OFFSET=height,
                ROUGHNESS=g.custom("Wind","return .078+.072*Storm;",hero.F1,Storm=rain),
                SPECULAR=g.scalar("Specular",.36))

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
