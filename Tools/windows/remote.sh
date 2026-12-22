#!/usr/bin/env bash
# Shared settings for reaching the Windows build PC with the build key. Source this file.
WIN="${WIN_BUILD_HOST:-linuxshare@ge76raider}"; WIN_DIR="DeadSeasonBuild"
WIN_UE="${WIN_UE_ROOT:-C:\\Users\\GE76 Raider\\Epic Games\\UE_5.9}"
SSH_OPTS=(-i "$HOME/.ssh/dead_season_build" -o IdentitiesOnly=yes -o BatchMode=yes -o ConnectTimeout=10 -o ServerAliveInterval=20)
# The key only works over Tailscale, and the plain name can also lead to the home network, so go to the Tailscale address
if TS=$(tailscale ip -4 "${WIN#*@}" 2>/dev/null); then SSH_OPTS+=(-o "HostName=$TS" -o "HostKeyAlias=${WIN#*@}"); fi
# Runs PowerShell text on the PC and passes its exit code back
win() { ssh "${SSH_OPTS[@]}" "$WIN" "powershell -NoProfile -EncodedCommand $(printf '%s' "\$ProgressPreference='SilentlyContinue'; $1" | iconv -t UTF-16LE | base64 -w0)"; }
