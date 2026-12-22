#!/bin/bash
# Buttonbrook's picture check. Plays a scripted run of the game inside the
# console on a Pi, reads every frame back from the console's framebuffer, and
# compares each with the approved one's SHA-256 in tests/bb-town/captures/.
# It is the check for a change to games/bb-town/engine that is meant to
# change no picture, and it needs the real GPU: there is no other renderer.
#
#   bash tools/bb-town/capture.sh retro@chirky.local route            22 frames: a walk, a cut, three lights
#   bash tools/bb-town/capture.sh retro@chirky.local sweep            140 frames: cuts all over the town
#   bash tools/bb-town/capture.sh retro@chirky.local route --record   approve what the game draws now
#
#   --root DIR   the Chirky checkout on the Pi; default chirky in the home directory
#   -- ...       anything after -- is passed to ssh (for example -i KEY)
#
# The console must be running with the game installed (build/games/bb-town.so)
# and its picture area must be 298 x 222 or larger. The run takes the screen:
# the game in progress is ended, and the console is left at its launcher. A
# frame that differs is fetched to build/bb-town/captures/ as raw RGBA, 298 x
# 222, top row first, beside nothing to compare it with: the approved
# pictures are kept as sums only (they are 37 MB). After --record look at
# the frames before committing the sums, and say in the commit why they
# changed.
set -euo pipefail
cd "$(dirname "$0")/../.."
fail() { echo "capture.sh: $*" >&2; exit 1; }
target=${1:-}; kind=${2:-}
[ -n "$target" ] && [ -n "$kind" ] || fail "usage: capture.sh <user@pi> <route|sweep> [--record] [--root DIR] [-- ssh options]"
shift 2
record= root=chirky
while [ $# -gt 0 ]; do
  case $1 in
    --record) record=1 ;;
    --root) root=$2; shift ;;
    --) shift; break ;;
    *) fail "unknown argument $1" ;;
  esac
  shift
done
case $kind in
  route) frames=22 ;;
  sweep) frames=140 ;;
  *) fail "no run named $kind" ;;
esac
sums=tests/bb-town/captures/$kind.sums
pi() { ssh "$@" "$target" "$remote"; }
remote="set -e; cd $root
[ -p run/control.fifo ] || { echo 'the console is not running'; exit 3; }
sed -i '/^run=/d' games/bb-town/game.conf
echo 'run=$frames 298 222 --$kind --stages --capture' >> games/bb-town/game.conf
mkdir -p /tmp/bb-town; rm -f /tmp/bb-town/raw-*.rgba
echo menu > run/control.fifo; sleep 1
from=\$(wc -l < run/chirky.log)
echo 'launch bb-town' > run/control.fifo
for i in \$(seq 1 180); do sleep 1; tail -n +\$((from + 1)) run/chirky.log | grep -q 'Buttonbrook run finished\\|Buttonbrook stopped' && break; done
sed -i '/^run=/d' games/bb-town/game.conf
[ -p run/control.fifo ] && echo menu > run/control.fifo
tail -n +\$((from + 1)) run/chirky.log | grep 'Buttonbrook stopped' >&2 || true
cd /tmp/bb-town; for i in \$(seq 0 $((frames - 1))); do sha256sum raw-\$i.rgba | cut -c1-64; done"
now=$(pi "$@") || fail "the run did not finish: $now"
[ "$(echo "$now" | wc -l | tr -d ' ')" = "$frames" ] || fail "the run kept $(echo "$now" | wc -l | tr -d ' ') of $frames frames"
if [ -n "$record" ]; then
  echo "$now" > "$sums"
  echo "approved $frames frames: $sums"
  exit 0
fi
[ -f "$sums" ] || fail "no approved pictures for $kind: $sums"
bad=$(paste -d' ' <(echo "$now") "$sums" | awk '$1 != $2 { printf "%s ", NR - 1 }')
if [ -z "$bad" ]; then
  echo "$kind: $frames of $frames frames as approved"
  exit 0
fi
mkdir -p build/bb-town/captures
for n in $bad; do
  remote="cat /tmp/bb-town/raw-$n.rgba"
  pi "$@" > "build/bb-town/captures/$kind-$n.rgba"
done
echo "$kind: frames not as approved: $bad(fetched to build/bb-town/captures/)"
exit 1
