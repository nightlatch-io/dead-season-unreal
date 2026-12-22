#!/usr/bin/env bash
# Two copies of the game on this computer play together over the network, both with simulated controllers and no window.
set -uo pipefail
cd "$(dirname "$0")/.."; PORT=$((24700 + RANDOM % 200)); T=Saved/plays/coop; mkdir -p "$T"
sed "s/PORT/$PORT/" Tools/plays/coop_guest.txt > "$T/coop_guest.txt"
export DS_RHI="${DS_RHI:--nullrhi}" SHOW="${SHOW:-80}"
DS_ARGS="-NetPort=$PORT" Tools/play.sh Tools/plays/coop_host.txt > "$T/host.out" 2>&1 & A=$!
sleep 3; DS_ARGS="-NetPort=$PORT" DS_RHI=-nullrhi Tools/play.sh "$T/coop_guest.txt" > "$T/guest.out" 2>&1; B=$?
wait $A; A=$?; echo "== host ($A)"; cat "$T/host.out"; echo "== guest ($B)"; cat "$T/guest.out"; [ $A = 0 ] && [ $B = 0 ] && echo "CO-OP OK"
