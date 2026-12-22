#!/usr/bin/env bash
# Imports raw_assets into Unreal without opening a window. Epic's mannequin animations are copied from your own engine install and never committed.
set -euo pipefail
cd "$(dirname "$0")/.."; UE="${UE_ROOT:-$HOME/unreal engine}"; mkdir -p Saved Content/Characters
[ -d Content/Characters/Mannequins ] || cp -r "$UE/Templates/TemplateResources/High/Characters/Content/Mannequins" Content/Characters/
for t in jacaranda_tree tree_small_02 island_tree_02 fir_sapling pine_sapling_small; do [ -f raw_assets/polyhaven/$t/${t}_thin.gltf ] || python3 Tools/thin_foliage.py $t; done
python3 Tools/make_tufts.py > /dev/null; python3 Tools/leaf_masks.py > /dev/null; python3 -I Tools/make_audio.py > /dev/null
nice -n 10 "$UE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$PWD/DeadSeason.uproject" -run=pythonscript -script="$PWD/Tools/import_assets.py" \
  -AllowCommandletRendering -RenderOffscreen "-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=11" -nosound -unattended -nosplash -stdout > Saved/import.log 2>&1 || true
sed '/Warning\/Error Summary/,$d' Saved/import.log | grep -oE 'DS .*|LogPython: Error.*|Fatal.*|Assertion.*' | cut -c1-500
