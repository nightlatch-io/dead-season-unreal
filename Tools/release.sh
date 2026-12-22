#!/usr/bin/env bash
# Makes the downloads in Releases/<version>/ from Packaged/. Tools/release.sh <version> linux|windows
set -euo pipefail
cd "$(dirname "$0")/.."; V="$1"; R="$PWD/Releases/$V"; N="DeadSeason-Unreal-$V-$2"; T="$R/stage/$N"
[ ! -e "$T" ] || { echo "$T already exists"; exit 1; }
[ "$2" = linux ] && P=Linux || P=Windows
python3 -I Tools/check_plugins.py Packaged/$P/Manifest_UFSFiles_*.txt
mkdir -p "$T"
# take only what this build lists, plus the game's data; leave out the test program, debug files and leftovers of older builds
( cd "Packaged/$P"; { cut -f1 Manifest_NonUFSFiles_*.txt | tr -d '\r'; find DeadSeason/Content/Paks -type f; find . -maxdepth 1 -type f ! -name 'Manifest_*' -printf '%P\n'; } | sort -u \
  | grep -vE '^(DeadSeason/Binaries/Linux/DeadSeason|DeadSeason/Binaries/Win64/DeadSeason\.exe|DeadSeason\.sh|DeadSeason\.exe)$|\.(pdb|sym|debug)$|^$' ) > "$R/files-$2.txt"
( cd "Packaged/$P"; find . -type f -printf '%P\n' | sort | comm -13 "$R/files-$2.txt" - | sed 's/^/not included: /' )
tar -cf - -C "Packaged/$P" -T "$R/files-$2.txt" | tar -xf - -C "$T"
cp CREDITS.md "$T/CREDITS.txt"; cp -r Mods "$T/Mods"
if [ "$2" = linux ]; then
  mv "$T/DeadSeason-Linux-Shipping.sh" "$T/DeadSeason.sh"; START="./DeadSeason.sh"
  [ -x "$T/DeadSeason/Binaries/Linux/DeadSeason-Linux-Shipping" ]
else
  START="DeadSeason.exe"; [ ! -e "$T/DeadSeason-Win64-Shipping.exe" ] || mv "$T/DeadSeason-Win64-Shipping.exe" "$T/DeadSeason.exe"
  [ -e "$T/DeadSeason.exe" ] && [ -e "$T/DeadSeason/Binaries/Win64/DeadSeason-Win64-Shipping.exe" ]
fi
printf 'Dead Season, early Unreal build %s\n\nUnpack everything, then start %s.\n%sThis is an early build, not the full game. A controller is recommended.\nThe game updates itself. Options has a switch for that. Your saved games are kept.\n' "$V" "$START" "$([ "$2" = linux ] || printf 'Unpack to a short path such as C:\\Games. Windows cannot open files in very long paths.\\n')" > "$T/README.txt"
python3 Tools/make_update.py "$T" "$2" "$V" "$R"
( cd "$R"; sha256sum "$N.zip" > "$N.zip.sha256"; ls -la | grep "$N\|update-$2" )
