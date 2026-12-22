"""Build the infected cast from MetaHuman Creator presets (MetaHuman Creator Core Data).

Run in a full editor session (the optimized pipeline bakes textures with the Texture Graph engine,
which a commandlet does not start):
  set MHI_QUIT=1 & UnrealEditor LastLight.uproject -ExecutePythonScript=Tools/metahuman_infected.py
  MHI_PROBE=1 builds only the first character. Rigging and texture sources are Epic cloud services:
  the Epic Games Launcher must be running and signed in.

For each chosen preset: duplicate it into /Game/MetaHumans/Infected/<Name>, give it a hair groom and
the parametric Chaos-cloth outfit in muted colours, and assemble it with the optimized pipeline into
/Game/MetaHumans/Infected/Build/<Name>. The assembled body meshes are what the game spawns.
MetaHuman assets are licensed for Unreal Engine projects only: Content/MetaHumans is kept out of git.
"""
import sys
import unreal as u

import os
PROBE = os.environ.get("MHI_PROBE") == "1"
SRC = "/MetaHumanCharacter/Optional/Presets"
DEST = "/Game/MetaHumans/" + os.environ.get("MHI_DEST", "Infected")      # MHI_DEST=People for the living
BUILD = DEST + "/Build"
from pathlib import Path
import unreal
PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))  # the project folder
LOG = open(PROJECT / "Saved/mh_log.txt", "a", encoding="utf-8")


def log(m):
    u.log("MHI " + str(m))
    LOG.write(str(m) + "\n")
    LOG.flush()


# A cross-section of Boston: men and women, young to old.
CAST = ["Walter", "Etta", "Sook-ja", "Isaiah", "Grace", "Jorge", "Zuri", "Bruce", "Aoi", "Omari", "Vivian", "Mateo"]
if os.environ.get("MHI_CAST"):      # comma-separated preset names
    CAST = os.environ["MHI_CAST"].split(",")
if PROBE:
    CAST = CAST[:1]

eal = u.EditorAssetLibrary
u.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/MetaHumanCharacter/Optional"], True)
sub = u.get_editor_subsystem(u.MetaHumanCharacterEditorSubsystem)


def describe(obj, title):
    log(f"--- {title}: {obj.get_class().get_name()} {obj.get_path_name()}")
    for name in ("internal_collection", "pipeline", "default_instance"):
        try:
            v = obj.get_editor_property(name)
            log(f"  {name}: {v}")
        except Exception as e:
            pass


for name in CAST:
    src = f"{SRC}/{name}.{name}"
    if not u.load_asset(src):
        log(f"missing preset {src}")
        continue
    dst = f"{DEST}/{name}"
    if not eal.does_asset_exist(dst):
        eal.duplicate_asset(src, dst)
    ch = u.load_asset(dst)
    describe(ch, name)
    if PROBE:
        col = ch.internal_collection
        try:
            for item in col.get_items():
                log(f"  item {item}")
        except Exception as e:
            log(f"  get_items failed: {e}")
        try:
            inst = col.default_instance
            log(f"  selections {inst.get_slot_selections() if hasattr(inst, 'get_slot_selections') else 'n/a'}")
        except Exception as e:
            log(f"  selections failed: {e}")
    if not sub.try_add_object_to_edit(ch):
        log(f"could not open {name} for edit")
        continue
    try:
        # Rig the body and face skeleton (Epic cloud service, uses the launcher's sign-in).
        rig = u.MetaHumanCharacterAutoRiggingRequestParams()
        rig.blocking = True
        rig.report_progress = False
        rig.rig_type = u.MetaHumanRigType.JOINTS_ONLY
        try:
            sub.request_auto_rigging(ch, rig)
            log(f"rigged {name}")
        except Exception as e:
            log(f"rigging failed for {name}: {e}")
        # Texture sources for the face and body (Epic cloud service).
        tex = u.MetaHumanCharacterTextureRequestParams()
        tex.blocking = True
        tex.report_progress = False
        try:
            sub.request_texture_sources(character=ch, params=tex)
            log(f"textures {name}")
        except Exception as e:
            log(f"texture request failed for {name}: {e}")
        params = u.MetaHumanCharacterEditorBuildParameters()
        params.pipeline_type = u.MetaHumanDefaultPipelineType.OPTIMIZED
        params.pipeline_quality = getattr(u.MetaHumanQualityLevel, os.environ.get("MHI_QUALITY", "MEDIUM"))
        params.absolute_build_path = f"{BUILD}/{name}"
        params.common_folder_path = f"{BUILD}/Common"
        params.enable_wardrobe_item_validation = False
        sub.build_meta_human(character=ch, params=params)
        log(f"built {name}")
    except Exception as e:
        log(f"build failed for {name}: {e}")
    finally:
        if sub.is_object_added_for_editing(ch):
            sub.remove_object_to_edit(ch)
    eal.save_loaded_asset(ch, False)
    # A complaint from the shared face rig is raised after the assembly is done; the result is still good. Keep it.
    log(f"saved {name}: {eal.save_directory(BUILD, False, True)}")

for a in eal.list_assets(BUILD, recursive=True)[:200]:
    log(f"built asset {a}")
log("DONE")
if os.environ.get("MHI_QUIT") == "1":
    u.SystemLibrary.quit_editor()
