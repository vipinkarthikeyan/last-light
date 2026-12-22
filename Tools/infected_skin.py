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
for tex_name in ("T_Zombie_BaseColor", "T_Zombie_Normal"):
    tex = u.load_asset(dest + "/" + tex_name)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("max_texture_size", 0)
    tex.set_editor_property("lod_bias", 0)
    tex.set_editor_property("lod_group", u.TextureGroup.TEXTUREGROUP_CHARACTER)
    tex.set_editor_property("filter", u.TextureFilter.TF_DEFAULT)
    u.EditorAssetLibrary.save_loaded_asset(tex, False)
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
};
FNoise3 Ns;

float weight = smoothstep(145,154,P.z) * (1-smoothstep(172,177,P.z));
// Pores and fine creases: gradient of small-scale noise on the rest pose.
float3 q = P * 3.1 + Seed;
float e = .07;
float n0 = Ns.N(q), nx = Ns.N(q + float3(e,0,0)), nz = Ns.N(q + float3(0,0,e));
float3 w = P * .9 + Seed * 2;
float c0 = Ns.N(w), cx = Ns.N(w + float3(e,0,0)), cz = Ns.N(w + float3(0,0,e));
float2 grad = float2(nx - n0, nz - n0) * 2.2 + float2(cx - c0, cz - c0) * 1.4;
return normalize(N.rgb + float3(Detail.xy*.25*weight + grad*weight, 0));
""", hero.F3, P=interp, N=normal, Detail=detail, Seed=g.scalar("Seed", 0))
surface = g.custom("Cornea, bruising and wet blood", """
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
};
FNoise3 Ns;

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
// The dye runs over the shoulders to the collar seam and stops short of the neck.
float seam = lerp(137,152,smoothstep(8,13,abs(P.x)));
float jacket = smoothstep(91,101,P.z)*(1-smoothstep(seam,seam+9,P.z)) * max(smoothstep(6,12,abs(P.x)), smoothstep(1,5,-P.y));  // open at the front only
float hair = smoothstep(163,169,P.z) * saturate((.3-lum)*5);
float pants = smoothstep(24,31,P.z) * (1-smoothstep(88,95,P.z));
float skinTone = (1-jacket) * (1-pants) * (1-hair) * smoothstep(.05,.2,C.r-C.b*.8) * smoothstep(30,36,P.z);
c = lerp(c,lum*float3(.78,.89,.82),Pallor);
c *= lerp(float3(1,1,1), TintIn.rgb, saturate(skinTone*1.4 + face));
// Clothing is re-dyed by luminance (white stays white), keeping the scan's folds, wear and dirt.
float jm = jacket * (1 - smoothstep(58,66,abs(P.x))) * saturate(abs(Jacket.r + Jacket.g + Jacket.b - 3) * 4) * .85;
float pm = pants * saturate(abs(Pants.r + Pants.g + Pants.b - 3) * 4) * .85;
c = lerp(c, Jacket.rgb * saturate(lum * 5.5) * (.75 + .25 * C.rgb / max(lum, .02)), jm);
c = lerp(c, Pants.rgb * saturate(lum * 5.5) * (.75 + .25 * C.rgb / max(lum, .02)), pm);
c = lerp(c, lum * Hair.rgb * 2.6, hair * saturate(3 - (Hair.r + Hair.g + Hair.b)));
// Mottled lividity, veins and stubble in the skin.
float skinMask = saturate(face + skinTone*.8) * (1-hair);
float mott = Ns.N(P * .35 + Seed * 3);
c *= lerp(float3(1,1,1), float3(.82,.78,.9), skinMask * smoothstep(.45,.85,mott) * .8);
float vn = Ns.N(P * float3(.55,.55,.22) + Seed * 5);
float vein = (1 - smoothstep(.0,.035,abs(vn - .5))) * skinMask * Veins;
c = lerp(c, float3(.16,.11,.2) * (.4+lum), vein * .55);
// Age: creases across forehead and around the eyes and mouth, and liver spots.
float crease = 1 - smoothstep(.0, .06, abs(Ns.N(P * float3(.7, .7, 2.6) + Seed * 7) - .5));
float spots = smoothstep(.72, .8, Ns.N(P * 1.6 + Seed * 9));
c *= 1 - skinMask * Age * (crease * .32 + spots * .22);
c = lerp(c, c * float3(1.05, .98, .92), skinMask * Age * .5);
float pore = Ns.N(P * 3.1 + Seed);
c *= 1 - skinMask * (pore - .5) * .18;
float jawZone = face * smoothstep(149,152,P.z) * (1-smoothstep(158.5,160.5,P.z)) * (1-smoothstep(6.5,8.5,abs(P.x)));
float dots = smoothstep(.55,.7,Ns.N(P * 5.3 + Seed));
c *= 1 - jawZone * Stubble * (.25 + .35*dots);
// A seeded gash across cheek, brow or neck.
float3 wc = float3(sin(Seed*1.7)*5.5, 0, 152 + 9*frac(Seed*.37));
float2 wd = float2(P.x - wc.x, P.z - wc.z);
float2 wdir = normalize(float2(cos(Seed*2.3), sin(Seed*2.3)*.5));
float along = dot(wd, wdir), across = abs(dot(wd, float2(-wdir.y, wdir.x)));
float gash = face * Wound * (1-smoothstep(.15,.55+.25*Ns.N(P*1.9),across)) * (1-smoothstep(1.6,2.8,abs(along)));
c *= 1 - Grime * saturate(.56-lum);
c *= lerp(float3(1,1,1),float3(.71,.46,.6),bruise);
float wound = saturate((C.r-max(C.g,C.b)*1.24)*9);
// Old blood: flecks and smears at two scales, thickest down the chin and front.
float fine = Ns.N(P*1.15+Seed*4)*.6 + Ns.N(P*2.9+Seed*6)*.4;
float spatter = smoothstep(.60,.68,fine + .12*Ns.N(P*float3(.32,.32,.12)+Seed) - .06);
// Fresh wounds, where they landed on the body (rest pose, cm; w = size). Torn dark centre, soaked ring, runs below.
float4 Hits[4] = {H0,H1,H2,H3};
float fresh = 0, torn = 0;
[loop] for (int i=0;i<4;i++) {
    float4 W = Hits[i];
    if (W.z <= 0) continue;     // unset
    float3 d = P - W.xyz;
    float ragged = Ns.N(P*.85+W.x)*.55 + Ns.N(P*2.4+W.z)*.3;
    float r0 = length(d*float3(1,1,d.z<0?.62:1.15))/W.w + ragged - .42;
    fresh = max(fresh, 1-smoothstep(.62,.98,r0));
    torn = max(torn, 1-smoothstep(.16,.3,r0));
    float runs = smoothstep(.56,.66,Ns.N(float3(P.x*.9,P.y*.9,W.x+P.z*.025)));
    fresh = max(fresh, runs * (1-smoothstep(W.w*.5,W.w*.95,length(d.xy))) * step(d.z,0) * (1-smoothstep(W.w*2.4,W.w*4.2,-d.z)));
}
// Irregular streaks below one eye and patches of lividity along the cheek.
float side = sign(sin(Seed+.01));
float drip = abs(P.x*side - 4.98 - .18*sin(P.z*1.3) + .28*N.x);
float trail = face*(1-smoothstep(.06,.31,drip))*smoothstep(156,163,P.z)*(1-smoothstep(162,164,P.z));
float front = smoothstep(-2,9,abs(P.y)) * smoothstep(95,135,P.z);
float stain = saturate(wound*.61 + mouth*(.29+spatter) + Blood*spatter*(.25+.6*front+mouth)+trail*.85+gash+fresh);
float wet = stain * (1-eye);
c *= 1-face*float3(.13,.33,.24)*spatter*(1-eye);
c = lerp(c, lerp(float3(.052,.0045,.003),float3(.085,.004,.003),fresh)*(.45+lum*1.1), wet*.9);
c = lerp(c, float3(.016,.0015,.0015), torn);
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
float rough = lerp(lerp(.8,.55,face),lerp(.46,.2,fresh),wet);
// Muted, desaturated look: drain colour from everything but blood.
float gl = dot(c, float3(.3,.59,.11));
c = lerp(float3(gl,gl,gl), c, .72 + .28 * wet);
return float4(saturate(c*lerp(lerp(1.05,.85,wet),1,eye)),lerp(rough,.115,eye));
""", hero.F4, P=interp, C=albedo, N=normal, Detail=detail, TintIn=g.vector("Tint", (1,1,1)),
                   Jacket=g.vector("Jacket", (1,1,1)), Pallor=g.scalar("Pallor", .25),
                   Grime=g.scalar("Grime", .22), Blood=g.scalar("Blood", .15), Seed=g.scalar("Seed", 0),
                   Hair=g.vector("Hair", (1,1,1)), Pants=g.vector("Pants", (1,1,1)), Stubble=g.scalar("Stubble", 0),
                   Veins=g.scalar("Veins", .3), Wound=g.scalar("Wound", 0), Age=g.scalar("Age", 0),
                   **{f"H{i}": (g.vector(f"Hit{i}", (0,0,0)), "RGBA") for i in range(4)})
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
