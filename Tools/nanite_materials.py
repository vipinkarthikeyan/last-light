"""Lets every scenery material draw on Nanite meshes. Run inside Unreal (-AllowCommandletRendering)."""
import unreal as u
for name in ["M_Surface", "M_Paint", "M_Glass", "M_Light", "M_CourtGround", "M_WetRoad", "M_Interior", "M_Facade", "M_BuildingFacade", "M_BloodPool"]:
    m = u.load_asset("/Game/Environment/Hero/" + name)
    if m is None or m.get_editor_property("used_with_nanite"):
        continue
    m.set_editor_property("used_with_nanite", True)
    u.MaterialEditingLibrary.recompile_material(m)
    u.EditorAssetLibrary.save_loaded_asset(m)
    u.log("NANITE " + name)

# Scanned foliage: tens of thousands of instances, so it must be Nanite as well (Content/Megascans is not in git).
import re
sub = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
reg = u.AssetRegistryHelpers.get_asset_registry()
for a in reg.get_assets_by_path("/Game/Megascans", True):
    if str(a.asset_class_path.asset_name) != "StaticMesh":
        continue
    m = a.get_asset()
    n = m.get_editor_property("nanite_settings")
    leafy = bool(re.search("ivy|grass|leaves|weeds", m.get_name()))
    if n.get_editor_property("enabled"):
        continue
    n.set_editor_property("enabled", True)
    if leafy:
        n.set_editor_property("shape_preservation", u.NaniteShapePreservation.PRESERVE_AREA)
    m.set_editor_property("nanite_settings", n)
    for s in m.static_materials:
        base = s.material_interface.get_base_material() if s.material_interface else None
        if base and not base.get_editor_property("used_with_nanite"):
            base.set_editor_property("used_with_nanite", True)
            u.MaterialEditingLibrary.recompile_material(base)
            u.EditorAssetLibrary.save_loaded_asset(base)
    u.EditorAssetLibrary.save_loaded_asset(m)
    u.log(f"NANITE {m.get_name()}")
