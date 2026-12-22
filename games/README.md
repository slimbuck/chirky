# Game folders

Every immediate child directory is one independent game. A game contains:

```text
games/my-game/
  game.conf       launcher metadata and tweakable settings
  game.c          the loadable game module
  editor.json     optional dashboard editor descriptions
  assets/         ordinary images, sounds, maps, and other editable data
```

Required manifest keys in `game.conf`:

```ini
id=my-game
name=My Game
description=One short line for the launcher and dashboard
module=build/games/my-game.so
```

The remaining keys belong to that game and may be changed without rebuilding.
The dashboard's **Save + reload** action copies the settings to the Pi and
reloads the active module.

`game.c` exports `chirky_game_entry()` using the interface in
`include/chirky.h`. The host supplies the screen dimensions, rectangle
rendering, audio playback, and one frame of input state. `make` automatically
builds every `games/*/game.c` into a matching shared module; no central source
list needs editing.

Platform API 13 exposes eight Chirky inputs: Left, Right, Up, Down, Primary,
Secondary, Start and Menu. `input->buttons[CHIRKY_BUTTON_PRIMARY]` is held
Primary; `input->button_pressed[CHIRKY_BUTTON_SECONDARY]` is a new Secondary
press. Use `button_label` for the host's current label. Games must not read raw
keyboard state or assume a controller model. Primary selects and Secondary goes
back in menus. Menu belongs to the host for pause (or leaving diagnostics).
Start is available to games. Rebuild both hosts and all modules for this ABI.

The complete host/game contract, including logical CRT-safe coordinates,
bottom-left drawing, top-down image source rectangles, retained assets, and
native-size sprite guidance, is documented in
[`docs/platform-api.md`](../docs/platform-api.md). Games must use the host's
reported `screen_width` and `screen_height`; they must not add physical CRT
margins or calibrated offsets themselves.

For titles, dialogs, result cards and button hints, use the host's interface
service through `include/chirky_ui.h` rather than building panels from
rectangles: it provides proportional anti-aliased text in two faces, rounded
panels and caps labelled with the player's current controls. See
[`docs/ui-service.md`](../docs/ui-service.md) for the calls and an example;
Rosey Chop's `render.c` is the reference consumer.

For screen/phase changes, use the shared `include/input_gate.h` helper. Keep a
`chirky_input_gate` in game state, pass each update through
`chirky_gate_filter`, and call `chirky_gate_begin` when changing a title,
result, gameplay phase or level. It suppresses held buttons and new-press flags
until all Chirky inputs have been neutral for two updates. The update that finishes
release detection is also consumed; the next fresh press belongs to the new
screen. This prevents Primary from both beginning a run and performing its gameplay
action. Normal gameplay holds and repeated chopping are unchanged after release.
The host uses the same rule for all launcher/settings transitions, including
mapping and test screens, and ignores Linux key-autorepeat events.

Adding a new game therefore means copying an existing folder, changing its
manifest, code, settings, and assets, then choosing **Deploy + build** in the
dashboard. The native host restarts at the launcher and discovers it
automatically. The browser catalog is generated from the same `game.conf`; its
`id` must match the directory and its `name`, `description`, and `module` are
required. Rebuild with `make web`, restart the dashboard, and test selection
from `/play/`; loading `/play/?game=<id>` directly is not a substitute for
testing the launcher.

## Dashboard editors

An optional `editor.json` exposes game-owned data to reusable dashboard tools.
Version 1 supports rectangular, single-character tilemaps and pixel sprites:

```json
{
  "version": 1,
  "editors": [{
    "id": "level-01",
    "name": "Level 1",
    "type": "tilemap",
    "file": "assets/levels/level-01.txt",
    "tileSize": 8,
    "empty": ".",
    "viewport": { "width": 40, "height": 30 },
    "palette": [
      { "value": ".", "name": "Empty", "color": "#050a14" },
      { "value": "#", "name": "Solid", "color": "#35d7d3", "minimum": 1 },
      { "value": "S", "name": "Spawn", "color": "#c878ff", "minimum": 1, "maximum": 1 }
    ]
  }]
}
```

A sprite uses the same palette-driven text format without `tileSize` or
`viewport`:

```json
{
  "id": "player",
  "name": "Player sprite",
  "type": "sprite",
  "file": "assets/sprites/player.sprite",
  "empty": ".",
  "palette": [
    { "value": ".", "name": "Transparent", "color": "#050a14" },
    { "value": "c", "name": "Cyan", "color": "#35d7d3", "config": "platform_edge" }
  ]
}
```

Each palette value is one character. Optional `minimum` and `maximum` counts
are enforced by both the browser and server. Lines beginning with `# ` are
treated as level comments and preserved when the map is saved. An optional
`config` names a six-digit colour in `game.conf`; the explicit `color` remains
the editor fallback.

**Save locally** atomically updates the repository asset. **Save and play on
Pi** copies the game package and Makefile, builds its module if needed, and
launches the game. The server rejects stale edits if the source file changed
after the editor was opened. Sprite editors provide animation frames, timing,
native playback preview, horizontal flip and complete undo/redo.


### Catalogs and animation frames

Games may add `catalog: "content.conf"` and `templates: {level: {...}, sprite: {...}}`
to their version-1 editor document, keeping `editors: []` or explicit registrations.
Catalog entries use `level.id=relative/path.txt` and `sprite.id=relative/path.sprite`.
The dashboard expands each entry from its template; campaign order follows the
level entries. Catalog games gain asset duplication and campaign reordering.

Sprite files can contain multiple equal-sized frames separated by `---`, with
`# ticks=N` setting frame duration at 60 ticks/second. They support 1–64 frames,
1–600 ticks/frame, and dimensions up to 128×128. Existing single-frame sprites
remain valid. See [Phosphor Run](phosphor-run/README.md) for the complete shared
runtime/editor contract and the Save and play deployment behavior.
