# MIT environment target

The target is a photorealistic winter campus, including west-campus housing.
The current generated courtyard is a gameplay blockout, not the final environment.

## Geographic scope

Start at Building 10 / Great Dome and Killian Court, with the Charles across
Memorial Drive. Extend west to Maseeh, McCormick, Baker, Burton-Conner,
MacGregor, New House and Next House. Include a Vassar Street branch for
New Vassar and Simmons. Tang, Westgate and Graduate Junction remain expansion
candidates pending the user's housing preference. Build exterior routes first;
select playable interiors separately.

Building identities: [MIT campus map index](https://web.mit.edu/facilities/maps/campusmap_index.pdf).
Do not infer precise dimensions, current condition or interior layouts from names.

## Source geometry acquired

Six original archives in SourceAssets/CambridgeGIS cover tiles E-4, F-4 and G-4.
The selection is a broad WGS84 search envelope:
west -71.113, south 42.352, east -71.087, north 42.362.
This is a discovery envelope, not an exact campus boundary.

All six ZIP CRC checks passed. They contain 2,541 building/object OBJ files and
three terrain OBJ files across the surrounding area, not 2,541 campus buildings.
Building files have material definitions but no image textures in these archives.
They provide a starting point for building shapes, not finished photorealistic art.

The city's live download map links use 2023 in building filenames and 2018 in
terrain filenames. Some contained metadata has later edit/export dates.
Record per-model Model_Date, Edit_Date and source; filename year alone is not
a reliable acquisition date. The documentation update date is also not a survey date.

Sources:
- [City 3D downloads](https://www.cambridgema.gov/gis/3d/3ddata)
- [Building metadata](https://www.cambridgema.gov/gis/3d/3ddata/buildngmodelobj)
- [Download map](https://www.cambridgema.gov/gis/3d/3ddata/3ddatadownloadmap)

The source geometry uses Massachusetts Mainland State Plane coordinates in US
survey feet, with an offset coordinate frame. Preserve original archives and
per-model metadata. Check the included README before importing. Establish one
campus origin and transform all geometry consistently to Unreal centimeters;
validate axis orientation, face winding, vertical datum and shared tile edges.
Do not import georeferenced feet as if they were local centimeters.

## Production sequence

1. Import and validate actual campus footprints, heights, terrain and road alignment.
   Keep the existing compressed combat arena separate from the geographic level.
2. Build one finished comparison view: river-side Killian Court looking toward the
   Dome. Match camera position and proportions to a reference photograph.
3. Replace close-up geometry with detailed columns, capitals, cornices, windows,
   steps, railings and entrances. Model distinctive dorm facades individually.
4. Add measured-scale limestone, brick, concrete, asphalt and glass materials.
   Use surface roughness, normal detail and restrained wear; avoid uniform gloss.
5. Add leafless winter vegetation, benches, signs, bikes, river edge and background.
   Place snow by exposure: sheltered doorways, plowed paths, drifts and footprints.
6. Establish readable night lighting, warm windows, cold sky and sparse holiday
   lighting. Confirm the environment also holds up in daylight.
7. Stream the expanded campus, author collision/navigation, then integrate combat
   and the selected dorm interior. Do not let dense visual meshes dictate collision.

Proposed Unreal rendering stack: Nanite for suitable static geometry, Lumen for
dynamic lighting/reflections, World Partition for campus streaming and HLODs for
distant blocks. These require actual asset setup and profiling, not just config flags.

References:
- [Nanite](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-virtualized-geometry-in-unreal-engine)
- [Lumen performance](https://dev.epicgames.com/documentation/unreal-engine/lumen-performance-guide-for-unreal-engine)
- [World Partition](https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition-in-unreal-engine)

## Acceptance targets

Initial development machine: RTX 4090 Laptop GPU, 16,376 MiB reported VRAM.
Proposed gameplay target: 60 fps at 1440p output, with internal resolution and
quality chosen after profiling. This is a target, not a measured result.
Keep GPU memory headroom for combat characters, streaming and effects.

Review three distances: arm's length, across the court, and the west-campus route.
Check scale against known dimensions; avoid melted facades, flat window decals,
floating props, repetitive snow and unreadable shadows. Check frame time during
combat and cell transitions, not only in a stationary beauty shot.

Start with public data and free assets. No asset purchases have been authorized.
Track source, applicable terms, author credit and modifications per asset before
distribution. MIT reference photos are references, not automatically texture assets.

## Still required

The source meshes have not yet been imported into an Unreal level.
No photorealistic materials, finished dorm assets, scanned facades or final
lighting have been produced. The final exterior environment requires substantial
asset work beyond the gameplay prototype.
