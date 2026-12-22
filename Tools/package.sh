#!/usr/bin/env bash
# Cooks and packages the game for Linux into Packaged/. Tools/package.sh [Shipping|Development|Shipping+Development]
set -euo pipefail
cd "$(dirname "$0")/.."; UE="${UE_ROOT:-$HOME/unreal engine}"; C="${1:-Shipping}"; mkdir -p Saved
nice -n 10 "$UE/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$PWD/DeadSeason.uproject" -platform=Linux -clientconfig="$C" -target=DeadSeason -build -cook -stage -pak -iostore -compressed -package -archive -archivedirectory="$PWD/Packaged" \
  -nop4 -utf8output -unattended -noP4 -nodebuginfo -ubtargs="-MaxParallelActions=${JOBS:-6} -NoUBA" -AdditionalCookerOptions="-nosound" > Saved/package.log 2>&1 && echo "PACKAGED $C" || { echo "FAILED"; grep -E 'Error:|ERROR|error:' Saved/package.log | sort -u | head -20 | cut -c1-300; exit 1; }
