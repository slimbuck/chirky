#!/bin/bash
# Copy the console's Mesa (built by build.sh) to a Pi, beside the host.
#
#   bash tools/pi-mesa/install.sh retro@chirky.local             install
#   bash tools/pi-mesa/install.sh retro@chirky.local --restart   install, restart the console
#   bash tools/pi-mesa/install.sh retro@chirky.local --check     say which driver the host loaded
#
#   --root DIR   the Chirky checkout on the Pi; default chirky in the home directory
#   -- ...       anything after -- is passed to ssh (for example -i KEY)
#
#   CHIRKY_MESA_WORK   where build.sh built; default build/pi-mesa in this checkout
#
# It writes <root>/mesa only. The directory holds the libraries and a file
# named environment, which chirky.service reads when it exists. An install
# takes effect when the console next starts; --restart does that now and ends
# a game in progress. To go back to the system's Mesa, delete <root>/mesa and
# restart the console.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
work=${CHIRKY_MESA_WORK:-$repo/build/pi-mesa}
out=$work/mesa

fail() { echo "install.sh: $*" >&2; exit 1; }

target=
root=chirky
action=install
restart=0
ssh_options=()
while [ "$#" -gt 0 ]; do
    case "$1" in
        --root) [ "$#" -ge 2 ] || fail "--root needs a directory"; root=$2; shift 2 ;;
        --restart) restart=1; shift ;;
        --check) action=check; shift ;;
        --) shift; ssh_options=("$@"); break ;;
        -h|--help) sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*) fail "unknown option: $1" ;;
        *) [ -z "$target" ] || fail "one Pi at a time: $target, $1"; target=$1; shift ;;
    esac
done
[ -n "$target" ] || fail "name the Pi, for example retro@chirky.local"
case "$root" in *[!A-Za-z0-9_./-]*) fail "unsupported characters in --root: $root" ;; esac

remote() { ssh ${ssh_options[@]+"${ssh_options[@]}"} "$target" "$@"; }

# The scripts below run on the Pi, in the checkout, with $root set to it.
enter="cd '$root' || { echo 'No Chirky checkout at $root on this Pi.' >&2; exit 1; }; root=\$(pwd)"

# Which Mesa the running host has mapped, and whether it is the one installed.
IFS= read -r -d '' report <<'EOF' || true
pid=
for attempt in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    pid=$(pidof chirky-host || true)
    line=
    [ -z "$pid" ] || line=$(grep -m1 libgallium "/proc/$pid/maps" || true)
    [ -z "$line" ] || break
    sleep 0.5
done
[ -n "$pid" ] || { echo "The host is not running."; exit 1; }
[ -n "$line" ] || { echo "Host $pid has no Mesa driver loaded."; exit 1; }
loaded=/${line#*/}
echo "Host $pid loaded: $loaded"
case "$loaded" in
    *" (deleted)")
        echo "That file has been replaced or removed since the host started."
        echo "Restart the console to load what is installed now."
        exit 1 ;;
    "$root/mesa/"*)
        if (cd "$root/mesa" && sha256sum -c --quiet SHA256SUMS); then
            echo "That is the console's Mesa: $(cat "$root/mesa/VERSION")"
        else
            echo "The files in $root/mesa are not the ones in its SHA256SUMS."
            exit 1
        fi ;;
    *) echo "That is the system's Mesa." ;;
esac
EOF

# Unpack beside the final place, verify there, then swap the directory in one
# rename, so the console never starts from a half-copied driver.
IFS= read -r -d '' unpack <<'EOF' || true
set -eu
[ "$(uname -m)" = aarch64 ] || { echo "This build is for 64-bit Raspberry Pi OS (aarch64)." >&2; exit 1; }
[ -x build/chirky-host ] || { echo "No host at $root/build/chirky-host: install Chirky first." >&2; exit 1; }
rm -rf mesa.next mesa.old
mkdir mesa.next
tar -xf - -C mesa.next
(cd mesa.next && sha256sum -c --quiet SHA256SUMS)
printf 'LD_LIBRARY_PATH=%s/mesa\nGBM_BACKENDS_PATH=%s/mesa\n' "$root" "$root" > mesa.next/environment
chmod -R go-w mesa.next
[ ! -e mesa ] || mv mesa mesa.old
mv mesa.next mesa
rm -rf mesa.old
echo "Installed $root/mesa: $(cat mesa/VERSION)"
if systemctl cat chirky.service 2>/dev/null | grep -Fqx "EnvironmentFile=-$root/mesa/environment"; then
    echo "chirky.service reads it when the console next starts."
else
    echo "chirky.service on this Pi does not read mesa/environment yet. Install the"
    echo "project from a checkout whose deploy/chirky.service has that line (the"
    echo "dashboard, or: sudo sh deploy/install-service.sh), then check again."
fi
EOF

if [ "$action" = check ]; then
    remote "$enter; $report"
    exit
fi

[ -f "$out/SHA256SUMS" ] || fail "nothing built in $out: run tools/pi-mesa/build.sh first"
(cd "$out" && shasum -a 256 -c SHA256SUMS > /dev/null) || fail "$out does not match its SHA256SUMS: build again"

files=$(cd "$out" && ls *.so* SHA256SUMS VERSION)
# A Mac's tar otherwise adds a ._ file and an attribute header for each one.
# shellcheck disable=SC2086
COPYFILE_DISABLE=1 tar --no-xattrs -C "$out" -cf - $files | remote "$enter; $unpack"

if [ "$restart" -eq 1 ]; then
    remote "$enter; sudo -n systemctl restart chirky.service; sleep 1; $report"
fi
