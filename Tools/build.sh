#!/usr/bin/env bash
# Compile the editor module. UE_ROOT defaults to this laptop's engine.
# -NoUBA: Unreal's build accelerator breaks when `rm` is a shell wrapper.
set -euo pipefail
cd "$(dirname "$0")/.."
UE_ROOT="${UE_ROOT:-$HOME/unreal engine}"
exec "$UE_ROOT/Engine/Build/BatchFiles/Linux/Build.sh" "${1:-DeadSeasonEditor}" Linux "${2:-Development}" \
  -project="$PWD/DeadSeason.uproject" -MaxParallelActions="${JOBS:-4}" -NoUBA
