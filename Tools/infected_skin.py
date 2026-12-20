"""Generate the infected material without changing the source mesh or texture maps.
Run with UnrealEditor-Cmd LastLight.uproject -run=pythonscript -script=Tools/infected_skin.py
"""
from pathlib import Path
import importlib.util
import unreal as u

spec = importlib.util.spec_from_file_location("hero", Path(__file__).with_name("hero_lib.py"))
hero = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hero)
lib = u.MaterialEditingLibrary
dest = "/Game/Characters/Zombie"
name = "M_Infected"
path = dest + "/" + name
mat = (u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path)
       else hero.tools.create_asset(name, dest, u.Material, u.MaterialFactoryNew()))
mat.set_editor_property("used_with_skeletal_mesh", True)
lib.delete_all_material_expressions(mat)
g = hero.Graph(mat)
albedo = g.node(u.MaterialExpressionTextureSample, texture=u.load_asset(dest + "/T_Zombie_BaseColor"))
normal = g.node(u.MaterialExpressionTextureSample, texture=u.load_asset(dest + "/T_Zombie_Normal"),
                sampler_type=u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
# Measure in centimetres on the 180 cm reference body before animation.
pos = g.node(u.MaterialExpressionPreSkinnedPosition)
p = g.custom("Rest coordinates", "return P * ScaleCM;", hero.F3, P=pos, ScaleCM=g.scalar("ScaleCM", 1.8))
interp = g.node(u.MaterialExpressionVertexInterpolator)
assert lib.connect_material_expressions(p, "", interp, "")
detail = g.node(u.MaterialExpressionTextureSample, texture=u.load_asset(dest + "/T_Zombie_Normal"),
                sampler_type=u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
uv = g.node(u.MaterialExpressionTextureCoordinate, u_tiling=9.0, v_tiling=9.0)
assert lib.connect_material_expressions(uv, "", detail, "UVs")
skin_normal = g.custom("Fine surface relief", """
float weight = smoothstep(145,154,P.z) * (1-smoothstep(172,177,P.z));
return normalize(N.rgb+float3(Detail.xy*.25*weight,0));
""", hero.F3, P=interp, N=normal, Detail=detail)
surface = g.custom("Cornea, bruising and wet blood", """
float3 c = C.rgb;
float lum = dot(c,float3(.30,.59,.11));
float y = abs(P.y);
float face = smoothstep(9.8,12.5,y) * smoothstep(148,151,P.z);
float2 orbit = float2(abs(P.x)-4.17,P.z-165.35);
float socket = (1-smoothstep(1.5,3.65,length(orbit*float2(.8,1.1))))*face;
float mouth = (1-smoothstep(3,6,length(float2(P.x*.85,P.z-154.4))))*face;
float eye = socket * smoothstep(.08,.25,lum) * (1-smoothstep(.94,1.51,length(orbit*float2(.9,1.32))));
float bruise = socket*(1-eye);
float skin = face * (1-eye) * (1-smoothstep(172,177,P.z));
float jacket = smoothstep(91,101,P.z)*(1-smoothstep(137,150,P.z)) * smoothstep(6,12,abs(P.x));
c = lerp(c,lum*float3(.78,.89,.82),Pallor) * TintIn.rgb * lerp(1,Jacket.rgb,jacket);
c *= 1 - Grime * saturate(.56-lum);
c *= lerp(float3(1,1,1),float3(.71,.46,.6),bruise);
float wound = saturate((C.r-max(C.g,C.b)*1.24)*9);
float spatter = smoothstep(.62,.83,.5+.23*sin(P.x*2.3+P.z*.4+Seed)+.23*cos(P.y*3.2+P.z+Seed)+.32*N.x);
// Irregular streaks below one eye and patches of lividity along the cheek.
float side = sign(sin(Seed+.01));
float drip = abs(P.x*side - 4.98 - .18*sin(P.z*1.3) + .28*N.x);
float trail = face*(1-smoothstep(.06,.31,drip))*smoothstep(156,163,P.z)*(1-smoothstep(162,164,P.z));
float stain = saturate(wound*.61 + mouth*(.29+spatter) + Blood*spatter*(.65+mouth)+trail*.85);
float wet = stain * (1-eye);
c *= 1-face*float3(.13,.33,.24)*spatter*(1-eye);
c = lerp(c, float3(.14,.005,.003)*(.33+lum*2), wet*.79);
// Reuse the scan's high-frequency normal detail at a smaller scale. The
// coordinates stay fixed on the surface as the face turns and the jaw opens.
float grain = Detail.x + .48*Detail.y;
c *= 1 + skin*(.23*grain-.19);
float2 q = orbit + float2(.09,-.03) + .028*Detail.xy;
float r = length(q);
float angle = atan2(q.y,q.x);
float radial = .5 + .25*sin(angle*36+8*r) + .25*sin(angle*57-4*r);
float iris = 1-smoothstep(.51,.68,r);
float pupil = 1-smoothstep(.22,.35,r);
float3 sclera = float3(.31,.28,.21)*(.36+lum);
float haze = .5+.5*cos(Seed+sign(P.x)*1.38);
float3 cloudy = lerp(float3(.13,.16,.12)*(.46+radial),float3(.012,.015,.013),pupil);
cloudy *= 1-.72*smoothstep(.37,.55,r);
cloudy += float3(.15,.18,.19)*(.22+.78*haze)*(.94+grain*.26);
float lid = 1-.61*smoothstep(.1,.85,abs(q.y+.08));
float3 cornea = lerp(sclera,cloudy,iris)*lid;
float glint = 1-smoothstep(.018,.108,length(q-float2(sign(P.x)*.23,.28)));
c = lerp(c,cornea + glint*.56,eye);
float rough = lerp(lerp(.76,.52,face),.23,wet);
return float4(saturate(c*1.35),lerp(rough,.115,eye));
""", hero.F4, P=interp, C=albedo, N=normal, Detail=detail, TintIn=g.vector("Tint", (1,1,1)),
                   Jacket=g.vector("Jacket", (1,1,1)), Pallor=g.scalar("Pallor", .25),
                   Grime=g.scalar("Grime", .22), Blood=g.scalar("Blood", .15), Seed=g.scalar("Seed", 0))
rough = g.node(u.MaterialExpressionComponentMask, r=False, g=False, b=False, a=True)
assert lib.connect_material_expressions(surface, "", rough, "")
# Weight drops off toward the hinge below the ears, preserving the maxilla.
jaw = g.custom("Mandible", """
float w = smoothstep(7,17,abs(P.y)) * (1-smoothstep(152.6,154.55,P.z));
w *= smoothstep(145.8,149.3,P.z) * (1-smoothstep(4.9,8.1,abs(P.x)));
return w * JawOffset.rgb;
""", hero.F3, P=p, JawOffset=g.vector("JawOffset", (0,0,0)))
for node, pin, prop in [(surface,"","BASE_COLOR"), (rough,"","ROUGHNESS"),
                        (skin_normal,"","NORMAL"), (jaw,"","WORLD_POSITION_OFFSET")]:
    assert lib.connect_material_property(node, pin, getattr(u.MaterialProperty, "MP_"+prop))
lib.recompile_material(mat)
assert u.EditorAssetLibrary.save_loaded_asset(mat, False)
u.log("Infected material saved")
