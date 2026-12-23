# Last Light: Killian Court

An Unreal Engine 5.9 C++ zombie-survival game set on a fictional, post-apocalyptic version of the MIT campus
in Cambridge, Massachusetts. For forty-one nights a man broadcast from the Great Dome and kept its floodlights
burning. It is Day 44, the Dome is dark, and you have followed his voice, and his two dogs, to find out why.

![The Great Dome at dawn](Docs/Screenshots/dome_dawn.jpg)

> **Independent fan project.** Last Light is not affiliated with, sponsored by or endorsed by the
> Massachusetts Institute of Technology (MIT) or any other organisation named here. Real place names are used
> only to describe the setting; the story is fiction. Code is [Apache 2.0](LICENSE), original content is
> [CC BY-NC 4.0](LICENSE-CONTENT.md), and third-party material keeps its own licence: see
> [Licence and legal](#licence-and-legal).

**Contents:**
- Getting started: [Screenshots](#screenshots), [Requirements](#requirements), [Build and play](#build-and-play),
  [Gameplay](#gameplay), [Wave defense](#wave-defense), [Your dogs](#your-dogs),
  [Story cinematics](#story-cinematics), [World](#world).
- Assets and code: [Assets and licences](#assets-and-licences), [Code](#code), [Field audio](#field-audio).
- Films: [The narrated film](#the-narrated-film-last-light-about-two-minutes),
  [Room Four trailer](#room-four-trailer), [Original trailer](#original-trailer).
- [Licence and legal](#licence-and-legal).

## Screenshots

In-engine frames from the narrated film (Lumen, hardware ray tracing, 4K, 2.39:1):

| | |
|---|---|
| ![Aerial over the campus](Docs/Screenshots/aerial.jpg) | ![One steps out from behind a tree](Docs/Screenshots/treepeek.jpg) |
| *Day 1: the campus from the air* | *Something behind the trees* |
| ![The breakout from Lobby 10](Docs/Screenshots/breakout.jpg) | ![A burning wreck on Memorial Drive](Docs/Screenshots/burning.jpg) |
| *The breakout from Lobby 10* | *Memorial Drive, burning* |
| ![The dogs](Docs/Progress/14_film_dogs.jpg) | ![The horde crossing MIT Sailing](Docs/Progress/15_film_horde.jpg) |
| *The Shepherd and the Husky* | *At night they come up out of the river* |
| ![The B2 lab by torchlight](Docs/Screenshots/basement.jpg) | ![Bullet time](Docs/Screenshots/blast.jpg) |
| *B2, by torchlight* | *Bullet time* |
| ![The fight on the bridge](Docs/Screenshots/bridge.jpg) | ![The Dome's floodlights at night](Docs/Screenshots/lights_on.jpg) |
| *The bridge* | *The last light* |

How it got here, from the first greybox render: [Docs/Progress](Docs/Progress/README.md).

## Requirements

- Windows 10/11, a DirectX 12 GPU with hardware ray tracing (developed on an RTX 4090 laptop GPU).
- **Unreal Engine 5.9** from the Epic Games Launcher (or a source build registered with UnrealVersionSelector).
- **Visual Studio 2022** with the *Game development with C++* workload (MSVC v143, Windows 10/11 SDK).
- **Git LFS** before cloning (`git lfs install`): meshes, textures and `.uasset` files are stored in LFS.
- Optional, only for the content tools in `Tools/`: Python 3.10+ with `pip install -r Tools/requirements.txt`.
  Scripts that start with `import unreal` run inside the editor
  (`UnrealEditor-Cmd LastLight.uproject -run=pythonscript -script=<path>`), not in your own Python.

The scripts find the engine by itself: `-EngineRoot <folder>`, else the `UE_ROOT` environment variable,
else the engine registered for version 5.9 (Epic Games Launcher or UnrealVersionSelector). In the
commands below, `$UE` means the folder that contains `Engine\`
(e.g. `$UE = 'C:\Program Files\Epic Games\UE_5.9'`), and they run from the project folder.

### Content you may need to fetch

Third-party sources that may not be redistributed are kept out of git (see [Assets and licences](#assets-and-licences)).
The game builds and runs without them, falling back to its own procedural or synthesized versions:

- **Field audio** (Sonniss GDC 2026 bundle, free from sonniss.com): extract into `SourceAssets/Sonniss/GDC2026`,
  then see [Field audio](#field-audio). Without it the game uses its own synthesized Court sounds.
- **Raw Megascans and Poly Haven downloads** for re-importing: the listings are in
  `SourceAssets/Megascans/CREDITS.txt` and `SourceAssets/PolyHaven/CREDITS.txt`.

## Current state

| First render | Lit campus | Realism pass | The film |
|---|---|---|---|
| ![](Docs/Progress/01_first_render.jpg) | ![](Docs/Progress/03_lit_campus_infected.jpg) | ![](Docs/Progress/10_court_realism.jpg) | ![](Docs/Progress/15_film_horde.jpg) |

Rendering: DX12 SM6, Lumen GI and reflections with
hardware ray tracing, virtual shadow maps, TSR, Nanite for scanned props. The game is
verified through headless in-game captures; hands-on playtesting is still needed.
See [the environment brief](Docs/Environment.md) for the original scope and source data.

## Build and play

Double-click `PlayLastLight.cmd` to build (first run) and play.
The launcher builds the Unreal module if it is missing. After editing C++, use the
PowerShell script below to recompile.

Save and close Unreal Editor before building; an active Live Coding session blocks
external compilation. From this folder in PowerShell:

```powershell
.\BuildAndPlay.ps1
```

The engine is found as described under [Requirements](#requirements); use `-EngineRoot '<folder>'` to override it.
Add `-BuildOnly` to compile without launching, or `-Editor` to open the editor instead.
The world is generated when Play starts (the editor viewport is initially empty).

## Gameplay

The story starts on Day One, forty-four days before the rest of it. Switching modes resets your run.

- **F1** starts the story. **Day One** first: walk to work across the court at noon in October, and then run
  (`Source/LastLight/DayOne.cpp`; nothing to fight with, R tries the run again, `?Night` skips it). Then eight chapters from sundown to the dead of night, fully voiced and subtitled.
  Follow the voice on channel four to the sailing dock, restore the drive's power, decide what to do about
  the two students behind a closet door, search his lab in B2, call for help from Harvard Bridge, hold the
  rooftop pad, and finish at the Dome (`Source/LastLight/Story.cpp`).
  More chapters are being added; the script is in [Docs/Story.md](Docs/Story.md) (full spoilers).
- **Pacing:** infected arrive in packs of one to four with quiet between them. When pressure peaks they are held
  back for 20 seconds. The quiet has its own events: footsteps, a figure that is gone when you look again, the
  dogs growling at nothing, a torch that cuts out.
- **F2** starts six waves in Killian Court. Seal the Dome to win.
- **F3** starts free roam without enemies. Run across Harvard Bridge to the Esplanade or press
  M to cycle through eight landmarks. F4 hides the HUD and weapon. F6 cycles dynamic weather,
  clear skies, a thunderstorm and night.
- **Tab** shows the field pack. H treats infection and injuries. C crafts a kit for two scrap.
  B spends three scrap on a barricade on clear level ground. Objectives and kills yield scrap.
  Release Shift to recover stamina. Press V to escape a grab.
- **Infected** include drifters, stalkers, screamers, brutes, sleepers and pack hunters.
  Hit a screamer before its call finishes. Brutes break barricades. Leg hits slow pursuit.
- **Dying** in the campaign costs the chapter, not the campaign: R picks up where the chapter began, with what you
  carried into it. During the last stand the generator stalls once and has to be restarted by hand.

## Checks and captures

- `Tools/check.ps1` runs all seven automated gameplay checks headless, three at a time (about a minute).
- Add `-StoryReel` to the game's command line and a scripted player walks the whole campaign along its own objective
  markers, fighting as it goes. It saves a frame a second to `Saved/Reel` and logs where it got stuck or died.
  `-ReelDie` also kills it once in every chapter to exercise the checkpoints. `-FightReel` plays two waves instead, and
  `-WaveReel` fights all six and seals the Dome (`-ReelDoor` skips to the sealing).
- `Tools/package.ps1` cooks and stages a standalone Win64 build into `Saved/Packaged` (run `Tools/bake.ps1` first).
  Anything handed to others must follow [the third-party notices](THIRD_PARTY_NOTICES.md).
- `Tools/look.ps1 [-Shots dock,court,...]` captures the player's view of each chapter into `Saved/Look`.
- `-DayOne -StoryReel` plays the opening too. `Tools/day_audio.py` makes its voices (temporary, Kokoro), loops and cues,
  and `Content/Data/Mouths.bin`, the mouth shapes that move the speakers' faces.
- `Tools/story_audio.py` mixes and imports the campaign's voices and score cues (`Content/Audio/Story`).

## Wave defense

- **Waves** bring 9 to 24 infected (6 + 3 per wave) with a 12-second break between waves.
  Up to 6 to 14 can be alive at once (4 + 2 per wave, capped at 14), spawning every 1.2 to 3 seconds.
  A screamer can call one hunter from the remaining wave. The opening cinematic counts toward the wave.
  Crawlers appear in wave 2 and runners in wave 3. About 35% of walkers lurk
  until disturbed. Their shriek alerts nearby infected. With three or fewer
  left, the HUD shows the direction and distance to the nearest one.
  The lone feeder takes a slot but can be left undisturbed to finish the wave.
- **Encounters:** victims lie in blood-soaked leaves, some with feeders crouched over them.
- **Final objective:** after wave 6, reach the entrance beneath the Dome and hold E for
  three seconds. Up to five stragglers can be alive at once, arriving four seconds apart.
- **Weapons** include a crowbar, baseball bat, machete, fire axe, service pistol
  (12 rounds) and automatic carbine (30 rounds). Headshots do triple damage.
  Gunfire wakes nearby infected. Look near the steps for both guns.
- **Combat feel:** hit-stop, camera kick, knockback by weapon weight, blood spray that
  splatters any surface, spreading blood pools, ragdoll deaths flung by the blow, and
  decapitation on blade, heavy and head-shot kills with an arterial jet.
- **Infected** track you with their heads and shoulders, stagger away from impacts,
  and blend between shambling, rushing, feeding and attacking. Watch for the windup
  and sidestep after they commit. Jump over a crawler's strike.
- **Shove** interrupts attacks in front of you. It takes 3.2 seconds to recover
  and cancels a reload. A quick shove or hit can interrupt a lurker's alarm.
- **Flares** distract infected within 25 m of the landing point for the remainder
  of an eight-second burn. They break away if hit or if you get too close. Start
  with two flares and earn one after each wave, up to three.
- **Pickups:** medkits (+40) and ammo (+12) respawn on the paths; zombies drop some.

| Input | Action |
| --- | --- |
| WASD / mouse | Move / look |
| Shift / Space | Sprint / jump |
| Space or Enter during a cinematic | Skip the current sequence |
| Left mouse | Attack / fire |
| Right mouse | Aim with a firearm |
| R | Reload a firearm or restart after death or victory |
| V | Shove |
| Q | Throw a flare toward the crosshair |
| J / L | Send a dog for a field kit / ammunition |
| K | Switch between heel and assist, cancelling active fetches |
| Tab | Check the dogs' assignments and recovery times |
| 1-6, mouse wheel | Switch weapon |
| F | Flashlight |
| Hold E | Interact at the story objective or seal the Dome after wave 6 |

## Your dogs

The German Shepherd and Husky ([portrait](Docs/Progress/08_shepherd.jpg)) travel with you in story,
wave defense and free roam. They match your pace and regroup if separated. In assist mode the
Shepherd goes for the legs of approaching infected. The Husky protects your flanks, knocks back
close attackers and can break a grab. Call them to heel to stop attacks. They ignore dormant
feeders and sleepers, and will not block your shots.

Press **J** for a kit or **L** for 12 rounds. Both dogs can fetch either item. Press both
keys to send them on separate trips. The dogs look for visible pickups within 30 metres
and physically carry them back. Kits go into your field pack even at full health. Use **H**
to treat wounds. Cancelling a trip or losing the route leaves the pickup at its original spot.
The mission supplies on the dock still require holding E. Use `-NoDogs` to play solo.

Run `-VerifyDogs -NoCinematics -benchmark -nullrhi` for companion checks. For video frames
of the opening shot with both dogs, add `-DogReel` to the offscreen expedition check.
For individual Shepherd and Husky portraits, use
`-DogPortraits -ResX=1200 -ResY=1200` in a separate run. The PNGs go into `Saved`.

The companion meshes and 4K texture maps come from Grab3D's CC0
[German Shepherd](https://grab3d.com/models/animals/german-shepherd/) and
[Siberian Husky](https://grab3d.com/models/animals/husky-dog/). The game uses the
rigged assets in `Content/Characters/Dogs`. It drives the legs, neck, head, tail
and carried items from `Source/LastLight/DogModel.cpp`.

To rebuild the assets, place the original `german-shepherd.glb` and `husky-dog.glb`
in `Saved`. Run `Tools/rig_dogs.py` once (Python 3.13, bpy 5.3.1) for the texture maps, then `Tools/dog_rig.py`
with Python, NumPy, SciPy and OpenCV.
Then run `Tools/import_dog_rig.py` with Unreal's PythonScript commandlet.
For the fur, run `Tools/dog_fur.py`, then `Tools/import_dog_fur.py` the same way with `-AllowCommandletRendering`.
Do both every time the skin changes, because the hairs are bound to it.
For the strides, extract `raw_bvh_data.zip` from the
[recorded dog](https://doi.org/10.6084/m9.figshare.24968946) (Lei Han et al., CC BY 4.0) into
`Saved/DogMocap/raw`. Run `Tools/dog_mocap.py cache`, then `Tools/dog_motion.py`.
These steps are only needed when changing the rigs or source models.

## Story cinematics

Four skippable sequences follow the campaign across nine shots. The opening moves from the
river to the sailing pavilion and the dock supplies before both dogs take their positions.
Restoring power switches on the
bridge lights and pavilion lamps. Calling rescue reveals
the inbound helicopter. After boarding, the camera follows
the flight out over the Charles and shows the outcome of the Field School decision.

Story encounters and the rescue countdown wait while the camera is away. Skipping still
restores the power and keeps the full 38 seconds until rescue. Add `-NoCinematics` to the
game launch to disable story and wave sequences, or use F3 for free roam.

For a camera review, use the game launch above with `-VerifyExpedition -benchmark -fps=30`.
The test moves between objectives automatically and takes the rescue branch.

- Add `-RenderOffscreen -StoryFrames` to capture each midpoint in `Saved/Story_*.png`.
- Add `-RenderOffscreen -StoryReel` to capture every cinematic frame in `Saved/StoryReel/`.
  A 1280 × 720 run takes about 1 GB. Repeated runs reuse frame names.
- Add `-nullrhi -SkipStoryChecks` to exercise early skips. Look for `Expedition check PASS`
  and the live light count in the log.
- Use `-VerifyCinematics -benchmark -nullrhi` separately for the 13 wave sequences.

## World

- **Killian Court and Building 10:** survey massing in scanned limestone, a hand-built Ionic
  portico, entablature with dentils, granite steps, the Great Dome, and recessed windows
  (many boarded up, a few still lit).
- **Post-apocalyptic dressing (Quixel Megascans):** a failed military checkpoint (concrete
  barriers, sandbags, pallets, tires), burning drums with embers, rubble spilled from the
  wings, litter, cones, dead trees, overgrown grass and weeds, leaf drifts, and decals for
  leaf litter, mud, cracks, oil, water-leak streaks, moss, footprints, tire tracks and blood.
- **Around the court:** the 40 buildings that stand near the Dome and Memorial Drive, taken from the City
  of Cambridge survey (`Tools/build_near.py`) and given real depth: recessed sashes, pilasters, spandrels,
  cornices, blinds and boarded windows (`Source/LastLight/Facades.cpp`). The far city is not built.
  Lawns, jointed slab walks, ivy hedges, planes and fallen leaves lie between them.
- **Baked world:** the C++ world is generated, then baked to Nanite meshes on your machine
  (`Tools/bake.ps1`, run by `BuildAndPlay.ps1` when needed; `Content/Baked` is not in git). Without a bake
  the game still runs, more slowly. `-PerfLog` prints frame times.
- **The river:** Memorial Drive, the Charles, the Harvard Bridge (arched spans, granite piers,
  lamps) and the Back Bay skyline with the Prudential and Hancock at their real bearings.
- **Light:** late-fall sunrise from the east-south-east, morning mist, failing power
  (most lamps dead, some flickering).
  - Window light follows the day cycle. Lobby 10, campus windows and the Back Bay
    skyline glow at night, but by day they show only a faint warm glimpse through dusty glass.
  - Back Bay is mostly dark: the grid is down.
  - Shaded walls take a 2.2× skylight boost so open shade reads as cool morning light
    (`-SkyBoost=` overrides it).
  - Grime streaks run down from the sills of upper windows around the court.

## Assets and licences

Every third-party asset, its author, its licence and whether it is in this repository is listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md); the attributions that must travel with the work are in
[NOTICE](NOTICE). In short:

- Poly Haven (CC0): `SourceAssets/PolyHaven/CREDITS.txt`.
- Quixel Megascans via Fab (free, Fab Standard License):
  `SourceAssets/Megascans/CREDITS.txt`.
- Zombie model and animations (CC0): `SourceAssets/Zombies/import_report.json`.
- City buildings (City of Cambridge GIS) and streets (© OpenStreetMap contributors, ODbL —
  attribution required in a shipped game): `SourceAssets/OSM/CREDITS.txt`.
- Wrecked cars: photoscans under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), via the
  Objaverse index. All four were cropped (ground and debris removed), levelled, scaled to real size,
  decimated and given a lit material (`Tools/wreck_prep.py`, `Tools/import_wrecks.py`):
  - "Destroyed Car 1 (raw scan)", "Destroyed Car 03 (raw scan)" and "Gutted Car (free raw scan)" by
    Renafox (sketchfab.com/3d-models/destroyed-car-1-raw-scan-31b37f29fa824bff9f49a8691b962042,
    …/destroyed-car-03-raw-scan-483fe7f26336463fba66638ca4200c5a,
    …/gutted-car-free-raw-scan-b64174d7bea644a7b86f8d1aa980dc51)
  - "Wrecked 2003 BMW M5" by Sircher (sketchfab.com/3d-models/wrecked-2003-bmw-m5-3d7710b71a0f4bf6b9fa49477411680a)

Rebuild order (Unreal commands: `UnrealEditor-Cmd <project> -run=pythonscript -script=<file>`,
or `-ExecutePythonScript=<file>` where noted):

1. `Tools/fetch_polyhaven.ps1`; `Tools/build_hero_assets.py`; `Tools/import_gameplay_assets.py`;
   `Tools/add_world_materials.py`; `Tools/world_facades.py`; `Tools/limestone.py` (the coursed, weathered stone and
   the window glass; it replaces `MI_Ashlar`, `MI_DressedStone` and `M_Glass`)
2. `Tools/import_megascans.py`, `Tools/import_decals.py`, `Tools/add_gore_assets.py`
   (`-ExecutePythonScript`; they need editor subsystems)
3. Outside Unreal: `python -I Tools/build_campus_world.py` and `python -I Tools/build_roads.py`

Review capture (waits for shaders, then saves 1920×1080):
`UnrealEditor-Cmd LastLight.uproject /Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode -game -RenderOffscreen -benchmark -HeroShot=<folder>/shot.png [-ShotX= -ShotY= -ShotZ= -ShotYaw= -ShotPitch=] [-ShotWeapon=4] [-ShotCombat]`

Add `-DayOne -Explore -HourOffset=150 -Weather=1` for the campus as it was on Day One, before any of it: autumn
trees, a mown lawn, whole windows and fourteen people (`HeroScene.cpp`, `People.cpp`). `-ShotFov=` sets the lens.
The leaves need `Tools/autumn_leaves.py` (cut from the Megascans
maple decal) and the students need the MetaHumans below; without them the trees stay bare and nobody is there.

Use `-ShotDuel` for a single close attacker or `-ShotLure` to throw a flare after
the camera settles. Run `-game -VerifyInfected -benchmark -nullrhi` on the same
map for a short encounter test. Search the game log for `Infected checks PASSED`.

Run `Tools/infected_skin.py` through Unreal's Python commandlet to rebuild the
infected material. The runtime binds it directly, including on meshes with an empty
material slot. For the original synthesized effects, run
`python Tools/build_court_audio.py` with NumPy and SciPy, then run the same script
through the Python commandlet to import the WAV files.

## Code

- `Source/LastLight/InfectedAnim.cpp` handles clip sampling, pelvis motion, pose blending and upper-body reactions.

- `Source/LastLight/CampusGame.cpp`: waves, weapons, pickups, zombie AI and gore, HUD, survey buildings and windows.
- `Source/LastLight/HeroScene.cpp`: lighting, terrain, trees, portico, props, Megascans dressing, river, bridge, skyline, city and streets.
- `Config/DefaultInput.ini`, `Config/DefaultEngine.ini`: bindings, map, game mode, rendering features.

## Day 41 build notes

The playable Windows development build uses the installed UE 5.9 editor runtime.
The skyline, waterfront and fictional field sites are approximations. The students use
Unreal mannequin models. Four infected meshes share a rig, textures and existing animation
clips. Runtime posing adds foot placement, low obstacle vaults, head tracking and hit reactions.
Weather includes a 15-minute day cycle, wind, rain, wet roads, moving water, thunder and fog.

- `Source/LastLight/Expedition.cpp` contains the campaign, inventory, extraction and travel.
- `Waterfront.cpp`, `FieldStations.cpp` and `CharlesWeather.cpp` build and animate the new locations.
- `Tools/infected_variants.py`, `Tools/river_weather.py` and `Tools/basin_audio.py` generate assets.
- Add `-VerifyExpedition -benchmark -nullrhi` to the game launch to sample ground and clearance
  along 12 routes and simulate objective interactions. The test teleports between sites.
  Search the log for `Expedition check PASS`. A full manual playthrough is still needed.
- See [the sailing pavilion](Docs/Progress/06_charles_mit_sailing.jpg).

Jaw motion uses weighted material displacement. Obstacle avoidance uses local sweeps
and separation, so complex blockages may still trap enemies. The Megascans full trees
need the Fab plugin in the editor.

`-VerifyCourtPhysics` still checks the suitcase drop, impulse and reset.

Killed infected use a 13-body ragdoll built at runtime (`Source/LastLight/Ragdoll.cpp`). The imported
`SK_Zombie_PhysicsAsset` has only two bodies, because the mesh is authored in metres. Bodies settle after
6 seconds. After 30 seconds they sink away, or vanish at once if off screen. At most 16 stay at a time.
Add `-VerifyRagdoll -benchmark -nullrhi` to check that every body type ends up on the ground and is
cleared (`Ragdoll checks PASSED`). Use `-HeroShot=... -ShotCorpses` to capture four fresh kills.

Hit reactions (`Source/LastLight/HitReact.cpp`) work as follows:
- Living infected carry the same bodies, kinematic until struck.
- A hit hands the chest, head and arms to physics for 0.5 to 0.9 seconds. The impulse lands where the
  blow struck, and physical-animation motors pull the pose back. A heavy blow moves the head about
  24 cm. Brutes take less than half the impulse.
- A second leg hit drops a walker or runner (not a brute) into a crawl.
- Capture with `-ShotDuel -ShotReact` or `-ShotDuel -ShotDowned -ShotPitch=-38`.
- `-ReactMotor=` and `-ReactKick=` scale the motor strength and impulse for tuning.

## The Charles

The water is one wave model shared by the material (`Tools/river_weather.py`, M_Charles,
Single Layer Water) and gameplay (`Source/LastLight/CharlesWaves.h`).
- Eight Gerstner waves, spread around the wind, move the surface.
- 48 wind-wave components with gravity-capillary dispersion add the fine detail.
- The two wave tables must stay identical.
- Boats sample the surface under bow, stern and gunwales.
- Swimming (`Swimming.cpp`): you float with your eyes just above the waves and pay stamina, and
  you climb out at any ledge up to 2.3 m (Space, or swim into it).
- Drowned bodies float and drift downwind.
- Splashes, strokes, floating bodies and boats send expanding ring ripples through 12 material slots.
- Bullets that reach the water throw up a spout.
- Run `-VerifyWater -benchmark -nullrhi` and search the log for `Water checks PASSED`.
- Capture with `-ShotSplash`.

## The Great Dome and Lobby 10

Rebuilt from photographs (`CampusGame.cpp`, BuildCampus). The dome rises 0.8 R above a drum of radius
17.8 m. From the bottom up:
- the ashlar drum with the MCMXVI tablet and 64 frieze panels;
- the cornice and the set-back upper drum;
- the lead and copper lip, then five stepped rings;
- the stone saucer and the verdigris oculus.

The portico frieze carries MASSACHVSETTS INSTITVTE OF TECHNOLOGY. Behind the columns:
- the five centre bays are steel-framed glass walls, with bronze doors and hoods in the middle three;
- the outer bays keep ordinary windows.

Day 41:
- some panes are smashed out and low ones are boarded;
- a HELP / DAY 41 sheet hangs between the centre columns;
- spray paint, blood on the doors, run-off streaks down the drum and weeds in the cornices;
- the lobby is dark by day and glows a weak, stuttering amber at night (a failing generator).

The steps do not receive decals or the litter layer.

## Day 41 layout and lights

Killian Court follows one story (`HeroScene.cpp`, Apocalypse). Survivors hold Building 10. The National
Guard checkpoint in front of it failed in the first week, and the evacuation queue that led to it was
overrun.
- **Checkpoint:** a barrier line with a coned entry lane, two cones knocked flat, sandbagged posts and
  squared-up supply pallets.
- **Fires:** only on the forecourt, where the survivors keep watch.
- **Queue:** belongings dropped along the court's axis, densest near the barriers. The suitcase lies
  beside its owner, and wind has blown some bags against the wings.

The grid is down:
- the court's street lamps, the Back Bay crown lights and the city windows are dark;
- Memorial Drive, the bridge and the sailing pavilion share one circuit, tagged `DriveLight` / `DriveGlow`;
- that circuit lights only after story mode's "restart the power" objective (`SwitchGrid`).

`-VerifyCourtPhysics` now prints `Court physics checks PASSED` and exits.

## Cinematics pause the fight

During any cinematic, every infected outside the shot holds still. The ones staged in the shot may
move but cannot attack, and they stop short of the player. A grab is released when a cinematic starts,
and attacks stay off for 1.5 seconds after it ends. `-VerifyCinematics` places an infected beside the
player and checks that it does not move.

## How the dogs move and behave

The dogs walk, trot and gallop with the strides of a recorded dog (`DogModel.cpp`,
`Content/Data/DogStrides.bin`):
- thirteen clips, from standing to 6 m/s, are blended by speed;
- the spine, shoulder blades, hocks and toes follow the recording, and the spine curves into turns;
- each paw is then set on the ground under it with fixed bone lengths;
- looking, sniffing, sitting, lying, biting and shaking are layered on top in code.
`-DayOne -Explore -DogStage` lines both dogs up at nine speeds; `-DogStrip` also saves every second
frame to `Saved/DogStrip`.

Behaviour (`FieldDog.cpp`, Mood):
- beside a stationary handler they sit after 2.5 seconds and lie down after 12 to 16;
- they sniff the ground now and then;
- they carry their heads low with ears forward and tails up when infected are hunting within 16 m,
  and bark at them;
- they growl when they attack and pant audibly after a run;
- out of the river they stop and shake from head to tail, throwing water.

The fur is about 200,000 separate hairs a dog, grown along the skin from the nose back (`Tools/dog_fur.py`).
It darkens and slicks down after a swim, and thins with distance. In the court at 1440p it costs about 3 ms a frame.
`-NoFur` leaves it off; `-DogStage -DogNear=0 -DogTurn=60` stands one of each in front of the camera, `-DogWet` wets them.

Coats (`Tools/dog_coat.py`, run through the Python commandlet with `-AllowCommandletRendering`):
- the scans are desaturated and dusty, with mud on the legs and belly;
- the coat stays dark and slick for a few minutes after a swim.

The dogs use the field recordings described below when available. `Tools/build_court_audio.py`
provides the original synthetic sounds as a fallback.
Capture the dogs at rest with `-Explore -ShotDogs -HeroShot=... -ShotTime=7` (sitting) or `-ShotTime=18` (lying).


## Field audio

The game and the Room Four trailer share the local Sonniss GDC 2026 library. The game
uses 43 edits, including alternate dog calls, infected voices, weapons, impacts and
swim strokes. Wind, rain, water and fire loop across their edits. The original
Court bank remains available on machines without the recordings.

To rebuild, extract the files listed in `Tools/make_trailer.py` into
`SourceAssets/Sonniss/GDC2026`. Keep the source recordings and imported Field bank local.
Run these commands from the project root with NumPy, Pillow and imageio-ffmpeg installed.

```powershell
python Tools/field_audio.py
& "$UE/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$PWD/LastLight.uproject" -run=pythonscript -script="$PWD/Tools/field_audio.py" -AllowCommandletRendering -RenderOffscreen -unattended -nosound -nop4
```

## The narrated film (Last Light, about two minutes)

Day 41: a man whispering into a radio in the dark. Day 1: a sunny morning at MIT, cut with flashes of what
is coming; the wind lifts the leaves off blood, something crawls in the distance, the lights die to screaming
and the infected break out of Lobby 10. The buses, the last helicopter, the dogs. Day 41 again: a flickering
lamp, the B2 lab, the classroom doorway, a horde crossing MIT Sailing, the fight in speed ramps and bullet
time, silence, the Dome's floods, the title, and an answer on the radio. Stills: `Docs/Trailer/film_stills.jpg`.

1. Takes, 2.39:1 at 4K: `UnrealEditor-Cmd LastLight.uproject /Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode -game -Trailer -Film -TrailerOut=Trailer/Film -RenderOffscreen -windowed -ResX=3840 -ResY=1608 -benchmark -fps=30 -unattended -nosound`
   (`-TrailerOut=Trailer/FilmTest -ResX=1280 -ResY=536` and `python Tools/film_sheet.py Saved/Trailer/FilmTest` to review a pass).
   The cut reads the selected frames from `Saved/Trailer/FinalFrames` (`film/` and the original trailer's `original/`).
   To redo one shot, render it alone with `-TrailerFrom=N -TrailerCount=1 -TrailerFrameBase=<its first frame in
   FinalFrames/film/shots.txt> -TrailerOut=Trailer/<folder>`, then `python Tools/film_merge.py Saved/Trailer/<folder> <Shot>`
   (copies the frames and their sounds, and rebuilds `FinalFrames/InOrder`, every frame in playing order).
2. Narration: `Tools/narrator_dia.py` (Dia 1.6B by Nari Labs, Apache 2.0, cloned from one cast take; every line
   checked word by word with Whisper small.en, MIT) writes `Saved/Trailer/Narration3`; `Tools/narration_trim.py`
   removes run-on words. Dia goes in `Saved/TTSTools`, weights in `Saved/TTSModels` (`HF_HOME`). Earlier voices:
   `Tools/narrator_models.py` (Chatterbox) and `Tools/narrator.py` (Kokoro).
3. Extra recordings: `python Tools/fetch_film_sounds.py <folder with the Sonniss GDC 2026 bundle zips>`.
4. `python Tools/film.py` writes `Docs/Trailer/LastLight_Film.mp4` (local, not committed) with a soft subtitle track (`LastLight_Film.srt`).
   `--burn` writes `LastLight_Film_Subtitled.mp4` with the subtitles in the lower letterbox bar; `--remux` rebuilds
   only the sound into the existing cut; `--audio` writes the mix; `--stems` also writes the piano alone;
   `--test` cuts a quick 720p version. The picture is graded on the GPU (PyTorch with CUDA) when available.

Score and sound, all in `film.py`: a modelled grand piano (rolled sus4, 7th and 9th chords on the cuts, D major
turning minor at the blood), synthesized trailer drums with reversed swells and sub drops, Sonniss GDC 2026
recordings (licensed, not redistributed) and the game's own sounds on their frames. Subtitles follow film SDH
style: speaker labels where needed, italics for voices off screen, sounds in brackets. The classroom's surfaces
come from `Tools/interior_material.py` (`M_Interior`) and `Tools/door_wood_prep.py` (door wood made from the
Megascans plank scan, kept out of git); blood pools from `Tools/blood_pool_material.py`. Fonts: Cinzel (SIL OFL);
subtitles in the system Arial (DejaVu Sans elsewhere). Car scans: see Assets and licences.

## Room Four trailer

Rendered locally (not in the repository): `Docs/Trailer/LastLight_RoomFour.mp4`, its score
`Docs/Trailer/RoomFour_Score.wav` and captions `Docs/Trailer/LastLight_RoomFour.srt`.

Jo's radio call leads from the classroom to the dogs and back. The 1920 × 804,
30 fps cut combines six new Unreal takes with selections from the original 4K shoot.
`Tools/room_score.py` synthesizes the piano, strings and percussion against the
cut points in `Tools/room_four.py`. The music falls silent for the last transmission.
The standalone stereo WAV starts at frame zero and runs the full length of the cut.

1. Keep the original numbered frames from the render below. To regenerate the new
   takes, run the following command. It writes frames starting at 4000.

   ```powershell
   & "$UE/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$PWD/LastLight.uproject" '/Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode' -game -Trailer -RoomFour -TrailerFrom=27 -TrailerCount=7 -TrailerFrameBase=4000 -RenderOffscreen -windowed -ResX=1920 -ResY=1080 -benchmark -fps=30 -unattended -nosound -nosplash
   ```

2. Jo uses the stock Kokoro `af_nicole` voice. Install it locally with
   `python -m pip install --target Saved/VoiceTools kokoro-onnx==0.6.1`.
   Place `kokoro-v1.0.onnx` and `voices-v1.0.bin` from the
   [Kokoro ONNX model release](https://github.com/thewh1teagle/kokoro-onnx/releases/tag/model-files-v1.0)
   in `Saved`. Run `python Tools/jo_radio.py` to perform the lines.
3. With the Sonniss sources, fonts, NumPy, SciPy, Pillow, OpenCV and imageio-ffmpeg
   available, run `python Tools/room_four.py` to export the film, captions and score.
   The `--audio` option rebuilds the WAVs and captions without updating the MP4.

## Original trailer

`Docs/Trailer/LastLight_Trailer.mp4` (rendered locally, not in the repository) is a 59 s, 4K (2.39:1) trailer. It uses sound effects only, with no music.

1. Render the shots (Trailer.cpp directs them):
   `UnrealEditor-Cmd LastLight.uproject "/Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode" -game -Trailer -RenderOffscreen -windowed -ResX=3840 -ResY=2160 -benchmark -fps=30 -unattended -nosound`
   - Frames go to `Saved/Trailer/Frames` and the cue to `Saved/Trailer/shots.txt`.
   - `Saved/Trailer/events.txt` logs every sound the game played during the render, with its frame, gain, distance from the lens and pan.
2. To re-render a few shots, add `-TrailerFrom=N -TrailerCount=K -TrailerFrameBase=B`. Pick a frame base that doesn't overlap the full render. The cue goes to `shots_partial_N.txt` and overrides the full render's cue.
3. Run `python Tools/make_trailer.py` to grade, letterbox and title the frames, mix the sound and encode the result. `--audio` builds only the mix.

The structure is story first:
1. A prologue in day stamps:
   - Day 1 over MIT;
   - Day 3, the jam on Memorial Drive;
   - Day 9, the last evacuation flight;
   - Day 41 at the sailing pavilion;
   - the silent Dome;
   - a barrel someone still feeds.
2. The reveal.
3. The fight, with speed ramps: slow motion through each impact.
4. The dogs: they run, charge down the dock, square up, take an infected down and fetch the kit.
5. The fuel-drum blasts and the last stand.
6. A flash-cut montage and the title.

Gameplay sounds are placed by event:
- Each gunshot, impact, bark, growl, explosion and thunderclap is placed on the frame the game produced it.
- Each is panned and attenuated by its distance from the lens.
- Each uses real recordings layered with the game's own sound.

Credits:
- Fonts: Cinzel and Bebas Neue (SIL OFL), in `SourceAssets/Fonts`.
- Music: "Dangerous" by Kevin MacLeod (incompetech.com), licensed under CC BY 4.0
  (`SourceAssets/Music/CREDITS.txt`).
- Sound effects: the Sonniss GDC 2026 Game Audio Bundle (royalty-free). The raw recordings are kept out of git and must not be redistributed. `make_trailer.py` lists the files it uses, which are extracted into `SourceAssets/Sonniss/GDC2026`.

MIT is not affiliated with this project and has not endorsed it.

## Fire, explosions and wrecks

- **Fire (Fire.cpp, Tools/fx_materials.py).**
  - Flames, smoke, fireballs and dust are procedural materials on cards that turn to face the camera every frame.
  - Their 3D noise evolves over time, so they boil rather than slide.
  - Embers rise on the updraft, and each fire has a flickering shadow-casting light.
  - Burn barrels, the road flares at the Dome checkpoint and burning wrecks all use it.
- **Fuel drums (Blast.cpp).**
  - Shoot one and it explodes into a fireball that cools into black smoke, with a ground-level dust ring and sparks.
  - Torn drum debris is simulated by Chaos physics.
  - Every infected within 7 m is thrown and scorched, loose physics props are knocked away, and a nearby drum goes up a beat later.
  - The wreck keeps burning for 45 s.
- **Traffic (Wrecks.cpp).** The evacuation jam on Memorial Drive and the Harvard Bridge:
  - cars abandoned with doors open, rear-ended, nosed into the median, flipped, or burnt out to the shell;
  - one lane is left clear, the way people walked out.

## The infected crowd (Variety.cpp)

Each infected gets its own:
- build: female or male proportions, gaunt or heavy, an elderly stoop;
- age: grey hair, creases and spots for the old;
- skin tone, hair colour and stubble;
- muted, re-dyed jacket and trousers;
- veins, wounds, and a cadence, so a crowd never walks in step.

The face texture is never streamed at a lower resolution. Pores and fine creases are procedural, so faces stay sharp in close-ups.

## Dogs at a gallop

The run is a transverse gallop:
- footfalls go hind-left, hind-right, fore-left, fore-right;
- the stride lengthens to about 3.3 m at 3 strides a second;
- each planted paw stays planted, with the stance sized to the leg's reach;
- in swing, the forelegs tuck high and overreach;
- the body rocks nose-up over the hind drive, with a flight phase.

A shepherd's bite takes an infected down.

## The Great Dome (rebuilt against roof-level and court photographs)

- **Rise:** the dome rises 0.56 of its diameter above Building 10's roof, in this order:
  - a plinth band with a ring of small square windows;
  - the plain main drum carrying the MCMXVI tablet;
  - a frieze of upright panels and a projecting cornice;
  - the set-back upper drum;
  - five lead stepped rings;
  - the stone saucer and its oculus.
- **Survey prism removed:** the Cambridge GIS model's faceted 12-sided drum prism was skipped, because it showed as a pale pedestal under the dome.
- **Attic:** a plain attic sits over the portico between the inscribed entablature and the drum. From the court, it hides the lower drum, as in the photographs.
- **Campus survey:**
  - each survey building gets its own facade: limestone for the Maclaurin group, otherwise brick, concrete or buff;
  - each gets its own roof: tar, dark membrane or light membrane;
  - roofs carry plant: AC units, penthouses, vent stacks, skylights and masts.
- **Night:** in the trailer's final shot, survivors run the Dome's floodlights off a generator. It is the last light in a dark city.

## MetaHuman people and infected

- **Setup:** MetaHuman Creator, with its Core Data, is enabled in the project.
- **Builder:** `Tools/metahuman_infected.py` turns a cross-section of the presets (men and women, young to old) into infected candidates:
  - it duplicates each preset;
  - it rigs it (Epic cloud);
  - it fetches texture sources (Epic cloud);
  - it assembles it with the optimized pipeline.
- **The living:** the same script builds the people of Day One: set `MHI_DEST=People`, `MHI_CAST=Celeste,Mateo` and
  `MHI_QUALITY=HIGH`. `People.cpp` sits them down, poses them in code and moves their faces and eyes.
- **Their clothes:** the presets come barefoot in a T-shirt and shorts. `Tools/people_wear.py` (numpy, scipy, OpenCV) cuts
  jeans, slim jeans, chinos or cargo trousers, one of seven tops (tee, jumper, hoodie, coat, flannel shirt, rolled flannel,
  open jacket), socks and laced trainers from each body, and `Tools/import_wear.py` dumps the bodies (`WEAR=dump`)
  and skins the result (`WEAR=build`, run with `-AllowCommandletRendering`). The meshes stay in `Content/MetaHumans`.
  The shader (`DYE` in `import_wear.py`) adds tartan, hoops, argyle, knitted yokes, tweed, corduroy, camouflage, buttons,
  pockets and stitching; `Tools/wear_prints.py` draws the chest prints, all invented. `WEAR_SET=B` builds a second outfit.
- **Portraits:** `-DayOne -Explore -Portrait=Mateo -Dist=80 -Side=25` with `-HeroShot` keeps the camera on one face.
- **The infected:** ten of the Day One people come back infected, men and women, young to old (`Source/LastLight/Turned.cpp`).
  - The old CC0 model still does the walking, hit boxes and ragdoll, unseen; each frame its pose is carried over to the person.
  - `Tools/turned_materials.py` builds their skin, eyes and clothes: pallor, veins, bites, blood round the mouth, rips and
    dirt, with wounds where the blows land. They snarl with their own faces. About half have cloth torn right off, a sleeve
    or a trouser leg in ribbons (`M_TurnedTorn`; `-Rags` tears everybody's).
  - Without the MetaHumans the game falls back to the old model; `-OldInfected` forces it.
  - To look at them: `-Waves -Lineup=5 -Away=330 -Apart=95 -Turned=0 -ShotTorch`, and `-Face=<0-9>` for one face.
- **Licence:** generated MetaHuman content stays in `Content/MetaHumans` (git-ignored; Unreal Engine use only).

## Licence and legal

- **Code** (`Source/`, `Tools/`, `Config/`, build scripts and project files): [Apache License 2.0](LICENSE).
- **Original content** (docs, screenshots, the game's synthesized sounds, materials and other assets made for
  this project): [CC BY-NC 4.0](LICENSE-CONTENT.md). Credit "Last Light by Vipin Karthikeyan"; no commercial use.
- **Third-party material** keeps its own licence:
  - Epic Games' template content: Unreal Engine EULA;
  - CC0 assets from Poly Haven, Grab3D and RRR PRO MEX;
  - the CC BY car scans and music, which need credit;
  - the OFL fonts;
  - OpenStreetMap ODbL data;
  - City of Cambridge PDDL data.

  Megascans, Sonniss recordings, MetaHumans and the narration models are **not** in this repository; you
  download them yourself under their own terms. Details: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
  Attributions: [NOTICE](NOTICE).
- **Not affiliated with MIT.**
  - Last Light is an independent, unofficial, non-commercial project. It is not affiliated with, sponsored
    by or endorsed by the Massachusetts Institute of Technology, MIT OpenCourseWare, the MIT Sailing Pavilion,
    the City of Cambridge, Epic Games or anyone else named here.
  - "MIT" and related names are trademarks of MIT. Place and building names only describe the fictional
    story's setting.
  - No MIT logos, seals or official artwork are used.
  - The "MIT License" used by some third-party tools is a generic software licence, unrelated to the institute.
- **Fiction:** the outbreak, characters and events are invented; any resemblance to real people or events is
  coincidental. All narration voices are synthetic; no real person's voice was cloned.
- **Not legal advice:** the summaries in this repository are a good-faith guide. The linked licences govern.
  Rights holders with a concern: please open an issue.
