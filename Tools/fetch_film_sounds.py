"""Copy the extra Sonniss GDC 2026 recordings the narrated film uses out of the bundle zips into
SourceAssets/Sonniss/GDC2026 (git-ignored: licensed for use in productions, not for redistribution).
python Tools/fetch_film_sounds.py <folder with Sonniss.com-GDC2026-GameAudioBundle*.zip>"""
import sys
import zipfile
from pathlib import Path

DEST = Path(__file__).resolve().parents[1] / "SourceAssets/Sonniss/GDC2026"
WANT = [
    "HMNBrth_Police Officer Gasp Vocal Male Shocked Alert 1.wav",
    "VOXMale_Police Officer Custom Lines Vocal Male Emergency Shots Fired Need Backup.wav",
    "AMBPubl_Cruise Ship Walla Distant Adults Children Laughing Screaming 4_ESM_CPS.wav",
    "AMBWar_Paintball Match Firefight Shots Walla Nearfield Full 05_ESM_CPS.wav",
    "VOXCry_Crying Female 04 05_SNDBTS_VH.wav",
    "VOXReac_British Detective Pain Vocal Female Dying High Grunt Breath_ESM_AAAGCBFD.wav",
    "MECHClik_USALightSwitch_On05_InMotionAudio_USAHotel.wav",
    "WINDDsgn_Wind, Rush, Whoosh, Long x5 01_344 Audio_Elemental Palette Designed Vol 1.wav",
    "METLMisc_Metal, Slow Whoosh, Rattle, Pass By x4 01_344 Audio_Elemental Palette Designed Vol 1.wav",
    "VOXFutz_TannoyAnnouncement_MainHall08_InMotionAudio_GrandCentralStation.wav",
    "CRWDChld_Walla Children Kids Daytime School Playing Laughing Playground 01_ESM_CPS.wav",
    "DSGNErie_NoiseBoxHit_10_InMotionAudio_SinisterTextures4.wav",
    "AMBSubn_Electricity Hum, Lightbulb,  Coil Pickup 01_344 Audio_East Coast America.wav",
    "ELECBuzz_Buzz27_InMotionAudio_Arc.wav",
    "ELECMisc_Impact Electric Tonal Deep Movement Motion Hiss Glitch 01_ESM_EMWI.wav",
]

src = Path(sys.argv[1]) if len(sys.argv) > 1 else Path.home() / "Downloads"
DEST.mkdir(parents=True, exist_ok=True)
left = set(WANT) - {p.name for p in DEST.glob("*.wav")}
for z in sorted(src.glob("Sonniss.com-GDC2026-GameAudioBundle*.zip")):
    with zipfile.ZipFile(z) as f:
        for info in f.infolist():
            name = info.filename.rsplit("/", 1)[-1]
            if name in left:
                (DEST / name).write_bytes(f.read(info))
                left.discard(name)
                print("copied", name)
print("missing:", sorted(left) if left else "none")
