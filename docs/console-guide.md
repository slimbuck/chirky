# Console controls and Pi operation

See the [project README](../README.md) for builds and the browser quick start.
Controls and input setup are shared by both hosts; display calibration,
snapshots and Pi administration below apply to the native console.

## Default controls

Chirky exposes eight logical inputs: **Left, Right, Up, Down, Primary,
Secondary, Start and Menu**. Games use these names; physical controllers and
keyboards are mapped by the host. Both platforms use the same game-facing API.
On-screen prompts show the mapped physical control, rather than these internal
action names, and follow the last input device used. Remapping changes prompts
immediately without changing game logic. Setup uses the eight logical input names
listed above; normal menus and games show the assigned button/key.

| Chirky input | Default SNES controller | Default keyboard |
| --- | --- | --- |
| Arrows | D-pad | Arrow keys |
| Primary | B | N |
| Secondary | Y | M |
| Start | Start | Enter |
| Menu | Select | Escape |

## Controller setup

New controllers default to SNES bindings and labels on both platforms. Saved
profiles, including Generic controller mappings, take precedence.

Both platforms offer the same controller setup: **Settings > Input Settings >
Map controller 1** (or another connected controller's numbered entry).
Choose **SNES preset** for B/Y, Start/Select and arrow labels with default bindings,
or **Generic controller** to map all eight inputs with neutral button/axis labels.
**Remap buttons** changes bindings while retaining the selected label profile.
Directions and keyboard arrow keys use `← → ↑ ↓`; letter keys keep their letters.
Use a keyboard or an already configured controller to navigate setup for an
unmapped controller.

The SNES preset matches the tested [SNES/Pico adapter](snes-pico-usb-controller.md)
and browser-standard gamepad positions. Other USB adapters can expose different
button numbers; use Generic controller to configure those devices. Remap buttons
lets you customize the bindings within an existing profile.
Profiles are saved per controller model on both platforms. Two identical
controllers share a profile but remain independent input devices; different models
can use different profiles. Settings are local to each Pi or browser, not synced.
Existing Pi SNES/Pico bindings and browser controller mappings remain usable.

- Primary selects menu items; Secondary goes back. Menu pauses gameplay.
- Rosey Chop: Primary chops and Secondary jumps.
- Phosphor Run: Primary jumps, Secondary dashes, Start uses a life to retry.
- Bramble Hollow: Primary interacts/closes dialogue, Secondary mounts/dismounts the bicycle or uses
  a dialogue service, Start opens/closes world controls.
- Start, Primary or Secondary begins a title screen after inputs are released.
- F1 is native recovery/cancel, F12 captures a Pi snapshot. The physical
  Start + Select recovery chord remains available outside input setup.

## Keyboard mapping and input testing

Choose **Settings > Input Settings**, then **Map keyboard 1**, **Map keyboard 2**, or a numbered **Map controller** entry.
Keyboard setup and the Generic controller/Remap buttons wizards capture the eight
Chirky inputs in the order above, with Primary before Secondary. Release inputs between prompts. Duplicate bindings are
rejected; a key used by the other player shows "ALREADY USED" and keeps the current
prompt open. Completed mappings save atomically. F1 cancels keyboard setup; holding
two controller buttons for one second cancels controller setup. F1/F12 remain
reserved. Cancellation and failed saves preserve the previous mapping.

P1 is the default keyboard layout everywhere: arrow keys with N/M. P2 uses
WASD with F/G. Enter (Start) and Esc (Menu) are shared. There is no separate solo
layout: changing P1 also changes menu and single-player controls. Player layouts
must use distinct keys except matching Start/Menu bindings. The fighter joins
with each player's action button, so Enter does not claim both slots. Prompts
and keyboard help follow the saved mappings.

The menu order is Test inputs, Map keyboard 1, Map keyboard 2, a numbered entry
for each connected controller, then Back. No controller entries appear when
none are connected. Selecting a controller entry opens its options directly; pressing a
controller button briefly marks its menu row to help identify it. Esc/Menu,
Secondary or F1 returns from its options. Disconnecting the selected controller
returns to input settings and cancels any unfinished mapping.

In the browser touch layout, Input Settings is hidden until a controller is
detected or a physical keyboard is used. Disconnecting the last controller before
keyboard use returns an open input screen to Settings. Keyboard mapping entries
are initially hidden: the menu is Test inputs, connected controllers, Back.
Keyboard use reveals both mapping entries before controller entries and test rows
for the rest of the current page session. Physical keyboards still control games normally.
Desktop browser and Pi keyboard setup remain available as before.

**Test inputs** gives each connected source a separate labelled, coloured row,
including both keyboard layouts and each controller (abbreviated CTRL1, CTRL2,
and so on in the compact table). Fixed touch controls are not listed.
The table always shows configured physical labels under D-pad, Prim,
Sec, Start and Menu. Up sits above Left/Down/Right when row space permits.
Held or newly pressed inputs highlight their cells.
This screen suspends navigation; hold any device's Menu binding for one second or press F1
to return. Screen transitions consume the opening press and wait for two neutral
updates before accepting input on the next screen.

## Display calibration (Pi)

Choose **Settings > Display Area** to calibrate CRT overscan. Up/Down selects Side Margin,
Top/Bottom Margin, Horizontal, Vertical, Save or Back; Left/Right adjusts the selected value. Keep all
four cyan edges visible. The defaults reserve 16 pixels per side and 12 at the top
and bottom, leaving a 288×216 playable area inside the physical 320×240 output.
Margins can be 0–32 horizontally and 0–24 vertically. All drawing is translated
and clipped to this area at native pixel size; game cameras and UI use its logical
dimensions. Back restores the previous area; Save persists it across restarts.
The workshop's level editor uses the connected Pi's viewport for its guides.

Horizontal and Vertical move the whole safe region one native pixel per step
without changing its dimensions. Positive values move right/up; negative values
move left/down. The full region stays inside the 320×240 output: horizontal
movement is limited to ±Side Margin and vertical movement to ±Top/Bottom Margin.
Reducing a margin clamps the corresponding position if necessary. Save persists
size and position; Back or Secondary restores both. Old configurations are centred
by default. Position is saved as `safe_offset_x` / `safe_offset_y`; drawing adds
these offsets to the existing margins, with no scaling or additional render pass.

## Television, sound output and the console's name (Pi)

**Settings > TV** chooses the picture timing for the television the Pi is
connected to. It changes on the spot and is saved as `tv=` in
`config/host.conf`, so each Pi keeps the choice for its own television.

| TV | Horizontal front porch / sync / back porch | For |
| --- | --- | --- |
| Standard | 16 / 32 / 39 pixel clocks | The RGBerry's own 320×240 mode. |
| Sony Trinitron | 15 / 33 / 39 | A Sony KV-14LT1U, which showed a green cast and buzzed through its speaker with the standard timing. |

Both are 320×240 at 6.4 MHz with 407 clocks to a line and 262 lines, so
nothing a game draws changes. The row is offered only when the display is the
RGBerry's mode. To add a television, add a row to `tv_timings` in
`src/platform/linux/host.c`; a change of one clock is visible, so try values
on the television itself.

**Settings > Sound** chooses where sound comes out: **TV** (through the SCART
lead, GPIO 18/19) or **Speaker socket** (the Pi's own 3.5 mm socket). Both are
the same sound device; the setting moves it between the two pairs of pins
with `pinctrl`, on the spot, and is saved as `sound_output=`. Until it is
chosen the console leaves the pins as the Pi booted, which is TV. The
console's user must be in the `gpio` group; provisioning and the service file
see to that.

The launcher and Settings show the console's network name under the wordmark,
such as `chirky-shed.local`: the name to give SSH and the workshop.

Settings shows the build the console is running on the line below that
(`464c614`, or `464c614+a3f2` for a build made from a modified tree). The
console reads it from `build.json` in its folder at start, and again when an
install reloads a game; whatever installed the build wrote that file. A
console with no `build.json` shows no build.
The browser console shows its own in the same place.

The console's status reports these as `name`, `build`, `tv` and
`sound_output`, and the commands `tv <id>` and `sound <id>` set one without a
controller (`tv sony`, `sound jack`); see "Commands" below.

## Saved settings

Pi controller profiles live in `config/controllers.conf`, keyed by USB identity
and device name. `config/host.conf` retains legacy `bind_*` and
`controller_labels` values as a fallback for the tested SNES/Pico model until
that model has a saved profile. `input_version=5` keyboard settings use `key_*` for P1 and
`p2_key_*` for P2. The former arrow/X/Z default migrates to arrow/N/M. Existing SNES B/Y/Select
bindings migrate to Primary/Secondary/Menu; earlier action mappings still migrate.
Explicit new names take precedence. Conflicting new defaults are left unbound.
Retired A/X/L/R bindings are removed when saving. Host and all games must be
rebuilt together for ABI 20. `safe_x` and `safe_y` retain display margins.

## Game configuration and Pi snapshots

Each game owns one inspectable directory under `games/`. For example,
`games/rosey-chop/` contains `game.conf` with plain `key=value` settings and
ordinary WAV sound files under `assets/`. Relaunch the game after changing its
configuration or assets. Restart the native host after manually editing
`config/host.conf`. The native executable takes no command-line arguments.

Snapshots are written as lossless PPM files under `snapshots/`. Press `F12`, or
send `SIGUSR1` to the running process. The latter is the workshop integration
point:

```sh
pkill -USR1 -x chirky-host
```

## Workshop and Pi administration

Start the workshop with `node workshop/server.js` from the repository root,
then open <http://127.0.0.1:3030/>. It has three places, and every page has
its own address:

- **Consoles** lists every configured Pi and every browser tab opened from
  the workshop, each with what it is showing, the build it is running and
  whether that is this project as it is now. **Update** installs this
  project's build on one. Opening a console gives its own page (below).
- **Games** lists the games. Opening one gives its levels, sprites, tools,
  settings file and data files, and **Play in browser**.
- **Set up a Pi** is the numbered steps that make a Pi with a newly flashed
  card into a console (`provision/README.md`).

`node tools/device.cjs list` prints the consoles, and `--json` the route's
whole answer (`GET /api/devices`), which also has the browser build this
workshop serves at `/play/` and the published site's. Every route that acts
on a console takes `?device=<name>` and uses the first configured Pi
without it.

### Commands

Every console the workshop can reach takes the same commands, a Pi and a
browser tab alike. A tab is linked when it was opened from the workshop's
`/play/`; it is listed as `web-1`, `web-2` and so on.

```sh
node tools/device.cjs list                       # every console, its build and what it shows
node tools/device.cjs follow chirky-2 web-1      # keep these on the project as it changes
node tools/device.cjs pin chirky-2               # stop: it keeps the build it has
node tools/device.cjs updates                    # who is following, and what was last sent
node tools/device.cjs launch chirky-2 bb-town    # start a game
node tools/device.cjs menu web-1                 # back to the launcher
node tools/device.cjs snapshot chirky-2 shot.png # the frame as drawn, 320x240
node tools/device.cjs logs chirky-2 --lines 40   # what the console wrote
node tools/device.cjs timing chirky-2 on         # the frame timing overlay (Pi)
node tools/device.cjs capture chirky-2 --frames 600   # a recording: docs/live-profiling.md
node tools/device.cjs saves list chirky-2        # each game's saved records
node tools/device.cjs saves keep chirky-2 bb-town start-of-cave
node tools/device.cjs saves put web-1 bb-town start-of-cave
node tools/device.cjs saves clear web-1 bb-town
node tools/device.cjs command chirky-2 tv sony   # any other command
node tools/device.cjs backup chirky-2            # keep a Pi's settings and saves here
node tools/device.cjs restore chirky-2           # put the latest kept copy back
node tools/device.cjs provision chirky-2         # set a Pi up: provision/README.md
```

A kept save is the records themselves, in `build/saves/<game>/<label>/`,
and goes onto any console; a running game is stopped while its saves change
and started again. A console that cannot do something says so (a tab has no
timing overlay), and the command exits 1. The other commands are `reload`
(start the game on screen again from its files), `refresh` (read again which
build is installed), `restart` (a tab loads its page again), `update` (a tab
takes the build the workshop serves now; a Pi is given its builds by
`deploy`), `launcher-reload`, `settings input`, `settings display`,
`sound <id>`, `quit` and `poweroff`.

A console that is **following** takes each change to the project as it is
saved, with no other step: edit a level, a sound or a line of a game's C,
and a second or three later the game on that console starts again with it.
Tick **Update on every change** beside a console on the Consoles page, or
use `follow`. The workshop builds first and sends nothing if the build
fails; `updates` and the Consoles page show the compiler's message. A change to the console
itself restarts the console (a tab loads its page again and returns to its
game); a change that does not affect what is on screen restarts nothing.
Every console starts **pinned** and a pinned console is never touched: a
pinned tab keeps its installed build through reloads, as a Pi does through
restarts (`web/README.md`, "Installed copy").
Following lasts while the workshop runs: start it again and every console
is pinned.

On the Pi itself the same lines can be written to `run/control.fifo`, which
gives no reply, and `run/status.json` holds the console's current status
line. A Pi's console must be running a build with the link (any build from
this checkout); `deploy` works on a console of any age.

A console's own page has, from the top:

- **Screen**: the frame as the console drew it, fetched when the page opens
  and on **Refresh the picture**. **Save this picture** keeps a PNG in
  `workshop/captures`.
- **Build**: the build it has beside this project's, **Update**, and whether
  it is updated on every change.
- **Play**: back to the launcher, restart the game, start any game, and (a
  Pi) open one of its settings screens.
- **Saved games**: what it holds for each game, with **Keep a copy**,
  **Put it on** and **Erase** (`saves keep|put|clear`).
- **Startup and launcher menu** (a Pi): what it shows when switched on, and
  the launcher's own menu.
- **About** and **Maintenance** (a Pi): its television, sound and picture
  settings, temperature and driver; restart the console, keep and put back
  its settings and saves, set it up again, and power down.
- **Log**: what the console has written.

The launcher's menu can be renamed, reordered and hidden item by item.
**Save the menu** writes `config/launcher.conf` on both the laptop and the Pi
and reloads the menu without restarting the running game. Each section must
keep at least one item shown. Settings always includes a Back row, selected
with Primary; Secondary also goes back. Names are up to 24 characters in the
CRT font. An install preserves the Pi’s existing launcher configuration;
save the menu to change it. Missing or invalid configuration falls back to
the default menu.

**Update** builds the laptop project for the Pi (`make pi`, on the
laptop) and copies the files that differ to that Pi, writing its
`build.json` last. It restarts the least that is needed: the game on screen
when only that game's files changed, the console when the console itself or
the set of games changed, and nothing when the game on screen is unaffected.
A game that was on screen when the console restarted is started again.
`node tools/device.cjs deploy <name>` does the same from a terminal;
`--all` installs on every Pi and `--build <id>` puts back a build this
checkout made earlier (they are kept in `build/store/` until `make clean`).
Given a tab's name (`deploy web-1`) it builds the browser console and has
that tab take it; a tab takes only the tree's build, not an earlier one.
Saving a game's settings with **Save and update** and playtesting a level from
an editor install the same way. A playtest's start level is written to the
Pi alone, so after one the Pi reports no build until the next install.
An install never reads or changes `config/`, `saves/`, `run/` or
`snapshots/` on the Pi. A compile error stops it before anything is copied.
**Restart the console** uses the existing Pi build.

List your Pis in `workshop/config.local.json`; that file is intentionally
ignored by Git and replaces the checked-in list:

```json
{
  "devices": [
    { "name": "chirky-shed", "host": "chirky-shed.local", "identityFile": "/path/to/key" },
    { "name": "chirky-2", "host": "chirky-2.local" }
  ]
}
```

`name` is what the workshop and its commands call the Pi; `host` is what SSH
connects to. `user` defaults to `retro` and `remoteRoot` to that user's
`chirky` folder; `identityFile` and `knownHostsFile` are optional. The
checked-in list is one Pi at `chirky.local`, advertised through mDNS, with
DHCP assigning its Ethernet/Wi-Fi addresses. Give each Pi its own hostname.
Restart the workshop after changing its configuration. See the
[provisioning guide](../provision/README.md#finding-the-pi-after-a-network-change)
for Wi-Fi setup, old static installations and finding a Pi when `.local` fails.
The workshop lists the devices it is given; it does not scan for them.

The workshop and CRT launcher both include a deliberate Pi power-down action.
The workshop asks for confirmation; the launcher keeps `POWER DOWN` separate
from the game list and activates it with Primary.
