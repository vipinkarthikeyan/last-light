"""Build the Last Light companion rigs from the two original CC0 Grab3D GLBs."""
from pathlib import Path
import json
import struct
import sys
import os

SAVED = Path(__file__).resolve().parents[1] / "Saved"
OUT = SAVED / "DogRig"
OUT.mkdir(exist_ok=True)
os.environ["BLENDER_USER_RESOURCES"] = str(OUT / "Blender")
sys.path.insert(0, str(SAVED / "DogTools"))
import bpy
import numpy as np


def ramp(v, lo, hi):
    t = np.clip((v-lo)/(hi-lo), 0, 1)
    return t*t*(3-2*t)


def build(name, filename):
    shepherd = name == "Shepherd"
    scale = .935 if shepherd else 1.045
    bpy.ops.wm.read_factory_settings(use_empty=True)
    units = bpy.context.scene.unit_settings
    units.system, units.scale_length = 'METRIC', .01
    data = (SAVED / filename).read_bytes()
    size = struct.unpack_from("<I", data, 12)[0]
    gltf = json.loads(data[20:20+size])

    def block(i):
        view = gltf["bufferViews"][i]
        offset = 28 + size + view.get("byteOffset", 0)
        return data[offset:offset+view["byteLength"]]

    for i, suffix in enumerate(("Normal", "Color", "Masks")):
        (OUT / f"T_{name}_{suffix}.jpg").write_bytes(block(i))

    # Both originals use interleaved position, normal and UV. Weld UV splits
    # before simplification, keeping texture coordinates on face corners.
    raw = np.frombuffer(block(3), "<f4").reshape(-1, 8)
    indices = np.frombuffer(block(4), "<u4")
    points, remap = np.unique(raw[:, [2, 0, 1]]*100, axis=0, return_inverse=True)
    angle = np.deg2rad(-49 if shepherd else 30)
    c, s = np.cos(angle), np.sin(angle)
    points[:, :2] = (points[:, :2] - ([-12,-7] if shepherd else [-9,0])) @ [[c,-s],[s,c]]
    faces = remap.reshape(-1)[indices].astype(np.int32)
    uv = raw[indices, 6:].copy()
    uv[:, 1] = 1 - uv[:, 1]
    mesh = bpy.data.meshes.new(name)
    mesh.vertices.add(len(points))
    mesh.vertices.foreach_set('co', points.ravel())
    mesh.loops.add(len(faces))
    mesh.loops.foreach_set('vertex_index', faces)
    mesh.polygons.add(len(faces)//3)
    mesh.polygons.foreach_set('loop_start', np.arange(0, len(faces), 3, dtype=np.int32))
    mesh.update(calc_edges=True)
    mesh.uv_layers.new().data.foreach_set("uv", uv.ravel())
    mesh.validate()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    mod = obj.modifiers.new("Reduce", "DECIMATE")
    mod.ratio = .13
    bpy.ops.object.modifier_apply(modifier=mod.name)
    mesh = obj.data
    mesh.polygons.foreach_set("use_smooth", np.ones(len(mesh.polygons), dtype=bool))
    mesh.materials.append(bpy.data.materials.new(name+"Coat"))
    xyz = np.empty(len(mesh.vertices)*3, dtype=np.float32)
    mesh.vertices.foreach_get('co', xyz)
    xyz = xyz.reshape(-1,3)
    x, y, z = xyz.copy().T

    # Remove the sideways glance in the scans so the neutral gaze follows +X.
    if shepherd:
        neck, skull, mouth = (29,1,56), (48,13,75), (61,28,70)
        turn = -44
        throat = ramp(z+.65*(x-38), 48, 77)
        face = ramp(z+.45*(x-42), 61, 78)
        tail = [(-39,3,56), (-49,4,39), (-57,4,23)]
        brush = ramp(-x-.21*np.maximum(0,48-z), 38, 45) * ramp(z,65,51)
        legs = [
            [(32,-7,49),(30,-7,31),(33,-6,10),(35,-6,4)],
            [(29,9,49),(26,9,31),(28,8,10),(30,9,4)],
            [(-30,-11,53),(-26,-13,32),(-39,-13,16),(-36,-16,4)],
            [(-32,10,53),(-28,11,32),(-40,12,16),(-38,15,4)]]
    else:
        neck, skull, mouth = (25,-1,48), (39,-7,61), (52,-14,56)
        turn = 29
        throat = ramp(z+.65*(x-30), 41, 62)
        face = ramp(z+.45*(x-34), 48, 65)
        tail = [(-26,0,49), (-34,1,60), (-25,4,68)]
        brush = ramp(np.maximum(-x, z-26), 27, 34) * ramp(z,38,47)*ramp(x,-8,-16)
        legs = [
            [(26,-9,42),(23,-10,29),(23,-10,9),(25,-11,4)],
            [(27,7,42),(24,6,29),(25,7,9),(27,7,4)],
            [(-21,-9,44),(-18,-11,29),(-26,-11,14),(-25,-13,4)],
            [(-23,8,44),(-20,10,29),(-28,9,14),(-27,11,4)]]
    center = np.array(skull[:2], dtype=float)
    def straighten(p, amount):
        a = np.deg2rad(turn*amount)
        u, v = (p-center).T
        return np.column_stack((u*np.cos(a)-v*np.sin(a)+center[0], u*np.sin(a)+v*np.cos(a)+center[1]*(1-amount)))

    xyz[:, :2] = straighten(xyz[:, :2], throat)
    mouth = (*straighten(np.array(mouth[:2]), 1)[0], mouth[2])
    skull = (skull[0], 0, skull[2])
    # Relax the sharp ridges of the ruff after bringing the head to centre.
    # Leave the face, ears, strap and torso out of the smoothing pass.
    collar = (ramp(z, 42, 53)*ramp(z, 68, 60)*ramp(x, 25, 35) if shepherd else
              ramp(z+.65*(x-31), 46, 51)*ramp(z, 57, 51)*ramp(x, 22, 32))
    edges = np.empty(len(mesh.edges)*2, dtype=np.int32)
    mesh.edges.foreach_get("vertices", edges)
    other = edges.reshape(-1,2)[:, ::-1].ravel()
    degree = np.maximum(1, np.bincount(edges, minlength=len(x)))
    for _ in range(7):
        for dim in xyz.T:
            mean = np.bincount(edges, weights=dim[other], minlength=len(x))/degree
            dim += .6*collar*(mean-dim)
    mesh.vertices.foreach_set('co', (xyz*scale).ravel())
    mesh.update()

    bones = {}
    def joint(label, parent, location, influence):
        bones[label] = (parent, np.array(location)*scale)
        group = obj.vertex_groups.new(name=label)
        for i in np.flatnonzero(influence > .002):
            group.add([int(i)], float(influence[i]), 'REPLACE')

    body = (1-throat)*(1-brush)
    trunk = body.copy()
    joint("Neck", "Torso", neck, throat*(1-face))
    head = throat*face
    ear_base = 88 if shepherd else 69
    ear = head*ramp(z, ear_base, ear_base+6)
    for i, side in enumerate((-1,1)):
        pivot = (50, side*8, ear_base) if shepherd else (42, side*6, ear_base)
        joint(f"Ear{i}", "Skull", pivot, ear*(side*xyz[:,1] >= 0))
    jaw = head*ramp(xyz[:,0], 54, 61)*ramp(z, 71, 66) if shepherd else np.zeros_like(x)
    if shepherd:
        joint("Jaw", "Skull", (54,1,70), jaw)
    joint("Skull", "Neck", skull, head-ear-jaw)
    joint("Mouth", "Skull", mouth, np.zeros_like(x))
    distance = (56-z) if shepherd else (z-49)+.6*np.maximum(0,x+33)
    mid = ramp(distance, 9, 24) if shepherd else ramp(distance, 6, 15)
    tip = ramp(distance, 26, 40) if shepherd else ramp(distance, 18, 26)
    joint("Tail0", "Torso", tail[0], brush*(1-mid))
    joint("Tail1", "Tail0", tail[1], brush*(mid-tip))
    joint("Tail2", "Tail1", tail[2], brush*tip)
    for i, (hip,knee,hock,paw) in enumerate(legs):
        side = 1 if i%2 else -1
        extent = ramp(x*(1 if i<2 else -1), 8, 20)
        weight = body*extent*ramp(z,hip[2]+4,knee[2]-5)*ramp(y*side,-1,5)
        trunk -= weight
        lower = ramp(z, knee[2]+6, knee[2]-6)
        ankle = ramp(z, hock[2]+4, hock[2]-4)
        foot = ramp(z, paw[2]+2, paw[2]-2)
        joint(f"Upper{i}", "Torso", hip, weight*(1-lower))
        joint(f"Knee{i}", f"Upper{i}", knee, weight*(lower-ankle))
        joint(f"Hock{i}", f"Knee{i}", hock, weight*ankle*(1-foot))
        joint(f"Paw{i}", f"Hock{i}", paw, weight*ankle*foot)
    joint("Torso", None, (0,0,0), trunk)
    rig = bpy.data.objects.new("Armature", bpy.data.armatures.new(name+"Rig"))
    bpy.context.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    for label, (_, pos) in bones.items():
        bone = rig.data.edit_bones.new(label)
        bone.head, bone.tail = pos, pos+[0,0,3]
    for label, (parent, _) in bones.items():
        if parent:
            rig.data.edit_bones[label].parent = rig.data.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")
    obj.parent = rig
    obj.modifiers.new("Skin", "ARMATURE").object = rig
    print(name, len(mesh.polygons), "triangles", len(bones), "bones")
    bpy.ops.export_scene.fbx(filepath=str(OUT/f"SK_{name}.fbx"), object_types={'ARMATURE','MESH'},
        axis_forward='-Y', axis_up='Z', add_leaf_bones=False, bake_anim=False, mesh_smooth_type='FACE')


build("Shepherd", "german-shepherd.glb")
build("Husky", "husky-dog.glb")
