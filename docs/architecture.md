# Architecture

Chirky has one portable game ABI, one reusable runtime layer, and thin
platform implementations. Dependencies point inward:

```text
games -> include/chirky.h -> src runtime/render/assets
                                  ^
                  platform/linux -+- platform/web
```

The Pi/Linux and desktop/mobile browser console are equally supported targets.
Chirky Workshop (`workshop/`) is a local development and Pi administration
tool, separate from the public static browser site. Bramble's director is an optional service,
not the console host. See [platform evolution](platform-evolution.md) for
proposed content identity, online scores, submissions and network multiplayer; those
features are not part of the implemented ABI described here.

## Portable code

- `include/chirky.h` is the complete game-facing ABI. It contains no operating
  system or browser types. Games receive logical console buttons, a logical
  viewport, rendering and asset callbacks, audio, optional local saves and the
  optional director transport.
- `src/runtime.c` owns game ABI validation and the init, update, render, and
  shutdown lifecycle used by both hosts.
- `src/console.c` owns console state and transitions: catalog menu construction,
  navigation, pause/resume, release gates, mapping commit/cancel, recovery holds,
  loading state, and display calibration. Both hosts feed `console_input` and
  implement `console_services`; platform adapters must not implement another
  menu state machine. Capabilities determine which platform actions appear.
- `src/link.c` owns what a console can be told from outside: the command
  language (`launch`, `menu`, `snapshot`, `saves`, ...), the line protocol
  it travels in, and the `hello` and `status` a console reports. Both hosts
  give it lines and the services that differ (`struct link_services`);
  neither parses a command. How lines travel is each platform's.
- `src/console_ui.h` draws console screens; `src/input_setup.h` manages mapping
  drafts and duplicate rejection. `src/drawing.h` implements shared font drawing
  and rectangle clipping.
- `src/ui.h` lays out the game-facing interface service (proportional text,
  rounded panels, button caps) as tinted quads from the generated atlas in
  `src/ui_atlas.h`; `src/ui_gpu.h` owns that atlas's texture and draws the
  quads through the shared renderer. Each host adds only its offset and
  viewport. `include/chirky_ui.h` holds the inline helpers games call.
- `src/rect_renderer.c`, `src/asset_store.c`, and the remaining files directly
  under `src/` implement reusable rendering, assets, timing, and host helpers.
- `src/viewport.h` is the canonical 320x240 framebuffer and the 288x216 default
  safe-viewport geometry of the Pi and the scripted-play host. The browser host
  uses only the framebuffer: its picture is the whole 320x240, with no margin.

Portable code must not include Linux, Emscripten, DOM, WebAudio, DRM, ALSA,
evdev, or socket APIs. Add a platform operation or callback instead of testing
for a game id or operating system in core or game code.

The shared menu scroll animation is presentation state in `src/console.c`, advanced
by the same fixed update as navigation. Selection changes immediately; a damped
spring moves the rows beneath a fixed highlight and retains velocity when input
reverses. Lists stop at their first and last entries; blocked movement adds no
animation, and rendering never repeats entries beyond either end. Rendering
rounds to framebuffer pixels and never changes navigation.
Launcher, Settings, Input settings and Display area use this same list renderer.
Both hosts load the same 64x64 mascot, drawn inline with the wordmark or page
title to leave the full width below for content. Fredoka glyph masks, rounded
cards and the cream/gold/navy palette are shared with mapping, button testing
and the in-game pause overlay. See `assets/launcher/README.md` for the offline
asset pipeline.
Game manifests provide `launcher_order` (default 1000, with name as tie-breaker)
for the native host, browser catalog and workshop defaults. Existing complete
Pi launcher configurations remain explicit overrides. `launcher_icon` refers
to a reviewed 20x20 PNG, compiled into a manifest-discovered portable icon
registry by the launcher artwork pipeline. Shared menu drawing clips the icon
with its scrolling row; it never scales game art at runtime.

Game-local persistent records use the optional ABI 13 `save_read` / `save_write`
callbacks. Games own versioned record formats; hosts own storage. Names are
bounded game/key identifiers, and records are limited to 64 KiB. Linux writes
`saves/<game>/<key>` using a flushed temporary file and atomic rename; deployment
leaves this directory intact. The browser stores the same bytes in localStorage
under `chirky.save.v1.<game>.<key>`. Storage is local to the device/browser origin,
not cloud-synced. Missing, oversized or unreadable records return zero; failed
writes return false so games can show a useful failure message.

## Linux platform

`src/platform/linux/` owns the Raspberry Pi executable and every Linux-only
dependency: DRM/GBM/EGL setup and presentation, evdev input and raw key state,
ALSA playback, POSIX HTTP transport, signals, control commands, and `dlopen`
game loading. Raw keyboard state is host control state and is never part of the
game ABI.

The host links the system's `libgbm.so.1`, `libEGL.so.1` and `libGLESv2.so.2`
by name and has no knowledge of which Mesa provides them. On a Pi the service
may start it on the console's own build of the VC4 driver instead: an
optional `mesa/` directory beside the host, selected by an environment file
inside it that `deploy/chirky.service` reads when present, and removed by
deleting the directory. The patch, the build and the install script are in
`tools/pi-mesa/`; the host's source has no part in the choice.

Raw analogue axes participate in mapping and release detection only after a
neutral value has been observed. Some digital USB controllers advertise unused
sticks fixed at their minimum; those must not block console navigation. Explicit
axis bindings still use the current device value for logical input.

The existing `button_label` callback resolves a logical action through the
current physical binding for the last-used input source. Both platforms support
SNES legends and generic button/axis identifiers through per-model profiles.
Controllers without a saved profile default to SNES bindings and labels on both hosts.
Browser generic standard pads use positional legends. Labels follow keyboard,
touch or the active gamepad and its saved mapping. Games query labels during rendering and never
interpret raw device identities. `include/input_labels.h` provides portable prompt
helpers without changing the input ABI or game update logic.

The developer link's lines travel on a Pi through `run/link.sock`
(`link_socket.c`), polled once a frame without waiting; `link_relay.c`
(`build/chirky-link`) joins an SSH session to it. The console opens no
network port. `run/control.fifo` feeds the same shared command function, and
`run/status.json` is the link's status line.

A game that draws with OpenGL ES itself does it in the host's context,
through the [GPU service](platform-api.md#gpu-service-abi-19), on both hosts.
The Linux host presents such a game (`gpu=1` in its manifest) two frames
ahead, so a frame that takes longer than a refresh does not halve the frame
rate; every other game and the console's own screens keep the shorter path.
No module has a display buffer, a context or a flip of its own.

## Web platform

`src/platform/web/host.c` owns the Emscripten/WebGL bridge.
`link_bridge.h` carries the developer link's lines to and from
`web/player.js`, which opens the link only when the page names a workshop:
the workshop adds that one `<meta>` line as it serves `/play/`, and the
built and published page has none. `web/install.js` keeps the page's release
in the browser and `web/sw.js`, a service worker that only reads, starts the
console from it (`web/README.md`, "Installed copy"); both are the same on
every site, and whether a console holds its build until told (`held`) is
the one thing a workshop's page changes. Told to update, the player takes
the release its site serves now, switches its `<base>` to it and reads its
lists again, or loads the page when the console's own files changed; a
game's files and module are fetched each time it starts, and a module whose
bytes have changed is loaded beside the old one under a name carrying its
fingerprint, because a module stays loaded under its name for the life of
the page.
`console_bridge.h` transports manifest metadata, raw input, localStorage mapping
results and browser actions to the portable console. Display calibration is
portable console code exposed by the Linux capability. Fullscreen, muting
and CRT presentation are browser capabilities. Power-down, timing instrumentation, the television's
picture timing and the sound output are Linux services; the last two are
Settings rows the Linux host adds after the catalog
(`chirky_console_device_rows`), with their current values from the host's
`setting_value` service.

`web/player.js` creates the canvas WebGL context once. `launcher.js/.wasm` is
one persistent Emscripten main module containing the console, game runtime,
renderer, asset store, image cache and virtual filesystem. Games compile as
side modules containing only their own C or C++ sources. Their generated `<id>.js`
files are descriptors, not separate hosts. JavaScript downloads module bytes and
assets into the host filesystem. The C adapter uses `emscripten_dlopen` to
compile and load them asynchronously, then starts the game through `src/runtime.c`.
Loading requests are serialized, and cancelled generations cannot initialize a
game. Both local builds and CI use the official SDK pinned in `.emscripten-version`.
Game symbols have hidden visibility and do not share game state with each other.

Game exit calls shutdown, disconnects audio/director services, releases images
and clears the asset store. The host, renderer and framebuffer remain alive.
Compiled side modules and downloaded files are cached per game for the page's
lifetime; `init` must reset all game state on every launch, just as after a Pi
module load. Cancellation invalidates pending download work before it can
activate a game. URL/history changes do not reload the document, preserving
fullscreen and fitted 4:3 canvas scaling. Games draw on the whole 320x240
framebuffer in a browser: there is no CRT-safe margin, calibration or Display
Area setting there. The browser presents the native 320x240
frame at integer physical-pixel scales, accounting for fractional device pixel
densities and aligning the display to avoid uneven rows or columns. Only windows
too small for a native-size physical frame use fractional downscaling.

`web/crt.js` is bundled into the player by `tools/web-assets.js`. The CRT
pass targets the [RGBerry configuration](../provision/rgbberry-config.txt),
which specifies progressive RGB666 with a 6.4 MHz pixel clock, 407 clocks per
line and 262 lines per frame. Browser simulation stays at 60 ticks per second.
Both tube profiles keep straight edges and the whole frame. The
Ferguson profile uses the repeating pattern measured in RAW photographs of
the 14-inch set. In the closest wordmark shot, the 16-source-pixel letter
spacing spans about 385 half-resolution sensor samples and a colour triad
spans about 16. A flat patch gives approximately 26.5 samples per scanline
and 15.8 per slot vertically. The shader uses rounded ratios of 1.52 and
1.67 cycles per source pixel and attenuates them for the output pixel
footprint. At 3x it substitutes a faint grid-aligned triad. Below 3x the
mask disappears. Dark areas have more pronounced scanlines than bright
lettering. Sony is the default and uses an estimated aperture grille with
tighter focus. Neither preset copies camera white balance, shutter bands or clipping.
Colours, diffusion strength and decay times are visual estimates.

At 2x physical scale or higher, the shared renderer draws the game and console
into a persistent 320x240 texture with a depth buffer. The host passes this
same framebuffer to games using the GPU service and restores it for overlays.
Workshop snapshots capture the native image before CRT presentation. The full path
runs the following WebGL 2 passes in that same context.

1. Drop the two least significant bits of each RGB channel, apply an offset
   power law and decay the previous emission on falling edges. Two native
   textures alternate. History is discarded on game transitions, changes of
   tube or scale, disabling the filter, long frame gaps and suspension.
2. Apply separable Gaussian diffusion at two radii for near bloom and a dim
   halo. Store square-root light values between passes to preserve dark
   gradients on ordinary RGBA8 hardware.
3. Reconstruct each line at four horizontal samples per native pixel, with
   slight edge defocus and RGB convergence error. This is the only enlarged
   intermediate texture (1280x240).
4. At output resolution, sum three overlapping beams with current-dependent
   widths, accounting for the output pixel footprint. Apply the physical
   phosphor mask to the beam, combine with scattered light and compress
   highlights before sRGB encoding.

The CRT pass never reads pixels back. Only the final pass depends
on display size. A frame-time controller samples 1.5-second windows. Repeated
late frames first drop wide diffusion and then switch to a one-pass fallback.
Stable rendering for nine seconds permits an upgrade, with a 20-second hold
after a downgrade. Touch-capable browsers and outputs at 8x and above start
at the middle tier. No tier changes layout, game coordinates or simulation
timing. Below 2x or with CRT off, the host draws directly to the native canvas.

Every game is declared once by `games/<id>/game.conf` beside its `game.c`
(`game.cpp` for a C++ game).
`id`, `name`, `description`, and `module` are required, and `id` must match the
directory. `role=diagnostic` marks a platform diagnostic instead of a normal
playable game. `browser_level_setting=<config-key>` optionally maps the browser
`level` query parameter to a game setting. `gpu=1` declares a game that draws
with the GPU service.

The native host reads these manifests directly. `tools/game-catalog.js`
validates the same manifests and generates `build/web/catalog.json`, which is
consumed by the browser launcher, workshop server, package validator, and
export. Do not add another hand-maintained game-id list.

## Build identity

Every installed build has a `build.json` beside it, in one format for both
targets, defined only in `tools/build-manifest.cjs`. Its `id` is what a
console shows in Settings: seven characters of the source commit, then `+`
and four characters of the input digest when the build's inputs (the
`INPUTS` list in that file) differ from the commit. The id and the per-game
`source` and `data` digests are computed from the tree, so a Pi and a browser
tab built from one tree report the same ones although their files differ.

A console reads its id; nothing compiles it in. The Linux host reads
`build.json` from its folder at start (`src/build_id.h`), the browser player
fetches the one beside its page, and both hand the string to the shared
console (`chirky_console.build`). Whatever installs a build writes
`build.json` last, and removes it before changing installed files one at a
time.

`make pi` makes the Pi build on the developer's machine: `build/pi/` is laid
out exactly as an installed console, and `tools/pi-package.cjs` writes its
manifest. A Pi build's files are the console, one module per game, the data
files a console loads (`tools/web-assets.js`, the same list the browser
build ships) and the service's files (`SYSTEM` in
`tools/build-manifest.cjs`). Every file is also kept under its SHA-256 in
`build/store/` with each build's manifest (`tools/build-store.cjs`), so an
earlier build can be installed again.

`workshop/deploy.js` is the only thing that installs a build on a Pi. It
owns `build/`, `games/`, `assets/`, `deploy/` and `tools/` in the console's
folder and refuses a manifest that names anything else; `config/`, `saves/`,
`run/` and `snapshots/` belong to the console. It compares what the console
holds with the manifest, so it needs no record of what it did before, and
removes only files the previous manifest listed. It uses SSH directly and
not the link, so it can install on a console of any age.

A deploy restarts the least that runs what it installed: the service, the
console, the game on screen, or nothing, in which case the console is only
told to read which build it now is. It refuses a build that lists a file
outside the places it asks a console about, since such a file would be
copied on every install.

`workshop/link.js` keeps one link per console (an SSH session to each Pi,
an event stream to each tab) and `workshop/saves.js` keeps saves by name in
`build/saves/`. `workshop/live.js` watches the tree and brings each console
that is following to it: it builds every target that has a follower before
it sends anything, installs on a Pi through `deploy.js`, and tells a tab,
from the difference between the two browser manifests, to `refresh`,
`reload` or `restart`. `docs/workshop.md` has the plan these are the first
four stages of.

## Validation

`make test` runs the same console event trace with Linux and browser capabilities,
then covers the portable runtime, real game modules, Linux host behavior,
catalog generation, workshop serving, and package validation. `make web`
builds one web host and a side module for each `games/*/game.c`, then generates the
catalog and asset package. It also plays the scripted scenarios in `tests/play/`
through the headless host and compares every frame and sound event with
approved references. Browser checks and a real Pi deployment remain
required for platform rendering, DRM, input-device, and audio behavior.

Presentation is covered without a Pi by `tests/host_runtime.c`, which runs
the host's real frame loop against a scripted four-buffer GBM surface and DRM
page flips with a fixture module (`tests/frame_module.c`): the ordinary loop,
the two-ahead loop of a GPU game, and the changes between them. Whether a
real buffer reaches the CRT intact is still a Pi check.

ABI 15 adds load-time RGBA image creation and camera-projected sprite drawing.
The asset store owns immutable CPU images; the host image cache owns their GPU
textures. Phosphor Run packs its editable text grids and configured palette once
at game init. Both hosts use the same renderer-owned glyph atlases for 5×7 text
and one-pixel outlines. Font atlases survive game switches; game scenery atlases
do not. The original rectangle paths remain pixel oracles and headless fallbacks.

ABI 20 adds sound a game makes itself: `sound_play_samples` plays mono
samples the host copies, as one of the mixer's voices, and `sound_stop` ends
one (`docs/platform-api.md`, "Sound a game makes"). No game has a mixer,
an output device or an audio context of its own.

ABI 19 adds the GPU service: `gpu_begin` and `gpu_end` lend a game the host's
own GL context inside `render()`, and `rect_renderer_reset` restores the
renderer's state afterwards (`docs/platform-api.md`, "GPU service"). The
browser host's context is WebGL 2 for this; the console's own renderer is
unchanged.

ABI 18 adds the interface service: `ui_text`, `ui_panel` and `ui_button_cap`.
Layout is portable and shared, so both hosts emit identical quads; the atlas
is generated offline by `tools/build-ui-atlas.sh` and described by
`assets/ui/manifest.json`. The console's own menus still draw their Fredoka
masks through `src/console_ui.h`; moving them onto this service is proposed in
[`ui-service.md`](ui-service.md), not implemented.

Circuit Clash's character sound levels use the optional ABI 17
`sound_play_volume` callback. The portable game selects a preloaded cue and
linear gain on the contact/miss update. Linux applies it in the existing mixer;
WebAudio applies it per source. The workbench records the same cue events and
only auditions the selected A/B take during playback, never during rebuilding
or scrubbing. No platform-specific audio code lives in the game.

## Local multiplayer (ABI 16)

The combined input remains the default for existing games and all console menus.
Alongside it, hosts provide up to eight logical device snapshots with opaque
connection IDs, independent button edges and physical labels. `src/local_input.h`
shares edge tracking between adapters; games never see evdev or Gamepad codes.
Games own device-to-player assignment and their response to a disconnected
source. The host reports devices without assigning player slots.

Both hosts expose two keyboard layouts. P1 also supplies the combined keyboard
input used by menus and solo games; there is no separate solo mapping.
Player layouts have independent movement/actions and may share Start/Menu keys.
Linux groups keyboard interfaces into these layouts, keeps gamepads separate, scans for newly
connected devices once per second, and clears unplugged state. Both platforms
keep profiles by model and input state by connection ID. Identical pads share a
profile but have separate inputs. Touch is one additional browser source.

Input settings derives controller availability and separate test rows from the same
per-device snapshots that games receive. Both hosts render this through the
shared console UI; colours supplement source labels rather than identifying
players. The test table keeps configured labels visible and highlights pressed
cells under shared action headings, with the four directions grouped together.
Fixed touch controls are omitted from this table; keyboard and controller mappings remain visible.
The browser supplies presentation flags for its touch layout: hide keyboard
mapping entries and diagnostic rows until a key is used. The shared
console owns filtering and selection recovery; game input snapshots are unchanged.
When keyboard setup is hidden and no controller is connected, Input Settings is
unavailable and any open input screen returns to Settings. Runtime availability
is separate from saved launcher visibility, preserving user menu preferences.

The shared console lists connected controllers after the keyboard mapping entries,
preserving selection by connection ID when devices change. Each entry opens that
controller's options directly. It owns SNES/Generic choice, remapping,
release/cancel gates and disconnect recovery. Platform callbacks resolve a
connection to its model, apply the platform-specific raw SNES preset and persist
bindings. Capture and release detection use only the selected connection.
Linux stores profiles atomically in `config/controllers.conf`, keyed by USB
bus/vendor/product/version plus a device-name hash. Old global `bind_*` and
legend settings remain a migration fallback for the tested Pico model only.
Browser `chirky.controllers.v2` uses the reported gamepad ID and mapping mode;
old v1 arrays load as Generic profiles. Storage remains local to each host.
Both hosts keep tracking per-source edges while the console is paused/loading,
so a menu press does not become a gameplay press on resume.

Circuit Clash owns its two-player join screen and match rules. Each slot claims
one source; a missing source freezes the match until a replacement explicitly
joins. Returning to the launcher or restarting clears these game-owned slots.
