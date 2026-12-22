# Third-party notices, licences and legal

Last Light combines code and content written for this project with third-party material.
Each third-party item keeps its own licence. This page lists all of them, says whether each one
is **in this repository**, and explains how to get the items that are not.

> This page is a good-faith summary to help you comply, not legal advice. Where it differs from a licence
> or agreement linked below, the linked text governs. If you hold rights in something here and think it is
> used incorrectly, please open an issue and it will be fixed or removed.

## This project's own work

| What | Licence |
|---|---|
| Code: `Source/`, `Tools/`, `Config/`, `BuildAndPlay.ps1`, `PlayLastLight.cmd`, `LastLight.uproject` | [Apache 2.0](LICENSE) |
| Original content: docs, screenshots, synthesized sounds, authored materials, modifications of third-party assets | [CC BY-NC 4.0](LICENSE-CONTENT.md) |

## Trademarks and non-affiliation

**Last Light is an independent, unofficial, non-commercial fan project.**

- **Not affiliated:** the project is not affiliated with, sponsored by, approved by or endorsed by:
  - the **Massachusetts Institute of Technology (MIT)**, MIT OpenCourseWare or the MIT Sailing Pavilion;
  - the City of Cambridge, Epic Games, Quixel, Sonniss;
  - any other organisation or person named here.
- **Real names, used descriptively:** "MIT", "Massachusetts Institute of Technology" and related names are
  trademarks of MIT. Real place and building names (Killian Court, the Great Dome, Building 10 and Lobby 10,
  the MIT Sailing Pavilion, Memorial Drive, the Charles River) are used only to describe where the fictional
  story is set.
- **No official MIT material:** no MIT logos, seals, wordmarks, photographs or other official artwork are
  included.
  - Buildings are modelled from public City of Cambridge GIS data and approximated by hand.
  - Signage, interiors and damage are invented.
  - The classroom is an original model loosely inspired by the layout of a public MIT OpenCourseWare
    classroom photograph. No OpenCourseWare content is reproduced.
- **Fiction:** the story, the outbreak, characters and events are fictional. Any resemblance to real persons
  or events is coincidental.
- **"MIT License":** a few tools mentioned below (Whisper, Chatterbox) are released under the "MIT License".
  That is a standard open-source software licence that takes its name from the institute's historic template.
  It does not involve the institute and implies no connection to it. This project's code uses Apache 2.0.
- **Other trademarks:**
  - Unreal® and Unreal Engine are trademarks or registered trademarks of Epic Games, Inc.
  - Fab, Quixel and Megascans are trademarks of Epic Games, Inc.
  - Sonniss is a trademark of its owner.
  - All other names belong to their respective owners.

## Included in this repository

| Component | Author / source | Licence | Where | Notes |
|---|---|---|---|---|
| Unreal Engine template content (mannequins, first-person weapons and animations) | Epic Games | [Unreal Engine EULA](https://www.unrealengine.com/eula) | `Content/Characters/Mannequins`, `Content/Weapons`, `Content/FirstPerson`, `Content/Variant_Shooter` | Epic's content, not covered by this project's licences; use it under the Unreal Engine EULA. |
| Scary Zombie Pack (model and 12 animations) | [RRR PRO MEX](https://rrrpromex.itch.io) | CC0 1.0 | `SourceAssets/Zombies/ScaryZombie`, `Content/Characters/Zombie` | Only the free CC0 pack is included, not the separately sold "Stylized Girl" pack described in the same readme. The infected variants are this project's modifications. |
| German Shepherd and Siberian Husky | [Grab3D](https://grab3d.com/models/animals/german-shepherd/) ([husky](https://grab3d.com/models/animals/husky-dog/)) | CC0 | `Content/Characters/Dogs` | Re-rigged by `Tools/dog_rig.py`; the original GLBs are not included. |
| Dog motion capture | Lei Han et al., [Figshare](https://doi.org/10.6084/m9.figshare.24968946) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | `Content/Data/DogStrides.bin` | **Attribution required**: see [`NOTICE`](NOTICE). Modified: strides selected, averaged, rescaled and retargeted. The original recordings are not included. |
| Poly Haven textures and models | Various authors, listed in `SourceAssets/PolyHaven/CREDITS.txt` | CC0 1.0 | `Content/Environment/Hero/Textures`, `Content/Props` | Raw downloads are fetched by `Tools/fetch_polyhaven.ps1`, not committed. |
| Wrecked car photoscans (4) | Renafox (3), Sircher (1), via Sketchfab | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | `Content/Vehicles/Wrecks` | **Attribution required**: see [`NOTICE`](NOTICE). Modified: cropped, levelled, scaled, decimated, new material. |
| "Dangerous" (music) | Kevin MacLeod, [incompetech.com](https://incompetech.com) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | `SourceAssets/Music` | **Attribution required** wherever the music is used: see `SourceAssets/Music/CREDITS.txt`. Used in the original trailer. |
| Cinzel, Bebas Neue (fonts) | The Cinzel Project Authors; Dharma Type | [SIL OFL 1.1](https://openfontlicense.org) | `SourceAssets/Fonts`, `Content/Fonts` | Licence texts are alongside (`OFL-*.txt`). |
| Street network | © OpenStreetMap contributors | [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/) | `SourceAssets/OSM/roads.json`, `SourceAssets/CampusWorld/roads.bin`; the plan of the sailing pavilion in `Waterfront.cpp` | The derived road database stays under ODbL 1.0. Anything shipped publicly must show "© OpenStreetMap contributors". |
| 3D buildings and terrain | City of Cambridge, MA, GIS | [PDDL 1.0](https://opendatacommons.org/licenses/pddl/1-0/) | `SourceAssets/CambridgeGIS`, `SourceAssets/CampusWorld/world.bin` | Public domain dedication; provided by the City without warranty. Source: the City's 3D data download map. |

## Not included: fetch these yourself

These are free to download but may not be redistributed as source files, so they are git-ignored.
The game builds and runs without them, falling back to procedural or synthesized versions.

| Component | Licence | How to get it | Notes |
|---|---|---|---|
| Unreal Engine 5.9 | [Unreal Engine EULA](https://www.unrealengine.com/eula) | Epic Games Launcher | Commercial releases of Unreal products carry Epic's royalty terms; this project is non-commercial. |
| Quixel Megascans (surfaces, props, decals) | Fab Standard License ([Fab EULA](https://www.fab.com/eula)) | Free on Fab; the list is in `SourceAssets/Megascans/CREDITS.txt`, import with `Tools/import_megascans.py` | Standalone redistribution is not allowed, so `Content/Megascans` (including the derived door wood) is git-ignored and was removed from the history. Megascans may appear inside finished renders, screenshots and films, which the licence allows. Some committed materials reference Megascans textures and fall back to defaults without them. |
| Sonniss GDC 2026 Game Audio Bundle | Sonniss bundle licence: royalty-free, commercial use, no attribution required, no standalone redistribution | Free from [sonniss.com](https://sonniss.com/gameaudiogdc); `Tools/fetch_film_sounds.py` and `Tools/field_audio.py` copy what is used | The raw and imported sounds (`SourceAssets/Sonniss`, `Content/Audio/Field`) are git-ignored. They appear only embedded in rendered films. |
| MetaHuman presets and generated characters | Epic Games' MetaHuman terms (see the [Unreal Engine EULA](https://www.unrealengine.com/eula)) | MetaHuman Creator | Only the builder script `Tools/metahuman_infected.py` is included. |
| Narration models | Kokoro-82M: Apache 2.0. Chatterbox (Resemble AI): MIT License. Dia 1.6B (Nari Labs): Apache 2.0. Whisper small.en (OpenAI): MIT License | Downloaded by the narration tools into `Saved/` | No model weights are committed. `Content/Audio/Story` holds campaign lines generated with Dia (the voice on channel four) and Kokoro (Jo, Eli, the pilot). Every narration voice is synthetic: no real person's voice was cloned. The Dia narrator was cast from a random seed, and the Chatterbox reference was itself a Kokoro voice. |
| Python packages for the tools (numpy, scipy, pillow, opencv-python, imageio-ffmpeg, torch, transformers, bpy) | Each package's own licence (BSD, Apache 2.0, MIT-CMU, GPL for bpy; imageio-ffmpeg fetches FFmpeg binaries under LGPL/GPL) | `pip install -r Tools/requirements.txt` | Installed by you, not bundled. They do not change the licence of this repository. |

## Renders, trailers and films

The rendered trailers and films (`Docs/Trailer/*.mp4`) are not committed; `Tools/film.py` and the trailer tools
rebuild them locally. A rendered film combines this project's work with the third-party material above.
If you share one, keep these credits with it:
- the CC BY attributions in [`NOTICE`](NOTICE);
- "© OpenStreetMap contributors".
