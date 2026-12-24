#!/bin/bash
# check.sh [--record]  Buttonbrook's recorded-run check. Plays every scripted
# run in scenarios.txt (label, frames, arguments on each line; # starts a
# comment) through the game layer with a renderer that draws nothing and
# records what it is asked: every uniform block, part, interface quad, tone,
# voice clip and stored progress record (trace.cpp has the format). It needs
# no GPU and takes seconds. It is the check for a change to games/bb-town/play
# that is meant to change nothing, and the way to see what a change that is
# meant to change something changed.
#
#   tests/bb-town/check.sh           builds the program, records each run into
#                                    build/bb-town/traces/new/ and compares
#                                    the record's SHA-256 with the approved
#                                    one in scenarios.sums. Where they differ
#                                    it lists what changed, if the approved
#                                    record itself is in build/bb-town/traces/.
#   tests/bb-town/check.sh --record  approves what the game does now: records
#                                    every run into build/bb-town/traces/ and
#                                    rewrites scenarios.sums. Commit that file
#                                    with the change that caused it, and say
#                                    why in the message.
#
# It first checks that the town's files in games/bb-town/assets are the ones
# the game layer makes from assets/story.json: to change the town, change the
# story or play/ and make them again with "make bb-town".
#
# A line's arguments may begin save=<name>: the run starts from the stored
# progress in saves/<name>.json, and records what the game then stores.
#
# The records are large (over a gigabyte) and are not in git: the sums are.
# To get the approved records back, check out the commit that last changed
# scenarios.sums and run --record there; it must leave the file as it is.
# The sums are a Mac's (arm64, Apple's C library): another C library rounds a
# handful of sines and powers one step differently, so on another machine
# compare records with trace-compare.py instead, which allows for that.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../.."
record=
[ "${1:-}" = --record ] && record=1
sums=$here/scenarios.sums
out=build/bb-town
game=$PWD/$out/bb-town-trace
mkdir -p "$out/traces/new"
# Renderer paging checks use fake records and require no GL context.
${CXX:-c++} -std=c++17 -O2 -Wall -Wextra tests/bb-town/stream.cpp -o "$out/stream-test" || exit 1
"$out/stream-test" || exit 1
# Where a run that keeps its pictures writes them (play/frame.h); the
# recording renderer's are blank.
mkdir -p /tmp/bb-town
# The game layer's flags are the Makefile's for a C++ game (GAME_CXXFLAGS).
${CXX:-c++} -std=c++17 -O2 -ffp-contract=off -fno-math-errno -Wall -Wextra -Igames/bb-town/play \
  tests/bb-town/main.cpp tests/bb-town/trace.cpp -o "$game" || exit 1
sum() { shasum -a 256 < "$1" | cut -c1-64; }
# play <record> <frames> [save=<name>] [arguments]
play() {
  local to=$PWD/$1 n=$2; shift 2
  local save=
  if [ "${1:-}" != "${1#save=}" ]; then save=$here/saves/${1#save=}.json; shift; fi
  local work; work=$(mktemp -d)
  cp games/bb-town/assets/story.json games/bb-town/assets/town.{poses,json,vox} "$work"
  (cd "$work" && BB_SAVE=$save BB_TRACE=$to "$game" "$n" 298 222 --sound=trace "$@" >"$work/log" 2>&1)
  local status=$?
  [ $status = 0 ] || grep -v '^{"frame"' "$work/log" | tail -20
  rm -r "$work"
  return $status
}
# The town's three files are written by the game layer itself
# (--compile-town) and committed: what it writes now must be what is there.
town=$(mktemp -d)
cp games/bb-town/assets/story.json "$town"
(cd "$town" && "$game" 0 298 222 --compile-town >/dev/null 2>&1)
for file in town.json town.poses town.vox; do
  cmp -s "$town/$file" "games/bb-town/assets/$file" || { echo "games/bb-town/assets/$file is not what the game layer makes now: run make bb-town"; rm -r "$town"; exit 1; }
done
rm -r "$town"
play "$out/traces/new/outing.trace" 0 --fresh --outing || exit 1
[ -n "$record" ] && : > "$sums.new"
bad=0 runs=0
while read -r label frames rest; do
  case "$label" in ''|'#'*) continue ;; esac
  runs=$((runs + 1))
  if [ -n "$record" ]; then
    # shellcheck disable=SC2086
    play "$out/traces/$label.trace" "$frames" $rest || { echo "$label: did not finish"; bad=$((bad + 1)); continue; }
    echo "$label $(sum "$out/traces/$label.trace")" >> "$sums.new"
    continue
  fi
  # shellcheck disable=SC2086
  play "$out/traces/new/$label.trace" "$frames" $rest || { echo "$label: did not finish"; bad=$((bad + 1)); continue; }
  [ "$(sum "$out/traces/new/$label.trace")" = "$(awk -v l="$label" '$1 == l { print $2 }' "$sums" 2>/dev/null)" ] && continue
  bad=$((bad + 1))
  if [ ! -f "$out/traces/$label.trace" ]; then echo "$label: not what was approved (its record is not here to compare with: see the top of this file)"; continue; fi
  python3 tests/bb-town/trace-compare.py "$out/traces/$label.trace" "$out/traces/new/$label.trace" | sed "s/^/$label: /" | tail -"${BB_LINES:-4}"
done < "$here/scenarios.txt"
if [ -n "$record" ]; then
  [ $bad = 0 ] || { rm -f "$sums.new"; echo "$bad of $runs runs did not finish: nothing approved"; exit 1; }
  mv "$sums.new" "$sums"
  echo "approved $runs runs: $sums"
  exit 0
fi
echo "$((runs - bad)) of $runs runs as approved"
[ $bad = 0 ]
