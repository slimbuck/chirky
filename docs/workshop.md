# Chirky Workshop: building, deploying and inspecting consoles

Status: a plan. Nothing in the "Stages" below is built unless a stage says
so. When a stage lands, move its description into the document that owns the
subject (`README.md`, `docs/architecture.md`, `web/README.md`) and leave a
one-line pointer here.

## The model

There are two things that ship and one place that makes them. That place is
Chirky Workshop, "the workshop" below. It is the development server in
`workshop/` and the build commands, grown to cover both targets.

| Piece | What it is | Where it runs |
| --- | --- | --- |
| Pi build | Console binary, game modules, assets | On each Pi |
| Web build | Browser modules, assets, player page | chirky.org, or served by the workshop |
| Chirky Workshop | Build commands, the development server, its page | The repository on a developer's machine |

- The developer's machine is the only place anything is built or authored.
  The working tree is the single source of code and data.
- A console is a target. A Pi, a browser tab and a phone are the same kind of
  thing to the workshop: each holds an installed build, reports what it is
  running, takes commands and accepts updates.
- A build is a set of files plus a list of them with a fingerprint each. That
  list is the build's identity. An update is the files whose fingerprints
  differ.
- Releasing to players is unchanged: commit, push to main, and the publish
  workflow rebuilds chirky.org from that commit. "Deploy" in this document
  means sending a build to consoles on the developer's own network. See
  "Where builds are made".
- The workshop is not a product. It is not installed anywhere but a checkout,
  and it is never reachable from the public site.

Agents do most of the work in this repository. Every workshop action is
therefore a command first and a button second: the page and the command line
call the same server routes, and every command prints what it did and exits
non-zero when it did not.

## Where builds are made

| Build | Made by | From | Goes to |
| --- | --- | --- | --- |
| Development | The workshop, in seconds | The working tree, committed or not | Consoles on the developer's network |
| Release | The publish workflow on GitHub, in about ten minutes | A commit on main, from a clean checkout, after every test | chirky.org |

Both exist today for the web build: `make web` locally, and
`.github/workflows/publish.yml` on every push to main, which builds, tests
and publishes without using anything from a developer's machine. A release
is therefore never a build someone made by hand, and its identity never
carries the modified mark.

The two are kept, not merged. Live updates need a build within a second or
two of a save, which a hosted workflow cannot give; a release needs a clean,
tested, repeatable build, which a working tree cannot promise. Stage 7 gives
the Pi the same release route the web build has.

## Kinds of change

Everything that can differ between two consoles, or between a console and
the working tree, is one of these. Each has one place it is authored, one
way it travels and one thing that identifies it.

| What changes | Authored in | Reaches a console by | The console then | Identified by | Stage |
| --- | --- | --- | --- | --- | --- |
| Workshop tools (build commands, server, page, compilers) | The repository; compiler versions pinned in it | Does not: `git pull`, then `sh tools/setup.sh --check` | Is unaffected | The commit; the pinned versions | 2 |
| Console code (`src/`, `include/`, `web/`) | The repository | A build | Restarts the console, or reloads the page | Build identity | 1, 2, 4 |
| Game code | The repository | A build | Restarts that game | Build identity; the game's source digest | 1, 2, 4 |
| Game data | The repository, by hand or through an editor | A build, often of one file | Restarts that game, or reloads the data where the game supports it | Build identity; the game's data digest | 4, 5 |
| Saved data | The console, by playing | Nothing, unless a developer copies a save over the link | Uses it | Game, record name and the version the game wrote in it | 3 |
| Device settings (calibration, television, sound output, button mapping, launcher order) | The console's own Settings | Nothing | Uses them | Reported in the devices list | 1 |
| The Pi's system (operating system, graphics driver, service) | `provision/`, `deploy/`, `tools/pi-mesa` | Provisioning, from the workshop and rarely | Restarts | Reported in the link's `hello` | Later |

Three rules follow from the table.

- A console and its games always come from one build. A deploy compares
  whole manifests, so a game module is never left running against a console
  built from a different commit.
- The left four rows flow one way, from the working tree outward. The saved
  data and settings rows belong to the console and are never overwritten by
  the rows above them.
- A change that fails its own check reaches no console: code that does not
  compile, data its editor or loader rejects.

## Where things stand

| Area | Today |
| --- | --- |
| Web build | `make web` on the developer's machine. `tools/web-assets.js` writes `build/web/build.json`: build id, source commit, per-game digests and a SHA-256 for every file. chirky.org serves each release under `releases/<identity>/`, and the workshop's `/play/` serves the tree's build the same way, built when it is asked for. |
| Pi build | `make pi` on the developer's machine cross-compiles the console and every game into `build/pi/` in seconds and writes its `build.json`. The workshop installs it on a chosen Pi by copying only the files that differ. A Pi compiles nothing. Provisioning a new Pi still copies source and compiles there. |
| Console control | One link to every console: one JSON line each way, the same commands on a Pi and in a browser tab (`src/link.h`). A Pi's console listens on `run/link.sock`, reached through one SSH session the workshop keeps open; a tab the workshop served calls back to it. `node tools/device.cjs` has a command for each action. `run/control.fifo` takes the same commands with no reply, and `run/status.json` holds the link's status line, for scripts on the Pi itself. Installing a build and restarting a console still use SSH directly, so they work on a console of any age. |
| Live updates | A console marked as following takes each change to the tree as it is saved: the workshop watches the tree, builds the targets that have a follower, and sends each console what differs. A console restarts the least that runs the change. Every other console is pinned and is never touched. `node tools/device.cjs follow|pin|updates`. |
| Buttonbrook's story | `games/bb-town/assets/story.json`, read when the game starts. Every build has the game layer read it on the developer's machine first and makes the town's files again when the buildings changed (`make bb-town`). |
| What is running where | Every build has an id, shown in each console's Settings. The workshop lists its configured Pis, every tab linked to it, its own `/play/` build and the published site, with the id each reports and what each is showing. |
| Browser install | The console keeps its build in the browser (`web/install.js`) and a service worker starts it from there (`web/sw.js`). chirky.org keeps the console and each game once played, starts the site's newest release when it can reach it and the installed one when it cannot. A tab opened from the workshop keeps every game and stays on its build until it is told to take another. `web/README.md`, "Installed copy". |
| Game data | Each game's files under `games/<id>/`, loaded through the asset calls. Buttonbrook's interface atlas and voice index are still compiled in (`games/bb-town/play/data.h`). |
| Saved data | Games save through `save_read` and `save_write`: named records of up to 64 KiB each, as many as a game needs. A Pi keeps them as files in `saves/<game>/`, replaced atomically; a browser keeps them in local storage. Phosphor Run saves scores per level and Buttonbrook its progress; the other games save nothing yet. Each console has its own. The workshop can list, keep, put back and clear them over the link (`build/saves/`), and a save kept from one console loads on another. |
| Tests | Scripted play and Node suites run on any machine. The Linux host's C tests run in the publish workflow, or on a Pi from a cross-built set with `make pi-test DEVICE=<name>`. |

## Decisions

These hold across every stage.

1. **One manifest format for both targets.** The Pi build has the same
   `build.json` the web build has, with the target named in it. Its id and
   per-game digests are computed from the tree, so they are equal on both
   targets; only the file list differs.
2. **A console reads its identity; it is not compiled in.** The console reads
   the installed `build.json` at start and after an update. A data-only
   update then changes the identity without touching a binary, and a binary's
   fingerprint does not depend on itself.
3. **Per-game identity is separate from the build's.** `build.json` also
   lists, for each game, a digest of its source and a digest of its data
   files. These are the same on the Pi and in the browser, where the compiled
   files necessarily differ. They are what two consoles compare before
   playing together (`docs/platform-evolution.md`, "First foundation").
4. **The Pi is reached over SSH and nothing else.** SSH already
   authenticates and copies files. The console listens only on a local
   socket in `run/`; it opens no network port.
5. **A browser console calls the workshop, never the reverse, and only from
   the workshop's own address.** The player opens the link only when its page
   came from the workshop. The published package contains no workshop address
   and the publisher checks that it makes no link request.
6. **The link is for developers. It is not the game's network transport.**
   Player-to-player networking gets its own service and its own server
   (`docs/platform-evolution.md`).
7. **No new dependencies in the server.** It stays plain Node. The browser
   link uses a streamed HTTP response for messages to the console and
   ordinary requests for messages from it, which needs no library.
8. **Device settings are not part of a build.** `config/`, saves, `run/` and
   `snapshots/` on a Pi, and local storage in a browser, are never written by
   a deploy.
9. **An update is complete or absent.** A console fetches every changed file
   and checks each fingerprint before it switches to the new build. Losing
   power, closing the tab or dropping the connection part-way leaves the
   previous build whole. Once switched, the build is on disk: a refresh or a
   restart of the machine brings back the same one.
10. **A save outlives the build that wrote it.** A game versions its own
    records and must start from a save written before any data or code
    change: unknown items are dropped, missing fields take defaults, and a
    record it cannot read is left alone and treated as no save, never
    overwritten unasked. This is what makes a live data update safe to send
    to a console someone is playing.
11. **Code replacement only ever comes from the workshop.** Player-made
   content, when it exists, stays data-only as `docs/platform-evolution.md`
   describes. This plan does not change that.

## Stages

Each stage is usable on its own and ends with checks that can be run.

### 1. Build identity on every console

Done. `docs/architecture.md` ("Build identity") describes the format and
who reads it, `README.md` and `docs/console-guide.md` the devices list and
its configuration.

- `build.json` version 2, defined in `tools/build-manifest.cjs`: `target`,
  `id`, a digest of the build's inputs, and per-game `{source, data}`
  digests. The id is the commit's first seven characters, then `+` and four
  characters of the input digest when the inputs differ from the commit. It
  comes from the tree, not from the built files, so it is the same on every
  target.
- Both consoles show the id in Settings; a Pi also reports it in
  `run/status.json`.
- The workshop is configured with a list of devices. Its page,
  `GET /api/devices` and `node tools/device.cjs list` show each Pi, the
  browser build served at `/play/` and the published site, with the build
  each is running and whether it is the checkout's current one.

One thing is a stand-in until stage 4: `/play/` serves the last `make web`
with data files straight from the working tree, so its id describes the
compiled files. The devices list marks it as differing once the tree has
changed.

### 2. Build for the Pi on the developer's machine

Done, provisioning included (below). `README.md` and `docs/console-guide.md`
describe the commands, `docs/architecture.md` ("Build identity") the build
store and what a deploy owns.

- `make pi` cross-compiles the console and every game into `build/pi/`, laid
  out exactly as an installed console (`build/chirky-host`,
  `build/games/<id>.so`, `games/<id>/...`, `assets/...`, and the service's
  files under `deploy/` and `tools/`), and writes `build/pi/build.json`.
  About twenty seconds from nothing on a laptop, under a second when nothing
  changed. `tools/bb-town/cross.sh` is gone.
- Toolchain: one zig release (`.zig-version`), which carries clang, the
  linker, the C library for any glibc version and its own C++ library. The
  only things taken from a Pi are its four display libraries and the GLES
  headers, kept in `~/.cache/chirky/pi-libs` with the packages they came
  from. This replaced the first design (Homebrew clang, a separate linker and
  a 60 MB copy of a Pi's headers and libraries): one download per machine
  instead of three parts, the same on macOS and Linux, and a C++ game no
  longer depends on the Pi's C++ library. `make pi` refuses to build with
  another zig version.
- zig defines `NDEBUG` whenever it optimises. `make pi` undoes that
  (`-UNDEBUG`), so a cross-built program keeps every `assert`, as `make`'s
  does.
- `make` stays the build for the machine it runs on. The publish workflow
  uses it for the Linux tests, and it still works on a Pi, but the workshop
  no longer asks a Pi to compile.
- Deploy (`workshop/deploy.js`) asks the console for the digest of every
  file under the folders a build owns, sends the ones that differ in one
  stream, renames each into place, removes files the previous manifest
  listed and the new one does not, and writes `build.json` last. It then
  does the least that is needed: nothing when the running game's files did
  not change, that game again for its module or data, the console (and the
  game it was showing) for the console binary or a changed set of games, the
  service for its own files. About four seconds for a code change; nothing
  is copied when nothing changed. `config/`, `saves/`, `run/` and
  `snapshots/` are outside what a build may name.
- Every file `make pi` builds is kept under its fingerprint in
  `build/store/`, with every build's manifest.
  `node tools/device.cjs deploy <name> --build <id>` puts an earlier build
  back on a console. `make clean` empties the store.
- Saving a game's settings and an editor's playtest install the tree the
  same way, so a Pi keeps naming a real build. Only a playtest's start
  level is written to the Pi alone, and that removes its `build.json`.
- `make pi-test DEVICE=<name>` cross-builds the Linux host's C tests (one
  list in the Makefile, shared with `make test`), runs them on a Pi in a
  folder beside the console's, and reports each.
- `sh tools/setup.sh` checks or fetches the compilers; see "Setting up".

Provisioning a new Pi follows the same rule since 2026-12-24
(`workshop/provision.js`, `provision/README.md`): the workshop writes the
card, sets up the Pi's system over SSH (`provision/provision-pi.sh`: packages,
picture, sound, name, network; no compiler), then installs the console with
an ordinary deploy, which already installs onto a Pi that has nothing, and
the console's graphics driver when this machine has built it. It is the
**Set up a Pi** page and `node tools/device.cjs cards | card | provision |
backup | restore`. Tried on a working console; a card flashed from nothing
is the test still to make.

Left on Pis installed before this stage: their source tree, which a deploy
neither uses nor removes.

Checked on the two Pi 3 B+ consoles: `tools/bb-town/capture.sh` gives the
approved pictures from a cross-built module (22 of 22 and 140 of 140
frames); all 24 C tests pass from a cross-built set; every game's module
loads from a cross-built console; Buttonbrook's drawing thread and game
layer and Phosphor Run's frame take the same time as the gcc build's within
run-to-run variation (about 4%), measured by alternating the two modules on
one Pi at a fixed hour of the game's day; a second deploy copies nothing;
`config/` and `saves/` are as they were.

### 3. One link to every console

Built.

- The commands live in the shared console code (`src/link.c`): one function
  takes a command line and gives a reply, for both hosts. A host supplies
  only what differs, as services: capturing a frame, reloading a game, its
  save store, its settings. A service a host lacks is answered with
  "This console cannot ...", never silence.
- Messages are one JSON object per line. From a console: `hello` (link
  version, target, name, build, graphics driver), `status` on every change
  of screen or game, `log`, a `result` for each `command`, `snapshot`
  (the frame as drawn, 320x240) and `profile` (a finished recording). To a
  console: `command`, with a number the result repeats. A console ignores
  what it does not understand, so a newer workshop can still list and
  update an older console; installing never goes through the link.
- Commands: `menu`, `launch <game>`, `settings input|display`, `refresh`,
  `reload`, `restart`, `launcher-reload`, `snapshot`, `timing on|off`, `tv <id>`, `sound <id>`,
  `capture <frames>`, `quit`, `poweroff`, `saves <game>` and
  `save get|put|clear <game> <record>`.
- Pi: the console listens on `run/link.sock`, a socket only its own user
  can open, and polls it once a frame without waiting. `build/chirky-link`
  joins a terminal session to it; the workshop keeps one SSH session per Pi
  running it, and opens it again when the console restarts. No network port
  is opened on the Pi. The console's log reaches the link by following its
  own output file. `run/control.fifo` takes the same command lines and
  `run/status.json` holds the same status line, for scripts on the Pi.
- Browser: the workshop adds one line to the page it serves at `/play/`
  naming where the link is; the player opens it only then. A tab on this
  machine, on a second machine or on a phone appears in the devices list as
  `web-1`, `web-2`, ..., described by its browser. The built and published
  page has no such line and asks for nothing.
- Saves: `node tools/device.cjs saves list|keep|put|clear`. A kept save is
  the records themselves in the ignored `build/saves/<game>/<label>/`, so a
  point in a game can be put on any console, Pi or tab, and a console's own
  save set aside and put back. A game that is running is stopped first and
  started again after, so it never writes over what was put.
- Saves from earlier builds are kept in `tests/saves/` (Phosphor Run) and
  `tests/bb-town/saves/` (Buttonbrook), and each game's test loads every
  one with the current code.
- `node tools/device.cjs`: `list`, `deploy`, `launch`, `menu`, `reload`,
  `snapshot`, `logs`, `timing`, `capture`, `saves`, and `command` for
  anything else. The workshop's page uses the same routes.

Checked on the two Pi 3 B+ consoles and a Chrome tab: `launch`, `snapshot`
and `logs` give the same results against each, and the snapshot is a PNG of
what that console is showing; a Buttonbrook save kept from a Pi loads in a
tab; a 600-frame recording comes back over the link with none missed; the
publisher's browser check fails if a page no workshop served makes a
workshop request; stopping the workshop leaves both consoles in their games
with the same process, and frame work is the same with and without a link
(about 0.7 ms a frame in Phosphor Run, 6 ms in Buttonbrook).

Not done: a recording made on these Pis has no GPU timings (none valid in
any frame). Recordings made before this stage have none either, so it is not
the link; the kernel collector's samples are not reaching the console.

### 4. Live updates

Built.

- A console is either following or pinned. Every console starts pinned,
  and a pinned console is never sent anything. `node tools/device.cjs follow
  <console>...` (or the checkbox in the workshop's Devices table) starts a
  Pi or a tab following and brings it to the tree as it is at once; `pin`
  stops it. Following is kept by the running workshop, so starting the
  workshop again pins everything.
- The workshop watches the tree (`workshop/live.js`). When a file that a
  build is made from is saved, and once nothing has been written for a
  quarter of a second, it works out what the tree would build now
  (`tools/build-manifest.cjs`, the same identity every build carries). If a
  following console is not on that build, the targets with a follower are
  built: `make pi` when a Pi follows, `make web` when a tab does.
- Every target is built before anything is sent. A build that fails sends
  nothing to any console and reports the compiler's message
  (`node tools/device.cjs updates`, the Devices panel and the workshop's own
  output).
- A Pi is then given the files that differ, by the same deploy as an
  install. A tab is told to take what the workshop now serves (`update`,
  stage 6): it fetches what differs itself and works out what to start
  again. Each restarts the least that runs the change:

  | What changed | A Pi | A tab |
  | --- | --- | --- |
  | Data or code of the game on screen | That game starts again (`reload`) | That game starts again |
  | Data or code of another game, or nobody is in a game | Nothing restarts; the console reads which build it is (`refresh`) | Nothing restarts |
  | The console's code, the launcher's files, a game's manifest, the set of games | The console restarts, and a game on screen is started again | The page loads again and returns to its game |

- In a tab a changed game module loads beside the old one under a name
  that carries its fingerprint, with no page load; the old one's memory
  comes back when the page next loads. A tab keeps its name (`web-1`) and
  its following across page loads.
- `refresh` (read again which build this is) and `restart` (start the
  console again; a page loads again) are new commands of the link. A
  deploy now sends `refresh` where it used to restart a console that had
  nothing on screen to change, so a data edit no longer restarts a console
  sitting at its launcher.
- Restarting the game is the rule for every game. A call that lets a game
  take changed data without restarting is added with its first consumer
  (stage 5), not before.
- There are no network sessions yet, so "devices in one session are updated
  together" is, for now, that every following console is updated in the
  same pass, after every build has succeeded.

Checked on a Pi 3 B+ and a Chrome tab, both following, with the second Pi
pinned: a changed level file reached both in about 2 seconds and the game
on each started again; saving the same level through the workshop's editor
did the same with no other step; a changed line of a game's C reached both
in about 3 seconds, the tab without loading its page; code that does not
compile changed neither and the compiler's message was reported; a change
to the page's own files reloaded the tab, which kept its name and its
following; a data change while the Pi sat at its launcher restarted
nothing. The pinned Pi's console process and its installed `build.json`
were the same afterwards as before.

A pinned tab used to read the working tree's files whenever it started a
game or loaded its page. Since stage 6 a tab keeps a build of its own.

### 5. Buttonbrook's data as files

Built.

- The story is `games/bb-town/assets/story.json`: Pip, the residents, the
  buildings, the rides, the deposits and sites, the ten stages with what is
  said at each, the puzzles, hints and postcards. It was compiled into
  `play/story.h` and `play/quest.h`; `play/story.h` now reads the file when
  the game starts and holds what it read. `games/bb-town/README.md` "The
  story" has the entries. (This plan first named `play/data.h`. That file is
  the generated interface atlas and voice index, and stays compiled in until
  its generators are brought here.)
- The file is JSON, as `JSON.stringify(story, null, 2)` writes it, so that a
  workshop editor, a script or an agent can write it without a formatter of
  its own. What happens at each stage is still code; the game refuses a
  file its code could not play, naming the entry.
- A console compiles nothing, so every build first has the game layer,
  built for the developer's machine, read the story
  (`tools/bb-town/town.cjs --build`, a prerequisite of `make`, `make pi` and
  `make web`). A story the game would refuse fails the build, and under
  live updates reaches no console, the same as code that does not compile.
- The town's files (`town.json`, `town.poses`, `town.vox`) are made from the
  story's buildings, deposits and sites. They stay made on the developer's
  machine and committed, so that every console has the same town to the last
  bit, which matters once two consoles share a session: the recorded runs
  show C libraries rounding a few sines and powers differently. (A Pi's g++
  and C library do make this town the same as a Mac's; the browser's has not
  been compared.) `town.json` carries a stamp of what it was made from; the same
  build step makes the town again when the story's stamp differs, and the
  game refuses a town that is not its story's.
- No data-reload call was added. On a Pi 3 B+ Buttonbrook is ready 2.1
  seconds after it is told to start again, so an edit is playable about five
  seconds after it is saved, and the game returns to the saved stage. That
  is quick enough to work with; a call that takes new data without
  restarting waits for an editor that needs it.

Checked: `tests/bb-town/check.sh` reports 61 of 61 runs as approved with the
story read from the file, with no re-recording, and the town made from the
file is the committed town byte for byte. With a Pi 3 B+ and a Chrome tab
following, a changed quest title and coat colour reached both in 2.5
seconds with one 14 KB file copied and no module rebuilt; a repainted roof
made the town again and reached both in 2.8 seconds; a resident of a kind
the game does not have reached neither, and `node tools/device.cjs updates`
showed `story.json: residents[3].kind must be one of: bun, cat, bear, fox`.

Not done: the workshop has no editor for the story yet, so the file is
edited as text; and the interface's own wording is still in the code.

### 6. The browser console installs itself

Built. `web/README.md`, "Installed copy", is the reference; this is what
was decided and what was checked.

- Every site serves the console the way chirky.org already did: an entry
  page that names one release, and that release's files under
  `releases/<fingerprint of its build.json>/`. The workshop's `/play/` now
  does the same (`workshop/site.js`), from `build/store/`, and builds the
  tree first when the build folder holds something else. It keeps its last
  30 releases, so a page goes on finding the files of the build it is
  running. A tree that does not build is answered with the compiler's
  message, and a console that asked keeps the build it has.
- The page keeps a release in the browser's Cache Storage, each file under
  its fingerprint (`web/install.js`): it fetches what it does not hold,
  checks every fingerprint, and only then records the release as installed.
  A service worker (`web/sw.js`) serves from that and writes nothing.
- The two kinds of site differ in one rule, which page starts:

  | | chirky.org | A tab opened from the workshop |
  | --- | --- | --- |
  | Starts | The site's newest release; the installed one when the site does not answer within 3 seconds | The installed build, whatever the tree is now |
  | Keeps | The console, and each game once it has been played | The console and every game |
  | Moves to a new build | On the next visit, by itself | When told: `update` over the link (a deploy, or following), Settings, Update, a `?update` link, or a forced reload |

  A tab is therefore a console like a Pi: it holds one build, shown in the
  devices list, and a reload or a restart of the browser brings back the
  same one. `node tools/device.cjs deploy web-1` gives it the tree's build,
  and every "Play in browser" link in the workshop asks for it (`?update`).
- `update` is a command of the link (`src/link.c`); a Pi answers that it is
  given its builds by a deploy. The tab decides what to start again from
  the two builds' lists of files, so the workshop no longer has to remember
  which build each tab was sent.
- The browser is asked to keep the site's storage after the first save is
  written. Saves stay in local storage, apart from the installed copy,
  which never reads or writes them.
- Installing needs a secure address and a browser with service workers.
  Without them the console runs as before, fetching each visit. The
  workshop's address and chirky.org are different sites to a browser, so
  each has its own installed build and its own saves; so are
  `localhost:3030` and `127.0.0.1:3030`.

Changed from the plan above the line it was written on: chirky.org does not
fetch every game on a first visit (the build is 45 MB, 20 MB of it one
game's voices), so a game that has never been played does not start
offline; there is no "return to the published build" item, because the
published site moves to its newest release by itself and a forced reload
goes round the installed copy to the site, which is then installed.

Checked in Chrome by `tools/install-browser.cjs`, which the publisher runs
before anything is uploaded, against a site that serves three releases in
turn: the console and a played game start with the site off the air after
one visit; a new release starts on the next visit and replaces the
installed one, and a site too slow to wait for starts the installed build
and has its release installed behind it; the kept files are exactly the
build's, each equal to its fingerprint; an update that fails part-way starts the build before it, and
finishes on the next visit; a save is the same afterwards. Checked by hand
with a tab opened from the workshop: a reload starts with the page and
every file from the installed build; `deploy web-1` after a story change
restarted the game on screen without loading the page, and after a change
to the page's stylesheet loaded the page again on the new build; a story the game refuses left
the tab's build alone and reported the game's message; a following tab took
a save in 0.6 seconds; Settings showed Update and its result.

Not checked: Safari and Firefox, a phone, and chirky.org itself, which has
no service worker until this is published.

### 7. Release builds for the Pi

Depends only on stage 2.

- The Pi's headers and libraries become a pinned download with a recorded
  digest, so a hosted machine can make the same Pi build a developer's can.
- The publish workflow runs `make pi` beside `make web` and publishes the
  Pi package under the same release, with its own `build.json`.
- `deploy <name> --release` puts the published build on a Pi, so a console
  can be set to exactly what players have.

Checks: a Pi package built by the workflow and one built locally from the
same commit list the same per-game source and data digests; a Pi running
the release build shows the same build id as chirky.org.

## Setting up

One command, run once per machine: `sh tools/setup.sh`. It is
non-interactive, safe to run again, and `--check` only reports. It prints
each thing it will fetch and from where before fetching it.

| Needs | For | How |
| --- | --- | --- |
| Node 22 or newer | Server, tools, tests | Reported if missing; not installed for you |
| Emscripten, version in `.emscripten-version` | Web build | Fetched to `~/.cache/chirky/emsdk-<version>` |
| zig, version in `.zig-version` | Pi build: compiler, linker, C library | Fetched from ziglang.org to `~/.cache/chirky/zig-<version>` and checked against the release index's SHA-256 |
| A Pi's four display libraries and GLES headers | Pi build | Copied from a Pi the workshop lists (`--pi <device>`, default the first) to `~/.cache/chirky/pi-libs`, with the packages and versions they came from |

macOS and Linux are supported directly. Windows goes through WSL, as the
web build already does.

Day to day:

```sh
make web            # browser build
make pi             # Pi build
make test           # everything that runs on this machine
npm start --prefix workshop           # the server, on 127.0.0.1:3030
node tools/device.cjs list            # what is running where
node tools/device.cjs deploy <name>   # send the current build
```

## What this leaves for later

- **A session server for network play.** A browser cannot accept
  connections, so two consoles need a server between them. It is a third
  thing that ships, separate from the workshop; the workshop runs a local
  copy for testing. The scripted-play host is the likely starting point if
  that server runs a game's rules. Stage 1's per-game digests and stage 4's
  "update a session together" are the parts of this plan it depends on.
- **Saves that follow a player between consoles**, and shared score tables.
  Both need a player identity and a service
  (`docs/platform-evolution.md`, "Global scores"). Until then a save belongs
  to the console it was made on.
- **Larger saves.** A record is limited to 64 KiB and a browser's local
  storage to a few megabytes for the whole site. Buttonbrook's progress is
  under 1 KiB today. Raise the limit or move the browser's store only when a
  game needs it.
- **A Pi that updates itself from published releases**, for a console that
  is not a developer's. Stage 7 publishes what it would fetch.
- **A native desktop console.** Not planned. A workshop-served tab is the
  local console. Revisit only if debugging a renderer in a browser proves
  too costly in practice.

## Open questions

- What kind of network play Buttonbrook wants: seeing other players in the
  town, a town whose state persists between visits, or shared tasks. This
  decides whether consoles must compute identical results, which the Pi and
  the browser do not do for some floating-point maths today.
- Whether the Pis' customised graphics driver (`tools/pi-mesa`) is installed
  by the same deploy or stays a separate, rarer step. Either way the link's
  `hello` reports which driver a console is running.
