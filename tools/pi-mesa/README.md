# The console's Mesa

An optional build of the Pi 3's GPU driver for the Chirky host: Mesa 25.0.7
with two changes. It is installed in `mesa/` beside the host on a Pi, and
`chirky.service` starts the host with it when that directory exists. Without
it the host uses the system's Mesa and everything runs.

## The changes

Each is one hunk, and `build.sh` applies every `*.patch` in this directory.
Nothing else differs from the source of Raspberry Pi OS's package
`mesa 25.0.7-2+rpt4`.

`vc4-job-queue.patch`, in `src/gallium/drivers/vc4/vc4_job.c`: the VC4 driver
makes a program wait once five render jobs are outstanding; the patch makes
that sixteen. The next section is about this one.

`vc4-register-allocate-leak.patch`, in `vc4_register_allocate.c`, frees
memory the driver otherwise keeps until the program ends. The driver first
compiles each fragment shader for two threads and, when the shader is too big
for that, compiles it again for one; the first attempt left its working graph
allocated. A game's large shaders are compiled again each time the game
starts, so the console grew with every start: Buttonbrook left about 0.7 MB
each time on a Pi 3 B+ (2026-12-24), and none with the patch over twenty
starts. The system's Mesa does not have this fix: a console without `mesa/`
still grows that way.

## The reason, as measured

Buttonbrook sends seven or eight small render jobs a frame. With a limit of
five the driver stops the program part of the way through each frame while the
GPU still has room, and the game falls behind outdoors. Measured on a Pi 3 B+
on 2026-12-22, with the game in its own process loading its own copy of this
driver: about 58 frames a second on a scripted lap of the town with the patch
and about 50 without it; rooms, dialogue and still views hold 60 either way.

The driver is the console's because that game is moving into the host's
process (`docs/gpu-games.md`), where the host's driver is the one it draws
with. That in-process measurement has not been made yet.

The four games that draw through the host, and the console's own screens,
gain nothing from it and lose nothing: on a Pi 3 B+ their pictures are the
same and they miss no refresh with either driver. See "Checked" below.

## What is installed, and what it has to match

`mesa/` on the Pi is a complete Mesa for one program, in six files:

| File | What it is |
|---|---|
| `libEGL.so.1`, `libGLESv2.so.2`, `libgbm.so.1` | Mesa's own libraries under the names the host links (built without libglvnd) |
| `dri_gbm.so` | libgbm's backend, which it opens by path |
| `libgallium-25.0.7.so` | the driver, VC4 only |
| `environment` | `LD_LIBRARY_PATH` and `GBM_BACKENDS_PATH`, both naming the directory |

plus `VERSION` and `SHA256SUMS`. `chirky.service` has the line
`EnvironmentFile=-<root>/mesa/environment`; the `-` makes a missing file no
error. Both variables are needed: without the second, the private libgbm looks
for its backend in the build's prefix, `/opt/chirky-mesa/lib/gbm`, which does
not exist. This Mesa reads no driver path (`LIBGL_DRIVERS_PATH` is not used):
the driver is an ordinary dependency of the three libraries.

While it is installed the host loads none of the system's Mesa. From the
system it uses `libdrm.so.2`, `libzstd.so.1`, `libz.so.1`, `libstdc++.so.6`
and the C library, and the kernel's VC4 interface. So it does not have to be
the same version as the system's Mesa, and on one of the two consoles it is
not: that Pi's packages have moved on to Mesa 26.2.8 and its host runs this
25.0.7. Two things follow:

- A console with this installed does not get Mesa fixes from system updates.
  Rebuild from a newer source to move it on; check first that each patch
  still applies and is still needed, and measure again.
- `build.sh` builds exactly 25.0.7 and refuses another tree.

The host's environment is inherited by anything the host starts. The
Buttonbrook installed on the Pis today is started by a script that sets
`LD_LIBRARY_PATH` to its own Mesa, and it has no libgbm, so it is unaffected.

## Build

A cross build on an Apple Silicon Mac. Nothing it needs is in this repository
and it downloads nothing; it takes a few minutes and about 450 MB under
`build/pi-mesa/`.

```sh
CHIRKY_MESA_TOOLCHAIN=/path/to/toolchain bash tools/pi-mesa/build.sh
```

The toolchain directory must hold:

| Path | Contents |
|---|---|
| `mesa-25.0.7/` | `mesa_25.0.7.orig.tar.xz` unpacked, with the patches of `mesa_25.0.7-2+rpt4.debian.tar.xz` applied in `series` order (both from archive.raspberrypi.com) |
| `work/orig/` | the untouched original of every `src/gallium/drivers/vc4/vc4_*.[ch]` that an experiment changed in that tree. The build takes those files from here and the driver's other files from the tree, so experiments left in the shared tree do not reach it |
| `work/sysroot/` | an arm64 Debian 13 root: the C library, libstdc++ and GCC 14's support files, kernel headers, and `libdrm-dev`, `libzstd-dev`, `zlib1g-dev` |
| `work/venv/` | a Python environment with meson 1.8, ninja, Mako and PyYAML |
| `work/bin/` | `ld.lld` (an ELF linker) and `bison` (GNU bison 3) |

and the Mac needs LLVM's clang (Homebrew's by default; `CHIRKY_MESA_LLVM`
names another directory) and `pkg-config`. The script checks each of these and
names the first one missing. It copies the Mesa tree before touching it and
writes nothing to the toolchain directory.

The meson options are in `build.sh`. In short: `-Dgallium-drivers=vc4`,
`-Dgbm=enabled`, `-Degl=enabled`, `-Dplatforms=` (which leaves EGL's
surfaceless and DRM platforms), `-Degl-native-platform=drm`,
`-Dglvnd=disabled`, GLES 2 only, no LLVM, no window system.

The result is `build/pi-mesa/mesa/`: the five libraries, `VERSION` and
`SHA256SUMS`.

## Install

```sh
bash tools/pi-mesa/install.sh retro@chirky.local --restart
```

It copies the libraries to `mesa.next` beside the host, checks their hashes on
the Pi, writes `environment`, and renames the directory into place. Without
`--restart` the console picks it up when it next starts; with it the console
restarts now, which ends a game in progress. `--root DIR` names a checkout
other than `~/chirky`, and anything after `--` goes to `ssh`.

The service must have the `EnvironmentFile` line. A Pi installed before this
change gets it from the workshop's **Install on Pi**, or from
`sudo sh deploy/install-service.sh` in its checkout; `install.sh` says so when
the line is missing.

The workshop's install, `provision/install.ps1` and `make clean` leave
`mesa/` alone: they copy named source directories over the checkout and delete
only `build/`.

## Check which driver the host loaded

```sh
bash tools/pi-mesa/install.sh retro@chirky.local --check
```

prints the driver file the running host has mapped and, when it is the one in
`mesa/`, compares it with `SHA256SUMS`. By hand on the Pi:

```sh
grep -o '/[^ ]*libgallium[^ ]*' /proc/$(pidof chirky-host)/maps | sort -u
```

`/home/retro/chirky/mesa/libgallium-25.0.7.so` is this build;
`/usr/lib/aarch64-linux-gnu/libgallium-...so` is the system's.

## Remove

```sh
ssh retro@chirky.local 'rm -rf ~/chirky/mesa && sudo systemctl restart chirky.service'
```

Deleting the directory is the whole of it: the service then finds no
`environment` file and the host loads the system's Mesa. Delete all of it; a
directory with `environment` but without the libraries stops the host from
starting.

Only the service reads `environment`. A host started by hand
(`./build/chirky-host`), the benchmarks and the tests use the system's Mesa.
To run the host on this one: `env $(cat mesa/environment) ./build/chirky-host`.

## Checked

On a Pi 3 B+ (Raspberry Pi OS Trixie, kernel 6.12.47, system Mesa 26.2.8) on
2026-12-22, with the service restarted on each driver in turn:

- With `mesa/` installed the host had `libgallium-25.0.7.so`, `libEGL.so.1`,
  `libGLESv2.so.2`, `libgbm.so.1` and `dri_gbm.so` mapped from it and no Mesa
  file from `/usr/lib`. After `rm -rf mesa` and a restart it had the system's
  `libgallium-26.2.8` mapped and neither variable in its environment.
- Eight snapshots each of the launcher and of the title screens of Phosphor
  Run, Rosey Chop, Bramble Hollow and Circuit Clash were the same byte for
  byte on the two drivers, all forty pairs.
- The host's frame timing lines showed no missed refresh while the launcher or
  one of those games was on screen, with either driver, snapshots included.
  One refresh is missed while the first game loads and one while Buttonbrook's
  process starts, with either driver.
- The Buttonbrook installed on that Pi, started from the host running on this
  Mesa, still loaded its own Mesa and presented 60 frames a second.
- After a reboot the service started the host on this Mesa at the first
  attempt.
- A `mesa/` with `environment` but no libraries stops the host from starting
  (libgbm finds no backend). `install.sh` cannot leave that state; deleting
  files by hand can.

Not checked: frames during play (a control command reaches title screens
only); a game that draws through the GPU service on this driver; the gain with
Buttonbrook in the host's process; a Pi whose system Mesa is still 25.0.7.
