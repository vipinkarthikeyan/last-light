"""M_BloodPool: a masked surface material from the scanned blood-stain decal textures, for blood that must
read on any surface (decals do not draw on the road material). Run inside Unreal:
  UnrealEditor-Cmd <project>/LastLight.uproject -run=pythonscript -script=<project>/Tools/blood_pool_material.py -AllowCommandletRendering
Needs the Megascans decal blood_stain_sg3bdgoc (see SourceAssets/Megascans/CREDITS.txt)."""
import sys
from pathlib import Path
import unreal as u
PROJECT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
sys.path.insert(0, str(PROJECT / "Tools"))
import hero_lib as hero

SRC = "/Game/Megascans/Decals/blood_stain_sg3bdgoc/T_Blood_Stain_sg3bdgoc_4K_"


def blood(g, m):
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_MASKED)
    col = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Color", texture=u.load_asset(SRC + "BaseColor"))
    op = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Opacity", texture=u.load_asset(SRC + "Opacity"))
    op.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    nm = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Normal", texture=u.load_asset(SRC + "Normal"))
    nm.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    rough = g.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name="Roughness", texture=u.load_asset(SRC + "Roughness"))
    rough.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    dark = g.scalar("Darken", .75)
    c = g.custom("Col", "return B.rgb * D;", hero.F3, B=(col, "RGB"), D=dark)
    hero.lib.connect_material_property(c, "", u.MaterialProperty.MP_BASE_COLOR)
    hero.lib.connect_material_property(op, "R", u.MaterialProperty.MP_OPACITY_MASK)
    hero.lib.connect_material_property(nm, "RGB", u.MaterialProperty.MP_NORMAL)
    hero.lib.connect_material_property(rough, "R", u.MaterialProperty.MP_ROUGHNESS)


hero.simple_material("M_BloodPool", blood)
u.log("BLOODPOOL: built")
