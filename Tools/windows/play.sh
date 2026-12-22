#!/usr/bin/env bash
# Plays a script with the packaged game on the Windows PC, offscreen and muted, and copies back the log and pictures.
# Tools/windows/play.sh Tools/plays/<name>.txt
set -euo pipefail
cd "$(dirname "$0")/../.."; . Tools/windows/remote.sh; N="$(basename "$1" .txt)"; O="Saved/plays/$N-win"; mkdir -p "$O"; T="$WIN_DIR/plays/$N-$(date +%s)"
win "New-Item -ItemType Directory -Force \"\$HOME\\${T//\//\\}\\saves\" | Out-Null"; scp -q "${SSH_OPTS[@]}" "$1" "$WIN:$T/play.txt"
win "\$d=\"\$HOME\\${T//\//\\}\"; \$p=Start-Process -PassThru -WindowStyle Hidden \"\$HOME\\$WIN_DIR\\Packaged\\Windows\\DeadSeason\\Binaries\\Win64\\DeadSeason.exe\" -ArgumentList \"DeadSeason -unattended -nosplash -nosound -RenderOffscreen -ResX=1280 -ResY=720 -ForceRes -DSPlay=\$d\\play.txt -DSOut=\$d -DSSaves=\$d\\saves -abslog=\$d\\log.txt\"; if(-not \$p.WaitForExit(${LIMIT:-200}*1000)){ \$p.Kill(); 'TIME LIMIT' }"
ssh "${SSH_OPTS[@]}" "$WIN" "tar -cf - -C ${T//\//\\} --exclude=saves ." | tar -xf - -C "$O"
grep -aE 'LogDSPlay|Fatal|Assertion failed|Chosen D3D12|Critical' "$O/log.txt" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300 | grep -v 'ok  ' | head -40; ls "$O"; grep -aq 'END bad=0' "$O/log.txt"
