# Dead Season (Unreal Engine)

Zombie homestead survival for Linux and Windows, rebuilt in Unreal Engine 5.9.
This is a separate project from the Godot game at `nightlatch-io/dead-season`,
which keeps its own repo, releases and updates. Nothing here touches it.

**Status:** in development. See [docs/PLAN.md](docs/PLAN.md) for what is done.

## Set up on a new computer

1. Install Unreal Engine 5.9. Set `UE_ROOT` if it is not in `~/unreal engine`.
2. `python3 Tools/fetch_assets.py` and `Tools/fetch_characters.sh` download the CC0 sources into `raw_assets/`.
3. `Tools/build.sh` compiles the game.

Binary assets are not committed: they are rebuilt from the sources by the scripts in `Tools/`.

## Layout

- `Content/Data/`: all game rules and maps as JSON, carried over from the Godot game.
- `Source/DeadSeason/`: the C++ game.
- `Tools/`: asset download, import, build and test scripts.
- `CREDITS.md`: every third-party source and its licence.
