#!/usr/bin/env bash
# Plays a script offscreen and muted, saving pictures. Tools/play.sh Tools/plays/<name>.txt
# PKG=1 plays the packaged Development game instead of the project.
# Uses its own folder for saves, never the player's.
set -euo pipefail
cd "$(dirname "$0")/.."; UE="${UE_ROOT:-$HOME/unreal engine}"; N="$(basename "$1" .txt)${PKG:+-pkg}"; O="$PWD/Saved/plays/$N"; S="$O/saves-$(date +%s)"; mkdir -p "$S"
RUN=("$UE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$PWD/DeadSeason.uproject" -game); [ -z "${PKG:-}" ] || RUN=("$PWD/Packaged/Linux/DeadSeason/Binaries/Linux/DeadSeason" DeadSeason)
timeout "${LIMIT:-280}" nice -n 5 "${RUN[@]}" -unattended -nosplash -nosound ${DS_RHI:--RenderOffscreen} -ResX="${W:-1280}" -ResY="${H:-720}" -ForceRes -DSPlay="$(realpath "$1")" -DSOut="$O" -DSSaves="$S" ${DS_ARGS:-} -stdout > "$O/log.txt" 2>&1 || true
grep -aE 'LogDSPlay|Fatal|Assertion failed|Ensure|LogDSData: Error|Failed to load|Failed to find' "$O/log.txt" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-420 | uniq | head -${SHOW:-60}; ls -la "$O" | grep png || true; grep -aq 'END bad=0' "$O/log.txt"
