"""Poly Haven props were imported with Nanite on, but their Interchange materials lack the Nanite usage
flag, so they rendered with the default material. They are small props: turn Nanite off for them."""
import unreal as u

eal = u.EditorAssetLibrary
for path in eal.list_assets("/Game/Props", recursive=True):
    asset = u.load_asset(path)
    if isinstance(asset, u.StaticMesh):
        ns = asset.get_editor_property("nanite_settings")
        if ns.get_editor_property("enabled"):
            ns.set_editor_property("enabled", False)
            asset.set_editor_property("nanite_settings", ns)
            eal.save_loaded_asset(asset)
            u.log(f"HERO: nanite off {path}")
u.log("HERO: props fixed")
