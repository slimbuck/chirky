# Circuit Clash

A local fighting-game prototype with Arthur's authored pixel art, six attacks,
standing/crouching guard, solo practice and two independent local players.
Native Pi and browser use the same portable game code and tuning definitions.

## Play

Select Circuit Clash in the launcher. Release the launch button, then press
Primary or Secondary to join. After joining alone, press Start for practice
against a stationary dummy; Start resets the practice round. Alternatively,
join a second input source. First to three knockdowns wins the match. After
the win presentation, release buttons and both press Primary to rematch
(only P1 needs to confirm in practice).

Default keyboard: P1 arrows + N/M; P2 WASD + F/G. Enter is Start, Escape is Menu.
Controller and browser touch controls use the same remappable logical actions.

| Action | Control | Behaviour |
| --- | --- | --- |
| Walk | Left/right | Acceleration, braking and slower retreat |
| Jump | Fresh Up press | Quick launch, tucked rise, heavier descent and buffered input |
| Crouch | Hold Down | One-knee pose and lower collision body |
| Punch | Primary | Quick attack; different moves standing, crouching and airborne |
| Kick | Secondary | Slower, stronger attack in each stance |
| Block | Hold Primary + Secondary | Stationary frontal guard; add Down for crouching guard |
| Practice reset | Start | Resets score, health, positions and countdown |
| Pause | Menu | Shared console pause |

Backwards movement no longer blocks. The two-button chord tolerates slightly
staggered presses by cancelling only the first configured startup frames,
strictly before the attack becomes active. Active frames and recovery cannot
be cancelled into guard. Releasing guard briefly locks actions; releasing one
button does not attack. A fresh press is required.

Crouching attacks remain low for their full duration, including the collision
body. Air attacks use tucked legs and retain steering, momentum and gravity.
Their hitboxes follow their height, allowing air-to-air contacts. Touchdown
cancels an unfinished air attack before contact resolution and applies landing
recovery. One press gives one strike; another fresh press is allowed after
recovery. Hitstun interrupts attacks and cannot be converted into guard.

Holding guard continues protection through blockstun. Standing and crouching
guard currently cover all attack heights, without chip damage. High/low mixups,
air guard, throws, dedicated crouch/air hit reactions and knockdown animations remain future work.
Contacts resolve simultaneously, allowing trades and double KOs. Missing input
devices freeze the round and allow an unassigned device to claim the vacant
slot, followed by release and a resume countdown.

## Knockdowns and winning

Emptying a health bar awards the attacker one knockdown. The finishing hit
keeps its normal hit-stop, then recoil, attack recovery and airborne landing
continue with new attacks disabled. The downed fighter settles into the existing
kneeling drawing after 18 unfrozen frames (or after landing). This is a placeholder
for dedicated fall/get-up artwork; sprites remain unchanged at their native size.
The other fighter continues animating instead of freezing on the last punch.

Small marks beneath each health bar show knockdowns scored. A short result banner
and shrinking timer precede an automatic reset of **both** fighters' health and
positions, followed by a ready countdown. Holding a button cannot stall this
transition or trigger an attack carried over from the finishing hit. A double
knockdown awards no points and automatically replays the exchange, even at 2–2.

On the third knockdown, the match winner is announced and the result stays on
screen with animated fighters. After the victory hold, each player must release
buttons and press Primary to mark themselves ready. A rematch clears the score.
Disconnects pause the result and resume it on reconnection without losing points.
Practice uses the same match flow; Start resets the whole match and Down + Start
also cycles the dummy mode. Workbench recordings finish the KO reaction but keep
the result for inspection instead of automatically starting another exchange.

Stage schema 2 exposes match rules in `assets/stages/dojo.conf` and the generated
content schema. All timings count 60 Hz updates; post-hit timings exclude hit-stop:

| Setting | Default | Purpose |
| --- | --- | --- |
| `knockdowns_to_win` | 3 | Points required to win; range 1–5 |
| `knockdown_ticks` | 108 | Reaction/result before automatic reset (1.8 s) |
| `ready_ticks` | 60 | Countdown between exchanges (1 s) |
| `victory_ticks` | 90 | Result hold before rematch confirmation (1.5 s) |
| `countdown_ticks` | 90 | Existing initial/reconnect countdown |

These match settings are edited in the stage file for now; the character balance
editor still controls fighter properties. Existing stage files must be updated
to schema 2 with these four additional fields.

## Character balance

Open **Edit games / Circuit Clash / Character balance** in the dashboard, or
`/balance.html?game=circuit-clash`. It lists every character definition and
shows all six moves side by side. Numeric controls cover timings, damage,
reach, hitbox height, stun, knockback, movement, weight, guard and animation.
Saves stay local, preserve comments, validate ranges/cross-field rules and
reject stale writes. Restart the browser game after saving. Pi and public-site
updates still require explicit deployment.

`game.conf` selects `player1_character`, `player2_character` and `stage` by ID.
Definitions live in `assets/characters/<id>.conf` and `assets/stages/<id>.conf`.
Both player slots load independent values. Duplicate a character definition
and select its ID in game settings to compare different balances. It can share
Arthur's atlas. Character creation/roster selection and level-editor UIs are
future work; this prototype has one flat arena.

Arthur's Quick and planted balance, in simulation frames at nominal 60 Hz:

| Move | Startup / active / recovery | Damage | Reach | On block, earliest contact |
| --- | --- | --- | --- | --- |
| Standing punch | 3 / 2 / 8 | 14 | 38 px | -5 |
| Standing kick | 6 / 3 / 12 | 23 | 41 px | -7 |
| Crouching punch | 3 / 2 / 6 | 10 | 32 px | -4 |
| Crouching kick | 6 / 3 / 12 | 18 | 36 px | -8 |
| Air punch | 3 / 3 / 7 | 12 | 41 px | -4 |
| Air kick | 5 / 4 / 10 | 32 | 41 px | Special blocked response below |

Kicks commit longer for more damage; punches recover sooner. The on-block
comparison is `blockstun - active - recovery`, assuming first-active-frame
contact. Later contact improves it, and landing can shorten an air move.
Actual punishes also depend on spacing, pushback and guard-release timing.
These are starting values, not a claim of final competitive balance.

- All six move prefixes (`punch`, `kick`, `crouch_punch`, `crouch_kick`,
  `air_punch`, `air_kick`) own fourteen independent fields: startup, active,
  recovery, visual followthrough, damage, reach, bottom/top, hitstun, blockstun,
  knockback, hit-stop, block hit-stop and recoil duration.
- Frame zero is the first startup frame; contact is possible for
  `startup <= action_tick < startup + active`. Zero startup hits immediately.
  Visual followthrough holds the strike pose into recovery without extending
  the hit window, total move duration or action lock. Standing punch adds five
  followthrough frames, crouching punch four and air punch four: their strike
  drawings stay visible for seven, six and seven frames. Standing/crouching kicks
  add five followthrough frames and air kick four, holding each extension for
  eight frames before retracting. Each move owns its
  own `followthrough_ticks`, which must be smaller than its recovery so at least
  one frame remains for retraction. Interrupted moves still leave the pose immediately.
- The editor presents all timings as frames. Existing `_ticks` keys count these
  same simulation frames, nominally 60 per second. Native currently
  follows display presentation; cross-platform replay determinism is not claimed.
- `_px` measures framebuffer pixels. Reach starts at the body centre; hitbox
  bottom/top are relative to the fighter's ground origin, including in the air.
- `_fp8` is eighths of a framebuffer pixel: velocity per update, acceleration
  per update squared. Rendering rounds positions to integers.
- `weight_percent` scales received knockback by `100 / weight_percent`.
  `block_knockback_percent=50` halves it again when guarding.
- `block_chord_ticks=2` is the early-startup allowance for the second button;
  it cannot cancel a zero-startup move. `block_release_ticks=2` is guard recovery.
- Crouch entry and exit each take two frames. Its smaller hurtbox applies
  immediately; attacking waits until the entry transition finishes.
- Jump uses one takeoff frame, approximately 39 px of rise, 23 frames from
  launch to touchdown and two landing frames. `gravity_fp8` controls ascent,
  `fall_gravity_fp8` descent, and `max_fall_speed_fp8` caps falling velocity.
  `jump_buffer_ticks=6` retains fresh Up presses; holding Up does not repeat.
- `air_attack_landing_ticks=4` applies to unfinished attacks on touchdown,
  taking the larger of that and normal landing recovery.
- Idle holds are 16/5/10/5 frames. Walk holds (4/3/5/3) are measured at
  full forward speed: each drawing covers `hold * walk_speed_fp8` eighth-pixels.
  Actual travel advances the cycle, so acceleration, retreat and collisions
  change pose progression. Retreat reverses the gait. Position remains integer
  at draw time; the existing one-pixel body dip is baked into the artwork.
- `push_off_ticks=2` holds the planted walk stance before the first passing foot.
  Movement begins immediately. Releasing movement or meeting an obstacle plants
  the wide-contact drawing for at least `stop_plant_ticks=2`, continuing while
  braking displacement remains. `stop_sink_ticks=2` then uses idle's low drawing,
  and `stop_rise_ticks=4` uses its rise drawing before restarting idle at neutral.
  Each visual hold may be zero. New movement interrupts settling, reversal starts
  a fresh push-off when velocity changes direction, and attacks, jumps, crouch,
  guard and hit reactions always take priority. These phases add no action lock.

Definitions use `key=value` and whole-line `#` comments. All fields are required;
unknown, duplicate, missing and invalid values fail initialization. Character
names are 1-23 printable ASCII bytes and atlas paths stay under `assets/`.
`content-schema.json` is generated from the C field list in `tuning.h` and
supplies the editor's ranges, move groups and cross-field constraints.

Characters now use `schema_version=11`; stages remain at 1. Migrate v10 by adding
`punch_sound_percent`, `kick_sound_percent`, `block_sound_percent` and
`miss_sound_percent` (0–100), then setting the version to 11. Zero preserves
silent playback; Arthur defaults to 70/80/55/35 respectively. Migrate v9 by adding
`hit_reaction_style=1`, `hit_impact_ticks=2`, `hit_recover_ticks=2`, selecting the
28-cell atlas and setting the version to 10. Style 0 retains the borrowed poses;
1 is restrained and 2 exaggerated. Migrate v8 by adding
`hitstop_ticks`, `blockstop_ticks` and `recoil_ticks` for each of the six move
prefixes, then setting the version to 9. Zero for all three preserves the old
unfrozen, instantaneous knockback. Migrate v7 by adding
`push_off_ticks`, `stop_plant_ticks`, `stop_sink_ticks`, `stop_rise_ticks` and
setting the version to 8. Zero disables each transition hold; the walk still
uses travel rather than elapsed time. Migrate v6 by adding
`followthrough_ticks` for each of the six move prefixes (zero preserves the old
pose timing) and setting the version to 7. Migrate v5 by first adding
the full crouching move definitions, seven missing power/geometry fields for
each air move, and the three block fields, then select the 22-cell atlas.
Older versions also require walk durations, fall gravity, jump buffering and
the kick/kneel layout introduced in versions 2-4. Use Arthur's complete current
definition as a reference. No dashboard or network connection is needed to play.

## Contact feedback

All six moves share the same native/browser contact response. A hit applies
health/stun once, then holds both fighters for `hitstop_ticks` extra updates;
guarded contact uses `blockstop_ticks` and a miss never freezes. Position,
velocity, gravity, animation, attack, stun and round timers all stop. Fresh input
edges are collected during the freeze and offered once when play resumes; normal
action locks still apply. This is not an attack buffer through all of recovery.
Simultaneous hits use the larger freeze, preserving trades; reset clears it.

`knockback_px` is still total travel, scaled by the recipient's weight and guard.
`recoil_ticks` spreads that distance over a fast-starting quadratic ease-out,
using integer eighth-pixel arithmetic and integer sprite draws. Zero is immediate.
Duration is capped at `stun - 1`, so displacement finishes before control returns.
Walls consume blocked travel without storing a later burst. Air reactions retain
gravity outside hit-stop. Grounded hits now have two authored three-pose studies:
restrained and exaggerated, selected by the recipient's `hit_reaction_style`.
Impact holds throughout hit-stop and then for `hit_impact_ticks` stun updates.
Recoil fills the middle; recover uses the final `hit_recover_ticks`. Drawing
holds are capped to fit the existing hitstun, reserving one middle frame and one
recovery frame when stun is at least three updates. Shorter stuns may truncate
the sequence. This never extends stun or changes knockback. Style 0 retains the
earlier wide-contact/low/rise study. Guard, crouch and air keep their existing
poses. Every frame uses the same 96x96 native cell with integer drawing.

Arthur's standing punch starts with 3 hit-stop frames (1 on block), 8 px of recoil
over 6 frames, and 8 hitstun frames. Hit-stop adds real time equally to attacker
and defender; active-frame counts and on-block differences above exclude it.

## Animation workbench

Build the local preview with `wsl make animation-workbench NODE=node.exe`, then
open `/animation-workbench.html?game=circuit-clash` in the dashboard. The game
tools and Character balance page both link to it. This development module is
separate from the public player and is not installed on the Pi.

The initial study holds idle for 45 frames, walks forward for 18, releases
movement for 12, presses punch once, then returns to idle for 45. The sequence
allows the longer A/B attack, hit-stop and defender stun before the final idle hold. Sequence lengths are
editable; both takes always receive identical inputs. Solo movement isolates
one fighter with real wall limits; the other modes include opponent collision
and combat reactions.

- Each A/B preview now contains an attacker and an opponent using that take's
  character settings. **Takes the hit**, **Blocks** and **Solo movement** select
  the setup; the shared starting gap is in pixels. **Try a miss** uses a 120 px
  gap. **Jump to contact** seeks to B's first hit or block event without guessing
  a frame. Gap and scenario are shared preview settings, not saved character data.
- Separate P1/P2 motion and pose tracks plus a contact/hit-stop track share one
  time ruler. Readouts show health, stun, recoil progression and freeze remaining.
  The contact frame is followed by the configured number of extra frozen samples.
- Punch and kick contact controls tune hit-stop, block hit-stop, knockback distance,
  recoil duration, hitstun and blockstun. The Hit reaction artwork group compares
  borrowed, restrained and exaggerated drawings with editable impact/recovery
  holds, independently of combat timings. Pre-v10 takes retain borrowed poses.
  Every numeric character field is retained
  in named takes; the balance editor exposes the equivalent fields for all moves.
- B is the working draft: ground speed, acceleration/braking, push-off and
  plant/sink/rise frames, punch phases, follow-through, and each idle/walk
  drawing's hold can be changed immediately. The motion timeline distinguishes
  push-off, walk, plant/brake, sink and rise from the actual drawing names.
- A starts from the character loaded from disk. Compare side by side, or choose
  a named take as A. Saving B does not replace A during that session.
- Choose Punch or Kick for the shared sequence. Enable Sound with a click and
  choose Listen to A or B; only that take is audible. Combat sound levels are
  stored with the character and named takes. Older takes inherit these new
  fields from the loaded character. Sound events have their own timeline row.
  Playback runs cues once on their recorded frames, at normal pitch even in slow
  motion. Rebuild, scrub, frame step and paused previews are silent. Switching
  takes, pausing, or leaving the tab stops active sources; returning stays paused.
- Pause, single-frame step, scrub or slow playback to 1/2, 1/4 or 1/10 speed.
  The input, motion-phase and sprite timelines share the same frame cursor.
- Onion skins show samples two frames before/after the cursor, where available.
  Ground/anchor guides expose foot sliding; hitboxes distinguish active frames
  from visual follow-through. Positions and velocities are reported in pixels.
- Live controls record the same arrows and N/M input into both takes. The
  on-screen buttons support touch and multiple simultaneous inputs. Scrubbing
  replays the recording; Restart clears it. Recording pauses at 600 frames.
- Named takes are stored in this browser, scoped to game, character and schema
  version (up to 20). Keep a take before discarding or reloading an unsaved draft.
  v7/v8 takes remain available in v9: their values are retained and missing
  visual/contact fields are inherited from the current character when loaded.
  They use the current simulation, not a recording of an older engine.
- Only **Save character locally** writes character data, using the same
  validation and stale-write checks as the balance editor. Reload the game to
  use saved settings; deploying remains separate.

`tools/circuit-workbench.c` compiles the actual game simulation and pose selector
into a small development WASM module. It captures the game's own sprite draw
rectangle, source cell and facing. The dashboard displays those existing atlas
pixels at 1:1 inside the native viewport; CSS presentation uses integer physical
pixel scales. Movement and pose selection are not duplicated in JavaScript.
Each A/B instance has isolated simulation state. Deterministic reset/replay
makes this useful for timing work; it is not a claim of platform-wide replay
determinism or an implementation of a different character renderer.

Verify with `node tools/animation-workbench-browser.cjs`. Native adapter checks
also run under `make test`.

## Combat sound pipeline

`python tools/build-circuit-sounds.py` builds four original synthetic effects
using only Python's standard library. `--output <directory>` supports clean
regeneration; `tests/circuit_sounds.py` byte-compares it with the shipped WAVs
and manifest, and checks format, headroom and faded endings. Sources are the
oscillator/noise recipes in that single generator. Runtime assets and the
machine-readable cue IDs, sizes and hashes live in `assets/sounds/`.

Each is mono 24 kHz PCM16, 75–135 ms long, with peak amplitude capped at 21000.
Punch has a quick pop, kick a lower thump, block a short clack, and miss a soft
noise swish. There are no external recordings or runtime synthesis costs.
Game init acquires four SOUND handles, and shutdown releases them. Missing
sound or unavailable audio never prevents play. Both native and browser hosts
use ABI 17 per-play volume, so a full host/module rebuild is required.

The shared simulation emits punch/kick or block exactly on contact, for standing,
crouching and airborne attacks. A miss emits only on the final active frame if
there was no contact; interrupted wind-ups stay silent. Hit-stop never repeats
an event. Audio continues while the animation freezes. Trades preserve both
original attack types. Block level belongs to the attacking character, like the
move's contact tuning. These four cue levels apply across all six move variants.

## Native artwork pipeline

Animation stays short and sharp: held poses with quick transitions, following
the rhythm of the original Gorillaz *Clint Eastwood* video. The visible neutral
Arthur is 64 pixels tall. All source and destination cells are exactly 96x96,
with anchor (48,80), transparent gutters and grounded feet at row 79. Airborne
and lifted feet have explicit per-frame rows in the manifest. No runtime
scaling, interpolation or procedural redrawing is used.

The revised ground punch has a small shoulder drive; the kick has a pronounced
backward lean. `kick-proportioned-v4.png` ends at cell x88, between the earlier
long/short variants. Air punch/kick tuck the supporting legs. Crouching punch
and sweep stay low. Block poses close both arms in front of the face. White eye
glints and the approved character palette are preserved at the native grid.

One production command, using Python with Pillow:

```sh
python tools/build-circuit-art.py
```

It reads `art/clips.json`, copies the approved PNG cells into a 1536x288 RGBA
PAM atlas, and writes `art/manifest.json`, `animation_layout.h` and the tuning
schema. `--output <directory>` supports temporary, byte-compared regeneration.
The 16-column atlas keeps indices 0-15 in their original order: idle, walk,
punch, jump, kick, kneel. Row two holds air punch/kick, crouching punch/kick
and standing/crouching block at indices 16-21; unused cells are transparent.
Air/low attacks use jump/kneel guard drawings during startup and recovery,
and their distinct strike drawing during active frames plus configured visual
followthrough. Followthrough is part of recovery and cannot hit.

The exporter never regenerates AI art, resizes sprites or changes their palette.
Reviewed native source sheets and generation prompts live in `art/arthur/`.
The hit-reaction import is part of the same build tool. Generated sources are
retained in `output/arthur-hit-v1/source/` (local, not needed for ordinary builds).
To re-import them for review, with Pillow, NumPy and SciPy installed:

```sh
python tools/build-circuit-art.py --import-hit-sources output/arthur-hit-v1/source --output output/arthur-hit-v1/review
```

`art/arthur/hit-reduction.json` records the established sampling grid and foot
registration. The importer translates source frames to that shared anchor,
reduces once into the approved palette and preserves native lower-leg pixels
from row 68. The torso, arms, expression and upper legs are generated artwork;
no runtime resampling or extra body bob is applied. Review both 1x and enlarged
sheets before replacing the named native sources and rebuilding normally.
Prompts are in `art/arthur/hit-generation-prompts.json`. The two candidate sheets
are retained as visual references; tests compare the atlas to those exact pixels
and separately protect the planted feet. Choosing a style changes character data,
not the atlas. The existing 22 frames are byte-for-byte unchanged.

High-resolution sources and the established grid/palette reduction experiments
live under ignored `output/`. Intentional art changes require reviewing the
native result and updating the source and manifest, not manually patching PAMs.

## Validation

```sh
wsl make test NODE=node.exe
wsl make web NODE=node.exe
node tools/circuit-clash-browser.cjs http://127.0.0.1:3030/play/
node tools/character-balance-browser.cjs
```

Portable tests cover input ownership, guard chords/recovery, all six attack
windows, crouching collision height, air movement/landing, trades, damage,
weight, per-character tuning and 1:1 sprite draws. Asset tests compare runtime
pixels with reviewed PNGs, dimensions, gutters, baselines and semantic details.
Browser tests use real WASM, both facings and fractional desktop/mobile sizes.
The balance editor tests saving, validation and stale-write protection. Physical
Pi/controller verification remains a separate deployment step.

## Block and counter study

In the workbench, **Block & counter study** sets the shared sequence to idle
45 → step 18 → stop 12 → kick → recover, starting 72 px apart. Both fighters
use the selected take. The opponent guards, releases guard after actual blocked
contact, waits for stun/guard recovery and the configured **Counter delay**
(default 2 actionable frames), then presses punch once. It returns to guard
after the attempt. It does not move into range, cancel recovery, read future
inputs or retry a missed counter. Hit-stop freezes its wait counter too.
A hit interrupts a pending reply; missing the opponent never arms it.

P2's input track shows guard, wait and punch. **Jump to counter** seeks to the
reply's contact. The summary distinguishes a hit during attack recovery, a hit
after recovery, a guarded reply and a miss. Recovery-hit flags come from the
shared collision update, after timers advance, so a fighter recovering on the
same update is not falsely labelled as punished. The sequence reserves time
for the reply and its hit-stop/recovery before returning to idle.

Arthur's existing combat tuning is retained. With the standard study and a
2-frame response, the kick blocks at sample 82, the reply starts at 94 and
connects at 97 during the kick's recovery. At gap 78 the reply misses after
block pushback. A punch instead blocks at 79 and receives the counter at 90,
when it has recovered and can guard if both attack buttons are held. These
are measured simulation frames, not an assumed frame-advantage formula.
Guard release and blocked knockback are editable alongside both moves' timings.

On Pi and browser, join P1 then press **Start** for practice. The dummy now
starts in **COUNTER** mode, using the same controller and a two-frame delay.
Hold **Down + Start** to cycle COUNTER → DUMMY (takes hits) → BLOCK → COUNTER;
each mode change resets the round. **Start** alone resets without changing mode.
The P2 heading identifies the mode. Move into range yourself and try punching,
kicking, retreating or holding both attack buttons to guard after an attack.
This is a training opponent, not a general fighting AI. Normal two-player
matches still receive only their assigned physical input.


## Character move definitions and outcome studies

Character schema 12 keeps the existing flat, validated character files and adds
move definitions for the six shared input slots (primary/secondary while standing,
crouching or airborne). `moves.h` resolves each slot from that fighter's own
character data. The common simulation has no Arthur-specific attack branch.
The current slot set and 34-cell native atlas contract are still fixed; this is
not yet a combo, projectile, throw or arbitrary animation-graph system.

Each move independently controls:

- Availability (`*_enabled`) and startup/strike/recovery atlas frame indices.
- Existing timing, damage, hitbox, hit-stop, opponent stun and weighted knockback.
- On block: attacker self-damage, backwards rebound distance and stagger frames.
- On hit, block or miss: landing recovery, plus extra recovery on a miss.

These properties let characters share the same controls but have different
strengths, costs and drawings. Disabling a slot ignores its attack press. Frames
refer to that character's atlas at native size; character assets still follow the
existing manifest/layout contract. Adding a new shared effect later should add
an explicit definition and tests rather than branch on a character name.

Arthur's first risky move is the jump kick:

| Result | Defender | Attacker |
| --- | --- | --- |
| Hit | 32 damage, existing recoil and 12-frame hitstun | 4-frame landing recovery |
| Blocked | No damage, 8-frame blockstun | 8 self-damage, 12 px backwards rebound over 12 frames, 14-frame stagger, 12-frame landing recovery |
| Miss | Unaffected | 6 extra recovery frames, 14-frame landing recovery |

Stagger and landing timers can overlap; they are not added together. Hit-stop
freezes timers and recoil. Rebound is an authored distance (not weight-scaled).
Block self-damage can knock the attacker down and awards the defender a point
through the ordinary match rules. Both contacts are resolved from a snapshot,
so trades remain fair; a simultaneous incoming strike owns its hit reaction.

Every attack resolves once: hit, blocked, miss, or interrupted. A miss is decided
on the last active frame, or on touchdown if it cancels an unresolved aerial
attack. An interruption is reported separately and makes no miss sound. Aerial
landing debt survives an expired/interrupted attack until touchdown; another
air attack cannot erase an earlier penalty. If several moves occur in one jump,
the largest outstanding landing penalty applies. `air_attack_landing_ticks`
remains a minimum when touching down during an aerial attack; ordinary jumps
still use `landing_ticks`. Resetting a round clears all outcome/landing state.

In the animation workbench, use **Jump kick study → Hit / Blocked / Miss**.
These presets replay normal input: idle 30, step 18, stop 8, jump, attack three
frames later. Hit/block use gap 78; miss uses gap 120. The opponent is stationary;
no pose, collision, damage or result is forced by the study. Changing jump delay,
movement or move timings can therefore change the actual outcome.

With saved Arthur values, in both facings:

| Study | Outcome frame | Touchdown | Ready again |
| --- | --- | --- | --- |
| Hit | 65 | 83 | 87 |
| Blocked | 65 | 82 | 94 |
| Miss | 68 | 80 | 94 |

The **Selected move** controls expose its drawings and outcome properties.
The summary reports damage to each fighter, resolution, landing penalty and
recovery; dedicated outcome and landing tracks support frame scrubbing. A/B
runs use identical inputs and isolated simulations. Named takes keep the new
fields, and pre-12 takes inherit missing fields from the current character.
The character balance editor also exposes these fields under each move.
Saving remains explicit and local; Pi/public builds require deployment.

Validation includes native hit/block/miss studies in both facings, independent
character definitions and disabled slots, blocked self-KO, late/early touchdown,
exact freeze/event semantics, plus real WASM presets, A/B edits, saved takes and
fractional desktop/mobile preview checks.


## Match-ending animations (character schema 13)

The final match winner salutes, bows once, then holds the salute. The loser
kneels and loops an inhale, sob and eye wipe with visible tears. Both keep their
feet planted. Ordinary knockdowns retain the brief kneeling recovery, and a
double KO does not trigger a victory animation. The final hit and any airborne
landing finish before either fighter enters a result pose. Rendering does not
advance the animation; pausing/disconnecting freezes its simulation clock.

All holds are per-character frames, nominally 60 Hz:

| Setting | Arthur |
| --- | --- |
| Minimum delay after the finishing hit | 24 |
| Salute / lower / bow hold / rise | 12 / 6 / 24 / 8 |
| Cry inhale / sob / wipe (loop) | 12 / 8 / 14 |

`victory_first_frame` and `defeat_first_frame` select the first of each three-pose
strip in that character's atlas. Defaults are 28 and 31. The layout still uses
96x96 cells drawn 1:1; Arthur is 64 pixels tall standing. The atlas now has 34
occupied cells in three 16-column rows, with unused cells transparent. All
previous 28 cells retain their approved pixels. Schema 13 requires the ten new
result fields; older workbench takes inherit them from the current character.

Use **Match ending - bow & cry** in the workbench, or open
`/animation-workbench.html?game=circuit-clash&study=match-ending`.
This is an explicitly staged final-result preview, using the game's own result
clock and drawings. A/B takes, scrubbing, mirroring and saving work normally.
The matching controls expose result timings; choosing a combat study returns to
normal input-driven combat. Nothing is deployed when saving a local character.

The generated bow and crying sources were reduced once offline, into the
approved palette plus two cyan tear colours, using the established build tool
(Pillow and NumPy):

```sh
python tools/build-circuit-art.py --import-result-sources output/arthur-results-v1/source --output output/arthur-results-v1/review
python tools/build-circuit-art.py
```

`art/arthur/result-generation-prompts.json` retains the image-generator prompts,
reference paths and generated-source hashes. `result-reduction.json` specifies
the native heights and registration. The importer aligns the feet and preserves
the first generated pose's lower legs across each strip from row 68. Reviewed
native sheets are `bow-v1.png` and `cry-v1.png`; they are the reproducible build
inputs, so ordinary builds do not need the locally retained generated originals.
The atlas tests compare every authored cell byte-for-byte, including the crying
strip crossing a row boundary, and protect feet, tears and distinct silhouettes.
