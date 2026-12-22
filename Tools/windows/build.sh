#!/usr/bin/env bash
# Builds the Windows version on the Windows PC over SSH and copies it back to Packaged/Windows.
# Tools/windows/build.sh [Shipping|Development|Shipping+Development]
set -euo pipefail
cd "$(dirname "$0")/../.."; . Tools/windows/remote.sh; C="${1:-Shipping}"; mkdir -p Saved Packaged; M=Saved/windows-sent; NEW=(); [ -f "$M" ] && NEW=(--newer-mtime="@$(stat -c %Y "$M")"); touch "$M.next"
FREE=$(win '[int]((Get-PSDrive C).Free/1GB)' | tr -d '\r'); [ "$FREE" -ge 15 ] || { echo "only $FREE GB free on the PC, need 15"; exit 1; }
echo "sending changed files"; tar -cf - "${NEW[@]}" --exclude=Content/Developers --exclude=Content/Collections DeadSeason.uproject Config Source Content | ssh "${SSH_OPTS[@]}" "$WIN" "tar -xf - -C $WIN_DIR"; mv "$M.next" "$M"
echo "building (${C})"
win "Set-Location \"\$HOME\\$WIN_DIR\"; (Get-Process -Id \$PID).PriorityClass='BelowNormal'; & \"$WIN_UE\\Engine\\Build\\BatchFiles\\RunUAT.bat\" BuildCookRun \"-project=\$PWD\\DeadSeason.uproject\" -platform=Win64 -clientconfig=$C -target=DeadSeason -build -cook -stage -pak -iostore -compressed -package -archive \"-archivedirectory=\$PWD\\Packaged\" -nop4 -utf8output -unattended -nodebuginfo '-ubtargs=-MaxParallelActions=6 -NoUBA' '-AdditionalCookerOptions=-nosound' *> build.log; \$r=\$LASTEXITCODE; Get-Content build.log -Tail 4; exit \$r" || { echo FAILED; win "Set-Location \"\$HOME\\$WIN_DIR\"; Select-String -Path build.log -Pattern 'Error:|ERROR|error C' | select -first 20 | % Line" | cut -c1-300; exit 1; }
echo "copying back"; ssh "${SSH_OPTS[@]}" "$WIN" "tar -cf - -C $WIN_DIR\\Packaged Windows" | tar -xf - -C Packaged; du -sh Packaged/Windows
