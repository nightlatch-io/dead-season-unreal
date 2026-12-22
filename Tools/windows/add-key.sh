#!/usr/bin/env bash
# Run once on the Linux laptop. Lets it sign in to the Windows build PC with a key instead of a password.
# You type the Windows password yourself; it is not stored. The key only works from this laptop's Tailscale address.
# Undo: on the PC, remove the "dead-season-build" line from the file this prints.
set -euo pipefail
WHO="${1:?Usage: add-key.sh account@pc}"; KEY="$HOME/.ssh/dead_season_build"
LINE="from=\"$(tailscale ip -4 | head -1)\",no-port-forwarding,no-agent-forwarding,no-X11-forwarding $(cat "$KEY.pub")"
read -r -d '' PS <<P || true
\$ErrorActionPreference = 'Stop'; \$ProgressPreference = 'SilentlyContinue'
\$line = '$LINE'
\$me = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
\$admin = \$me.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
# Windows reads administrators' keys from one shared file, everyone else's from their own folder
\$file = if (\$admin) { "\$env:ProgramData\ssh\administrators_authorized_keys" } else { "\$env:USERPROFILE\.ssh\authorized_keys" }
New-Item -ItemType Directory -Force (Split-Path \$file) | Out-Null
if (Test-Path \$file) { Copy-Item \$file "\$file.before-dead-season" -Force }
\$old = if (Test-Path \$file) { @(Get-Content \$file | Where-Object { \$_ -notmatch ' dead-season-build\$' }) } else { @() }
[IO.File]::WriteAllLines(\$file, [string[]](@(\$old | Where-Object { \$_ }) + \$line))
if (\$admin) { icacls \$file /inheritance:r /grant '*S-1-5-32-544:F' '*S-1-5-18:F' | Out-Null }
"Key added to \$file (administrator: \$admin)"
P
echo "Type the Windows password for $WHO when asked."
ssh -o StrictHostKeyChecking=accept-new -o PubkeyAuthentication=no "$WHO" "powershell -NoProfile -EncodedCommand $(printf '%s' "$PS" | iconv -t UTF-16LE | base64 -w0)"
echo "Checking that the key works..."
ssh -i "$KEY" -o IdentitiesOnly=yes -o BatchMode=yes "$WHO" whoami && echo "Done. You can close this window."
