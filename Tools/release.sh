#!/usr/bin/env bash
# Makes the downloads in Releases/<version>/ from Packaged/. Tools/release.sh <version> linux|windows
set -euo pipefail
cd "$(dirname "$0")/.."; V="$1"; R="$PWD/Releases/$V"; N="DeadSeason-Unreal-$V-$2"; T="$R/stage/$N"
[ ! -e "$T" ] || { echo "$T already exists"; exit 1; }
mkdir -p "$T"; [ "$2" = linux ] && P=Linux || P=Windows
# leave out the test program, debug files and build lists
tar -cf - -C "Packaged/$P" --exclude='./DeadSeason/Binaries/Linux/DeadSeason' --exclude='./DeadSeason/Binaries/Win64/DeadSeason.exe' --exclude='./DeadSeason.sh' --exclude='./DeadSeason.exe' --exclude='./Manifest_*' --exclude='*.pdb' --exclude='*.sym' --exclude='*.debug' . | tar -xf - -C "$T"
cp CREDITS.md "$T/CREDITS.txt"
if [ "$2" = linux ]; then
  mv "$T/DeadSeason-Linux-Shipping.sh" "$T/DeadSeason.sh"; START="./DeadSeason.sh"
  [ -x "$T/DeadSeason/Binaries/Linux/DeadSeason-Linux-Shipping" ]
else
  START="DeadSeason.exe"; [ ! -e "$T/DeadSeason-Win64-Shipping.exe" ] || mv "$T/DeadSeason-Win64-Shipping.exe" "$T/DeadSeason.exe"
  [ -e "$T/DeadSeason.exe" ] && [ -e "$T/DeadSeason/Binaries/Win64/DeadSeason-Win64-Shipping.exe" ]
fi
printf 'Dead Season, early Unreal build %s\n\nUnpack everything, then start %s.\nThis is an early build, not the full game. A controller is recommended.\n' "$V" "$START" > "$T/README.txt"
cd "$R/stage"; if [ "$2" = linux ]; then tar -I 'zstd -T6 -10' -cf "../$N.tar.zst" "$N"; else python3 -I -m zipfile -c "../$N.zip" "$N"; fi
ls -la "$R" | grep "$N"
