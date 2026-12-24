<h1 align="center">
  <img src="assets/launcher/source/mascot.png" alt="Chirky mascot" width="64" align="absmiddle"> Chirky
</h1>

Chirky is a small games console written in C for **Raspberry Pi/Linux and
desktop/mobile browsers**. Both targets share the same games, console menus,
renderer and portable runtime. It is an experiment in responsive, low-resolution
games, with four unfinished games to explore and extend, and
Buttonbrook, a 3D town that draws with the GPU itself, in the console's
graphics context.

**[Play in your browser](https://chirky.org/)** ·
[Architecture](docs/architecture.md) · [Game API](docs/platform-api.md)

The idea came from playing the original Mario on a NES while visiting family
in France: could I recreate that smooth, immediate feeling on today's hardware?
My Chirky Box runs on a Raspberry Pi 3B+ connected to a CRT through a SCART HAT,
with a SNES controller wired to a Raspberry Pi Pico as a USB joystick.
You can also build and play the browser version without any of that hardware.

<a href="https://chirky.org/?game=phosphor-run"><img src="docs/media/phosphor-run.gif" alt="Phosphor Run gameplay: the opening camera zoom and a jump to collect a signal shard" width="320" height="240"></a>

## What is here

- A shared console with a game launcher, pause menu and remappable controls.
- Native shared game modules on the Pi and WebAssembly side modules in the
  browser, using the same C game API.
- A 320×240 framebuffer. On the Pi the picture is the part of it a CRT shows:
  288×216 by default, calibrated per television. A browser has no overscan and
  shows the whole frame at 4:3 with adaptive CRT simulation by default.
  Choose the Ferguson or Sony profile in **Settings → CRT Tube**, or turn off
  **CRT Filter** for sharp nearest-neighbour scaling.
- Keyboard and gamepad input on both targets, plus browser touch controls and
  mobile Home Screen launch.
- Chirky Workshop, a local Node.js server for editing game data, browser
  playtesting and deploying source/assets to one configured Pi over SSH/SCP.

The installed Pi runs independently of the workshop. The public browser site
is a standalone static build; the workshop is a local development tool.

| Icon | Game | Current state |
| --- | --- | --- |
| <img src="assets/launcher/icons/phosphor-run.png" alt="" width="20" height="20"> | [Phosphor Run](games/phosphor-run/README.md) | Platformer with wall-jumps, dashes, checkpoints, signal shards and device-local high scores |
| <img src="assets/launcher/icons/rosey-chop.png" alt="" width="20" height="20"> | [Rosey Chop](games/rosey-chop/README.md) | Garden game about chopping dead roses and dodging wasps before a storm |
| <img src="assets/launcher/icons/bramble-hollow.png" alt="" width="20" height="20"> | [Bramble Hollow](games/bramble-hollow/README.md) | Woodland adventure proof of concept with gardening, dialogue, cycling and an optional world director |
| — | [Circuit Clash](games/circuit-clash/README.md) | Local two-player fighter prototype with device joining and rematches |

All four games are works in progress. Bramble's optional
[director service](director/README.md) supplies asynchronous world state;
the game remains playable without it. Global leaderboards, public content
submissions and network multiplayer are future work described in the
[platform evolution plan](docs/platform-evolution.md).

## Build and play in a browser

From a checkout, install **Make, Python 3, Node.js 22 or newer**, and the
official Emscripten SDK pinned in [`.emscripten-version`](.emscripten-version).
The [browser setup guide](web/README.md#build-and-run) has SDK installation
commands and explains how to use an existing installation. The build verifies
the compiler version.

Run from the repository root:

```sh
make web
node tools/serve-web.cjs
```

Open <http://127.0.0.1:3031/>. This serves the standalone site from `build/web/`
without needing a Pi or workshop. Re-run `make web` after changing code or
assets to refresh that build.

On Windows, install the SDK in WSL and use `wsl make web NODE=node.exe`, then
run the preview server with Windows Node.js. See the
[browser guide](web/README.md) for mobile/LAN previews and
[web deployment](deploy/WEB.md) for publishing.

### Basic controls

| Action | Keyboard (player 1) | Default SNES controller |
| --- | --- | --- |
| Move | Arrow keys | D-pad |
| Primary / select | N | B |
| Secondary / back | M | Y |
| Start | Enter | Start |
| Menu / pause | Escape | Select |

Player 2 uses WASD and F/G, sharing Enter and Escape. Configure keyboards and
controllers under **Settings > Input Settings**; on-screen prompts follow saved
bindings. Browser touch controls appear on mobile. See the
[console guide](docs/console-guide.md) for remapping, input testing and CRT
calibration, and each game's README for its actions.

## Edit games with Chirky Workshop

From the repository root:

```sh
node workshop/server.js
```

Open <http://127.0.0.1:3030/>. The workshop has no third-party runtime
dependencies. It edits files in your checkout and works with the Pi offline.
All games expose settings; level and sprite editors appear where a game
provides an editor description.

Open <http://127.0.0.1:3030/play/?update> or use **Play in browser** from an
editor. The workshop builds the working tree first when it has changed. A
tab then keeps that build, as a Pi keeps its own, until it is given another:
see the [browser guide](web/README.md#build-and-run).

Circuit Clash's **Animation workbench** previews the real movement simulation
with frame scrubbing, live tuning and A/B takes. Build its local module with
`wsl make animation-workbench NODE=node.exe`, then open it from the game's
workshop tools or Character balance page. See the
[workbench guide](games/circuit-clash/README.md#animation-workbench).

For Pi administration, list your Pis under `devices` in the gitignored
`workshop/config.local.json` (`name`, `host` and an optional `identityFile`
each; see [`config.local.example.json`](workshop/config.local.example.json)).
The checked-in [`workshop/config.json`](workshop/config.json) names one, at
`chirky.local`. New installations use DHCP on Ethernet and Wi-Fi; give each
Pi its own hostname. See
[Wi-Fi and network recovery](provision/README.md#finding-the-pi-after-a-network-change).
SSH/SCP and working key-based SSH access are required.

`make pi` builds the console and every game for the Pi on this machine, in
seconds, into `build/pi/`. `node tools/device.cjs deploy <name>` (or the
workshop's **Update** beside a console) builds the tree as it is and copies to that Pi
only the files that differ, then restarts no more than is needed: the game
on screen when only its files changed, the console when the console did.
`deploy --all` does every Pi; `--build <id>` puts back a build made earlier.
A Pi compiles nothing. `sh tools/setup.sh` fetches the compilers once per
machine (`--check` only reports), and `make pi-test DEVICE=<name>` runs the
Linux host's C tests on a Pi.

While the workshop is running, every console it can reach takes the same
commands, a Pi or a browser tab opened from its `/play/` (listed as `web-1`,
`web-2`, ...): `node tools/device.cjs launch|menu|reload|snapshot|logs|timing|capture|saves`.
`snapshot` writes a PNG of what that console is showing, and `saves keep`
and `saves put` move a game's saves between consoles. See
[the console guide](docs/console-guide.md#commands).

`node tools/device.cjs follow <console>...` keeps a Pi or a tab on the
project as it changes: each save is built and sent, and the game it changed
starts again a second or three later. A build that fails sends nothing.
`pin` stops it, and every console starts pinned.

The workshop's **Consoles** page, and `node tools/device.cjs list` while the
workshop is running, show every console and the build each is running:

```text
This checkout: build 464c614+a3f2 (modified since its commit)

DEVICE       TARGET  BUILD                  SHOWING      TV        SOUND  PICTURE  ADDRESS
chirky-shed  pi      464c614+a3f2  current  Buttonbrook  sony      tv     298x222  chirky-shed.local
chirky-2     pi      464c614       differs  launcher     standard  jack   294x220  chirky-2.local
play         web     464c614+a3f2  current  -            -         -      -        127.0.0.1:3030/play/
published    web     464c614       differs  -            -         -      -        chirky.org
```

A build id is the first seven characters of the commit it was made from,
then `+` and four more when the build's inputs differ from that commit, so
two different modified trees read differently. Each console shows its own in
Settings. `current` means the id equals this checkout's as it is now.

Select a Pi in that table to use it for the rest of the page. **Install
project on Pi** copies and builds the project there, records the build and
restarts the console. See the
[console guide](docs/console-guide.md#workshop-and-pi-administration) for
launcher editing, snapshots and other Pi controls.

## Build and run on a Pi

Start with the [Pi provisioning guide](provision/README.md) for Raspberry Pi OS
Lite **64-bit Trixie (Debian 13)**, DHCP/Wi-Fi setup, packages, hardware
permissions, RGBerry display timings and automatic startup. A Pi is set up
from Chirky Workshop's **Set up a Pi** page (or `node tools/device.cjs
provision <name>`): the card, the Pi's system, then the console by a deploy.

A Pi has no compiler and no source. The console and every game are built
for it on the developer's computer (`make pi`) and installed by the workshop
(`node tools/device.cjs deploy <name>`); setting a Pi up installs the
DRM/Mesa and sound libraries the console runs on. The native host uses
DRM/KMS, GBM/EGL and OpenGL ES directly, with evdev input and ALSA audio, and
needs access to the display and input devices: it is a Linux console
application without a desktop window system. Use the browser build for
desktop play on macOS or Windows.

Rebuild the host and games together when the game ABI changes; `make pi`
does. Once installed as a service, the Pi boots to the launcher by default
and needs no development computer attached.

The host draws with the system's Mesa. A Pi 3 can instead be given the
console's own build of its GPU driver, which differs in one constant and is
there for a game that draws with the GPU itself. It is optional, is installed
separately into `mesa/` beside the host, and the service uses it only while
that directory exists: see [`tools/pi-mesa/README.md`](tools/pi-mesa/README.md).

## Find your way around

| Location | Responsibility |
| --- | --- |
| [`include/chirky.h`](include/chirky.h) | Game-facing C API and ABI version |
| [`src/`](src/) | Shared console, game lifecycle, rendering and assets |
| [`src/platform/linux/`](src/platform/linux/) | Native devices, module loading, networking and persistence |
| [`src/platform/web/`](src/platform/web/), [`web/`](web/) | Emscripten bridge and browser input, presentation and services |
| [`games/`](games/) | Game code, manifests, settings and assets |
| [`workshop/`](workshop/) | Local editors, browser playtesting and Pi administration |
| [`director/`](director/) | Optional Bramble world service |
| [`tools/`](tools/), [`tests/`](tests/) | Build tools, asset pipelines and validation |
| [`deploy/`](deploy/), [`provision/`](provision/) | Static-site publication and Pi installation |

To add a game, start with the [game folder guide](games/README.md) and
[game API](docs/platform-api.md). Games export `chirky_game_entry()` and use
host callbacks for input, drawing, audio, assets and optional services.
Builds discover `games/*/game.c`; adjacent `game.conf` files provide the catalog
metadata, so there is no central game list to edit.

Keep game and core code portable, with operating-system and browser APIs in
their platform adapters. Draw within the host's reported logical viewport,
whose size differs between a browser and each calibrated Pi; the host owns CRT
margins and offsets. See [architecture](docs/architecture.md)
for ownership and [artwork guidance](games/ARTWORK.md) for asset requirements.

## Validate changes

On Linux/Pi or in WSL, with the native build dependencies installed:

```sh
make test
make web
```

On Windows, use `wsl make test NODE=node.exe` and `wsl make web NODE=node.exe`.
The regression suite covers games, the shared console, assets, input, workshop
and browser packaging without requiring a live Pi or access to DRM/input
devices. It includes Linux-specific tests, so the full suite is not a native
macOS test command. One step compiles a header as C++, so `make test` needs
`g++` as well as the C compiler; `build-essential` provides both.

`make play-test` is the part that runs anywhere, macOS included: it plays
button scripts against every game with no display or controller and compares
each frame with approved references. `make play GAME=<id> INPUT=...` captures
frames to look at. See [scripted play](docs/scripted-play.md).

For rendering or catalog changes, also select the affected games through the
launcher and inspect them in the browser; a successful build alone does not
verify appearance or integration. The [browser guide](web/README.md#test-and-publish)
describes the Chrome integration checks. For native performance work, see
[live profiling and the timing overlay](docs/live-profiling.md) and
[Pi benchmark measurements](docs/performance-pi3.md).
