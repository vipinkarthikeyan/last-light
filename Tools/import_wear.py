"""Editor half of people_wear.py. WEAR=dump writes the bodies out; WEAR=build skins the garments and makes M_Wear."""
import array
import os
import unreal as u

OUT = u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()) + "Cloth/"
os.makedirs(OUT, exist_ok=True)
WHO = [w for w in os.environ.get("WEAR_WHO", "Celeste,Mateo").split(",") if w]
ROOT = "/Game/MetaHumans/People"
AU = u.GeometryScript_AssetUtils
SLOTS = ["Denim", "Knit", "Canvas", "Rubber", "Lace", "Sock"]


def first(r, kind):
    return next(x for x in r if isinstance(x, kind)) if isinstance(r, tuple) else r


def mesh_of(asset):
    d = u.DynamicMesh()
    AU.copy_mesh_from_skeletal_mesh(asset, d, u.GeometryScriptCopyMeshFromAssetOptions(), u.GeometryScriptMeshReadLOD())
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
BUMP = """
float3 dx=ddx(Pw), dy=ddy(Pw); float3 r1=cross(dy,N), r2=cross(N,dx); float det=dot(dx,r1);
float3 g=sign(det)*(ddx(H)*r1+ddy(H)*r2);
return normalize(max(abs(det),1e-6)*N-g*Gain);
"""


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
    fab = custom(FABRIC, {"UV0": (uv0, ""), "UV1": (uv1, ""), "UV2": (uv2, ""), "V": (vc, ""), "Kind": (kind, "")}, T.CMOT_FLOAT3)
    pick = lambda pin: custom(f"return F.{pin};", {"F": (fab, "")}, T.CMOT_FLOAT1)
    h, tone, sew = pick("x"), pick("y"), pick("z")
    col = custom("float3 c=lerp(Tint,Pale,Kind<.5?V.y*.75:0); return lerp(c*Tone*lerp(.22,1.12,V.x),Thread,Sew*.8);",
                 {"Tint": (tint, ""), "Pale": (pale, ""), "Kind": (kind, ""), "V": (vc, ""), "Tone": (tone, ""), "Sew": (sew, ""), "Thread": (vector("Thread", (.42, .22, .07, 1)), "")}, T.CMOT_FLOAT3)
    pw, vn = E(u.MaterialExpressionWorldPosition), E(u.MaterialExpressionVertexNormalWS)
    bump = custom(BUMP, {"Pw": (pw, ""), "N": (vn, ""), "H": (h, ""), "Gain": (scalar("Gain", .8), "")}, T.CMOT_FLOAT3)
    P = u.MaterialProperty
    L.connect_material_property(col, "", P.MP_BASE_COLOR)
    L.connect_material_property(bump, "", P.MP_NORMAL)
    L.connect_material_property(scalar("Rough", .88), "", P.MP_ROUGHNESS)
    L.connect_material_property(scalar("Specular", .25), "", P.MP_SPECULAR)
    ao = custom("return lerp(.45,1,V.x);", {"V": (vc, "")}, T.CMOT_FLOAT1)
    L.connect_material_property(ao, "", P.MP_AMBIENT_OCCLUSION)
    fuzz = custom("return Tint*1.6+.02;", {"Tint": (tint, "")}, T.CMOT_FLOAT3)
    L.connect_material_property(fuzz, "", P.MP_SUBSURFACE_COLOR)
    L.connect_material_property(scalar("Cloth", .35), "", P.MP_CUSTOM_DATA0)
    L.recompile_material(m)
    u.EditorAssetLibrary.save_loaded_asset(m)
    made = []
    look = {"Denim": (0, (.035, .055, .11), .9), "Knit": (1, (.42, .2, .035), .95), "Canvas": (2, (.03, .035, .045), .85),
            "Rubber": (3, (.62, .6, .55), .55), "Lace": (4, (.7, .68, .63), .9), "Sock": (4, (.5, .5, .5), .95)}
    for n in SLOTS:
        p = f"{ROOT}/Wear/MI_{n}"
        i = u.load_asset(p) if u.EditorAssetLibrary.does_asset_exist(p) else u.AssetToolsHelpers.get_asset_tools().create_asset(
            "MI_" + n, ROOT + "/Wear", u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
        L.set_material_instance_parent(i, m)
        k, c, r = look[n]
        L.set_material_instance_scalar_parameter_value(i, "Kind", k)
        L.set_material_instance_scalar_parameter_value(i, "Rough", r)
        L.set_material_instance_scalar_parameter_value(i, "Cloth", 0 if n == "Rubber" else .35)
        L.set_material_instance_vector_parameter_value(i, "Tint", u.LinearColor(*c, 1))
        L.update_material_instance(i)
        u.EditorAssetLibrary.save_loaded_asset(i)
        made.append(i)
    return made


def build():
    # WEAR_KEEP=1 reads the finished materials, so several of these can run side by side on different people.
    mats = [u.load_asset(f"{ROOT}/Wear/MI_{n}") for n in SLOTS] if os.environ.get("WEAR_KEEP") else material()
    read = lambda who, tag, ty: (lambda a, p: (a.fromfile(open(p, "rb"), os.path.getsize(p) // a.itemsize), a)[1])(array.array(ty), OUT + f"{who}_wear_{tag}.bin")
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
            b.set_editor_property("uv1", [u.Vector2D(v[3 * j + 1], c[5 * j + 2]) for j in order])
            b.set_editor_property("uv2", [u.Vector2D(c[5 * j + 3], c[5 * j + 4]) for j in order])
            b.set_editor_property("vertex_colors", [u.LinearColor(c[5 * j], c[5 * j + 1], abs(n[3 * j]), 1) for j in order])
            b.set_editor_property("triangles", tri)
            u.GeometryScript_MeshEdits.append_buffers_to_mesh(d, b, slot)
        # Weights come from the nearest skin or shirt: legs and feet from the body, hips and chest from the outfit.
        src = mesh_of(body)
        u.GeometryScript_MeshEdits.append_mesh(src, mesh_of(outfit), u.Transform())
        o = u.GeometryScriptTransferBoneWeightsOptions()
        o.set_editor_property("num_smoothing_iterations", 12)
        o.set_editor_property("smoothing_strength", .6)
        u.GeometryScript_BoneWeights.transfer_bone_weights_from_mesh(src, d, o)
        path = f"{ROOT}/Wear/SKM_{who}_Wear"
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
        for k, keep in enumerate((.32, .13, .05), 1):
            u.GeometryScript_MeshSimplification.apply_simplify_to_triangle_count(d, int(full * keep), thin)
            at = u.GeometryScriptMeshWriteLOD()
            at.set_editor_property("lod_index", k)
            u.GeometryScript_AssetUtils.copy_mesh_to_skeletal_mesh(d, sk, far, at)
        u.EditorAssetLibrary.save_loaded_asset(sk)
        u.log(f"WEAR built {path}: {len(t) // 3} triangles, {S.get_lod_count(sk)} LODs {[S.get_num_verts(sk, k) for k in range(S.get_lod_count(sk))]}, slots {[str(x.material_slot_name) for x in sk.materials]}")


if not os.environ.get("WEAR_PARTS"):                         # turned_materials.py only borrows the cloth
    (dump if os.environ.get("WEAR") == "dump" else build)()
