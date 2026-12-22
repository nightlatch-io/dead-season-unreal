#!/usr/bin/env bash
# Tries a real update on the Windows PC. Tools/windows/test_update.sh <version>   (made by Tools/release.sh <version> windows)
# The "newer" one is the same build with its program, game data and some small files altered, so all of those have to be replaced.
set -euo pipefail
cd "$(dirname "$0")/../.."; . Tools/windows/remote.sh; V="$1"; O="${V%.*}.$((${V##*.} + 1))"; N="DeadSeason-Unreal-$V-windows"; W="Saved/winup-$(date +%s)"; ON="DeadSeason-Unreal-$O-windows"; T="$WIN_DIR/$(basename "$W")"
mkdir -p "$W/stage"; cp -r --reflink=auto "Releases/$V/stage/$N" "$W/stage/$ON"; S="$W/stage/$ON"
printf 'newer' >> "$S/DeadSeason/Binaries/Win64/DeadSeason-Win64-Shipping.exe"; for f in "$S"/DeadSeason/Content/Paks/DeadSeason*.ucas; do printf 'newer' >> "$f"; done
printf '\n' >> "$S/DeadSeason/Content/Data/items.json"; rm "$S/DeadSeason/Content/Icons/quilted_coat.png"; rm -f "$S/DeadSeason/installed.json"
python3 Tools/make_update.py "$S" windows "$O" "$W" > /dev/null
win "New-Item -ItemType Directory -Force \"\$HOME\\${T//\//\\}\" | Out-Null"
scp -q "${SSH_OPTS[@]}" "$W/$ON.zip" "$WIN:$T/new.zip"; scp -q "${SSH_OPTS[@]}" "Releases/$V/$N.zip" "$WIN:$T/old.zip"; scp -q "${SSH_OPTS[@]}" "$W/update-windows.json" Tools/windows/try_update.py "$WIN:$T/"
win "Set-Location \"\$HOME\\${T//\//\\}\"; & \"$WIN_UE\\Engine\\Binaries\\ThirdParty\\Python3\\3.13\\Win64\\python.exe\" -I try_update.py \$PWD.Path $V $O; exit \$LASTEXITCODE"
