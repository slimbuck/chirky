# Buttonbrook

A small 3D town: Pip walks, talks, rides and counts his way round it. It is
the one Chirky game that makes its own picture, with OpenGL ES in the
console's context (the GPU service, `docs/platform-api.md`), where the other
games ask the console to draw rectangles and sprites.

It was written in its own repository and brought here as a snapshot of that
repository's commit `f1b17a0` (branch `claude/pi-optimize`), without its
history: the experiments and older copies of the game stay there.

## High Street and Button Park

From the front step, open the map with Start (Enter on a keyboard). Choose
High Street and press A (N) to walk to the crossing. Or walk west along the
southern road. Coins go straight into Pip’s purse on foot. Across the road
from the shops, Button Park has two swings, a roundabout and a picnic blanket.
There are separate map stops for the rides and the blanket.

* Walk up to either swing and press A to sit down. Kick with A as the marker
  crosses the green strip at the bottom of each arc. Four good kicks earn a
  coin. Misses cost nothing and you can start moving again from a standstill.
* Press A to board the roundabout, then tap A to spin it. It coasts when you
  stop tapping. Two full turns earn a coin. B (M) gets off either ride.
* Honeybun Bakery sits between Paintbox and Clover’s Music. Pipkin Greens is
  across the river, opposite Story Nook. Walk up to a striped counter inside.
  A buys the item shown at the bottom of the screen. The postcard is at the back.
  Journal → Satchel lists purchases. Press A at the blanket to eat one snack.
* Paintbox sells a paint set for three coins. The brush and paints stay in
  the satchel. Clover sells a ukulele for four coins. Pip can buy each once.
  Painting and music lessons are future activities.

The purse, tool IDs, collected coin IDs and snacks by shop ID travel with the existing
progress record. Older records start with empty pockets. A saved game resumes
on foot beside a playground ride. None of these activities changes the Moon
Song quest.

## Layout

| Path | What it is |
|---|---|
| `game.conf` | The catalog entry. `gpu=1`: the game needs the GPU service. |
| `game.cpp` | The module's entry (`init`, `update`, `render`, `shutdown`) and the game layer's one translation unit. It stands between the console and the two halves below. |
| `play/` | The game layer: world, characters, story, menus, interface. It decides what is in each frame and hands the renderer a list of parts, a block of numbers for the camera and lights, and the interface's quads. `play/host.h` is everything it asks of what runs it. |
| `engine/` | The renderer: sun shadows, bounced light, the camera pass, lighting, silver, the effects, the interface. It knows nothing of the story. `engine/video.cpp` is its one translation unit. |
| `play/highstreet.h` | The shopfronts, lettering, displays, counters and park grounds. |
| `play/park.h` | The purse, shopping and picnic actions, playground motion and live models. |
| `assets/story.json` | The story: Pip, the residents, the buildings, the bikes and cars, the quests and what is said at each, the puzzles, the postcards. Read when the game starts. See "The story" below. |
| `assets/town.*` | The town made from the story's buildings: `town.json`, `town.poses`, `town.vox`. The game layer makes them on the developer's machine (`make bb-town`) and `tests/bb-town/check.sh` holds them to that. |
| `assets/voices.pak` | Every recorded line, one after another: mono 16-bit samples. `play/data.h` has where each begins. |
| `assets/artwork/` | The load picture, `splash.png` and `splash.ppm` (320 x 240), shown while the town is made ready. |
| `licenses/` | For the interface font, the pronunciation list and the matrix arithmetic the game layer carries. |

`play/seam.h` is the whole interface between the halves and the module's
entry: every function in it is named `bb_...`, and they are the only names
the halves share.

## The story

`assets/story.json` is the story, and changing it needs no compiler: the
game layer reads it when the game starts (`loadStory`, `play/story.h`). With
a console following (`node tools/device.cjs follow <console>`), saving the
file restarts Buttonbrook there with the change: on a Pi 3 the file arrives
in two or three seconds and the game is ready two seconds after that.

| Entry | What it holds |
|---|---|
| `player` | Pip's name, kind (`bun`, `cat`, `bear`, `fox`), three colours and scale. |
| `residents` | Each resident: name, role, kind, colours, where they stand (`x` east, `z` south), scale, and the two lines they say when met (`hint`, then `chat`). |
| `places` | Each building: `id`, name, position, wall, roof and trim colours, the `theme` of its room (`home`, `cafe`, `post`, `books`, `bike`, `art`, `greens`, `music`) and its `postcard`. Optional `sign` (1–8 uppercase letters) selects a 4.7-unit shopfront. Set `item` and `price` (1–99 coins) together for a food counter. Add a unique, stable `tool` ID for a permanent satchel item instead. |
| `park` | Name and centre of the play green. Equipment, the crossing, lamp posts and map stops follow its x position. Keep the gate on the south side of the road at z = 10. |
| `coins` | Collectible positions with unique, stable `id` strings. Changing an ID makes it a fresh pickup. |
| `rides` | Each bike or car: where it is parked and which way it faces. |
| `deposits`, `sites`, `armour` | The three iron deposits, the anvil and the lair's mouth, and the names of the three pieces of armour. |
| `quests` | One entry for each of the ten stages: `title`, `task`, `goal` (a resident's name, `ore`, `forge`, `cave` or nothing), the `news` shown when the stage is reached, and the `speech` its resident gives. A speech entry is a line, or `{"puzzle": n}` where puzzle `n` is asked. |
| `puzzles` | The counting puzzles: `kind` (`fill`, `pair`, `fade`, `join`), who asks, a title, the two numbers and the line that asks it. The lair asks the fourth to sixth, and the seventh to ninth on a second visit. |
| `hints`, `numbers`, `ember`, `encore` | The hint for each kind of puzzle, the words for one to ten, Ember's lines and verse, and what is said when the moonstone is won, and by whom. |

What the story is, is the file's. What happens in it is still the code's:
there are ten stages and the code says what each does, three deposits, three
pieces of armour, and the buildings `home` and `aunt` have gardens. The game
refuses a file its code could not play and says which entry is wrong
(`story.json: residents[3].kind must be one of: bun, cat, bear, fox`). The
interface's own wording (menus, the journal, the camera's hints) is in
`play/interface.h` and `play/play.h`, not in the file.

A line of speech is the key its recording is looked up by (`play/data.h`).
Change a line and it is spoken by rule (`play/speech.h`) for mouth animation and stays silent until it is
recorded again; `make bb-town` lists the story's lines that have no
recording.

A console compiles nothing, so two things are done on the developer's
machine by `tools/bb-town/town.cjs`, which every build runs first
(`make`, `make pi`, `make web`):

- The game layer, built for this machine, reads the story. A story it would
  refuse fails the build with the game's own message and reaches no console.
- The town's files are made again when the story's buildings, signs, park, deposits or
  sites are no longer the ones they were made from. `town.json` carries a
  stamp of those (`townStamp`, `play/story.h`); the game refuses a town
  whose stamp is not its story's. The town is made here, and committed,
  rather than on each console, so that every console has the same town to
  the last bit whatever its C library.

`make bb-town` does both whatever has changed, and writes any of the town's
files that differs at all. Run it after a change to the scenery's code
(`play/scenery.h` or `play/highstreet.h`), and commit the town's files with the change that caused
them.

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
pronunciations) is generated, and is still compiled in: it changes only when
a line is recorded or the interface's art is redrawn. Its generators have not
been brought here yet:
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

- `tests/bb-town/check.sh` checks the shops, park, trail and cave save point and plays 68 scripted runs through the game layer with
  a renderer that records what it is asked and draws nothing. No GPU, a few
  seconds. A change to `play/` that is meant to change nothing leaves it at
  "68 of 68 runs as approved"; the script says how to approve one that is
  meant to.
- `tests/bb-town/story.test.cjs` (part of `make test`) checks that the town's
  files are the story's town, and that the game refuses a story it could not
  play with a message naming the entry.
- `tools/bb-town/capture.sh` plays a scripted run inside the console on a Pi
  and compares every frame with the approved pictures' sums
  (`tests/bb-town/captures/`). This is the check for a change to `engine/`.
- `node tools/bb-town/speed.cjs <console>` plays each route in
  `tests/bb-town/speed.json` inside the console on a Pi at the speed of play,
  records 1500 frames' timing and holds three figures to what was approved
  for that route: the refreshes missed in 1000, how long the GPU was working
  in a frame, and the console thread's time in a frame. This is the check for
  a change that adds to the town or to what the renderer does: a picture can
  be as approved and slower. Run it before and after such a change, on the
  same Pi; `--record` approves what it measures, and the reason goes in the
  commit. It leaves a Pi that is showing a game alone unless given `--take`.
  The routes today are `lap`, a stress on which the GPU is never idle and
  about one refresh in ten is missed, and `night`, standing in the lamplit
  town, where the GPU works 14.5 ms of a 16.7 ms frame. That 2 ms is the room
  there is: a change that takes it shows in `night` first. A frame that
  misses a refresh lasts two, which is how `lap`'s GPU figure is more than
  one frame's length. Add a route when the town gains a place worth
  measuring; its arguments are a scripted run's (`play/frame.h`).
- A line `run=<arguments>` in `game.conf` on a console plays that scripted
  run in place of the game (`game.cpp`). `play/frame.h` has the arguments.

## Expanded town

The regular game loads the compiled valley on both platforms and keeps
progress through the existing host save callbacks. The save format is
unchanged. When a save is made in the lair, Pip returns to the trail
outside the entrance. Scripted runs and renderer comparisons skip saves.
Run `make web` and `node tools/serve-web.cjs 3048`, then open
[Buttonbrook](http://127.0.0.1:3048/?game=bb-town).

Walk west off the upstream bridge, then turn north at the purple crystal. Follow
the left bank past the lamps and up the hill to the waterfall. Press A
to read the warning or, once equipped for the Songblade quest, enter
Ember’s lair. Leaving the encounter returns Pip to the top of the trail.
On the map (Enter), choose Lair for the automatic walk. Clock church
takes Pip to the tower at the west end of High Street. Its hands follow
the town clock. The church is an exterior landmark.

The shop sign material draws the capitals in `engine/lettering.h`
as round-ended strokes, filters their coverage with mipmaps and chooses
one of 32 shades of enamel per pixel. This happens before ordinary
lighting and fog. The final picture and the HUD stay nearest-neighbour.

### Scenery and lighting

- The renderer groups scenery transforms by 16-unit square and material.
  The visibility workers build vertex data and face lists the first time a
  block intersects the camera or shadow pass. Large silhouettes, ground and
  water stay resident. Uploads of nearby optional detail have a 1 MiB budget
  per frame. Anything needed for the current view takes priority. Distant
  unused GPU buffers expire after 120 frames. CPU geometry lasts 240 frames
  away from both passes, so repeated shadow checks can reuse it.
- The game moves the outdoor 64 × 16 × 64 lighting grid in four-unit
  steps with the camera focus. The renderer copies overlapping texels and
  shifts their validity masks by the same amount. It fills new visible cells
  before shading, including after a camera cut. Gradual sunlight changes
  refresh six groups of world rows, preferably on frames that reuse static
  shadows. Large lighting jumps and scene changes refresh immediately.
  Rooms use the original fixed volume.
- `--stream-stats` reports the centre, cumulative
  geometry builds and probe traces, and current and peak payload in KiB.
  VBO counts packed detail buffers on the GPU. GI counts CPU cells and ray
  hits in a 10 × 10 cache of 8 × 16 × 8 blocks. It excludes spare allocation
  capacity, indices, permanent assets, textures and temporary draw buffers.
- The game reduces sampling on animated resident faces below about nine
  pixels per eye. It restores full detail at 10.5 pixels and in dialogue.
  Pip and Ember keep full detail. `--no-residents` omits resident models
  for timing. The renderer uses a smaller proxy for distant buds and their
  coarse shadows.
- `--resident-mesh` keeps scenery buffers resident for comparison.
  `--full-faces` and `--full-leaves` disable the two detail reductions.

`play/valley.h` places the church, hillside, brook and falls.
`world.h` defines the slope and the address of each occupancy cell.
The town, north and west each have a 64 × 16 × 64 RGBA tile. A ray
can cross tile borders during a probe trace. Source transforms and
these three tiles are resident, while detailed meshes and intersections
are generated as needed. This is still a finite map.

`tests/bb-town/check.sh` also exercises probe relocation, overlapping
refreshes during reversals, negative coordinates, cross-boundary rays,
cache collisions, draw limits and buffer retirement without a GL context.

For a temporary test build installed through Workshop, run
`node tools/bb-town/speed.cjs <console> --stream-trial` from the launcher.
The trial records 900 frames per route at that console's calibrated size.
Choose individual routes by appending names. `road` walks High Street
using the normal renderer. `full`, `pages` and `resident` repeat the walk
with full face and foliage detail, paging statistics and resident geometry
respectively. `bridge`, `lap`, `night`, `church`, `falls` and `ascent` use the
normal renderer.
The ascent starts a stage-seven map walk and includes time standing
at the entrance. The trial cannot write approved measurements.

### Expanded town on chirky-2

The release candidate and preview ran at 294 × 220 for 900 measured
frames per route. GPU times are estimates from the console. It reported
heat or voltage throttling on the High Street, ascent and waterfall runs.
The church and waterfall measurements are from the preview.

| Route | Missed refreshes in 900 frames | Mean GPU ms | Mean CPU ms |
| --- | ---: | ---: | ---: |
| ascent | 2 | 12.05 | 7.98 |
| church | 0 | 12.43 | 6.91 |
| road (High Street) | 41 | 16.52 | 13.09 |
| falls | 0 | 11.48 | 6.47 |
| bridge | 0 | 12.89 | 6.81 |

The High Street walk still exceeds the 16.67 ms frame budget on busy
frames. Measurements for the earlier, shorter map do not cover the
walk to the waterfall or the new church and signs.
