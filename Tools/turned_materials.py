"""Materials for the infected: the People of Day One, weeks later. Run with Unreal's Python commandlet, -AllowCommandletRendering.

Makes /Game/MetaHumans/People/Turned: M_TurnedSkin (over each person's own baked skin textures), M_TurnedEye, and
M_TurnedWear / M_TurnedShirt (the clothes of people_wear.py and the plain shirts, torn and stained). Turned.cpp dresses
the bodies in them. Every mark is placed by where a point sits on the resting body, in centimetres, so blood runs from that
person's own mouth and a wound stays where the blow landed. The textures used as defaults belong to the MetaHumans,
so the result stays out of git with them.
"""
import importlib.util
import os
from pathlib import Path
import unreal as u

HERE = Path(__file__).parent


def module(name):
    spec = importlib.util.spec_from_file_location(name, HERE / f"{name}.py")
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


os.environ["WEAR_PARTS"] = "1"
hero, wear = module("hero_lib"), module("import_wear")
L, E = u.MaterialEditingLibrary, u.EditorAssetLibrary
DEST = "/Game/MetaHumans/People/Turned"
COMMON = "/Game/MetaHumans/People/Build/Common"
MP, SM = u.MaterialProperty, u.MaterialShadingModel

NOISE = """
struct FN {
 float h(float3 p){ p=frac(p*.3183099+.1); p*=17; return frac(p.x*p.y*p.z*(p.x+p.y+p.z)); }
 float v(float3 x){ float3 i=floor(x), f=x-i; f=f*f*(3-2*f);
  return lerp(lerp(lerp(h(i),h(i+float3(1,0,0)),f.x),lerp(h(i+float3(0,1,0)),h(i+float3(1,1,0)),f.x),f.y),
              lerp(lerp(h(i+float3(0,0,1)),h(i+float3(1,0,1)),f.x),lerp(h(i+float3(0,1,1)),h(i+1),f.x),f.y),f.z); }
 float f(float3 p){ return .55*v(p)+.28*v(p*2.13+7)+.17*v(p*4.31+3); }
} n;
float3 S=float3(Seed*3.7,Seed*1.9,Seed*5.3);
"""
# x: blood, y: raw flesh, z: how wet, w: how torn the cloth is
GORE = NOISE + """
float ragged=n.f(P*.55+S)-.5, fine=n.f(P*2.1+S)-.5;
float blood=0, raw=0, torn=0;
float3 m=P-Mouth.xyz;
if(Feed>0){
 // Round the lips, then down the chin and throat onto the chest in runs that thin out.
 float smear=n.f(P*float3(.9,.9,.45)+S)-.5;
 blood=smoothstep(1.1,.35,length((m-float3(ragged*4,0,-1.2))*float3(.22,.13,m.z>0?.40:.17))+smear*2.6+fine*1.1)*saturate(Feed*2);
 float down=max(-m.z,0), reach=8+46*Feed;
 float wide=2.6+down*.13+ragged*5;
 float runs=n.v(float3(P.x*1.15,P.y*.7,P.z*.09)+S);
 float bib=(1-smoothstep(wide*.55,wide,abs(m.x)))*step(m.z,1)*step(-13-down*.2,m.y);
 blood=max(blood,bib*smoothstep(down/reach,down/reach+.16,runs*.95+.12+fine*.3));
 // Hands that have been in it, up to the wrists and beyond.
 float arm=length(P.xz-float2(sign(P.x)*15,143));
 blood=max(blood,smoothstep(42,58,arm+ragged*26)*step(80,P.z)*step(20,abs(P.x))*smoothstep(.5,.66,n.f(P*float3(.5,.5,.5)+S)+Feed*.22));
}
float4 H[5]={Hit0,Hit1,Hit2,Hit3,Bite};
for(int k=0;k<5;++k){
 float w=max(H[k].w,.01); float3 d=P-H[k].xyz; float r=length(d)/w;
 if(r>5) continue;
 r+=ragged*.7+fine*.3;
 raw=max(raw,1-smoothstep(.30,.42,r));
 torn=max(torn,1-smoothstep(.46,.52,r+fine*.4));
 blood=max(blood,1-smoothstep(.75,1.15,r));
 float drop=-d.z/w; float lane=n.v(float3(P.x*1.3,P.y*1.3,P.z*.07)+S);
 blood=max(blood,step(0,drop)*(1-smoothstep(.45,.75,length(d.xy)/w+ragged*.5))*smoothstep(drop/4.2,drop/4.2+.15,lane));
}
float spat=n.f(P*.30+S*2)*.76+n.v(P*2.2+S)*.24;
blood=max(blood,smoothstep(.70-.17*Blood,.75-.17*Blood,spat)*saturate(Blood*3));
blood=saturate(blood);
return float4(blood,raw,saturate(n.f(P*.4+S+9)*1.7-.35),torn);
"""
STAIN = "float3 dry=float3(.017,.0048,.0032), wet=float3(.040,.0024,.0020);\n"

DEFAULTS = {"Hit0": (0, 0, -1000, 1), "Hit1": (0, 0, -1000, 1), "Hit2": (0, 0, -1000, 1), "Hit3": (0, 0, -1000, 1), "Bite": (0, 0, -1000, 1)}


def start(name, shading, **props):
    path = f"{DEST}/{name}"
    m = u.load_asset(path) if E.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(name, DEST, u.Material, u.MaterialFactoryNew())
    L.delete_all_material_expressions(m)
    m.set_editor_property("shading_model", shading)
    m.set_editor_property("used_with_skeletal_mesh", True)
    for k, v in props.items():
        m.set_editor_property(k, v)
    return m, hero.Graph(m)


def rest(g):
    inter = g.node(u.MaterialExpressionVertexInterpolator)
    assert L.connect_material_expressions(g.node(u.MaterialExpressionPreSkinnedPosition), "", inter, "")
    return inter


def vector4(g, name, v):
    e = g.node(u.MaterialExpressionVectorParameter, -1400, parameter_name=name, default_value=u.LinearColor(*v))
    return (e, "RGBA")


def gore(g, P):
    ins = {k: vector4(g, k, v) for k, v in DEFAULTS.items()}
    return g.custom("Gore", GORE, hero.F4, P=P, Mouth=vector4(g, "Mouth", (0, 12, 160, 0)), Seed=g.scalar("Seed", 1), Feed=g.scalar("Feed", .5),
                    Blood=g.scalar("Blood", .3), **ins)


def finish(m, g, **links):
    for prop, src in links.items():
        e, pin = src if isinstance(src, tuple) else (src, "")
        assert L.connect_material_property(e, pin, getattr(MP, prop)), prop
    L.recompile_material(m)
    assert E.save_loaded_asset(m, False)
    u.log(f"TURNED made {m.get_path_name()}")


def skin():
    m, g = start("M_TurnedSkin", SM.MSM_SUBSURFACE_PROFILE)
    prof = next((u.load_asset(a) for a in E.list_assets(COMMON, True) if "ssp" in a.lower() and "skin" in a.lower()), None)
    if prof and isinstance(prof, u.SubsurfaceProfile):
        m.set_editor_property("subsurface_profile", prof)
    u.log(f"TURNED profile {prof}")
    base = "/Game/MetaHumans/People/Build/Celeste/Celeste/Body/Baked/"
    ST = u.MaterialSamplerType
    tex = lambda n, a, s: g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name=n, texture=u.load_asset(base + a), sampler_type=s)
    col = tex("Color", "T_Body_BC_VT", ST.SAMPLERTYPE_VIRTUAL_COLOR)
    nrm = tex("Normal", "T_Body_N_VT", ST.SAMPLERTYPE_VIRTUAL_NORMAL)
    srm = tex("Masks", "T_Body_SRMF_VT", ST.SAMPLERTYPE_VIRTUAL_MASKS)
    P = rest(g)
    G = gore(g, P)
    seed = g.scalar("Seed", 1)
    out = g.custom("Dead skin", NOISE + STAIN + """
float3 c=C; float lum=dot(c,float3(.3,.59,.11));
// The blood has left the surface and settled: grey-green above, blotched purple where it pools.
lum/=1+1.15*lum;                                     // no light left under it
float3 grey=lum*float3(.95,1.0,.86);
c=lerp(c,grey,Pallor*.82)*lerp(1,1.08,Pallor);
float pool=smoothstep(.44,.72,n.f(P*.16+S))*Pallor;
c=lerp(c,c*float3(.66,.47,.58),pool*.75);
c*=lerp(1,.72,smoothstep(.5,.75,n.f(P*.9+S+4))*Pallor*.7);                            // mottling
// Veins: thin dark lines where two noises agree, thickest at the throat, temples and wrists.
float3 q=P*.36+(n.f(P*.5+S)-.5)*2.2;
float a=abs(n.v(q+S)-.5), b=abs(n.v(q*2.2+S+5)-.5);
float vein=max(1-smoothstep(.012,.05,a),.65*(1-smoothstep(.015,.055,b)));
float3 up=P-Mouth.xyz;
float where=saturate(.35+.9*exp(-dot(up*float3(.05,.05,.07)-float3(0,0,-.7),up*float3(.05,.05,.07)-float3(0,0,-.7)))+.5*smoothstep(35,48,abs(P.x)));
c=lerp(c,c*float3(.24,.17,.33),vein*Veins*saturate(where*1.35));
// The eyes sit in bruised hollows.
float eye=min(length((P-EyeL.xyz)*float3(1,.8,1.15)),length((P-EyeR.xyz)*float3(1,.8,1.15)));
c*=lerp(1,float3(.26,.15,.19),(1-smoothstep(1.3,3.9,eye+n.f(P+S)*.8))*Hollow);
c=lerp(c,float3(.055,.043,.032),saturate(n.f(P*.23+S+2)*1.9-.75+.25*n.f(P*3+S))*Grime);
c*=Char;
// Torn flesh, then blood over everything, darker where it has dried.
float3 meat=lerp(float3(.17,.017,.012),float3(.05,.004,.004),n.f(P*2.6+S));
meat=lerp(meat,float3(.33,.22,.13),smoothstep(.62,.72,n.v(P*3.3+S))*.5);
c=lerp(c,meat,G.y);
float3 stain=lerp(dry,wet,G.z);
float cover=saturate(G.x*(.15+1.25*n.f(P*1.4+S)));
return lerp(c,lerp(c*float3(.35,.05,.04),stain,smoothstep(.2,.75,cover)),saturate(cover*1.5)*(1-.45*G.y));
""", hero.F3, C=(col, "RGB"), P=P, G=G, Seed=seed, Mouth=vector4(g, "Mouth", (0, 12, 160, 0)), Pallor=g.scalar("Pallor", .7), Veins=g.scalar("Veins", .7),
                   Hollow=g.scalar("Hollow", .85), Grime=g.scalar("Grime", .4), Char=g.scalar("Char", 1.0),
                   EyeL=vector4(g, "EyeL", (3.1, 9.4, 166.7, 0)), EyeR=vector4(g, "EyeR", (-3.1, 9.4, 166.7, 0)))
    rough = g.custom("Damp skin", "return lerp(lerp(saturate(R*.92+.04),.62,G.x*(1-G.z)),lerp(.30,.2,G.y),saturate(max(G.x*G.z,G.y)));", hero.F1, R=(srm, "G"), G=G)
    finish(m, g, MP_BASE_COLOR=out, MP_NORMAL=(nrm, "RGB"), MP_ROUGHNESS=rough, MP_SPECULAR=g.scalar("Specular", .42), MP_OPACITY=g.scalar("Flesh", .8))


def eye():
    """No texture: the ball is drawn by distance from the axis of the eye, so it fits every face."""
    m, g = start("M_TurnedEye", SM.MSM_DEFAULT_LIT)
    P = rest(g)
    c = g.custom("Clouded eye", NOISE + """
float side=P.x>0?1:-1;
float3 d=P-(side>0?EyeL.xyz:EyeR.xyz);
float r=length(d.xz); float ang=atan2(d.z,d.x);
float3 white=lerp(float3(.17,.145,.10),float3(.13,.062,.042),saturate(r*.9-.35));
float t=abs(n.v(float3(ang*3.1,r*3.2,side)+S)-.5)+.35*abs(n.v(float3(ang*8,r*6,side)+S)-.5);
white=lerp(white,float3(.24,.015,.01),(1-smoothstep(.015,.075,t))*smoothstep(.5,1.,r)*.95);
float fibre=n.v(float3(ang*9,r*4,2)+S);
float3 iris=lerp(float3(.13,.155,.15),float3(.23,.26,.235),fibre);
iris=lerp(iris,Glow.rgb,.35);
iris*=lerp(1,.38,smoothstep(.40,.60,r));                       // a dark ring survives the film
iris=lerp(float3(.035,.042,.042),iris,smoothstep(.10,.27,r));   // the pupil, seen through milk
float3 c=lerp(iris,white,smoothstep(.57,.64,r));
return c*.62;
""", hero.F3, P=P, Seed=g.scalar("Seed", 1), Glow=vector4(g, "Iris", (.2, .22, .19, 1)),
                 EyeL=vector4(g, "EyeL", (3.1, 9.4, 166.7, 0)), EyeR=vector4(g, "EyeR", (-3.1, 9.4, 166.7, 0)))
    finish(m, g, MP_BASE_COLOR=c, MP_ROUGHNESS=g.scalar("Rough", .09), MP_SPECULAR=g.scalar("Specular", .55))


def cloth(name, shirt, torn=False):
    m, g = start(name, SM.MSM_CLOTH, tangent_space_normal=False, two_sided=torn, blend_mode=u.BlendMode.BLEND_MASKED if torn else u.BlendMode.BLEND_OPAQUE)
    P, N = rest(g), g.node(u.MaterialExpressionVertexNormalWS)
    if shirt:       # no cut of ours underneath: take the cloth's own coordinates from the resting body
        uv0, uv1, uv2 = (g.custom(n, f"return {c};", u.CustomMaterialOutputType.CMOT_FLOAT2, P=P) for n, c in (("a", "P.xz"), ("b", "float2(P.y,9)"), ("c", "float2(99,99)")))
        v, al = g.custom("v", "return float3(1,0,.35);", hero.F3, P=P), g.scalar("Whole", .5)
    else:
        uv0, uv1, uv2 = (g.node(u.MaterialExpressionTextureCoordinate, coordinate_index=k) for k in range(3))
        v = g.node(u.MaterialExpressionVertexColor)
        al = (v, "A")
    kind = g.scalar("Kind", 2 if shirt else 0)
    fab = g.custom("Fabric", wear.FABRIC, hero.F3, UV0=uv0, UV1=uv1, UV2=uv2, V=v, Kind=kind)
    cut = g.scalar("Cut", 0)
    page = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Prints", texture=wear.prints(), sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    L.connect_material_expressions(g.custom("On the chest", wear.PRINT, u.CustomMaterialOutputType.CMOT_FLOAT2, UV0=uv0, UV2=uv2, A=al, Cut=cut, Print=g.scalar("Print", 0)), "", page, "UVs")
    dye = g.custom("Dye", wear.DYE, hero.F4, UV0=uv0, UV1=uv1, UV2=uv2, V=v, A=al, Cut=cut, Ink=(page, "R"), Tint=vector4(g, "Tint", (.05, .08, .15, 1)),
                   Pattern=g.scalar("Pattern", 0), Size=g.scalar("Size", 1), Marl=g.scalar("Marl", 0), ThreadOn=g.scalar("ThreadOn", 1), Dye2=vector4(g, "Dye2", (.2, .03, .02, 1)),
                   Dye3=vector4(g, "Dye3", (.2, .18, .13, 1)), Button=vector4(g, "Button", (.12, .11, .09, 1)), Thread=vector4(g, "Thread", (.42, .22, .07, 1)))
    G = gore(g, P)
    seed = g.scalar("Seed", 1)
    # Rips: long ones where it caught on something, round ones where somebody took hold; the edge is left in threads.
    keep = g.custom("Rips", NOISE + """
float t=n.f(P*float3(.10,.10,.19)+S*1.3)*.75+n.f(P*.55+S)*.25;
float fray=(n.v(float3(P.x*9,P.y*9,P.z*1.4))-.5)*.05+(n.v(P*4)-.5)*.03;
float hole=smoothstep(-.012,.012,t+fray-(.76-.17*Tear));
return max(hole,smoothstep(.25,.75,G.w));
""", hero.F1, P=P, G=G, Seed=seed, Tear=g.scalar("Tear", .5))
    col = g.custom("Worn for weeks", NOISE + STAIN + """
float3 c=lerp(Tint.rgb,Pale.rgb,Kind<.5?V.y*.75:0); c=lerp(c*F.y*lerp(.22,1.12,V.x),Thread.rgb,F.z*.8);
float dirt=saturate(n.f(P*.11+S)*2.2-.72+.7*(n.f(P*1.3+S)-.5)+.8*smoothstep(55,3,P.z)+.35*smoothstep(.55,.7,n.f(P*.4+S+6)));
c=lerp(c*lerp(1,.62,Grime),float3(.034,.026,.019),dirt*saturate(Grime*1.25))*Char;
float cover=saturate(G.x*(.6+.6*n.f(P*1.1+S)));
// Through a rip: skin with a dark line of shadow under the edge, or the wound that made it.
float3 bare=Skin.rgb*lerp(1,.55,smoothstep(.45,.7,n.f(P*.5+S+4)));
bare=lerp(bare,float3(.034,.026,.019),dirt*.5);
bare=lerp(bare,lerp(float3(.085,.009,.007),float3(.03,.003,.003),n.f(P*2.6+S)),smoothstep(.3,.7,G.y));
c=lerp(c,float3(.008,.007,.006),smoothstep(0,.35,Rip)*.9);
c=lerp(c,bare,smoothstep(.55,.8,Rip));
return lerp(c,lerp(c*float3(.4,.06,.05),lerp(dry,wet*.8,G.z)*lerp(F.y,1,Rip),smoothstep(.15,.7,cover)),saturate(cover*1.35)*(1-.6*G.y));
""", hero.F3, P=P, F=fab, V=v, G=G, Seed=seed, Kind=kind, Tint=dye, Pale=vector4(g, "Pale", (.2, .26, .36, 1)),
                   Thread=vector4(g, "Thread", (.42, .22, .07, 1)), Grime=g.scalar("Grime", .5), Char=g.scalar("Char", 1.0), Rip=keep, Skin=vector4(g, "Bare", (.16, .12, .09, 1)))
    # The cloth hangs in creases, pulled across at the joints, and a rip stands a little proud of the skin.
    H = g.custom("h", NOISE + """
float3 q=P+(n.f(P*.09+S)-.5)*14;
float f=1-abs(n.v(q*float3(.13,.13,.26)+S)*2-1), k=1-abs(n.v(q*float3(.30,.30,.17)+S+8)*2-1);
return (F.x+D.w)*(1-Rip)+Crease*(f*f*.85+k*k*.35)-.16*Rip;
""", hero.F1, F=fab, D=dye, P=P, Seed=seed, Rip=keep, Crease=g.scalar("Crease", 1.))
    bump = g.custom("Bump", wear.BUMP, hero.F3, Pw=g.node(u.MaterialExpressionWorldPosition), N=N, H=H, Gain=g.scalar("Gain", .8))
    rough = g.custom("Soaked", "return lerp(R,.38,G.x*G.z*.8);", hero.F1, R=g.scalar("Rough", .88), G=G)
    fuzz = g.custom("Fuzz", "return Tint.rgb*1.3*(1-G.x)+.01;", hero.F3, Tint=dye, G=G)
    ao = g.custom("ao", "return lerp(.45,1,V.x);", hero.F1, V=v)
    soft = g.custom("soft", "return K*(1-G.x);", hero.F1, K=g.scalar("Cloth", .35), G=G)
    more = {}
    if torn:
        # Cloth that is really gone, where there is skin below it: a sleeve or a trouser leg ripped off, ragged, hanging in
        # threads, and holes below the elbow and the knee. Off: how far down each is left, for the left and the right.
        more["MP_OPACITY_MASK"] = g.custom("Gone", NOISE + """
bool leg=Cut>.5&&Cut<1.5, arm=A<.25; if(!leg&&!arm) return 1;
float down=arm?UV2.y:100-P.z; float end=arm?(P.x>0?Off.x:Off.y):(P.x>0?Off.z:Off.w); float first=arm?28:56;
float a=arm?UV2.x:atan2(P.x-sign(P.x)*9,P.y)*7;
float rag=(n.f(float3(a*.16,down*.05,P.x>0?2:9)+S)-.5)*17+(n.v(float3(a*1.7,down*.12,4)+S)-.5)*3.2;
float thread=pow(n.v(float3(a*7,3,down*.05)+S),7)*9;
if(down>max(end+rag,first)+thread) return 0;
float hole=smoothstep(first,first+4,down)*step(.62,Rip); float strand=step(.76,n.v(float3(a*.5,1,down*4.2)+S));
return hole>.5&&strand<.5?0:1;
""", hero.F1, P=P, UV2=uv2, A=al, Cut=cut, Rip=keep, Seed=seed, Off=vector4(g, "Off", (999, 999, 999, 999)))
        col = g.custom("Inside", "return c*(F>0?1:.3);", hero.F3, c=col, F=g.node(u.MaterialExpressionTwoSidedSign))
    finish(m, g, **more, MP_BASE_COLOR=col, MP_NORMAL=bump, MP_ROUGHNESS=rough, MP_SPECULAR=g.scalar("Specular", .25),
           MP_SUBSURFACE_COLOR=fuzz, MP_CUSTOM_DATA0=soft, MP_AMBIENT_OCCLUSION=ao)


skin()
eye()
cloth("M_TurnedWear", False)
cloth("M_TurnedShirt", True)
cloth("M_TurnedTorn", False, True)
u.log("TURNED complete")
