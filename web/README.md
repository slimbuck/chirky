# Chirky in the browser

The existing C games compile to WebAssembly using Emscripten. `src/platform/web/host.c`
implements the host API with WebGL, reusing `src/rect_renderer.c`, the pixel
font, splash loader and launcher wordmark. Games retain their normal C source
and file paths. One persistent main module owns the console, renderer, assets
and game runtime. Each game is a loadable WASM side module with isolated game
symbols, using the same `chirky_game_entry()` contract as the Pi. The generated
`<game>.js` file only identifies its WASM and configuration paths. Both hosts
and all game modules use ABI 20 and must be rebuilt together. The host's
context is WebGL 2.

## Build and run

Install Make, Python 3 and Node.js 22 or newer. Use the official Emscripten SDK
version in `.emscripten-version`, matching CI. Distro packages can combine older
Emscripten sources with different LLVM/system libraries; the Ubuntu package
failed during main-module startup despite compiling successfully.

`sh tools/setup.sh` fetches it (and the Pi build's compiler) to where
`make web` looks; `sh tools/setup.sh --check` only reports. By hand, on
Linux or inside WSL, from the repository root:

```sh
version=$(cat .emscripten-version)
sdk="$HOME/.cache/chirky/emsdk-$version"
git clone --depth 1 --branch "$version" https://github.com/emscripten-core/emsdk.git "$sdk"
"$sdk/emsdk" install "$version"
"$sdk/emsdk" activate "$version"
```

`make web` automatically finds this SDK and verifies its version before building.
For another installation, set `EMCC=/path/to/emsdk/upstream/emscripten/emcc`.
See the [official SDK guide](https://emscripten.org/docs/tools_reference/emsdk.html).
Then build and preview:

```sh
make web
node tools/serve-web.cjs
```

Open <http://127.0.0.1:3031/> to play the exact standalone build. A different
port can be supplied, for example `node tools/serve-web.cjs 3032`.
To preview from another device over LAN or Tailscale, listen on all interfaces
with `node tools/serve-web.cjs 3033 0.0.0.0`, then open this computer's LAN or
Tailscale IP with port `3033` on that device.

On Windows with Emscripten installed in WSL, build with
`wsl make web NODE=node.exe`, then run the preview with Windows Node.js.

`build/web/` is also a standalone static site: serve that directory over HTTP
or HTTPS, with `.wasm` served as `application/wasm`. It needs no Pi or workshop
API. Do not open `index.html` directly with `file://`.

To work on the project, run `node workshop/server.js` and open
<http://localhost:3030/play/?update>. The workshop builds the working tree
(`make web`, when the build folder holds something else) and serves that
build as a release, the way the published site does.

A page served by the workshop also links back to it, so the tab can be
listed, commanded and looked at like a Pi (`node tools/device.cjs list`,
then `launch`, `snapshot`, `logs` or `saves` with the tab's name, such as
`web-1`). The workshop adds the one `<meta name="chirky-workshop">` line
that tells the player where; `build/web/index.html` has none, so a static or
published copy opens no link.

Such a tab keeps the build it has, like a Pi: a reload, or the browser
starting again, brings back the same one, whatever has been edited since.
It takes the tree's build when it is told to:

- `node tools/device.cjs deploy web-1`, or **Settings, Update** in the tab;
- `node tools/device.cjs follow web-1`, which then does so after every save;
- a link with `?update`, which is what every **Play in browser** and **Save
  and play in browser** button in the workshop opens;
- a forced reload (Shift and reload).

The game on screen starts again when its files changed, the page loads
again when the console's did, and otherwise nothing restarts. A tree that
does not build changes nothing and the tab's log has the compiler's message.
A browser holds back a page that is not on screen, so a tab that has to load
its page again finishes only once it is in view; `deploy` says so when it
has waited a minute.

## Installed copy

A console in a browser is installed: its files stay in that browser, and it
starts from them. There is one installed build for each site in each
browser profile; tabs of one browser share it.

- **Layout.** A site serves an entry page at its root, the service worker
  `sw.js` beside it, and each release's files under
  `releases/<SHA-256 of that release's build.json>/`. The entry's `<base>`
  names its release, so everything a page loads comes from one build.
  chirky.org, `node tools/publish-web.cjs --check` and the workshop's
  `/play/` all serve this layout; `node tools/serve-web.cjs` serves the
  build folder flat, and a flat page installs nothing.
- **Keeping** (`web/install.js`, called by the player once the console has
  started). The page asks the site which release it serves, fetches every
  file it does not hold, checks each against the fingerprint `build.json`
  lists, and only then records that release as the installed one; files
  only an earlier release listed are then removed. Files are kept in Cache
  Storage under their fingerprints, so a file two releases share is fetched
  once, and an update that stops part-way leaves the installed build whole
  and resumes where it stopped.
- **Starting** (`web/sw.js`). The service worker answers the entry page and
  the installed release's files from what is kept. It writes nothing, and
  anything it does not hold goes to the site as before.
- **Which build starts.** On a published site, the site's entry when it
  answers within 3 seconds, and otherwise the installed one: a visitor is
  moved to a new release by visiting, and plays without a network. A page
  that started from the installed copy still asks the site, so a release
  that arrived too slowly to start is fetched behind the game and starts
  next time. No page loads itself again. From a workshop, the installed
  one, until the tab is told to update (above).
- **What is kept.** A published site keeps the console and each game once
  it has been played; a workshop's tab keeps every game. `.conf` files are
  never fetched: configuration travels in `configs.json`.
- **Saves and settings** are in local storage, apart from all this, and no
  install or update reads or writes them. After a game's first save the
  page asks the browser to keep the site's storage (Firefox asks the
  visitor); without that a browser may clear a site it considers unused,
  the installed copy and the saves together.
- **Without it.** A browser without service workers, or an address that is
  not secure (anything but `https`, `localhost` and `127.0.0.1`), installs
  nothing and fetches the console each visit. A forced reload goes round
  the service worker to the site, and what it loads becomes the installed
  build.

`tests/install.test.cjs` runs the installer and the service worker against a
site and a store of its own; `tools/install-browser.cjs` does the same in
Chrome.

## Add a game to the browser

`make web` discovers every `games/*/game.c` and generates `catalog.json` from
the adjacent manifests through `tools/game-catalog.js`. The workshop,
packager, and browser launcher consume that same catalog; do not add another
game-id list. `src/platform/web/host.c` asks the player for the generated
launcher count and labels. After rebuilding, restart `workshop/server.js`, open
<http://127.0.0.1:3030/play/>, confirm the game appears, select it in the
launcher, and check that both `<game>.js` and `<game>.wasm` return HTTP 200.
A direct `?game=<id>` load only verifies the game route, not launcher
registration.

Run these focused checks before the full suite:

```sh
node --test workshop/play.test.js tests/game_catalog.test.cjs tests/player_audio.cjs tests/web_package.cjs
make web
```

## Test and publish

`build/web/` is the standalone site published at **chirky.org**. The player,
catalog, assets and configuration all come from this repository. Slimbuck links
to the site and no longer receives exported game files. Configuration files are
transported through `configs.json`, retaining their original paths inside WASM.

`build.json` (written by `tools/web-assets.js` in the format
`tools/build-manifest.cjs` defines) records the build's id, the source
commit, whether the build's inputs differed from it, a digest of those
inputs, a source digest and a data digest for each game, and a SHA-256 for
every file. The player reads the id from it and Settings shows it. A Pi's
`build.json` has the same format with `"target": "pi"`. Rebuild after changes. Test a local build with:

```sh
node tools/publish-web.cjs --check
```

This exercises every game through the launcher at desktop/mobile sizes and
checks gameplay, input, audio and lifecycle behavior, and then the installed
copy (`tools/install-browser.cjs`). The first three checks hold and replace
the page's own requests, so their pages are given no service worker. Reports
and screenshots are saved in `build/publish-checks/`. See [AWS publishing](../deploy/WEB.md)
for initial hosting setup, GitHub Actions, publishing, and deployed-byte checks.

Cold startup begins launcher JavaScript, WASM and mascot downloads from HTML
preloads. The player fetches catalog, asset list and configurations concurrently
with the module downloads, then initializes the shared console. Production HTML
pins every file to one immutable release directory. CloudFront compresses and
caches those files; the player honors HTTP caching instead of forcing downloads.
The root HTML uses `max-age=0,s-maxage=3600,must-revalidate`: browsers check
CloudFront on each visit, but the edge can serve it for an hour without checking
S3. Publishing invalidates `/`, `/index.html` and `/sw.js` after switching
releases. Local previews and the workshop retain their no-store responses.
`--check` previews the versioned layout used in production, including root game
links, rather than relying only on the flat development layout.

For repeatable cold/warm measurements in three fresh Chrome profiles:

```sh
node tools/profile-web.cjs https://chirky.org/ build/load-profile
node tools/profile-web.cjs https://chirky.org/ build/load-mobile --mobile
```

The optional throttle models 1.6 Mbps down, 750 Kbps up, 85 ms latency and 4x
CPU slowdown on the test computer; it is not a physical phone benchmark. Reports
include request waterfalls, transfer bytes, startup/compilation timings, a CPU
profile and launcher screenshot. Browser caches start empty; CDN caches are
left intact, as they would be for a new visitor.

## Controls and behaviour

Launcher order comes from each `game.conf`'s optional `launcher_order` integer
(0–1000000, default 1000). Diagnostic games stay in Settings. Optional
`launcher_icon` points to a native 20x20 picture built by
`python tools/build-launcher-art.py`; see `assets/launcher/README.md`.

- P1/default: arrows, N/M. P2: WASD, F/G. Both use Enter for Start and Esc for Menu.
- Console and game prompts resolve those internal actions to current physical
  controls. The last pressed device selects keyboard, touch or controller
  labels; a held pad does not override a subsequent keyboard/touch press.
  Keyboard remaps are reflected immediately; touch shows A/B and Menu/Start.
  Arrow keys and D-pad directions use `← → ↑ ↓`; letter bindings keep their letters.
  New controllers default to the SNES profile: B/Y/A/X, Start/Select and arrow labels.
  Explicitly saved profiles take precedence. Generic standard
  gamepads use positional face labels (South/East/West/North); generic raw adapters
  use button/axis identifiers. Disconnecting the active pad restores keyboard labels.
- The desktop keyboard guide uses chunky keycaps: an inverted-T movement cluster,
  coral Primary, turquoise Secondary, and cream Start/Menu keys. Labels follow
  saved keyboard mappings and depress while the corresponding key is held.
  Recovery and the display's double-click fullscreen shortcut sit below the keys.
  The guide wraps in narrow windows and stays hidden in touch layouts and fullscreen.
  Its Fredoka 500–600 character subset and SIL Open Font License are embedded in
  `style.css`, so the guide needs no external font request.
- **Settings → Input Settings** runs the same portable console code as the Pi: Test inputs,
  Map keyboard 1, Map keyboard 2, numbered Map controller entries, Back.
  Each controller entry appears only while that controller is connected. Its options have
  a Back option and accept Esc/Menu, Secondary or F1.
  The touch layout hides Input Settings entirely until a controller is detected
  or a physical keyboard is used. Losing the last controller before keyboard use
  closes input setup or testing and returns to Settings, discarding any draft.
  The touch layout initially hides both keyboard mapping entries and keyboard
  test rows. Keyboard use reveals both for the rest of the page session, and
  physical keyboards still work in games. Desktop layouts always show keyboard setup.
  Selecting a controller entry directly offers SNES preset, Generic controller and Remap buttons.
  Controller activity briefly marks its menu row to help identify it. Unplugging
  the selected controller returns to input settings and cancels any draft mapping.
  SNES applies default bindings and legends; Generic opens the mapping wizard;
  Remap retains the existing legend profile. The wizard captures all eight inputs and saves
  after the last release. Duplicate inputs are rejected. F1 cancels a draft;
  holding two controller buttons also cancels controller setup. In Test inputs, each source has its own labelled, coloured row showing its
  configured physical button labels, including when released. D-pad directions are
  arranged with Up above Left/Down/Right when row space permits, beside Prim, Sec, Start and Menu;
  pressed cells highlight in the device colour. Both keyboard layouts and each
  controller remain distinct; fixed touch controls are omitted. Hold Menu for one second to return. Cancel or a storage failure preserves
  the old mapping. Pi and browser mappings are stored independently.
- Menu opens the shared pause menu: Continue Game or Return to Launcher.
  Primary selects and Secondary goes back. Relaunching a game starts a fresh run. F1 provides keyboard
  recovery even if the saved mapping is inconvenient.
- Default SNES bindings on standard gamepads use D-pad/left stick, south for Primary, west for Secondary,
  and Start/Select for Start/Menu. Saving the SNES preset retains left-stick support. Remapped directions and
  Generic controller profiles use their explicit bindings.
  The GP2040 Generic HID adapter uses its separate D-pad buttons (16–19);
  old unmodified SNES presets are corrected automatically, preserving custom maps.
  Raw adapters default to the SNES/Pico layout; other USB devices can map their
  raw buttons and axes in Map controller; use the keyboard to get there first.
  Both platforms save profiles per model, independently of player connection IDs.
  Browser profiles use `chirky.controllers.v2` in localStorage; existing v1 maps
  migrate as generic profiles. Identical controllers share a profile. Selecting
  SNES preset installs the tested raw SNES/Pico or browser-standard bindings.
  Setup captures only the chosen connection; disconnecting discards its draft.
- Touch devices get a controller-shaped D-pad, A (Primary) and B (Secondary) face
  buttons, and smaller Menu/Start buttons above the two control groups. The A/B labels
  use [Fredoka Bold](https://fonts.google.com/specimen/Fredoka) (weight 700), by the Fredoka
  Project Authors, available under the [SIL Open Font License](https://github.com/google/fonts/blob/main/ofl/fredoka/OFL.txt).
  Their inline SVG outlines in `index.html` preserve the approved 30px lettering:
  each visible glyph bounding box is centred at (31,31) in a 62px button face.
  They need no font download or platform fallback. The toy handheld shell uses warm yellow,
  a graphite D-pad, coral Primary and turquoise Secondary, with inset grips and
  visible pressed feedback. Branding appears within the display only.
  Rounded corners, strong shell outlines and highlights, a raised five-pixel
  painted bezel, roomy grips and landscape speaker slots retain the handheld
  appearance. The measured display border stays one pixel; compact shell
  margins leave room for the painted bezel around the fitted display.
  All targets are at least 44 CSS pixels;
  the whole D-pad and an 8-pixel margin accept a sliding thumb. Directions follow
  the thumb around the fixed centre, with eight sectors (including diagonals)
  and a small neutral centre. Dragging beyond the pad keeps the direction held
  until release. A second finger can hold an action while steering; extra fingers
  on the D-pad do not take it over. Held directions/actions light up. Pointer cancellation,
  lost capture or loss of focus clears held inputs and the pressed appearance.
  In landscape, controls flank a centred display sized to the available height
  and width, in both normal and fullscreen mode. Portrait uses the visible viewport:
  the display gets the full available width, centred above the two grips anchored
  at the bottom. Normal desktop play wraps a centred shell around a display up
  to 800 pixels wide, with equal top and side margins and keyboard hints grouped
  together underneath. Smaller windows scale the display down; the keyboard
  guide wraps beneath it and can scroll into view in short windows;
  fullscreen still fills the available space. The page
  heading and keyboard help are hidden on touch layouts to leave room for play.
  Browser toolbar resizing and rotation recalculate the layout; bottom safe-area
  padding keeps controls above the phone's gesture bar. Safe-area padding keeps landscape controls clear of
  device cutouts. Layout and touch event handling belong in `web/`; they send the
  same logical Chirky inputs to the shared console and games.
  Canvas presentation uses the largest integer scale in physical device pixels
  that fits its slot at 4:3. CSS sizes can still be fractional on high-density
  displays. Browser zoom and density changes recalculate the fit. If even
  1x cannot fit, the display downscales.
- **Settings → CRT Filter** toggles CRT simulation for menus and games.
  **Settings → CRT Tube** switches between two flat 14-inch TV profiles.
  Ferguson (default) uses staggered slots and focus tuned against photos of
  the actual screen. Sony is an alternative with a tighter beam and continuous
  RGB stripes. Both use the same colour response. The filter and tube choices are saved
  independently under `chirky.crt.v1` and `chirky.crt.tube.v1` in localStorage.
  Turning the filter off restores nearest-neighbour scaling.
- The effect adapts to physical pixels. Below 2x, the original image is
  preserved. At 2x the beam softens edges without a mask. At 3x the player
  resolves RGB stripes. At 4x and above it can resolve staggered slot gaps.
  The Ferguson pattern follows the measured spacing as resolution increases.
  The game always draws at 320x240 regardless of display size.
- Touch devices and very large canvases start with a narrower glow.
  The player automatically adds wider light diffusion after sustained smooth
  playback, or reduces the work if frames repeatedly run late. The lightest
  mode keeps the CRT appearance in one pass, omitting temporal decay and
  multi-pass bloom. If the GPU cannot initialise even that pass, the player
  hides the CRT controls and uses nearest-neighbour scaling for that session.
- **Settings → Full Screen** toggles the whole player. Double-clicking or
  double-tapping the display also toggles it. Touch selections request fullscreen
  on finger-up, when the browser grants permission; short menu taps are delivered
  to the shared console inside that gesture, without advancing game simulation.
  Keyboard selections likewise retain their gesture. A gamepad alone may not
  authorize entry. Escape may exit browser
  fullscreen, so map Menu to another key if desired. **Mute / Unmute** is also
  inside Settings. There are no external navigation/settings buttons.
  The 320x240 framebuffer fits the available space at browser/OS zoom
  levels, including fractional device densities. `web/shell.js` is inlined into the generated
  HTML by `tools/web-assets.js`, applying saved touch preferences, keyboard
  labels and canvas sizing before the first paint, without another download.
  The same layout function handles later resizing and fullscreen changes.
  Its size is set before the player module or WASM loads, and the
  launcher and games share one persistent canvas, WebGL context, renderer and
  asset store. Switching
  games does not reload the page or leave fullscreen. No game sprite sizes change.
  Initial page startup has an HTML progress bar centred inside the display,
  visible before JavaScript or WASM is ready. Its percentage combines completed
  startup stages with host WASM download bytes (when an uncompressed byte total
  is available); it is not an elapsed-time estimate. Compilation and asset setup
  reserve the final portion, and 100% appears only after the first console render.
  Unknown or compressed response sizes advance at stage completion. Startup
  failures keep an in-display reload message visible. This browser bootstrap
  overlay does not replace the shared console's game-loading screen.
  While a game loads, the shared console draws a small single-scale `LOADING`
  badge in the picture's top-right corner, clear of the launcher rows.
  Standard and WebKit-prefixed fullscreen APIs are supported. Unsupported or
  blocked requests show a message over the player, including in landscape;
  they never replace the launcher/game title. Mobile browser checks use real
  touch events for double-taps and menu selection after earlier activation expires.
- Losing focus or hiding the tab pauses play. Resume continues the run.
- iPhone/iPad browsers that reject or lack element fullscreen show Safari's
  **Share → Add to Home Screen** instructions instead of suggesting repeated
  fullscreen retries. Enable **Open as Web App** when that option is shown, then
  launch Chirky from the new icon for a view without Safari's toolbar. Apple web
  app metadata also enables this mode on older iOS versions. A Home Screen app
  recognises that launch mode; its Full Screen action reports that it is already
  running as an app. Native fullscreen remains available where supported.
  This does not add offline caching; loading the games still requires a network.
- Page pinch/double-tap zoom is disabled across the console, including its display
  and empty shell. Viewport limits and `touch-action: none` are backed by
  non-passive Safari gesture handlers and multi-touch move cancellation.
  Pointer input remains active for diagonal D-pad movement and simultaneous
  action buttons; the display's deliberate double-tap fullscreen shortcut remains.
  The D-pad and action/system buttons also cancel native touch-start gestures
  to suppress browser long-press feedback while pointer events handle held inputs.
- Games draw on the whole 320x240 framebuffer: a browser has no overscan, so
  there is no CRT-safe margin, and no setting for one. Simulation
  runs at 60 ticks/second with bounded catch-up after slow frames.
- Restarting starts a fresh run; there is no general resume/save-state feature.
  Game-owned persistent records are supported through ABI 13. Phosphor Run's
  high scores survive reloads in localStorage, isolated to this browser origin.
  They are not global scores or synchronized with a Pi. Browser mappings and
  preferences also persist locally.

The public build currently provides play, not a public editor or submission
service. Workshop editing changes the developer's working tree. Personal
content drafts, shared leaderboards and multiplayer are planned separately;
see [platform evolution](../docs/platform-evolution.md).

See [architecture](../docs/architecture.md) for code ownership and module lifetime.

Automated checks use Chromium with simulated touch. Physical controllers,
touch devices, and other browser engines still require device testing.

### Circuit Clash local play

Select Circuit Clash in the launcher. Release the launch button, then each
player presses their own action button to join. One keyboard supports both
players: P1 arrows + N/M and P2 WASD + F/G, with shared Enter/Esc. Change either layout
in Input Settings; P1 also controls menus and solo games. Two gamepads or keyboard
plus gamepad also work; touch can claim one slot. Identical gamepads are distinct
players. Primary punches, Secondary (or Up) jumps, and left/right move. Prompts
show the mapped physical controls. Both players press their punch button to
rematch after a KO. A disconnected player pauses the match until an unassigned
device joins. Menu opens the normal shared pause menu.

Run `node tools/circuit-clash-browser.cjs` against the workshop for the real
WASM check with two simulated identical pads and keyboard replacement. It checks
independent movement and records fitted 4:3 gameplay/lobby screenshots.
