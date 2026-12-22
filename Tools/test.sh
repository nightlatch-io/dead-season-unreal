#!/usr/bin/env bash
# Runs the automated tests without a window or sound. Tools/test.sh [filter]
set -euo pipefail
cd "$(dirname "$0")/.."; UE="${UE_ROOT:-$HOME/unreal engine}"; F="${1:-DeadSeason}"; mkdir -p Saved; LOG="Saved/test-${F//[^A-Za-z0-9]/_}.log"
timeout "${LIMIT:-300}" nice -n 5 "$UE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$PWD/DeadSeason.uproject" ${DS_ARGS:-} -ExecCmds="Automation RunTests $F; Quit" -unattended -nopause -nosplash -nosound ${DS_RHI:--nullrhi} -stdout > "$LOG" 2>&1 || true
grep -oE 'Test Completed\. Result=\{[^}]*\} Name=\{[^}]*\}|LogAutomationController: Error: .*|Fatal error.*|Assertion failed.*|LogDSData: Error.*' "$LOG" | sort | uniq | cut -c1-300 || true
P=$(grep -c 'Result={Success}' "$LOG" || true); X=$(grep -c 'Result={Fail' "$LOG" || true); echo "$P passed, $X failed"; [ "$P" -gt 0 ] && [ "$X" -eq 0 ]
