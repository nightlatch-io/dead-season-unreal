# Mods

A mod is a folder of JSON files. It can change items, weapons, people, buildings, infected, loot, seasons, tasks and districts. Mods can't contain code.

Put each mod in its own folder inside either of these:

- `Mods/` next to the game's start file
- the folder that **Mods > Open the mods folder** opens from the title screen

Mods load in alphabetical order and later ones win. **Mods** on the title screen lists what loaded and anything wrong. **Load again** reads the folders again without restarting.

## Files

`mod.json` is optional: `{"name": "My mod", "enabled": true}`. Every other `.json` file, in any subfolder, is content:

```json
{"items": [{"id": "hand_warmer", "name": "Hand Warmer", "category": "medical", "warmth": 25, "weight": 0.1}]}
```

- A **new id** adds something.
- An **existing id** changes only the fields you write. `{"enemies": [{"id": "walker", "hp": 90}]}` makes walkers tougher.
- `"remove": true` takes it out.

Kinds: `items`, `weapons`, `survivors`, `buildings`, `behaviors`, `enemies`, `loot_tables`, `seasons`, `calendar`, `quests`, `areas`.
The game's own files, to copy from, are in `DeadSeason/Content/Data`.

`example_mod` is a working example. Set `"enabled": true` in its `mod.json` to try it. A new infected without its own model borrows an existing one.
Removing a mod that a saved game uses can leave things missing in that save.
