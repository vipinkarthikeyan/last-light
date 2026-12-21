# Killian Court winter study | Pre-implementation record

## Intent and baseline
The player looks north toward MIT Building 10 from snow-covered Killian Court. The baseline image is [Progress/01_first_render.jpg](Progress/01_first_render.jpg), a 1280 by 720 gameplay capture. Cambridge survey geometry supplies building positions. The current central elevation has a polygonal dome, a shallow portico, isolated window panels and an uninterrupted sheet of snow. The suitcase currently has fixed geometry. SourceAssets contains dated city data and the project already uses photographed snow and sandstone textures.

## Reference and scope
Use a frontal public photograph of Killian Court to compare the width and profile of the dome, portico and lawn. Record the source and distinguish visual estimates from surveyed geometry. Preserve the playable encounter and its entrance objective. This pass targets the opening shot. West-campus housing remains at its current level of detail.

## Planned implementation
Refine the dome profile over the underlying survey, articulate the column bases and cornice, and break up the foreground with winter paths and landscaping. Review at the same resolution as the baseline. Camera position or lens changes must be recorded. Keep the Christmas Eve setting in readable winter light.

Use Unreal Chaos rigid-body simulation for abandoned luggage, with gravity, ground contact, mass, damping and player interaction. Reset the prop transform and velocity when restarting. Architecture stays fixed and blocks movement. Snowfall remains visual. Document which behaviors are simulated.

## Verification and evidence
Compile LastLightEditor in Development on UE 5.9. Launch the actual game, capture the opening view, compare against baseline and reference, and check logs for runtime failures. Measure the luggage height before release and after ground contact, observe a physical impulse and verify reset state. Record test results, limitations and decisions here. No purchases or engine modifications planned.
Reference chosen before implementation: https://imes.mit.edu/sites/imes/files/styles/uncropped_mobile_2x/public/media/images/mit_winter.jpg?itok=2D7Nb94h (MIT IMES). Local reference copy: Saved/WinterReference.jpg. The 900x506 elevated reference has a roughly 150-pixel drum and 230-pixel portico. Retain the ground-level player viewpoint. Match architectural relationships, tree framing and winter light rather than claiming pixel registration. Tree locations and branch shapes will be art estimates. The physical example will be an 11 kg suitcase beside spawn. A command-line check will drop it, apply an impulse, and restart the round.
