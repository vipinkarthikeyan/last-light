"""Editor half of dog_rig.py: Saved/DogRig/v2/<Name>.glb -> /Game/Characters/Dogs/SK_<Name>Dog, with lighter versions for distance."""
import os
from pathlib import Path
import unreal as u

SRC = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())) / "DogRig" / "v2"
DEST = "/Game/Characters/Dogs"
E = u.EditorAssetLibrary
for name in os.environ.get("DOG_WHO", "Shepherd,Husky").split(","):
    tmp = f"{DEST}/Import{name}"
    task = u.AssetImportTask()
    for k, v in dict(filename=str(SRC / f"{name}.glb"), destination_path=tmp, automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(k, v)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    got = [u.load_asset(a) for a in E.list_assets(tmp, True)]
    u.log(f"DOG imported {[(type(a).__name__, a.get_name()) for a in got]}")
    big = next(a for a in got if isinstance(a, u.SkeletalMesh))
    path = f"{DEST}/SK_{name}Dog"
    for old in (path, path + "_Skeleton"):
        if E.does_asset_exist(old):
            E.delete_asset(old)                            # made by this script, made again below
    E.rename_asset(big.skeleton.get_path_name(), path + "_Skeleton")
    opt = u.GeometryScriptCopyMeshFromAssetOptions()
    r = u.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(big, u.DynamicMesh(), opt, u.GeometryScriptMeshReadLOD())
    d = next(x for x in (r if isinstance(r, tuple) else (r,)) if isinstance(x, u.DynamicMesh))
    full = d.get_triangle_count()
    volume = lambda m: u.GeometryScript_MeshQueries.get_mesh_volume_area(m)[1]
    if volume(d) < 0:                                      # the importer turns the file inside out, and the far side showed
        u.GeometryScript_Normals.flip_normals(d)
    assert volume(d) > 0, f"{name} is inside out"
    new = u.GeometryScriptCreateNewSkeletalMeshAssetOptions()
    coat = u.load_asset(f"{DEST}/M_{name}")
    new.set_editor_property("materials", {"Coat": coat})
    new.set_editor_property("use_mesh_bone_proportions", True)
    new.set_editor_property("enable_recompute_normals", False)
    new.set_editor_property("enable_recompute_tangents", True)
    thin, far = u.GeometryScriptSimplifyMeshOptions(), u.GeometryScriptCopyMeshToAssetOptions()
    far.set_editor_property("enable_recompute_normals", False)
    far.set_editor_property("enable_recompute_tangents", True)
    sk = None
    for k, want in enumerate((110000, 40000, 14000, 5000)):
        u.GeometryScript_MeshSimplification.apply_simplify_to_triangle_count(d, want, thin)
        u.GeometryScript_Normals.recompute_normals(d, u.GeometryScriptCalculateNormalsOptions())
        if k == 0:
            r = u.GeometryScript_NewAssetUtils.create_new_skeletal_mesh_asset_from_mesh(d, big.skeleton, path, new)
            sk = next(x for x in (r if isinstance(r, tuple) else (r,)) if isinstance(x, u.SkeletalMesh))
        else:
            at = u.GeometryScriptMeshWriteLOD()
            at.set_editor_property("lod_index", k)
            u.GeometryScript_AssetUtils.copy_mesh_to_skeletal_mesh(d, sk, far, at)
    for k in range(4):
        read = u.GeometryScriptMeshReadLOD()
        read.set_editor_property("lod_index", k)
        r = u.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(sk, u.DynamicMesh(), opt, read)
        m = next(x for x in r if isinstance(x, u.DynamicMesh))
        assert volume(m) > 0, f"{name} version {k} is inside out"
        out = []
        for t in range(0, m.get_triangle_count(), max(1, m.get_triangle_count() // 200)):
            face = next(x for x in u.GeometryScript_MeshQueries.get_triangle_face_normal(m, t) if isinstance(x, u.Vector))
            out += [face.dot(x) for x in u.GeometryScript_MeshQueries.get_triangle_normals(m, t) if isinstance(x, u.Vector)][:3]
        assert sum(out) / len(out) > .8, f"{name} version {k}: surface normals disagree with the faces ({sum(out) / len(out):.2f})"
    E.save_loaded_asset(sk.skeleton)
    E.save_loaded_asset(sk)
    S = u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem)
    b = sk.get_bounds()
    u.log(f"DOG built {path}: from {full} triangles, LODs {[S.get_num_verts(sk, k) for k in range(S.get_lod_count(sk))]}, centre {b.origin}, half size {b.box_extent}, skeleton {sk.skeleton.get_path_name()}")
    E.delete_directory(tmp)
