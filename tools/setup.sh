#!/bin/sh
# Everything a machine needs to build Chirky for the browser and the Pi.
#
#   sh tools/setup.sh                 fetch what is missing
#   sh tools/setup.sh --check         only report
#   sh tools/setup.sh --pi <device>   which Pi to copy the display libraries
#                                     from; default: the first the workshop lists
#
# Non-interactive and safe to run again. Each fetch is named, with its
# source, before it starts. Everything goes in ~/.cache/chirky; nothing is
# installed system-wide. macOS and Linux; on Windows run it inside WSL.
set -eu
cd "$(dirname "$0")/.."
check=0 pi=
while [ $# -gt 0 ]; do
  case $1 in
    --check) check=1 ;;
    --pi) pi=$2; shift ;;
    *) echo "usage: sh tools/setup.sh [--check] [--pi <device>]" >&2; exit 2 ;;
  esac
  shift
done
cache=$HOME/.cache/chirky
missing=0
ok() { echo "ok       $1"; }
need() { echo "missing  $1"; missing=$((missing + 1)); }

# Node: the server, the tools and most tests.
if command -v node >/dev/null 2>&1 && [ "$(node -p 'Number(process.versions.node.split(".")[0]) >= 22')" = true ]; then
  ok "Node $(node -v)"
else
  need "Node 22 or newer. Install it your usual way (nodejs.org, nvm, a package manager); this script does not."
fi

# Emscripten: the browser build.
emscripten=$(cat .emscripten-version)
sdk=$cache/emsdk-$emscripten
if [ -x "$sdk/upstream/emscripten/emcc" ]; then
  ok "Emscripten $emscripten in $sdk"
elif [ $check = 1 ]; then
  need "Emscripten $emscripten (make web). This script fetches it to $sdk."
else
  echo "fetching Emscripten $emscripten from https://github.com/emscripten-core/emsdk to $sdk"
  mkdir -p "$cache"
  git clone --depth 1 --branch "$emscripten" https://github.com/emscripten-core/emsdk.git "$sdk"
  "$sdk/emsdk" install "$emscripten"
  "$sdk/emsdk" activate "$emscripten"
  ok "Emscripten $emscripten in $sdk"
fi

# zig: the Pi build's compiler, linker and C library.
zig=$(cat .zig-version)
home=$cache/zig-$zig
if [ -x "$home/zig" ] && [ "$("$home/zig" version)" = "$zig" ]; then
  ok "zig $zig in $home"
elif [ $check = 1 ]; then
  need "zig $zig (make pi). This script fetches it to $home."
else
  case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) platform=aarch64-macos ;;
    Darwin-x86_64) platform=x86_64-macos ;;
    Linux-x86_64) platform=x86_64-linux ;;
    Linux-aarch64) platform=aarch64-linux ;;
    *) echo "No zig release is named here for $(uname -s) $(uname -m)." >&2; exit 1 ;;
  esac
  archive=zig-$platform-$zig.tar.xz
  echo "fetching $archive from https://ziglang.org/download/$zig/ to $home"
  work=$(mktemp -d)
  curl -fsSL "https://ziglang.org/download/$zig/$archive" -o "$work/$archive"
  # The release index lists every archive's SHA-256.
  wanted=$(curl -fsSL https://ziglang.org/download/index.json |
    node -e 'let t="";process.stdin.on("data",c=>t+=c).on("end",()=>console.log(JSON.parse(t)[process.argv[1]][process.argv[2]].shasum))' "$zig" "$platform")
  got=$(node -e 'console.log(require("crypto").createHash("sha256").update(require("fs").readFileSync(process.argv[1])).digest("hex"))' "$work/$archive")
  [ "$wanted" = "$got" ] || { echo "$archive does not have the SHA-256 the release index lists." >&2; exit 1; }
  mkdir -p "$home"
  tar -xf "$work/$archive" -C "$home" --strip-components 1
  rm -f "$work/$archive"; rmdir "$work"
  ok "zig $zig in $home"
fi

# The Pi's display libraries and GLES headers: the Pi build links and
# includes them, and nothing but a Pi has them.
libs=$cache/pi-libs
if node tools/pi-toolchain.cjs "$home/zig" "$libs" 2>&1 | grep -q "display libraries"; then
  if [ $check = 1 ]; then
    need "The Pi's display libraries and GLES headers (make pi). This script copies them from a Pi to $libs."
  else
    echo "copying the Pi's display libraries and GLES headers from ${pi:-the first Pi in workshop/config} to $libs"
    node tools/pi-toolchain.cjs fetch-libraries "$libs" $pi
    ok "The Pi's display libraries in $libs"
  fi
else
  ok "The Pi's display libraries in $libs"
fi

if [ $missing -gt 0 ]; then
  echo "$missing missing. Run: sh tools/setup.sh"
  exit 1
fi
echo "Ready: make web, make pi, npm start --prefix workshop."
