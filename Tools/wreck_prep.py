"""Clean the five CC BY wreck scans for Unreal: level them, crop ground and debris, set the pivot at the
road under the car's centre, scale to real dimensions, decimate for Nanite and export a GLB per car.

Run with UE's Python 3.13 and the Blender module in Saved/DogTools:
  <UE_ROOT>/Engine/Binaries/ThirdParty/Python3/3.13/Win64/python.exe Tools/wreck_prep.py [--measure] [names...]
Output: Saved/Wrecks/clean/<name>.glb (nose along +X, Z up in Blender; pivot on the ground) and a
three-view Cycles preview Saved/Wrecks/clean/<name>.png.
"""
import math
import os
import sys
from pathlib import Path

SAVED = Path(__file__).resolve().parents[1] / "Saved"
WORK = SAVED / "Wrecks"
OUT = WORK / "clean"
OUT.mkdir(exist_ok=True)
os.environ["BLENDER_USER_RESOURCES"] = str(SAVED / "DogRig" / "Blender")
sys.path.insert(0, str(SAVED / "DogTools"))
import bpy
import numpy as np
from mathutils import Matrix
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

# name, Objaverse UID, preview angles (deg) in the glTF Y-up frame, real length (m), target triangles.
# Angles rotate coordinate pairs (X,Z), (Z,Y), (X,Y) in order; afterwards the nose is along +X, up is +Y.
SCANS = [
    ("Coupe",   "31b37f29fa824bff9f49a8691b962042", (-47, 0, 0), 4.55, 450_000),
    ("Crushed", "483fe7f26336463fba66638ca4200c5a", (105, 0, 0), 5.05, 450_000),
    ("Shell",   "b64174d7bea644a7b86f8d1aa980dc51", (180, 0, 0), 4.50, 400_000),
    ("Saloon",  "3d7710b71a0f4bf6b9fa49477411680a", (-7, 9, 1), 4.78, 400_000),
    ("Hatch",   "8a540625b599428796cda78578040deb", (-141, -4, -5), 3.95, 400_000),
]
# Blender's glTF importer maps glTF (x, y, z) to Blender (x, -z, y).
C = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)


def pair(i, j, deg):
    t = math.radians(deg)
    m = np.eye(3)
    m[i, i], m[i, j], m[j, i], m[j, j] = math.cos(t), math.sin(t), -math.sin(t), math.cos(t)
    return m


def gltf_rotation(angles):
    a, b, c = angles
    return pair(0, 1, c) @ pair(2, 1, b) @ pair(0, 2, a)


def mesh_arrays(me):
    n = len(me.vertices)
    co = np.empty(n * 3, np.float32)
    me.vertices.foreach_get("co", co)
    tri = len(me.polygons)
    return co.reshape(-1, 3).astype(float), n, tri


def keep_faces(obj, keep):
    """Delete polygons where keep is False (and the vertices left unused)."""
    import bmesh
    me = obj.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    doomed = [f for f, k in zip(bm.faces, keep) if not k]
    bmesh.ops.delete(bm, geom=doomed, context="FACES")
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bm.to_mesh(me)
    bm.free()
    me.update()


def poly_arrays(me):
    loops = np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("loop_total", loops)
    start = np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("loop_start", start)
    verts = np.empty(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", verts)
    return start, loops, verts


def clean(name, uid, angles, length, target, measure):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(WORK / (uid + ".glb")), merge_vertices=True)
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    for o in bpy.context.scene.objects:
        o.select_set(o.type == "MESH")
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    # Bake parents and node transforms, then level and turn the car nose to +X.
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    for o in list(bpy.context.scene.objects):
        if o != obj:
            bpy.data.objects.remove(o)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    R = C @ gltf_rotation(angles) @ C.T
    m = Matrix.Identity(4)
    for i in range(3):
        for j in range(3):
            m[i][j] = R[i, j]
    obj.matrix_world = m
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
    me = obj.data
    co, nv, nf = mesh_arrays(me)
    lo, hi = np.percentile(co, .5, 0), np.percentile(co, 99.5, 0)
    print(f"{name}: {nv} verts {nf} faces, raw extent {np.round(hi - lo, 3)}")

    # Ground level: the densest height in the lowest fifth of the scan (a ground slab, or the tyre contacts).
    z = co[:, 2]
    low = z[z < lo[2] + .2 * (hi[2] - lo[2])]
    hist, edges = np.histogram(low, 80)
    ground = edges[np.argmax(hist)]
    height = hi[2] - ground
    # The body footprint from everything well above the ground; open doors count.
    body = co[z > ground + .3 * height]
    blo, bhi = np.percentile(body, .3, 0), np.percentile(body, 99.7, 0)
    margin = .035 * (bhi[0] - blo[0])
    start, count, verts = poly_arrays(me)
    pv = co[verts]
    fid = np.repeat(np.arange(len(start)), count)
    fmin = np.full((len(start), 3), np.inf)
    fmax = np.full((len(start), 3), -np.inf)
    np.minimum.at(fmin, fid, pv)
    np.maximum.at(fmax, fid, pv)
    inside = ((fmin[:, 0] > blo[0] - margin) & (fmax[:, 0] < bhi[0] + margin) &
              (fmin[:, 1] > blo[1] - margin) & (fmax[:, 1] < bhi[1] + margin))
    above = fmax[:, 2] > ground + .025 * height
    keep = inside & above
    # Drop floaters: pieces holding under 0.2% of the faces. Scans split into thousands of texture charts,
    # so connect vertices that share a position (welded to ~5 mm) rather than by index.
    eps = .0012 * (bhi[0] - blo[0])
    _, weld = np.unique(np.round(co / eps).astype(np.int64), axis=0, return_inverse=True)
    weld = weld.ravel()
    nw = weld.max() + 1
    edges_a = weld[verts]
    edges_b = np.roll(edges_a, -1)
    last = start + count - 1
    edges_b[last] = edges_a[start]
    graph = coo_matrix((np.ones(len(edges_a)), (edges_a, edges_b)), shape=(nw, nw))
    ncomp, label = connected_components(graph, directed=False)
    flabel = label[edges_a[start]]
    size = np.bincount(flabel[keep], minlength=ncomp)
    keep &= size[flabel] > .002 * keep.sum()
    print(f"  ground {ground:.3f}, height {height:.3f}, footprint {np.round(bhi - blo, 3)}, "
          f"keeping {keep.sum()} of {len(keep)} faces, {ncomp} pieces")
    if measure:
        return
    if "--nocrop" not in sys.argv:
        keep_faces(obj, keep)

    # Pivot on the ground under the footprint centre; scale to the real length.
    co, nv, nf = mesh_arrays(me)
    lo, hi = co.min(0), co.max(0)
    centre = np.array([(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]])
    scale = length / (hi[0] - lo[0])
    obj.location = (-centre * scale).tolist()
    obj.scale = (scale, scale, scale)
    bpy.ops.object.transform_apply(location=True, rotation=False, scale=True)

    if nf > target and "--nodecimate" not in sys.argv:
        mod = obj.modifiers.new("Decimate", "DECIMATE")
        mod.ratio = target / nf
        mod.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=mod.name)
    # Scan colour stays; the Unreal material supplies roughness and lighting.
    for mat in me.materials:
        if mat and mat.node_tree:
            for node in mat.node_tree.nodes:
                if node.type == "BSDF_PRINCIPLED":
                    node.inputs["Roughness"].default_value = .62
                    node.inputs["Metallic"].default_value = 0
    co, nv, nf = mesh_arrays(me)
    ext = co.max(0) - co.min(0)
    print(f"  final {nf} faces, extent {np.round(ext, 3)} m")
    obj.name = name
    me.name = name
    bpy.ops.export_scene.gltf(filepath=str(OUT / (name + ".glb")), export_format="GLB", use_selection=False,
                              export_apply=True, export_yup=True, export_image_format="JPEG",
                              export_jpeg_quality=93)
    preview(obj, name, ext)


def preview(obj, name, ext):
    """Side, plan and front views with Cycles on the CPU, lit by a plain sky, to check alignment and cropping."""
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 12
    scene.render.resolution_x, scene.render.resolution_y = 720, 360
    world = bpy.data.worlds.new("Sky")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.8, .8, .8, 1)
    scene.world = world
    cam_data = bpy.data.cameras.new("Cam")
    cam_data.type = "ORTHO"
    cam = bpy.data.objects.new("Cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    h = ext[2]
    views = {
        "side": ((0, -10, h / 2), (math.radians(90), 0, 0), ext[0] * 1.08),
        "plan": ((0, 0, 10), (0, 0, 0), ext[0] * 1.08),
        "front": ((10, 0, h / 2), (math.radians(90), 0, math.radians(90)), ext[1] * 2.1),
    }
    for view, (loc, rot, size) in views.items():
        cam.location = loc
        cam.rotation_euler = rot
        cam_data.ortho_scale = size
        scene.render.filepath = str(OUT / f"{name}_{view}.png")
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    measure = "--measure" in sys.argv
    names = [a for a in sys.argv[1:] if not a.startswith("--")]
    for row in SCANS:
        if not names or row[0] in names:
            clean(*row, measure=measure)
