# Chirky Agent Guide

## Project Context

Chirky is a small C games console with equally supported Raspberry Pi/Linux
and desktop/mobile browser targets. The Pi uses native shared game modules;
the browser uses WebAssembly side modules. Both share the portable console,
runtime, game code and game-facing ABI. Mobile currently means the browser
player, including Home Screen launch, not a separate native app.

There are four unfinished games (Phosphor Run, Rosey Chop, Bramble Hollow and
the local two-player Circuit Clash prototype). `games/*/game.conf` remains the authoritative catalog; this overview
is not a runtime registration list.

A fifth game, Buttonbrook (`games/bb-town`), is a 3D town in C++ that draws
with OpenGL ES in the console's context through the GPU service. Its source
is here: `games/bb-town/README.md` has its layout, its rules and its three
checks (`tests/bb-town/check.sh` for the game layer, on any machine;
`tools/bb-town/capture.sh` for the renderer's pictures and
`node tools/bb-town/speed.cjs <console>` for its speed, both on a Pi: run
the speed check before and after anything that adds to the town). Its story is data,
`games/bb-town/assets/story.json`: change that file, not the code, to change
a character, a building, a quest's wording or a puzzle, and run `make
bb-town` to have the game layer read it and make the town again. Both targets build it
from that source: a native module on the Pi, a WebAssembly side module in the
browser, like every other game.

Chirky Workshop (`workshop/`, "the workshop" below) is the local Node
development server. It edits working-tree game data and reaches the Pis
listed in its configuration over SSH/SCP, normally one at `chirky.local` with
DHCP; each request names the Pi it is about. Multiple Pis need unique
hostnames; the workshop is not a device-discovery service. `make pi` builds
the console and every game for the Pi on the developer's machine; the
workshop copies the files that differ to a Pi and writes that Pi's
`build.json` last. A new Pi is set up from the workshop as well (its card,
its system, then a deploy: `provision/README.md`). A Pi compiles nothing: never copy source to one or run
`make` there to install a change. `node tools/device.cjs list` shows the build every console
is running. While the workshop runs it keeps a link to every console, each
Pi and each browser tab opened from its `/play/` (`web-1`, ...), and the
same commands work on all of them: `node tools/device.cjs launch|menu|snapshot|logs|capture|saves <console> ...`
(`docs/console-guide.md` "Commands"). Use them to look at a running game
instead of asking for a photograph: `snapshot <console> file.png` is the
frame as drawn. `node tools/device.cjs follow <console>...` makes a console
take every later save of a build input without another step (built first;
a failed build reaches no console and `node tools/device.cjs updates` shows
the compiler's message); `pin` stops it. A tab keeps the build it has
installed through reloads, as a Pi does (`web/README.md` "Installed copy"):
`node tools/device.cjs deploy web-1` or a `/play/?update` link gives it the
tree's build, which the workshop makes first. Follow only the consoles you are
working with, and never one the user has not offered. The command language
is shared console code (`src/link.c`); add a command there, never in one host. The installed console runs without the workshop. The public browser build is a separate static site;
the checked-in publishing target is chirky.org. Do not expose the development
workshop or its Pi administration routes as a public player service.

Phosphor Run stores device-local scores through the host save callbacks.
Bramble's optional director supplies eventually-consistent world state; it is
not a multiplayer session service. Global scores, public content submissions
and network multiplayer are future work, not existing platform features.

Read `README.md` for operation, `docs/architecture.md` for code ownership,
`docs/platform-api.md` for the current ABI, and `docs/platform-evolution.md`
for the proposed sequence for online services, local content and multiplayer.
`docs/workshop.md` is the plan for how builds are made on the developer's
machine, identified, and sent to Pi and browser consoles; read it before
changing a build, deploy or workshop path.
Keep implemented behavior distinct from proposals when updating these files.

## Future Platform Work

- Preserve standalone single-player operation. Optional online services must
  not block game frames or make the workshop necessary for normal play.
- Design new game-facing services for both native and browser hosts. Keep
  transport, credentials and device identity outside game code; use explicit
  capabilities and unavailable states where support differs.
- Keep official content, local drafts and submitted content distinguishable.
  Before adding shared scores or sessions, define rules/content compatibility;
  a level name or client-reported hash alone does not prove a legitimate run.
- Add concrete service contracts when implementing their first consumer.
  Do not expand the ABI with unused networking callbacks or repurpose the
  world-director protocol for real-time player input.

## Rendering Contract

- Chirky targets a native 320x240 framebuffer. On the Pi the host reserves and
  centers a CRT-safe logical viewport using `safe_x`, `safe_y`, and the
  calibrated display offsets. Games draw only in
  `chirky_host_api.screen_width` by `chirky_host_api.screen_height` coordinates.
- Do not add the CRT border or centering offset inside a game. Native sprite and
  rectangle helpers in the host apply that offset and clip to the logical
  viewport. Phosphor Run is the reference implementation for this ownership.
- A browser has no overscan, so the browser host gives games the whole 320x240
  framebuffer: no border, no offset and no setting for one. The picture's size
  therefore differs between targets and between televisions: 320x240 in a
  browser, 288x216 by default on a Pi, and whatever a calibrated Pi shows. Lay
  out in whole pixels from `screen_width` and `screen_height`, and never scale a
  picture to fit. Full-picture art is authored at 320x240 and drawn one texel to
  a pixel, centred, so a smaller picture shows its middle (`splash_draw` in
  `include/splash_art.h`). Look at a layout change at both ends:
  `make play ... SAFE=0,0` and a calibrated size such as `SAFE=11,9`.
- Fit the browser's 320x240 frame at 4:3 using integer scales in physical device pixels. Mobile and fullscreen
  use the available space with compact shell margins; normal desktop play keeps
  a centred, compact shell and a display up to 800 CSS pixels wide. Align to physical
  pixels, including fractional browser/OS densities.
  Downscale only when a native-size physical frame cannot fit.
- The browser presents that frame through a CRT simulation by default
  (`web/crt.js`, `docs/architecture.md`; **Settings → CRT Filter** steps
  through Sony, Ferguson and Off). It is presentation only: games and the console still draw once, at
  320x240, into the host's scene framebuffer, and the passes run afterwards in
  the same WebGL context at the fitted physical scale. Below 2x, or with the
  filter off, the frame is shown with nearest-neighbour scaling and no shader.
  Do not let a game see the filter, draw at the output scale, or read the
  filtered picture back; a snapshot is the frame before it. With the filter on
  the screen's framebuffer is not the canvas, so a game using the GPU service
  binds the `framebuffer` it is given each frame, never zero.

## Pixel Art

- One runtime sprite texel should normally become one framebuffer pixel. Keep a
  sprite atlas cell the same dimensions as its destination draw rectangle.
- Never generate large art, enlarge it, and then shrink it at render time. A
  nearest-neighbour reduction such as 64x64 to 40x40 still distributes source
  pixels unevenly and looks stretched on both WebGL and the Pi.
- High-resolution generated artwork may be retained as source material, but it
  must be isolated and reduced exactly once offline to the final runtime grid.
  Inspect that reduction as pixel art; a valid image file is not evidence that
  facial details, silhouettes, or animation alignment survived. Do not replace
  approved artwork with crude procedural geometry merely to simplify scaling.
- Use a small palette, binary alpha where appropriate, transparent gutters,
  and a shared baseline for animation frames.
- Mixed-size subjects may share an atlas by using transparent padding in one
  common final-size cell. Do not compensate by drawing the same cell at several
  aspect ratios.
- Preserve integer positions and dimensions through camera, clipping, and draw
  calls. Do not add visual bobbing to an animation whose frames already move the
  body unless that motion is intentional and tested.

## Visual Verification

For rendering or asset changes:

1. Compare the authoritative source with the final runtime cell at a large
   nearest-neighbour zoom. Check identity details, facial marks, thin lines,
   silhouettes, transparency, and feet alignment.
2. Inspect the runtime asset at its original 1x resolution. Generated source
   art and a magnified preview can both hide a bad reduction.
3. Verify idle, every walk direction/frame, edge clipping, and every composed
   state such as riding a bicycle in the live game.
4. Check the browser at its actual fitted display scale, including fractional
   device pixel densities on desktop and mobile, as well as native-resolution assets. Judge
   pixel art with the CRT filter off, and look once with it on. Do not
   approve a visual change from code review or an atlas preview alone.
5. Run `wsl make test NODE=node.exe` and `wsl make web NODE=node.exe` on Windows.
6. When asked to deploy, use the workshop deployment path
   (`node tools/device.cjs deploy <name>`, which is
   `POST /api/deploy?device=<name>`), confirm with
   `node tools/device.cjs list` that the Pi reports this checkout's build,
   launch the game (`node tools/device.cjs launch <name> <game>`), confirm with `list` that it is showing,
   inspect a real Pi snapshot (`node tools/device.cjs snapshot <name> file.png`), and compare the deployed
   asset hash with the tested local asset. A successful build or deploy response
   alone is not visual verification.

Tests should assert atlas dimensions, transparent cell gutters, animation
baseline alignment, and 1:1 source/destination dimensions so visual regressions
fail before deployment.

Structural tests do not prove that artwork looks good. A game with authored
sprites should also retain approved runtime atlases or visual reference sheets.
Regeneration checks should build into a temporary location and byte-compare the
result with those approved files. Intentional visual changes require reviewing
and updating the reference, not weakening the comparison.

Each game with a nontrivial asset pipeline should have one documented build
command and one machine-readable manifest for atlas size, cell size, frame
order, alignment, and important semantic details. Do not manually patch shipped
runtime atlases or introduce a second undocumented generator.

## Scripted Play

`make play-test` (part of `make test`, and the one part that also runs natively
on macOS) plays every scenario in `tests/play/<group>/<name>/` through
`build/chirky-play`: the shared console and runtime, a software renderer, a
button script and one fixed step per frame. Every frame's hash and every sound
event must equal the approved reference. See `docs/scripted-play.md` for the
script syntax, file formats and what is and is not reproducible.

- Look at a game without a Pi or a controller:
  `make play GAME=<id> INPUT=30:0,2:primary,120:right CAPTURE=every:30`, then
  open `build/play/run/frame-*.png`. Each `/`-separated field in a step is
  another controller. Omit `GAME=` to drive the launcher.
- A failure names the first differing frame and writes a
  reference | now | difference image. Open it before deciding anything. An
  unexpected difference is a regression to fix, not a reference to refresh.
- To change a reference deliberately:
  1. Make the change and run `make play-test` to see which scenarios differ,
     from which frame, and where.
  2. For each one you intend, run `make play-record SCENARIO=<group>/<name>`.
     It replays the scenario twice and refuses to record a run that is not
     repeatable.
  3. Review every image it lists under `review` at 1x (or
     `node tools/play.cjs sheet tests/play/<group>/<name>`), against the
     pixel-art and visual-verification rules above.
  4. Commit `frames.txt`, `sounds.txt` and the images with the change that
     caused them, and say in the commit message why the frames changed.
- Never edit `frames.txt`, `sounds.txt` or a reference image by hand, record
  all scenarios blindly, or delete a scenario to get a pass.
- Add a scenario with a new game or a new mechanic: write `scenario.conf`
  (`game=`, commented `input=` lines, `keys=`), preview it with `make play`,
  then record and review it. Keep a run to a few seconds and a handful of key
  frames that each show something different.
- Keep games reproducible: seed generators with constants in `init`, never read
  the clock or files outside the asset and save callbacks, and keep
  transcendental float maths (`sinf`, `expf`, ...) to presentation rather than
  game state, because the Pi's and the browser's C libraries round them
  differently.
- `src/platform/headless/renderer.c` mirrors the pixel rules of
  `src/rect_renderer.c`. Change them together and expect the references to say
  so.
- A passing scripted run proves the game logic and the software frame. It is
  not GPU, CRT or audio verification: the visual verification steps above still
  apply to rendering and asset changes.

## Browser Game Registration

- Native and WebAssembly modules are discovered from `games/*/game.c`, or
  `game.cpp` for a C++ game.
  `tools/game-catalog.js` validates the adjacent `game.conf` files and generates
  the browser catalog. Do not add a hand-maintained game-id or title list.
- A game ships no browser code of its own: no `games/<id>/web/` folder and no
  JavaScript. A game that needs its own renderer uses the GPU service below.
- A manifest id must match its directory and provide `name`, `description`, and
  `module`. Use `role=diagnostic` for a platform diagnostic and
  `browser_level_setting=<key>` only when browser campaign links must override
  a numeric game setting.
- The launcher in `src/platform/web/host.c` obtains its count and labels from
  the generated catalog through `web/player.js`. The workshop allowlist and
  package validator consume that same catalog.
- A successful `make web`, a present `build/web/<game>.wasm`, or a working
  direct `/play/?game=<id>` URL does not prove launcher integration. Restart
  the workshop after server changes, open `http://127.0.0.1:3030/play/`,
  verify the game is visible, select it through the launcher, and check that the
  resulting JS and WASM requests return 200 without console errors.
- Run `workshop/play.test.js`, `tests/player_audio.cjs`, and
  `tests/game_catalog.test.cjs` and `tests/web_package.cjs` for browser-catalog
  changes, followed by
  `wsl make test NODE=node.exe` and `wsl make web NODE=node.exe` on Windows.

## GPU Service

- A game whose picture the rectangle, sprite and mesh calls cannot make draws
  with OpenGL ES in the host's own context, between `gpu_begin` and `gpu_end`
  inside `render()` (ABI 19, `include/chirky_gpu.h`, `docs/platform-api.md`
  "GPU service"), and declares `gpu=1` in `game.conf`. GPU Check
  (`games/gpu-check`) is the reference consumer.
- Never give a game a GL context, surface or canvas of its own, copy a frame
  between contexts, or present from a game. Text, panels and button caps over
  a game's own picture come from the interface service after `gpu_end`.
- While the host's framebuffer is bound the only viewport is the whole
  framebuffer. On the Pi's GPU a second viewport in one frame corrupts clipped
  geometry in every later program until the console restarts.
- A game deletes every GL object it made in `shutdown`; the context outlives
  it. The host owns state restoration (`rect_renderer_reset`): when the
  renderer starts depending on new GL state, add it there and to the reset
  case in `tests/texture_renderer.c`.

## Interface Service

- For titles, dialogs, result cards and button hints, games call the host's
  interface service through `include/chirky_ui.h` (ABI 18): proportional
  anti-aliased text in two faces, rounded panels and button caps. Do not build
  a second font or panel renderer inside a game. `docs/ui-service.md` has the
  calls and an example; Rosey Chop is the reference consumer.
- What a button cap looks like belongs to the console and follows the device
  in use: an SNES pad's own colours, a key on a keyboard, the on-screen
  buttons' colours on a touch screen (`ui_cap_look` in `src/ui.h`). A game
  passes a colour only for a controller the console does not know. Never draw
  a cap, hard-code a button's letter or colour, or describe a button by its
  colour in a game; a game with its own picture lists where its caps go and
  has the console draw them after `gpu_end` (Buttonbrook, `bb_caps`).
- Layout lives in the portable `src/ui.h` and is shared by both hosts. Do not
  add host-specific text layout, a size or scale argument, or run-time
  resampling of glyphs.
- `src/ui_atlas.h`, `assets/ui/atlas.png` and `assets/ui/manifest.json` are
  generated by `sh tools/build-ui-atlas.sh` (macOS, CoreText). Do not edit them
  by hand; change `assets/ui/shapes.txt` or the generator and rebuild.
- `tests/references/*.ppm` are approved images compared byte for byte. After an
  intended visual change, rerun the failing test with
  `CHIRKY_UPDATE_REFERENCES=1`, review the new image at 1x and enlarged, and
  commit it with the change.

## Platform Boundaries

- Keep `include/chirky.h`, games, and files directly under `src/` portable.
  They must not include Linux, Emscripten, DOM, DRM, ALSA, evdev, or socket
  interfaces.
- Linux-only implementation belongs in `src/platform/linux/`; the Emscripten C
  bridge belongs in `src/platform/web/`; browser JavaScript and presentation
  belong in `web/`. `src/platform/headless/` is the scripted-play host: no
  display, input device, clock, network or saved state.
- Both hosts use `src/console.c` for console state, navigation, pause, mapping
  workflow, recovery, loading transitions and capability-based settings. Keep
  platform adapters limited to raw input and service callbacks; do not add a
  second menu state machine in C or JavaScript. Console drawing lives in
  `src/console_ui.h`, with shared font drawing in `src/drawing.h`.
- The browser has one persistent main module, renderer and asset store. Game
  WASM side modules contain only game code; generated JavaScript descriptors
  identify their files. Game changes must not recreate the host or renderer.
- Build all browser modules with the official SDK version in `.emscripten-version`.
  `make web` verifies the compiler and finds the documented WSL/Linux SDK install
  automatically. See `web/README.md`; do not mix toolchain versions or bypass
  the version check when publishing.
- Both hosts use `src/runtime.c` for game lifecycle and `src/viewport.h` for
  framebuffer defaults. Do not duplicate init/shutdown sequencing or literal
  320x240/288x216 viewport geometry in a platform host.
- Platform code must use manifest metadata or generic capabilities instead of
  branching on a particular game id. See `docs/architecture.md` before changing
  host ownership or introducing a new platform service.

## Working Tree

This repository may contain unrelated user changes. Do not revert or reformat
them. Keep fixes scoped, and update documentation and validation together when a
runtime asset contract changes.
