#!/usr/bin/env bash
# Writes the State Trees (Content/AI) from the lists in Source/DeadSeasonEditor/DSMakeMindsCommandlet.cpp. Overwrites edits made by hand in the editor.
set -euo pipefail
cd "$(dirname "$0")/.."; UE="${UE_ROOT:-$HOME/unreal engine}"; mkdir -p Saved
"$UE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$PWD/DeadSeason.uproject" -run=DSMakeMinds -nullrhi -nosound -unattended -nosplash -stdout > Saved/minds.log 2>&1 || true
grep -oE 'DS minds: .*|Error: .*|Fatal.*|Assertion.*' Saved/minds.log | cut -c1-300 | sort -u
