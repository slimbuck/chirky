# Buttonbrook

A small 3D town: Pip walks, talks, rides and counts his way round it. It is
the one Chirky game that makes its own picture, with OpenGL ES in the
console's context (the GPU service, `docs/platform-api.md`), where the other
games ask the console to draw rectangles and sprites.

It was written in its own repository and brought here as a snapshot of that
repository's commit `f1b17a0` (branch `claude/pi-optimize`), without its
history: the experiments and older copies of the game stay there.

## Layout

| Path | What it is |
|---|---|
| `game.conf` | The catalog entry. `gpu=1`: the game needs the GPU service. |
| `game.cpp` | The module's entry (`init`, `update`, `render`, `shutdown`) and the game layer's one translation unit. It stands between the console and the two halves below. |
| `play/` | The game layer: world, characters, story, menus, interface. It decides what is in each frame and hands the renderer a list of parts, a block of numbers for the camera and lights, and the interface's quads. `play/host.h` is everything it asks of what runs it. |
| `engine/` | The renderer: sun shadows, bounced light, the camera pass, lighting, silver, the effects, the interface. It knows nothing of the story. `engine/video.cpp` is its one translation unit. |
| `assets/` | The town as the game loads it: `town.json`, `town.poses`, `town.vox`. The game layer writes them itself and `tests/bb-town/check.sh` holds them to that. |
| `assets/voices.pak` | Every recorded line, one after another: mono 16-bit samples. `play/data.h` has where each begins. |
| `assets/artwork/` | The load picture, `splash.png` and `splash.ppm` (320 x 240), shown while the town is made ready. |
| `licenses/` | For the interface font, the pronunciation list and the matrix arithmetic the game layer carries. |

`play/seam.h` is the whole interface between the halves and the module's
entry: every function in it is named `bb_...`, and they are the only names
the halves share.

## How a frame is made

`update` passes on the buttons and counts one sixtieth of a second. `render`
calls `gpu_begin`, has the renderer draw into the console's framebuffer, and
calls `gpu_end`.

On a Pi the game layer has a thread of its own (`play()` in `game.cpp`). It
prepares frame N+1 while the console's thread, in `render`, uploads and draws
frame N (`engine/pipeline.h`). Every GL call is made on the console's thread.
A browser has one thread, and so has a scripted run: there `render` calls the
game layer itself. The browser build is a side module of the console's page
(`make web`), with the same source and the same entry.

The picture is the size of the console's picture area: 320 x 240 in a browser,
the calibrated area on a television (298 x 222 and 294 x 220 on the two lab
Pis). The renderer is started with that size and builds its targets, tables
and shader constants from it (`sized` in `engine/video.cpp`, the layout at
the top of `engine/fx.h`); both sides must be even, which a console's picture
always is. A lab run names its own size, and a picture that is not the
console's size is centred in a larger area and shows its middle in a smaller
one. The approved captures are at 298 x 222, so `tools/bb-town/capture.sh`
needs a Pi whose area is at least that. Inside the renderer row zero of every
image is the top of the picture; the last pass turns it over as it places it
in the console's framebuffer (`finish`, `engine/frame.h`).

## Sound

The console's mixer plays everything (`sound_play_samples`, ABI 20); the game
has no mixer, device or thread for sound. The tones the game layer asks for
during one step, a blip or a whole jingle, are made into one run of samples
at the end of that step (`toneSamples`, `game.cpp`) and played as one voice.
A spoken line is a slice of `voices.pak`, one at a time: a new one, or a
stop, ends the one speaking. The game layer's thread only queues what it
wants heard; `update`, on the console's thread, makes the calls.

## Rules for changing it

- GL only inside `bb_start`, `bb_paint` (one thread) or `bb_draw` (two), all of
  which run inside `render`'s `gpu_begin`/`gpu_end`. No context, surface,
  swap or thread for GL of the game's own.
- While the console's framebuffer is bound the viewport is the whole
  framebuffer. Place with vertex positions and a scissor on draws, never a
  second viewport and never a scissored clear: on the Pi's GPU that breaks
  clipped geometry in every program until a reboot.
- The console's drawing has the context between the game's frames. A pass
  binds its own program, buffers, textures and target, and puts back any
  enable it changes; `baseline()` (`engine/video.cpp`) sets the rest.
- Nothing ends the process. A failure is recorded (`fail` in the renderer,
  `fail`/`leave` in the game layer) and reported upward; the module then
  shows why and waits for the console's menu.
- Everything is undone by `shutdown`: every GL object is noted as it is made
  (`Made`, `engine/video.cpp`) and every variable that can change is named in
  a `Kept` list beside it. A new variable goes in one.
- The game layer's arithmetic is compiled without fused multiply-add
  (`GAME_CXXFLAGS` in the Makefile), so that every compiler and target asks
  the renderer for the same frames.

`play/data.h` (the interface atlas, the voices' index and the fallback
pronunciations) is generated. Its generators have not been brought here yet:
they are `ui/`, `sound/` and `play/make-data.mjs` in the old repository.

The button caps in the game's hints are the console's, not the game's. The
game layer lists where they go (`buttonCap` in `play/interface.h`,
`bb_uiCaps`) and leaves room for the width the console says they have; the
list travels with the frame, and `render` draws them with `ui_button_cap`
after `gpu_end`. What a cap looks like follows the controller in use
(`docs/ui-service.md`).

## Load picture and launcher icon

`tools/bb-town/title.swift` makes both, on a Mac:

```sh
swift tools/bb-town/title.swift "$PWD"
python tools/build-launcher-art.py
```

The picture is a frame of the game itself, `tools/bb-town/title-town.png`,
with the title lettered over it; the icon is Pip's face from the same frame,
one pixel in three. The frame is frame 16 of the lab's camera sweep at
320 x 240: add `run=140 320 240 --sweep --stages --capture` to `game.conf`,
play the game in a browser through the workshop, and save that frame of the
canvas. `init` asks for `assets/artwork/splash.ppm` and `render` shows it
(`splash_draw`, `include/splash_art.h`) until the first picture of the town is
drawn, so on a calibrated television it shows its middle.

## Building

`make` builds `build/games/bb-town.so` with the other games for the machine
it runs on. `make pi` builds the Pi's module on the developer's machine in
seconds (a Pi 3 takes ten minutes), and `node tools/device.cjs deploy <name>`
installs it.

## Checking

- `tests/bb-town/check.sh` plays 61 scripted runs through the game layer with
  a renderer that records what it is asked and draws nothing. No GPU, a few
  seconds. A change to `play/` that is meant to change nothing leaves it at
  "61 of 61 runs as approved"; the script says how to approve one that is
  meant to.
- `tools/bb-town/capture.sh` plays a scripted run inside the console on a Pi
  and compares every frame with the approved pictures' sums
  (`tests/bb-town/captures/`). This is the check for a change to `engine/`.
- A line `run=<arguments>` in `game.conf` on a console plays that scripted
  run in place of the game (`game.cpp`). `play/frame.h` has the arguments.
