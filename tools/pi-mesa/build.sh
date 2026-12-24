#!/bin/bash
# Build the console's Mesa for a Raspberry Pi 3: Mesa 25.0.7 with the
# patches beside this script, as the five libraries install.sh copies to a Pi.
#
#   CHIRKY_MESA_TOOLCHAIN=/path/to/toolchain bash tools/pi-mesa/build.sh
#
# This is a cross build on a Mac. Nothing it needs is in this repository
# and nothing is downloaded. README.md beside this script lists what the
# toolchain directory must hold; the checks below say which part is missing.
#
#   CHIRKY_MESA_TOOLCHAIN  the toolchain directory (required)
#   CHIRKY_MESA_WORK       where to build; default build/pi-mesa in this checkout
#   CHIRKY_MESA_LLVM       directory of clang and llvm-ar; default Homebrew's
#   CHIRKY_MESA_PKG_CONFIG pkg-config; default the first on PATH
set -euo pipefail

version=25.0.7
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
patches=("$here"/*.patch)
tc=${CHIRKY_MESA_TOOLCHAIN:-}
work=${CHIRKY_MESA_WORK:-$repo/build/pi-mesa}
llvm=${CHIRKY_MESA_LLVM:-/opt/homebrew/opt/llvm/bin}
pkg_config=${CHIRKY_MESA_PKG_CONFIG:-$(command -v pkg-config || true)}

fail() { echo "build.sh: $*" >&2; exit 1; }
need() { [ -e "$1" ] || fail "missing $1 ($2)"; }

[ -n "$tc" ] || fail "set CHIRKY_MESA_TOOLCHAIN to the toolchain directory (see tools/pi-mesa/README.md)"
tc=$(cd "$tc" 2>/dev/null && pwd) || fail "CHIRKY_MESA_TOOLCHAIN is not a directory"
sysroot=$tc/work/sysroot
vc4=src/gallium/drivers/vc4
need "$tc/mesa-$version/meson.build" "the Mesa $version source with Raspberry Pi OS's patches applied"
need "$tc/work/orig/vc4_job.c" "the VC4 driver's files as that source package has them"
need "$sysroot/usr/include/xf86drm.h" "arm64 Debian sysroot: libdrm-dev"
need "$sysroot/usr/lib/aarch64-linux-gnu/pkgconfig/libdrm.pc" "arm64 Debian sysroot: libdrm-dev"
need "$sysroot/usr/lib/aarch64-linux-gnu/pkgconfig/libzstd.pc" "arm64 Debian sysroot: libzstd-dev"
need "$sysroot/usr/lib/aarch64-linux-gnu/pkgconfig/zlib.pc" "arm64 Debian sysroot: zlib1g-dev"
need "$sysroot/usr/lib/aarch64-linux-gnu/libstdc++.so.6" "arm64 Debian sysroot: libstdc++6"
need "$tc/work/venv/bin/meson" "Python environment with meson, ninja, mako and PyYAML"
need "$tc/work/venv/bin/ninja" "Python environment with meson, ninja, mako and PyYAML"
need "$tc/work/bin/ld.lld" "an ELF linker named ld.lld"
need "$tc/work/bin/bison" "GNU bison 3"
need "$llvm/clang" "LLVM's clang; set CHIRKY_MESA_LLVM"
need "$llvm/llvm-ar" "LLVM's llvm-ar; set CHIRKY_MESA_LLVM"
[ -n "$pkg_config" ] && [ -x "$pkg_config" ] || fail "missing pkg-config; set CHIRKY_MESA_PKG_CONFIG"
[ "$(cat "$tc/mesa-$version/VERSION")" = "$version" ] || fail "$tc/mesa-$version is not Mesa $version"

mkdir -p "$work"
src=$work/mesa-$version

# A private copy of the source: the toolchain's tree is shared and is never
# written to. On APFS -c makes the copy without duplicating the data.
if [ ! -d "$src" ]; then
    cp -cR "$tc/mesa-$version" "$src.partial"
    mv "$src.partial" "$src"
fi

# The driver's files are the package's originals plus the patches, whatever
# experiments the shared tree holds: work/orig has the original of every file
# an experiment there changed. A file is written only when it would change, so
# a second run recompiles nothing.
want=$(mktemp -d)
trap 'rm -rf "$want"' EXIT
mkdir -p "$want/$vc4"
cp "$tc/mesa-$version/$vc4"/vc4_*.[ch] "$want/$vc4/"
cp "$tc"/work/orig/vc4_*.[ch] "$want/$vc4/"
for patch_file in "${patches[@]}"; do
    (cd "$want" && patch -s -p1 < "$patch_file") || fail "$(basename "$patch_file") does not apply to the driver's original files"
done
for file in "$want/$vc4"/vc4_*.[ch]; do
    cmp -s "$file" "$src/$vc4/$(basename "$file")" || cp "$file" "$src/$vc4/"
done
grep -q 'const unsigned limit = 16;' "$src/$vc4/vc4_job.c" || fail "the patched job limit is not in $src/$vc4/vc4_job.c"

export PATH="$tc/work/bin:$tc/work/venv/bin:$PATH"
cat > "$work/arm.ini" <<EOF
[constants]
llvm = '$llvm/'
common = ['--target=aarch64-linux-gnu', '--sysroot=$sysroot', '--gcc-toolchain=$sysroot/usr', '-mcpu=cortex-a53', '-fuse-ld=$tc/work/bin/ld.lld', '-Qunused-arguments']
[binaries]
c = [llvm + 'clang'] + common
cpp = [llvm + 'clang++'] + common
ar = llvm + 'llvm-ar'
strip = llvm + 'llvm-strip'
pkg-config = '$pkg_config'
[host_machine]
system = 'linux'
cpu_family = 'aarch64'
cpu = 'cortex-a53'
endian = 'little'
[properties]
needs_exe_wrapper = true
sys_root = '$sysroot'
pkg_config_libdir = '$sysroot/usr/lib/aarch64-linux-gnu/pkgconfig'
EOF

# The VC4 driver only, with Mesa's own libEGL, libGLESv2 and libgbm (no
# libglvnd), for a program that draws on GBM and DRM with no window system.
# The prefix is never installed to: install.sh puts the libraries beside the
# host and the service names that directory in the environment.
options=(
    --prefix=/opt/chirky-mesa --libdir=lib --buildtype=release -Db_ndebug=true
    --wrap-mode=nofallback
    -Dgallium-drivers=vc4 -Dvulkan-drivers=
    -Dplatforms= -Degl-native-platform=drm -Dgbm=enabled -Degl=enabled
    -Dglvnd=disabled -Dglx=disabled -Dshared-glapi=enabled
    -Dgles1=disabled -Dgles2=enabled -Dopengl=false
    -Dllvm=disabled -Dxmlconfig=disabled -Dexpat=disabled -Dzstd=enabled
    -Dvideo-codecs= -Dgallium-va=disabled -Dgallium-vdpau=disabled
    -Dgallium-rusticl=false -Dgallium-opencl=disabled
    -Dbuild-tests=false
)
if [ ! -e "$work/build/build.ninja" ]; then
    meson setup "$work/build" "$src" --cross-file "$work/arm.ini" "${options[@]}" > "$work/setup.log" 2>&1 ||
        { tail -20 "$work/setup.log" >&2; fail "meson setup failed; the whole log is $work/setup.log"; }
fi
ninja -C "$work/build" > "$work/build.log" 2>&1 ||
    { grep -E 'FAILED|error:|not found' "$work/build.log" | cut -c1-260 | head -20 >&2
      fail "the build failed; the whole log is $work/build.log"; }
rm -rf "$work/pkg"
DESTDIR="$work/pkg" meson install -C "$work/build" --no-rebuild > "$work/install.log"

# What a Pi gets: one flat directory of real files under the names the loader
# asks for, and a list of their hashes.
lib=$work/pkg/opt/chirky-mesa/lib
out=$work/mesa
rm -rf "$out"
mkdir -p "$out"
cp "$lib/libEGL.so.1.0.0" "$out/libEGL.so.1"
cp "$lib/libGLESv2.so.2.0.0" "$out/libGLESv2.so.2"
cp "$lib/libgbm.so.1.0.0" "$out/libgbm.so.1"
cp "$lib/libgallium-$version.so" "$out/"
cp "$lib/gbm/dri_gbm.so" "$out/"
[ ! -e "$lib/libglapi.so.0.0.0" ] || cp "$lib/libglapi.so.0.0.0" "$out/libglapi.so.0"
printf 'Mesa %s, vc4 only, with these patches from tools/pi-mesa:\n' "$version" > "$out/VERSION"
for patch_file in "${patches[@]}"; do
    printf '%s (sha256 %s)\n' "$(basename "$patch_file")" "$(shasum -a 256 "$patch_file" | cut -d' ' -f1)" >> "$out/VERSION"
done
(cd "$out" && shasum -a 256 *.so* > SHA256SUMS)

echo "Built $out:"
(cd "$out" && ls -l *.so* && cat SHA256SUMS)
