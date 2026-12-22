# Port plan

## Goal
Dead Season as a stand-alone Unreal game: the same rules and story, all-new
assets, Linux and Windows builds at matching versions.

## Approach
Considered: (a) C++ with the existing JSON data, (b) Blueprints, (c) an
automatic Godot-to-Unreal converter. Chosen: (a). The JSON already holds the
rules and maps, C++ can be reviewed, tested and built from scripts, and
Blueprint graphs are binary files. No converter handles GDScript gameplay.

## Rules carried over
- Every button can be reached with a controller, and focus is never lost.
- The player is always visible. Fading what blocks the view never removes collision or interaction.
- Little text on screen. US units by default. It is called the "Wall".
- Automated launches are muted, offscreen and never take focus.
- Linux and Windows ship together at the same version once a Windows build exists.

## Stages
1. [ ] Playable slice: homestead, Route 9, combat, looting, building, day and night, one raid, save and load, controller menus, new art.
2. [ ] Mill Street, Chapel Hill, followers, all survivor jobs, tutorial, narration.
3. [ ] Co-op over LAN and internet.
4. [ ] Mods, options screen, updater, Steam artwork.
5. [ ] Windows package. It must be made on a Windows PC with Unreal 5.9.

## Units
JSON positions are metres as (x, z). Unreal is centimetres with Z up, so
data (x, z) becomes world (-z * 100, x * 100): "north" on the map is +X.
