# Scripted play and reference frames

`build/chirky-play` is the console without a display, a controller or a clock.
It plays a button script against any game, one fixed step per frame, and
writes the framebuffer. `make play-test` plays every scenario in `tests/play/`
and compares each frame with an approved reference. It is portable C plus a
Node script, needs no GPU or Linux-only library (so it also runs natively on
macOS, unlike the rest of the suite), and is part of `make test`.

This is implemented. The Pi and browser sections at the end describe what is
not.

## Commands

```sh
make play-test                                   # every scenario against its reference
make play-record SCENARIO=rosey-chop/first-chops # approve what a scenario looks like now
make play GAME=phosphor-run INPUT=30:0,2:primary,150:0,45:right CAPTURE=every:60
make play GAME=rosey-chop INPUT=30:0 SAFE=0,0    # the same, on a browser's whole 320x240 picture
make play-test-web                               # the same scenarios as WebAssembly under Node
```

`make play` is for looking around. It writes `frame-NNNNNN.png` into
`build/play/run` (or `OUT=`), which an agent can open as images. Leave out
`GAME=` to start at the launcher. Nothing is deleted from the output
directory: `keys.txt` lists the frames this run captured, and images from an
earlier run with other frame numbers stay beside them.

`SAFE=X,Y` (`--safe=X,Y`) sets the picture's margins inside the 320x240
frame, which is how a game is looked at in the sizes it really runs in. The
default `16,12` is a 288x216 picture; `0,0` is the whole frame, which is what a
browser shows; `11,9` is a Pi calibrated to 298x222. The limits are the
console's Display Area limits, 32 and 24. The captured image is always the
whole 320x240 frame, with the picture in its middle.

`NAME=<name>` (`--name=`) and `BUILD=<id>` (`--build=`) give the console the
network name and build id a Pi or a browser reads from its system and its
installed `build.json`. Without them the console has neither, as before.
`tests/play/console/identity` shows both in Settings.

Each game and the console have a `whole-frame` scenario (`safe=0,0`) and a
`calibrated` one (`safe=11,9`) beside their longer 288x216 run, so a layout
that only works at one size fails a reference. Give a new game the same pair.

`node tools/play.cjs sheet <directory>` puts every frame of a capture or a
reference into one `sheet.png`. `node tools/play.cjs compare <A> <B>` reports
the first differing frame of two captured runs and writes a diff image, which
is the way to A/B a refactor against a capture taken before it.

## The script

```
FRAMES:BUTTONS[/BUTTONS...],FRAMES:BUTTONS[/BUTTONS...],...
```

Each step holds its buttons for that many frames. `BUTTONS` is names joined by
`+` (`left right up down primary secondary start menu`, or `0` for none), or
the bit mask in `enum chirky_button` order (1 2 4 8 16 32 64 128). A press is
the first frame a button is down after a frame it was up, so `2:primary`
between idle steps is one press.

Each `/`-separated field is another controller: `60:right/left` moves two
players towards each other. The script's widest step sets how many controllers
are connected for the whole run. They are reported to games as
`CHIRKY_DEVICE_CONTROLLER` sources with ids 1, 2, ... and the SNES preset's
legends (`B`, `Y`, `START`, `SELECT`, arrows); the combined single-player
input is all of them together, as on the Pi.

Frame `n` is the picture after the `n`-th scripted input (counting from 0) has
been applied. After the script ends the buttons stay released.

A launch is followed by the console's transition gate: the game receives its
first update once two frames have passed with nothing held, so start scripts
with an idle step.

## Scenarios and references

A scenario is a directory `tests/play/<group>/<name>/`:

| File | Written by | Contents |
| --- | --- | --- |
| `scenario.conf` | you | `game=<id>` (omit to start at the launcher), `input=` (repeat the line to continue the script, with `#` comments between), optional `frames=`, optional `safe=X,Y` (the picture's margins, as `SAFE=` above; default `16,12`), optional `name=` and `build=` (as `NAME=` and `BUILD=` above), and `keys=` naming the frames kept as images: a list, `every:N`, `all` or `last` |
| `frames.txt` | `make play-record` | one line per frame: number, FNV-1a 64 hash of the 320x240 RGB frame, console screen |
| `sounds.txt` | `make play-record` | one line per sound a game played: frame, volume percent, path. Samples the game made are `samples:<voice>:<frames>@<rate>:<hash of the samples>`, and a stopped voice is `stop:<voice>` at volume 0 |
| `frame-NNNNNN.png` | `make play-record` | the key frames, for people and agents to look at |

Every frame is compared through its hash, so a difference anywhere in the run
fails. The images are there for review and for the visual diff.

A failure looks like this:

```
FAIL rosey-chop/first-chops: first differing frame 30 of 420
  reference 2d9d6d4d1d3b627b (game), now 7007945ddf88a835 (game)
  frame 30 as it is now: build/play/check/rosey-chop/first-chops/frame-000030.png
  frames 0..29 are identical to the reference
  first differing key frame 62: 122 pixels differ, x 22..63, y 28..34 from the top left
  reference | now | difference: build/play/check/rosey-chop/first-chops/diff-000062.png
```

The diff image is three panels: the reference, the frame now, and the
difference in magenta with a yellow box around it. The exact first differing
frame is always written as an image; the three-panel diff needs reference
pixels, so it is made for the first differing key frame. If a change falls
between key frames, add that frame to `keys=` at the last good commit, or use
`tools/play.cjs compare` on two captures.

Recording plays the scenario twice and refuses to write a reference if the two
runs disagree. An unchanged key image is not rewritten.

## What makes a run reproducible

| Source of variation | How the player removes it |
| --- | --- |
| Frame pacing | One update and one render per frame. No clock is read; the console's hold timers see `frame / 60` seconds. |
| Input devices | Only the script. No keyboard, evdev, Gamepad API or hot-plug. |
| GPU | `src/platform/headless/renderer.c` implements `src/rect_renderer.h` in software, in integers wherever the GLES result is defined by integers. |
| Loading | Assets are read synchronously before the game starts, so a launch has no loading frames. |
| Audio | Sounds are not mixed. Each `play_sound`, `sound_play`, `sound_play_volume`, `sound_play_samples` and `sound_stop` call becomes a line in `sounds.txt`. |
| Saved data | `save_read`/`save_write` use an empty in-memory store that lasts one run. |
| World director | `director_connect` reports the service as unavailable. |
| Console configuration | `config/host.conf`, `config/launcher.conf` and controller profiles are not read. The launcher is built from the manifests with the Pi's capabilities and zero offsets, on a 288x216 picture unless the run or the scenario names other margins. |
| Game randomness | Nothing to do: every game seeds its own generator with a constant in `init`. No ABI change was needed. |
| Compiler and C library | The player and its game modules (`build/play/games/<id>.so`, same sources and entry point as the Pi's modules) are built with `-ffp-contract=off`, the Pi's unsigned plain `char`, and `portable_math.h`, which makes `sinf`, `cosf`, `expf`, `powf` and the other transcendental float functions return the correctly rounded value. |

The last row was measured, not assumed. Without it Phosphor Run's robot was
one colour level different on a few pixels between an arm64 and an x86_64
build of the same commit, because the two C libraries round `sinf`/`cosf`
differently. With it, the references recorded on arm64 macOS are reproduced
byte for byte by an x86_64 build and by the WebAssembly build (32-bit, a third
C library).

The run does depend on the working tree: game sources, `games/<id>/game.conf`
and assets, which is the point.

## What is not reproducible yet

- **Bramble Hollow's local director file.** The game opens
  `games/bramble-hollow/runtime/director.conf` with `fopen`, outside the asset
  store. The directory is ignored by git and empty in a fresh checkout; a file
  left there by a local director run changes the world state.
- **Exact GPU pixels.** The software renderer is the reference. On GLES and
  WebGL, rectangles, text and 1:1 or nearest-scaled opaque sprites are defined
  by the same integer rules. Partial alpha, tinted sprites and meshes are
  computed by the GPU in its own precision, so a real frame can differ by one
  level there, and mesh edges by a pixel.
- **Double-precision libm.** A game that calls `sin`, `exp` or `pow` on
  `double` gets the platform's result. No game does today.
- **Data-model differences.** `long` and pointers are 64-bit on a desktop and
  32-bit on a 32-bit Pi OS or in the browser. The WebAssembly run covers the
  current games; nothing forces future code to be width-independent.
- **Undefined behaviour.** Out-of-range float-to-integer conversions and
  uninitialised reads differ between CPUs. The first five scenarios ran clean under
  AddressSanitizer and UndefinedBehaviorSanitizer; that is not part of
  `make test`.
- **Starting state.** A script begins at a launch. Reaching a late level means
  playing to it, or changing a game setting such as `start_level` in the
  working tree. There is no `--set` override or saved-state loader.
- **Real audio.** Which cue plays on which frame is compared; mixer output,
  voice limits and latency are not.

## Running the same script on the Pi (proposed)

Nothing below is implemented. The native host updates once per display
refresh and makes up a missed one before the next frame, so a script must be
indexed by update, and a frame after a missed refresh shows the state two
updates on. It needs:

1. **Script input.** A `script <input>` control command (the host already
   reads `run/control.fifo`) that replaces evdev-derived logical input with the
   scripted masks, using the same parser, and presents the sources with the
   SNES legends. Frame 0 must be the first frame after loading completes,
   because the native host loads asynchronously and shows a varying number of
   loading frames.
2. **Per-frame capture.** `save_snapshot` already reads the framebuffer with
   `glReadPixels` into a PPM. A scripted run needs that for chosen frame
   numbers, plus the same `frames.txt` hash line for every frame.
3. **A clean console.** Default safe area and zero offsets, a scratch save
   directory instead of `saves/`, the manifest launcher instead of
   `config/launcher.conf`, and the director unreachable.
4. **A sound log** written from the mixer's entry points in the `sounds.txt`
   format.
5. **A tolerant comparison for GPU-only cases.** Rectangle, text and sprite
   frames should match the references exactly, and a mismatch there is a host
   bug worth finding. Mesh pixels and partial-alpha blends need a per-pixel
   tolerance of one level and an edge allowance, and the Pi's own modules use
   glibc's `sinf`, so Phosphor Run's robot will not be byte-identical.

## Running the same script in the browser

Implemented: `make play-test-web` builds this player and the game modules with
the pinned Emscripten SDK and runs every scenario under Node against the same
references. That covers the browser's compiler, C library and 32-bit data
model. It does not cover WebGL or `web/player.js`.

Proposed, for the real page:

1. A test entry in `web/player.js` that bypasses its `requestAnimationFrame`
   accumulator and, for each scripted frame, calls `web_input_begin` /
   `web_input_device` / `web_input_end`, `web_console_tick`, `web_tick` and
   `web_render`, then `readPixels` on the 320x240 canvas. The existing
   `tools/*-browser.cjs` checks already drive headless Chromium.
2. The same clear colour on both hosts. The native host clears to `(3, 5, 8)`
   and the browser host to black, so whole frames cannot match today even
   where every drawn pixel does.
3. The Pi's console capabilities and SNES legends for the scripted source (the
   browser's menus list Full Screen and Mute instead of Power Down and Display
   Area), and an empty `localStorage` save namespace.
4. The same GPU tolerance as on the Pi.
