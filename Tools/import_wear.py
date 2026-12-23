"""Editor half of people_wear.py. WEAR=dump writes the bodies out; WEAR=build skins the garments and makes M_Wear."""
import array
import os
import unreal as u

OUT = u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()) + "Cloth/"
os.makedirs(OUT, exist_ok=True)
WHO = [w for w in os.environ.get("WEAR_WHO", "Celeste,Mateo").split(",") if w]
ROOT = "/Game/MetaHumans/People"
AU = u.GeometryScript_AssetUtils
SLOTS = ["Denim", "Knit", "Canvas", "Rubber", "Lace", "Sock", "Tee", "Hoodie", "Coat", "Flannel", "Jacket", "Chino", "Cargo"]
SET = os.environ.get("WEAR_SET", "")                         # "B" builds everybody's second outfit


def first(r, kind):
    return next(x for x in r if isinstance(x, kind)) if isinstance(r, tuple) else r


def mesh_of(asset, last=False):
    d, lod = u.DynamicMesh(), u.GeometryScriptMeshReadLOD()
    if last:
        lod.set_editor_property("lod_type", u.GeometryScriptLODType.RENDER_DATA)
        lod.set_editor_property("lod_index", u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem).get_lod_count(asset) - 1)
    AU.copy_mesh_from_skeletal_mesh(asset, d, u.GeometryScriptCopyMeshFromAssetOptions(), lod)
    return d


def dump():
    Q, LL = u.GeometryScript_MeshQueries, u.GeometryScript_List
    for who in WHO:
        base = f"{ROOT}/Build/{who}/{who}/"
        for tag, path in ("body", f"Body/SKM_{who}_BodyMesh"), ("outfit", f"Clothing/{who}_Outfits"):
            asset = u.load_asset(base + path)
            d = mesh_of(asset)
            v = LL.convert_vector_list_to_array(first(Q.get_all_vertex_positions(d, False), u.GeometryScriptVectorList))
            t = LL.convert_triangle_list_to_array(first(Q.get_all_triangle_indices(d, False), u.GeometryScriptTriangleList))
            ids = LL.convert_index_list_to_array(first(u.GeometryScript_Materials.get_all_triangle_material_i_ds(d), u.GeometryScriptIndexList))
            shorts = [str(m.material_slot_name).lower().endswith("short") for m in asset.materials]
            array.array("d", [c for p in v for c in (p.x, p.y, p.z)]).tofile(open(OUT + f"{who}_{tag}_v.bin", "wb"))
            array.array("i", [c for q in t for c in (q.x, q.y, q.z)]).tofile(open(OUT + f"{who}_{tag}_t.bin", "wb"))
            array.array("i", [int(shorts[i]) if i < len(shorts) else 0 for i in ids]).tofile(open(OUT + f"{who}_{tag}_m.bin", "wb"))
            u.log(f"WEAR dumped {who} {tag}: {len(v)} vertices, slots {sorted(set(ids))}")


# Height of the cloth in cm from the rest-pose position carried in the UVs; the shader turns it into a bump.
FABRIC = """
float2 P=UV0, Q=float2(UV1.x,UV0.y);
float side=saturate(V.z*1.6-.3);
float w=length(fwidth(P))+length(fwidth(UV1.x));
float h=0, tone=1;
for(int k=0;k<2;++k){
 float2 p=k?Q:P; float a=k?side:1-side; float hh=0, tt=1;
 if(Kind<.5){ float s=frac((p.x+p.y)*9.); hh=abs(s-.5)*.03; tt=lerp(.72,1.25,smoothstep(.15,.5,abs(s-.5))); tt*=1.12;                     // twill
   tt*=.9+.2*frac(sin(floor(p.x*14.)*12.99)*4375.5); }
 else if(Kind<1.5){ float rib=V.y; float g=lerp(3.6,2.2,rib); float x=p.x*g; float c=abs(frac(x)-.5)*2;
   float yy=p.y*g*1.15+(1-rib)*abs(frac(x)-.5)*1.1; float st=abs(frac(yy)-.5)*2;
   hh=lerp((1-c*c)*(.45+.55*(1-st*st))*.09,(1-c*c*c)*.13,rib); tt=.55+.55*saturate(hh/.08); }                                       // knit, ribbed at the edges
 else if(Kind<2.5){ float2 f=abs(frac(p*11.)-.5)*2; float o=step(.5,frac((floor(p.x*11.)+floor(p.y*11.))*.5)); hh=(1-lerp(f.x*f.x,f.y*f.y,o))*.018; tt=.82+.24*hh/.018; }  // canvas
 else if(Kind<3.5){ float2 q=float2(UV0.x,UV1.x); float z=abs(frac(q.x*.42)-.5)*2; float g=abs(frac(q.y*1.7+z*.8)-.5)*2;     // herringbone tread
   float cut=smoothstep(.62,.72,g); hh=-.06*cut*V.y; tt=lerp(1,.62-.3*cut,V.y); }
 else { float s=frac((p.x*.6+p.y)*7.); hh=(1-abs(s-.5)*2)*.03; tt=.85+.2*hh/.03; }                                               // braid, sock
 h+=a*hh; tone+=a*(tt-1); }
float period=Kind<.5?.11:Kind<1.5?.28:Kind<2.5?.09:Kind<3.5?.6:.14;
float fade=saturate(1.5-1.1*w/period);
// Yarn is never even: slubs along the thread that survive when the weave itself is too fine to see.
float2 s0=float2(lerp(P.x,Q.x,side),P.y); float slub=1;
if(Kind<2.5) for(int o=0;o<3;++o){ float2 c=s0*float2(5.,.7)*(Kind<.5?1:.8)*pow(2.1,o); float2 i=floor(c),f=c-i; f=f*f*(3-2*f);
 float4 r=frac(sin(float4(dot(i,float2(12.99,78.2)),dot(i+float2(1,0),float2(12.99,78.2)),dot(i+float2(0,1),float2(12.99,78.2)),dot(i+1,float2(12.99,78.2))))*43758.5);
 slub+=(lerp(lerp(r.x,r.y,f.x),lerp(r.z,r.w,f.x),f.y)-.5)*(Kind<.5?.34:.16)*saturate(1.5-w*4*pow(2.1,o)); }
// Jeans are sewn: a felled seam down each side with two rows of thread, and patch pockets on the seat.
float sew=0;
if(Kind<.5){ float aa=max(w*.6,.03);
 float s1=UV1.y, on=smoothstep(.35,.6,V.z); float dash=step(.3,frac(P.y*3.2));
 float rows=max(1-smoothstep(.05,.05+aa,abs(abs(s1)-.3)),0)*on*dash;
 h+=.10*on*(1-smoothstep(.42,.52,abs(s1)));
 float2 e=abs(UV2-float2(0,0))-float2(5.6,6.4); e.y+=UV2.y<0?.9*(1-abs(UV2.x)/5.6)*-1:0; float box=max(e.x,e.y);
 float pk=UV2.x>50?0:1; rows=max(rows,pk*step(.3,frac((e.x>e.y?P.y:P.x)*3.2))*(1-smoothstep(.05,.05+aa,abs(abs(box+.45)-.16))));
 h+=.09*pk*(1-smoothstep(-.06,.06,box));
 sew=rows*saturate(1.3-w*2.2); tone=tone; }
return float3(h*fade+(Kind<.5?0:0),lerp(1,tone,fade)*slub,sew);
"""
# The dye: what is woven, knitted or printed into the cloth, and how it is put together. rgb and a height in cm.
# C is the place on the cloth: round the body or the sleeve, and down from the neck. A: 0 sleeve, .5 back, 1 front.
DYE = """
struct FD {
 float h(float2 p){ return frac(sin(dot(p,float2(12.99,78.23)))*43758.5); }
 float v(float2 x){ float2 i=floor(x),f=x-i; f=f*f*(3-2*f); return lerp(lerp(h(i),h(i+float2(1,0)),f.x),lerp(h(i+float2(0,1)),h(i+1),f.x),f.y); }
 float band(float x,float a,float b,float w){ return smoothstep(a-w,a+w,x)*(1-smoothstep(b-w,b+w,x)); }
 float3 sett(float x,float3 a,float3 b,float3 c,float w){ float f=frac(x); float3 r=lerp(a,b,band(f,.06,.44,w)); r=lerp(r,a*.45,band(f,.20,.30,w));
  return lerp(r,c,max(band(f,.70,.735,w),band(f,.79,.80,w))); }
 float line1(float d,float r,float w){ return 1-smoothstep(r-w*.5,r+w,abs(d)); }
} f;
float2 C=UV2; bool legs=Cut>.5&&Cut<1.5;
float3 c=Tint.rgb, b=Dye2.rgb, e=Dye3.rgb; float h=0;
float aw=max(length(fwidth(legs?UV0:C)),.01);
bool body=A>.25, front=A>.75;
if(legs){ float side=saturate(V.z*1.6-.3); C=float2(side>.5?UV1.x:UV0.x,UV0.y); }
int k=(int)round(Pattern);
if(k==1){ float2 q=C/(9.5*Size); float w=aw/(9.5*Size)+.004; float3 x=f.sett(q.x,c,b,e,w), y=f.sett(q.y+.37,c,b,e,w);
 float tw=lerp(.5,step(.5,frac((C.x+C.y)*7)),saturate(1.2-aw*9)); c=lerp(x,y,lerp(.5,tw,.7)); }                                          // tartan, woven
else if(k==2){ float q=C.y/(4.2*Size); float w=aw/(4.2*Size)+.01; c=lerp(c,b,f.band(frac(q),.1,.45,w)); }                              // hoops
else if(k==3){ float2 q=C/float2(9,13); float2 i=floor(q), g=abs(frac(q)-.5)*2; float w=aw/7+.02; float d=g.x+g.y; float in1=1-smoothstep(1-w,1+w,d);
 float3 p=lerp(c,b,in1*step(.5,frac(i.x*.5+.25))); float l=abs(abs(frac(q.x+.5)-.5)*2+abs(frac(q.y+.5)-.5)*2-1);
 c=lerp(p,e,(1-smoothstep(.03,.03+w,l))*step(.35,frac(C.y*.9))*.9); }                                                                   // argyle
else if(k==4){ c=lerp(c,b,Ink*(front?1:0)*smoothstep(.22,.42,f.v(C*2.6)*.6+f.v(C*7)*.4)); }                                             // a print, cracked by washing
else if(k==5){ c=lerp(b,c,step(.25,A)); }                                                                                                // sleeves of another colour
else if(k==6){ float2 q=C*float2(1.1,2.2); float z=frac(C.y*.55+abs(frac(C.x*.32)-.5)*1.6); c*=lerp(1,lerp(.62,1.25,step(.5,z)),saturate(1.3-aw*3)); c=lerp(c,b,.3*f.v(C*9)); }   // herringbone tweed
else if(k==7){ float w=aw+.05; c=lerp(c,b,f.band(C.y,17,29,w)); c=lerp(c,e,max(f.band(C.y,15.2,16.2,w),f.band(C.y,29.8,30.8,w))); }      // a band round the chest and arms
else if(k==8){ float2 q=C/float2(.62,.56); float2 i=floor(q); float y=i.y; float on=0; float x=abs(frac(i.x/12)-.5)*12; float fade=saturate(1.6-aw*1.6);
 if(y>16&&y<24) on=step(abs(x-abs(y-20)),.6); else if(y>26&&y<30) on=step(.5,frac((i.x+y)*.5)); else if(y>32&&y<44) on=max(step(abs(6-x-abs(y-38)),.6),step(x+abs(y-38),2.1));
 else if(y>46&&y<50) on=step(.5,frac((i.x+y)*.5)); c=lerp(c,lerp(e,b,step(31,y)*step(y,45)),lerp(.4*step(16,y)*step(y,50),on,fade)); }     // a knitted yoke
else if(k==9){ float x=frac(C.x*2.1)-.5; float s=saturate(1.4-aw*2.4); h+=s*.07*cos(x*6.283); c*=lerp(1,.72+.42*smoothstep(.45,.1,abs(x)),s); } // corduroy
else if(k==10){ float2 q=C*.085+float2(0,UV1.x*.03); float n1=f.v(q*1.5+3)*.65+f.v(q*3.6)*.35, n2=f.v(q*1.9+17)*.6+f.v(q*4.1+9)*.4; float w=.012;
 c=lerp(c,b,smoothstep(.55-w,.55+w,n1)); c=lerp(c,e,smoothstep(.62-w,.62+w,n2)); }                                                       // camouflage
c=lerp(c,c*(.6+.8*f.v(C*float2(26,9))),Marl*saturate(1.3-aw*7));
// Put together: 1 trousers, 2 buttons down the front, 3 a coat, 4 an open jacket over a tee, 5 a hood with cords.
float th=0, dk=0; float dash=step(.34,frac((legs?C.y:C.y+C.x)*2.6))*saturate(1.3-aw*2.2);
if(Cut>.5&&Cut<1.5){ if(UV2.x>99.5){ float2 q=float2(UV2.x-200,UV2.y); float w=aw+.02;
   float fly=q.x-2.4+pow(saturate((2.5-q.y)/7),2)*2.4; float on=step(-4.5,q.y);
   th+=f.line1(abs(fly)-.12,.05,w)*on*dash; dk+=f.line1(q.x,.07,w)*step(-5,q.y)*.8; h-=.05*f.line1(q.x,.2,w);
   float2 m=float2(abs(q.x),q.y); float hip=(m.x-7.5)*1.25+(m.y-6.)*.8; float in2=step(m.x,18)*step(0,m.y)*step(m.y,13);
   dk+=f.line1(hip,.10,w)*in2*.9; h+=.09*in2*smoothstep(.2,-.2,hip); th+=f.line1(abs(hip+.55)-.14,.05,w)*in2*dash; } }
if(Cut>1.5&&front){ float x=UV0.x; float w=aw+.02;
 if(Cut<2.5){ th+=f.line1(abs(x)-1.35,.05,w)*dash; dk+=f.line1(x-1.6,.09,w)*.8; float2 q=float2(x,(frac((C.y-3)/8.6)-.5)*8.6); float r=length(q);
   float bt=1-smoothstep(.52,.52+w,r); c=lerp(c,Button.rgb*(r>.4?.7:1),bt); h+=.12*bt; dk+=.6*f.line1(r-.62,.08,w); dk+=.8*bt*step(length(abs(q)-.13),.075);
   float2 p=abs(float2(x-8.4,C.y-23.))-float2(5,5.6); float d=max(p.x,p.y); dk+=f.line1(d,.08,w)*.7; th+=f.line1(d+.35,.05,w)*dash;
   dk+=f.line1(C.y-20.2-.9*(1-abs(x-8.4)/5),.07,w)*step(d,0)*.6; }
 else if(Cut<3.5){ dk+=f.line1(x+5.6,.12,w)*.9; float2 q=float2(x+3.2,(frac((C.y-9)/13)-.5)*13); float r=length(q); float bt=(1-smoothstep(1.05,1.05+w,r))*step(5,C.y)*step(C.y,62);
   c=lerp(c,Button.rgb*(r>.8?.6:1),bt); h+=.2*bt; dk+=bt*step(length(abs(q)-.2),.13); dk+=.6*f.line1(r-1.2,.14,w)*step(5,C.y)*step(C.y,62);
   float2 p=abs(float2(abs(x)-11,C.y-54))-float2(6.5,2.4); float d=max(p.x,p.y); dk+=f.line1(d,.1,w)*.8; th+=f.line1(d+.4,.05,w)*dash*.6; }
 else if(Cut<4.5){ float o=UV1.y; float in3=1-smoothstep(-.06,.06+w,o); float3 under=Dye3.rgb; under=lerp(under,Button.rgb,Ink*.8*in3);
   float zip=f.line1(o-.35,.32,w)*step(.45,frac(C.y*2.4)); c=lerp(c,float3(.22,.2,.17),zip*.8); h+=.05*zip; dk+=f.line1(o-1.1,.08,w)*.7; dk+=.75*smoothstep(-1.6,0,o)*in3;
   c=lerp(c,under,in3); float2 p=float2(abs(x)-12.5,C.y-41); float s2=p.x*.35+p.y*.2; dk+=f.line1(p.x*.93+p.y*.36,.14,w)*step(abs(p.y),6.5); }
 else { float2 q=float2(abs(x)-3.2-.4*sin(C.y*.35+step(0,x)*2),C.y); float on=step(2,C.y)*step(C.y,x>0?25:19); float cd=f.line1(q.x,.24,w)*on; c=lerp(c,float3(.5,.48,.44),cd); h+=.16*cd; dk+=.5*f.line1(q.x-.32,.12,w)*on*(1-cd); } }
if(Cut>1.5){ float arm=body?0:1; dk+=.75*f.line1(C.y-15.8,.12,aw+.03)*arm; th+=f.line1(C.y-16.6,.05,aw+.02)*dash*arm*.7; }
c=lerp(c,Thread.rgb,saturate(th)*ThreadOn*.8); c*=1-.72*saturate(dk); h-=.05*saturate(dk);
return float4(c,h);
"""
# Where on the page of prints this point falls; a corner without ink when it is not on the chest.
PRINT = """
float2 q=float2(UV0.x/(Cut>3.5&&Cut<4.5?15.:26.)+.5,(UV2.y-(Cut>4.5?16.:13.))/(Cut>3.5&&Cut<4.5?15.:26.));
if(A<.75||any(q<.01)||any(q>.99)) q=.002;
float2 cell=float2(fmod(Print,4),floor(Print/4)); return (cell+q)/float2(4,2);
"""
BUMP = """
float3 dx=ddx(Pw), dy=ddy(Pw); float3 r1=cross(dy,N), r2=cross(N,dx); float det=dot(dx,r1);
float3 g=sign(det)*(ddx(H)*r1+ddy(H)*r2);
return normalize(max(abs(det),1e-6)*N-g*Gain);
"""


def prints():
    """Saved/Cloth/prints.png, drawn by Tools/wear_prints.py."""
    path = ROOT + "/Wear/T_Prints"
    if not os.environ.get("WEAR_KEEP") and not os.environ.get("WEAR_PARTS"):
        task = u.AssetImportTask()
        for k, v in dict(filename=OUT + "prints.png", destination_path=ROOT + "/Wear", destination_name="T_Prints", automated=True, replace_existing=True, save=False).items():
            task.set_editor_property(k, v)
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        t = u.load_asset(path)
        t.set_editor_property("srgb", False)
        t.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_MASKS)
        u.EditorAssetLibrary.save_loaded_asset(t)
    return u.load_asset(path)


def material():
    L = u.MaterialEditingLibrary
    path = ROOT + "/Wear/M_Wear"
    if u.EditorAssetLibrary.does_asset_exist(path):
        m = u.load_asset(path)
        L.delete_all_material_expressions(m)
    else:
        m = u.AssetToolsHelpers.get_asset_tools().create_asset("M_Wear", ROOT + "/Wear", u.Material, u.MaterialFactoryNew())
    m.set_editor_property("tangent_space_normal", False)
    m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_CLOTH)
    m.set_editor_property("used_with_skeletal_mesh", True)
    E = lambda c: L.create_material_expression(m, c)

    def scalar(name, v):
        e = E(u.MaterialExpressionScalarParameter); e.set_editor_property("parameter_name", name); e.set_editor_property("default_value", v); return e

    def vector(name, v):
        e = E(u.MaterialExpressionVectorParameter); e.set_editor_property("parameter_name", name); e.set_editor_property("default_value", u.LinearColor(*v)); return e

    def custom(code, inputs, out):
        e = E(u.MaterialExpressionCustom)
        e.set_editor_property("code", code); e.set_editor_property("output_type", out)
        rows = []
        for n in inputs:
            i = u.CustomInput(); i.set_editor_property("input_name", n); rows.append(i)
        e.set_editor_property("inputs", rows)
        for n, (src, pin) in inputs.items():
            L.connect_material_expressions(src, pin, e, n)
        return e
    T = u.CustomMaterialOutputType
    uv0, uv1 = E(u.MaterialExpressionTextureCoordinate), E(u.MaterialExpressionTextureCoordinate)
    uv1.set_editor_property("coordinate_index", 1)
    uv2 = E(u.MaterialExpressionTextureCoordinate)
    uv2.set_editor_property("coordinate_index", 2)
    vc = E(u.MaterialExpressionVertexColor)
    kind, tint, pale = scalar("Kind", 0), vector("Tint", (.05, .08, .15, 1)), vector("Pale", (.2, .26, .36, 1))
    al = (vc, "A")
    cut = scalar("Cut", 0)
    pr = custom(PRINT, {"UV0": (uv0, ""), "UV2": (uv2, ""), "A": al, "Cut": (cut, ""), "Print": (scalar("Print", 0), "")}, T.CMOT_FLOAT2)
    page = E(u.MaterialExpressionTextureSampleParameter2D)
    page.set_editor_property("parameter_name", "Prints"); page.set_editor_property("texture", prints()); page.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    L.connect_material_expressions(pr, "", page, "UVs")
    dye = custom(DYE, {"UV0": (uv0, ""), "UV1": (uv1, ""), "UV2": (uv2, ""), "V": (vc, ""), "A": al, "Cut": (cut, ""), "Ink": (page, "R"), "Tint": (tint, ""),
                       "Pattern": (scalar("Pattern", 0), ""), "Size": (scalar("Size", 1), ""), "Marl": (scalar("Marl", 0), ""), "ThreadOn": (scalar("ThreadOn", 1), ""),
                       "Dye2": (vector("Dye2", (.3, .05, .03, 1)), ""), "Dye3": (vector("Dye3", (.4, .35, .25, 1)), ""), "Button": (vector("Button", (.3, .27, .22, 1)), ""),
                       "Thread": (vector("Thread", (.42, .22, .07, 1)), "")}, T.CMOT_FLOAT4)
    fab = custom(FABRIC, {"UV0": (uv0, ""), "UV1": (uv1, ""), "UV2": (uv2, ""), "V": (vc, ""), "Kind": (kind, "")}, T.CMOT_FLOAT3)
    pick = lambda pin: custom(f"return F.{pin};", {"F": (fab, "")}, T.CMOT_FLOAT1)
    tone, sew = pick("y"), pick("z")
    h = custom("return F.x+D.w;", {"F": (fab, ""), "D": (dye, "")}, T.CMOT_FLOAT1)
    col = custom("float3 c=lerp(Tint.rgb,Pale,Kind<.5?V.y*.75:0); return lerp(c*Tone*lerp(.22,1.12,V.x),Thread,Sew*.8);",
                 {"Tint": (dye, ""), "Pale": (pale, ""), "Kind": (kind, ""), "V": (vc, ""), "Tone": (tone, ""), "Sew": (sew, ""), "Thread": (vector("Thread", (.42, .22, .07, 1)), "")}, T.CMOT_FLOAT3)
    pw, vn = E(u.MaterialExpressionWorldPosition), E(u.MaterialExpressionVertexNormalWS)
    bump = custom(BUMP, {"Pw": (pw, ""), "N": (vn, ""), "H": (h, ""), "Gain": (scalar("Gain", .8), "")}, T.CMOT_FLOAT3)
    P = u.MaterialProperty
    L.connect_material_property(col, "", P.MP_BASE_COLOR)
    L.connect_material_property(bump, "", P.MP_NORMAL)
    L.connect_material_property(scalar("Rough", .88), "", P.MP_ROUGHNESS)
    L.connect_material_property(scalar("Specular", .25), "", P.MP_SPECULAR)
    ao = custom("return lerp(.45,1,V.x);", {"V": (vc, "")}, T.CMOT_FLOAT1)
    L.connect_material_property(ao, "", P.MP_AMBIENT_OCCLUSION)
    fuzz = custom("return Tint.rgb*1.6+.02;", {"Tint": (dye, "")}, T.CMOT_FLOAT3)
    L.connect_material_property(fuzz, "", P.MP_SUBSURFACE_COLOR)
    L.connect_material_property(scalar("Cloth", .35), "", P.MP_CUSTOM_DATA0)
    L.recompile_material(m)
    u.EditorAssetLibrary.save_loaded_asset(m)
    made = []
    look = {"Denim": (0, (.035, .055, .11), .9), "Knit": (1, (.42, .2, .035), .95), "Canvas": (2, (.03, .035, .045), .85),
            "Rubber": (3, (.62, .6, .55), .55), "Lace": (4, (.7, .68, .63), .9), "Sock": (4, (.5, .5, .5), .95),
            "Tee": (2, (.4, .4, .38), .92), "Hoodie": (2, (.12, .12, .13), .95), "Coat": (2, (.1, .09, .08), .9), "Flannel": (2, (.2, .03, .02), .95),
            "Jacket": (2, (.05, .06, .05), .75), "Chino": (2, (.2, .14, .08), .9), "Cargo": (2, (.09, .09, .06), .9)}
    cuts = {"Denim": 1, "Chino": 1, "Cargo": 1, "Flannel": 2, "Coat": 3, "Jacket": 4, "Hoodie": 5}
    for n in SLOTS:
        p = f"{ROOT}/Wear/MI_{n}"
        i = u.load_asset(p) if u.EditorAssetLibrary.does_asset_exist(p) else u.AssetToolsHelpers.get_asset_tools().create_asset(
            "MI_" + n, ROOT + "/Wear", u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
        L.set_material_instance_parent(i, m)
        k, c, r = look[n]
        L.set_material_instance_scalar_parameter_value(i, "Kind", k)
        L.set_material_instance_scalar_parameter_value(i, "Rough", r)
        L.set_material_instance_scalar_parameter_value(i, "Cut", cuts.get(n, 0))
        L.set_material_instance_scalar_parameter_value(i, "Cloth", 0 if n == "Rubber" else .35)
        L.set_material_instance_vector_parameter_value(i, "Tint", u.LinearColor(*c, 1))
        L.update_material_instance(i)
        u.EditorAssetLibrary.save_loaded_asset(i)
        made.append(i)
    return made


def build():
    # WEAR_KEEP=1 reads the finished materials, so several of these can run side by side on different people.
    mats = [u.load_asset(f"{ROOT}/Wear/MI_{n}") for n in SLOTS] if os.environ.get("WEAR_KEEP") else material()
    read = lambda who, tag, ty: (lambda a, p: (a.fromfile(open(p, "rb"), os.path.getsize(p) // a.itemsize), a)[1])(array.array(ty), OUT + f"{who}_wear{SET}_{tag}.bin")
    for who in WHO:
        base = f"{ROOT}/Build/{who}/{who}/"
        body, outfit = u.load_asset(base + f"Body/SKM_{who}_BodyMesh"), u.load_asset(base + f"Clothing/{who}_Outfits")
        v, n, c, t, m = read(who, "v", "d"), read(who, "n", "d"), read(who, "c", "d"), read(who, "t", "i"), read(who, "m", "i")
        d = u.DynamicMesh()
        used = sorted(set(m))
        for slot, k in enumerate(used):
            rows = [i for i in range(len(m)) if m[i] == k]
            at, order = {}, []
            tri = []
            for i in rows:
                q = []
                for j in t[3 * i:3 * i + 3]:
                    if j not in at:
                        at[j] = len(order); order.append(j)
                    q.append(at[j])
                tri.append(u.IntVector(q[0], q[2], q[1]))     # the engine winds the other way
            b = u.GeometryScriptSimpleMeshBuffers()
            b.set_editor_property("vertices", [u.Vector(*v[3 * j:3 * j + 3]) for j in order])
            b.set_editor_property("normals", [u.Vector(*n[3 * j:3 * j + 3]) for j in order])
            b.set_editor_property("uv0", [u.Vector2D(v[3 * j], v[3 * j + 2]) for j in order])
            b.set_editor_property("uv1", [u.Vector2D(v[3 * j + 1], c[6 * j + 2]) for j in order])
            b.set_editor_property("uv2", [u.Vector2D(c[6 * j + 3], c[6 * j + 4]) for j in order])
            b.set_editor_property("vertex_colors", [u.LinearColor(c[6 * j], c[6 * j + 1], abs(n[3 * j]), min(1., c[6 * j + 5])) for j in order])
            b.set_editor_property("triangles", tri)
            u.GeometryScript_MeshEdits.append_buffers_to_mesh(d, b, slot)
        # Weights come from the nearest skin or shirt: legs and feet from the body, hips and chest from the outfit.
        src = mesh_of(body)
        u.GeometryScript_MeshEdits.append_mesh(src, mesh_of(outfit), u.Transform())
        o = u.GeometryScriptTransferBoneWeightsOptions()
        o.set_editor_property("num_smoothing_iterations", 12)
        o.set_editor_property("smoothing_strength", .6)
        u.GeometryScript_BoneWeights.transfer_bone_weights_from_mesh(src, d, o)
        path = f"{ROOT}/Wear/SKM_{who}_Wear{SET}"
        if u.EditorAssetLibrary.does_asset_exist(path):
            u.EditorAssetLibrary.delete_asset(path)          # made by this script, made again below
        opt = u.GeometryScriptCreateNewSkeletalMeshAssetOptions()
        opt.set_editor_property("materials", {SLOTS[k]: mats[k] for k in used})
        opt.set_editor_property("use_mesh_bone_proportions", True)      # the wearer's own bones, not the shared skeleton's
        opt.set_editor_property("enable_recompute_normals", False)
        opt.set_editor_property("enable_recompute_tangents", True)
        r = u.GeometryScript_NewAssetUtils.create_new_skeletal_mesh_asset_from_mesh(d, body.skeleton, path, opt)
        sk = first(r, u.SkeletalMesh)
        S = u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem)
        s = S.get_lod_build_settings(sk, 0)
        s.set_editor_property("use_full_precision_u_vs", True)
        s.set_editor_property("recompute_normals", False)
        S.set_lod_build_settings(sk, 0, s)
        # Fewer triangles with distance. The engine's own reducer ties them to the wrong bones, so each is cut here.
        far = u.GeometryScriptCopyMeshToAssetOptions()
        far.set_editor_property("enable_recompute_normals", False)
        far.set_editor_property("enable_recompute_tangents", True)
        thin = u.GeometryScriptSimplifyMeshOptions()
        full = d.get_triangle_count()
        # A body far away has lost its twist and corrective bones, and cloth tied to those stands still while the legs walk on.
        # So the far clothes hang on the few bones that the farthest body still has.
        plain = mesh_of(body, True)
        u.GeometryScript_MeshEdits.append_mesh(plain, mesh_of(outfit, True), u.Transform())
        for k, keep in enumerate((.32, .13, .05), 1):
            u.GeometryScript_MeshSimplification.apply_simplify_to_triangle_count(d, int(full * keep), thin)
            u.GeometryScript_BoneWeights.transfer_bone_weights_from_mesh(plain, d, o)
            at = u.GeometryScriptMeshWriteLOD()
            at.set_editor_property("lod_index", k)
            u.GeometryScript_AssetUtils.copy_mesh_to_skeletal_mesh(d, sk, far, at)
        u.EditorAssetLibrary.save_loaded_asset(sk)
        u.log(f"WEAR built {path}: {len(t) // 3} triangles, {S.get_lod_count(sk)} LODs {[S.get_num_verts(sk, k) for k in range(S.get_lod_count(sk))]}, slots {[str(x.material_slot_name) for x in sk.materials]}")


if not os.environ.get("WEAR_PARTS"):                         # turned_materials.py only borrows the cloth
    dict(dump=dump, look=material).get(os.environ.get("WEAR"), build)()
