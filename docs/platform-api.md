# Platform API 20

`include/chirky.h` defines the shared native/browser contract. Both host and
game report `CHIRKY_ABI_VERSION == 20`. Native games export
`chirky_game_entry()` from a shared library; browser builds link the same game
entry point into a WASM side module loaded by the persistent Emscripten host.
`src/runtime.c` owns the same lifecycle on both platforms; `src/console.c` owns
menus, pause and input setup outside the game ABI.

A game that draws its own picture with OpenGL ES uses the
[GPU service](#gpu-service-abi-19), on both hosts, with the host's own
context.

That is the only way to the screen. No game has a context, a surface or a
canvas of its own, and no host shows frames a game made somewhere else.

## Game callbacks

The game returns a `struct chirky_game_api` with `init(host, config_path)`,
`shutdown()`, `update(input)`, and `render()`. The host calls these on its main
thread. `init` returns success or failure; `shutdown` releases game allocations
and asset references, including partial initialization. Games must make
shutdown safe to repeat. Browser side modules can remain compiled in memory, so
`init` must explicitly reset game state on every launch. Shutdown must not enqueue new sound playback.

One `update` is one sixtieth of a second of game time on every host, whatever
the picture costs. The browser host steps a 60 Hz clock; the Pi host counts
display refreshes, and its display is 60 Hz. When a frame misses a refresh the
host calls `update` once for each refresh that passed before the next
`render`, up to six, so a slow frame costs smoothness and never speed. A
button's `button_pressed` edge is true in the first of those updates only. Do
not count on one `render` for each `update`, and keep nothing in `render` that
changes game state.

`struct chirky_host_api` supplies an opaque `context`, viewport dimensions,
rectangle/text drawing, button labels, an optional profiling callback, and the
asset operations below. Pass `context` back unchanged. Coordinates use the
logical playable viewport; the host applies its physical offset and clipping.
Games consume logical buttons and button edges from `struct chirky_input`.
Raw keyboard and controller-device state belongs to the platform host and is
not exposed through the portable ABI.

## Rendering contract

`screen_width` and `screen_height` describe the logical playable viewport, not
necessarily the physical display mode. The native host subtracts the calibrated
CRT-safe margins from 320x240 and translates all game drawing into that region:
288x216 by default, and a different size on each calibrated television (298x222
and 294x220 are real examples). A browser has no overscan, so the browser host
gives the whole 320x240 framebuffer with no margin. A game must never add a
safe-area border or display offset itself, and must lay out in whole pixels
from the size it is given rather than assume one: the same build runs at every
size from 256x192 to 320x240.

Drawing uses integer logical pixels with `(0, 0)` at the bottom left. Rectangles
cover the half-open area `[x, x + width)` by `[y, y + height)`. The host clips
destination geometry to the logical viewport while preserving the original
sprite mapping, then applies the physical safe-area translation. Games may use
their own top-left world convention, but must perform that conversion before
calling the host, as Bramble Hollow and Rosey Chop do.

Decoded images are top-down RGBA8. A sprite source rectangle therefore uses a
top-left `(sx, sy)` with positive `sw` and `sh`; its destination `(x, y)` uses the
bottom-left logical convention. Invalid or out-of-bounds source rectangles,
non-positive dimensions, zero alpha, failed assets, and fully clipped draws are
no-ops. Tint and alpha are applied during drawing, and `flip_x` mirrors the
source horizontally without changing its destination bounds.

The host supports nearest-neighbour scaling when destination and source sizes
differ. That capability is for intentional scaling; it is not an automatic
pixel-art cleanup step, and it is not how a picture is fitted to the viewport.
Full-picture art such as a title illustration is authored for the whole 320x240
frame and drawn one texel to a pixel, centred, so that a smaller viewport shows
its middle (`splash_draw` in `include/splash_art.h` does this for any picture up
to 320x240, leaving the border round one that is smaller than the viewport). For native pixel sprites,
use `width == sw` and `height == sh`; reduce source artwork once offline, keep
transparent gutters inside fixed atlas cells, and draw each complete cell at
its native size. Fractional ratios such as reducing a large generated character
to a small destination distribute source texels unevenly even with nearest
sampling and can make lines, wheels, and animation alignment appear malformed.

The browser enlarges the completed 320x240 framebuffer at integer multiples
where space permits. The optional CRT shader runs after game and console
drawing. Disabling it restores nearest-neighbour presentation. Neither mode
changes game coordinates. Native CRT calibration likewise changes only
the position and dimensions of the logical viewport, never individual sprites.

`draw_text` uses the built-in 5x7 font. `x` is its left edge and `y` identifies
the bottom-left coordinate of the glyphs' top pixel row; the remaining rows
descend in logical coordinates. Each character advances by `6 * scale` and each
set font pixel occupies `scale` square logical pixels. Both text renderers also
support the UTF-8 direction arrows `← → ↑ ↓`, each occupying one glyph cell.
Use `text_encoding.h` for glyph counts and clipping without splitting a symbol.
Use `button_label` when
showing controls: it resolves the logical action to the mapped physical control
on the most recently used device. Query it during rendering so remapping and
device changes are reflected immediately. Examples are `B` / `SELECT` on the
configured SNES/Pico, `N` / `ESC` on the default keyboard, and `A` / `MENU` on
touch. Unknown controls use button/axis identifiers, and missing bindings return
`UNBOUND`. With nonzero capacity the callback writes a NUL-terminated label.
`include/input_labels.h` also groups direction labels without assuming arrow keys.
Labels are presentation only; logical enums and combined button semantics stay
unchanged. Controller legends belong to host profiles, never game code.

## Asset operations

`chirky_asset` is a 32-bit opaque handle. Zero is invalid. Paths are exact cache
keys together with asset type; equivalent spellings are not normalized.
Relative paths resolve from the repository root in the normal host setup.

| Host callback | Behavior |
| --- | --- |
| `asset_request(context, path, type)` | Acquires a caller reference and returns a handle, or zero when the request cannot be accepted. An accepted request can still fail to load. |
| `image_create(context, width, height, rgba, size)` | Copies a load-time RGBA8 image into a READY immutable handle. Zero on invalid input or exhaustion; release normally. |
| `asset_status(context, handle)` | Returns `CHIRKY_ASSET_LOADING`, `CHIRKY_ASSET_READY`, or `CHIRKY_ASSET_FAILED`. Invalid/stale handles report failed. |
| `asset_data(context, handle)` | Returns an immutable borrowed `struct chirky_asset_view`; the view is empty unless ready. |
| `asset_release(context, handle)` | Releases one caller reference. Balance each successful request, even when multiple requests return the same handle. |
| `draw_sprite(context, image, x, y, width, height, sx, sy, sw, sh, r, g, b, a, flip_x)` | Draws an IMAGE source rectangle with tint, alpha, horizontal flip, scaling, and viewport clipping. An unready image is skipped. |
| `draw_sprite_projected(context, image, x, y, scale, sx, sy, sw, sh, r, g, b, a, flip_x)` | Draws with rounded camera-projected texel edges; retains fractional camera coordinates until sampling. |
| `sound_play(context, sound)` | Plays a preloaded SOUND handle. There is no device/path argument or playback-completion result. Unavailable sound may be skipped. |
| `sound_play_volume(context, sound, volume_percent)` | Optional ABI 17 per-play linear gain: 0 skips playback, 100 is unity, values above 100 clamp. Same preload, lifetime, duplicate suppression and voice limits as `sound_play`. |
| `sound_play_samples(context, samples, frames, rate, volume_percent)` | Optional ABI 20. Plays mono PCM16 the game made itself; the host copies it. Returns a voice, or 0. See [Sound a game makes](#sound-a-game-makes-abi-20). |
| `sound_stop(context, voice)` | Optional ABI 20. Ends a voice from `sound_play_samples`, faded over 5 ms. |
| `ui_text(context, font, x, baseline, text, colour)` | Optional ABI 18. Draws UTF-8 text in the proportional anti-aliased interface font and returns the pen's x after it. `colour.a == 0` only measures. |
| `ui_panel(context, panel)` | Optional ABI 18. Draws a rounded panel with an optional ring and drop shadow. |
| `ui_button_cap(context, action, x, y, colour)` | Optional ABI 18. Draws the cap of a logical button as it looks on the device in use (a yellow B on an SNES pad, a key on a keyboard), printed with its current label, and returns its width. `colour` is the cap's colour on a controller the console does not know. `colour.a == 0` only measures. |

The asset view contains `const void *data`, byte count `size`, and unsigned
`width`, `height`, `rate`, and `channels` metadata:

| Type | Data and metadata |
| --- | --- |
| `CHIRKY_ASSET_BLOB` | Original bytes plus an extra NUL terminator; `size` excludes that terminator. Used for config, level, sprite, and robot-model parsers. |
| `CHIRKY_ASSET_IMAGE` | Decoded top-down RGBA8 pixels, with `width` and `height`. The decoder reads opaque P6 PPM and RGBA P7 PAM. |
| `CHIRKY_ASSET_SOUND` | Decoded native-endian signed PCM16, interleaved, with `rate` and `channels`; `size` is bytes, not frames. The current decoder accepts uncompressed PCM WAV with 8- or 16-bit samples. Native playback supports mono/stereo. |

Retain a caller reference while reading a borrowed view. Do not modify or free
its data. Store clear invalidates all handles and views, regardless of their
reference counts. Handles encode a generation so a released slot cannot silently
become a different asset under its old handle.

`asset_store_retain` is an internal host/store operation for acquiring another
reference, including native sound pins. It is not a game-facing callback.

## Local persistent records

ABI 13 adds optional `save_read(context, game, key, data, capacity)` and
`save_write(context, game, key, data, size)` callbacks. Games own versioned
record formats and check whether the callbacks exist. Game and key identifiers
contain only letters, digits, hyphens or underscores, up to 95 bytes each.
Records contain 1 to 65,536 bytes. Reads return the byte count, or zero for a
missing, invalid, unavailable or oversized record. Writes return success/failure
and replace a record atomically; games must handle failure explicitly.

Linux stores `saves/<game>/<key>` with a flushed temporary file and rename.
The browser stores the same bytes under `chirky.save.v1.<game>.<key>` in
localStorage. Phosphor Run uses this for per-level high scores. These records
are local to the installation or browser origin, with no player authentication,
cloud synchronization or global ranking. Game/key names organize trusted game
records; they are not a sandbox for third-party executable game modules.

## World director transport

Introduced in ABI 11, the optional, eventually-consistent transport supplies bounded external
world direction. Games call `director_connect` with an HTTP base URL, game id,
and world id. A successful return means the host accepted the configuration,
not that the service is currently online. The native host performs network I/O
on a background thread; the browser host uses asynchronous `fetch`. Neither may
block a game update or render call.

`director_event` queues one bounded UTF-8 JSON object. It returns false when the
transport is unavailable or its queue is full; games must remain playable and
may keep a local diagnostic log. The host adds a per-process session and
monotonic sequence number. `/v1/sync` acknowledges those numbers so retries are
idempotent.

`director_state` copies an opaque NUL-terminated UTF-8 state document only when
the host has a complete revision newer than `after_revision`. It returns the
byte count excluding the terminator and writes the matching revision. Zero means
there is no newer state. Games validate the document and retain their previous
state if parsing fails.

The host owns HTTP, retries, queue bounds, and service lifecycle. The standalone
director owns persistence and model credentials. Games never call a model API
or contain an API key. Loss of either the network or director must not stop the
deterministic simulation.

## Native loading phases

1. The main thread unloads the previous game and starts prefetch for the selected
   game's directory. The host draws a loading screen while it polls readiness.
2. One asset-store pthread traverses the directory, reads files, and decodes PPM
   and WAV data. It never calls game code or accesses game state, GL, or ALSA.
3. Once prefetch completes, the main thread loads the game module and calls
   `init`. Game-specific config, level, sprite, and robot parsing still happens
   here, using cached BLOB bytes. Phosphor Run parses all campaign levels during
   init and reuses its level buffers during play.
4. After successful game init, the host reads cached `sound_device` configuration
   and starts or reuses the native mixer. Startup returns after creating the
   worker, without waiting for ALSA setup. The host polls STARTING/READY/FAILED
   status and logs worker setup wall/CPU time separately. A failed mixer is
   retried on the next game activation.
5. IMAGE textures are uploaded lazily on their first draw, on the main thread
   with its current GL context. Decoding completion does not mean a texture has
   already been uploaded. Subsequent draws reuse the host's texture cache.

Prefetch covers `.conf`, `.txt`, `.sprite`, `.robot`, `.ppm`, `.pam`, and `.wav` regular
files below the game directory. Every selected file has a BLOB entry; PPM/PAM
and WAV also have decoded entries. Prefetch retains ownership until store clear,
independently of game references. Symlinks are not traversed. The store has 1024
slots and a 64 MiB payload budget, including in-flight allocations. Traversal or
BLOB failures fail the bundle; a decoded IMAGE/SOUND failure can leave its BLOB
available and does not by itself fail the bundle.

`include/asset_file.h` adapts existing `FILE *` parsers through
`chirky_file_open` and `chirky_file_close`. With asset callbacks, it requests a
BLOB and opens a read-only `fmemopen` stream only if that handle is already
ready. It does not wait for a pending native request. Close the stream before
releasing its handle. Without an asset API, the helper uses ordinary `fopen`.
Consequently, init-time parser paths must match prefetched paths exactly;
out-of-directory paths or alternate spellings need preparation before init.

## Per-play sound level (ABI 17)

Circuit Clash uses `sound_play_volume` for character-configured punch, kick,
block and miss levels. Both hosts implement it; the original `sound_play`
remains a unity-gain wrapper. Gain is linear amplitude, not decibels. A silent
play does not enqueue, pin an asset or consume a voice. An already playing
sample is not restarted or changed by another request, even at a different level.
The native mixer scales each interpolated voice before mixing; the browser uses
a per-source GainNode. Neither path edits the cached sample. Hosts without the
optional callback leave these cues silent. Audio may be unavailable without
preventing gameplay. Rebuild the host and every game module together for ABI 20.

## Interface service (ABI 18)

`ui_text`, `ui_panel` and `ui_button_cap` give every game a proportional,
anti-aliased font in two faces (line heights 12 and 13), rounded panels and
button caps, drawn one atlas texel per framebuffer pixel. Coordinates are
logical pixels from the bottom left; text is placed by its baseline, panels
and caps by their bottom-left corner. The host clips and offsets them like
every other draw. Games normally include `include/chirky_ui.h`, which adds
measuring, centring, wrapping, cards and rows of button hints as inline
helpers, and test `chirky_ui_available(api)` once in `init`.

```c
#include "chirky_ui.h"
static const struct chirky_ui_colour cream={255,248,228,255},ink={80,53,35,255},
    white={255,255,255,255},teal={40,120,106,255};
chirky_ui_card(api,44,70,200,76,cream,white);
chirky_ui_text_centred(api,CHIRKY_UI_FONT_BOLD,144,128,"Paused",ink);
const struct chirky_ui_hint hints[]={
    {CHIRKY_BUTTON_PRIMARY,"Continue",teal},{CHIRKY_BUTTON_SECONDARY,"Quit",teal}};
chirky_ui_hints(api,144,78,hints,2,ink);
```

Both hosts draw through the same portable layout (`src/ui.h`) and texture
owner (`src/ui_gpu.h`), so they emit the same quads from the same generated
atlas (`src/ui_atlas.h`). The atlas persists across game switches. Rosey Chop's
title and result screens are the first consumer. `draw_text` and its 5x7 font
are unchanged. The full contract, the atlas build command and its manifest,
and the tests are in [`ui-service.md`](ui-service.md). Rebuild the host and
every game module together for ABI 20.

## GPU service (ABI 19)

A game whose picture the rectangle, sprite and mesh calls cannot make draws
with OpenGL ES itself, in the host's context, inside `render()`. There is one
context, one renderer and one presentation on each host; the game creates
neither a context nor a surface and never copies a frame.

```c
#include "chirky_gpu.h"

struct chirky_gpu_frame frame;
if (host->gpu_begin(host->context, &frame)) {
    glBindFramebuffer(GL_FRAMEBUFFER, frame.framebuffer);
    glViewport(0, 0, frame.width, frame.height);
    /* draw inside frame.x, frame.y, frame.picture_width, frame.picture_height */
    host->gpu_end(host->context);
}
```

| Field | Meaning |
|---|---|
| `framebuffer` | The framebuffer the host presents. Bind it to draw to the screen. It may change between frames when CRT presentation changes. |
| `width`, `height` | Its size in pixels; the only viewport allowed on it. |
| `x`, `y` | Bottom-left corner of the game's picture inside it, in GL window coordinates. |
| `picture_width`, `picture_height` | The picture's size: `screen_width` by `screen_height`. |

`gpu_begin` first draws everything the game has queued through the host's
calls, so host drawing before it lies under the game's and host drawing after
`gpu_end` lies over it: the interface service, button caps and the console's
pause menu all work over a game's own picture. The pair may be used more than
once in a `render()`. `gpu_begin` returns false outside `render()` and on a
host with no GPU; both callbacks are NULL on a host without the service
(`chirky_gpu_available`), and such a host does not list the game.

The rules, which `include/chirky_gpu.h` states in full:

- **State.** After `gpu_begin` all GL state is undefined, so set what a draw
  depends on. The game may leave any state behind; `gpu_end` restores what the
  host uses. The error flag is shared: read it before the first call whose
  error matters.
- **One viewport on the screen target.** `glViewport(0, 0, width, height)` is
  the only viewport a game may set while `framebuffer` is bound. Place the
  picture with vertex positions or a scissor. On the Pi's GPU a second
  viewport in one frame corrupts clipped geometry for every later program
  until the console restarts. A target of the game's own may have any viewport.
- **Stay inside the picture.** The area outside it is the CRT border and is
  the host's.
- **Objects.** Create programs, buffers, textures and targets in `init` or
  `render`, and delete every one in `shutdown`. The context outlives the game.
- **Thread.** GL calls are made on the thread that calls `render()`, and only
  between `gpu_begin` and `gpu_end` (or in `init` and `shutdown`).
- **Version.** The Pi host gives OpenGL ES 2.0 with the extensions its driver
  lists; the browser host gives WebGL 2. Write to ES 2.0 and test for anything
  more.

**Presentation on the Pi.** A game's own picture can take the GPU a whole
refresh, and now and then longer. For a `gpu=1` game the Pi host therefore
presents two frames ahead: it draws a frame, keeps it, and only then waits for
the refresh that shows the frame from two draws before, so the GPU always has
the next frame's work queued behind the one it is drawing. Measured on a
Pi 3 B+:

- GPU Check's steady load holds 60 frames a second with about 15.6 ms of GPU
  work in a frame, where the ordinary loop shows 30, and degrades smoothly
  beyond that (47.8 against 30 at about 21 ms). One frame ahead does as well
  here.
- Buttonbrook's load varies from frame to frame around a refresh. Its scripted
  lap shows 58.2 frames a second two ahead and 54.9 one ahead, and its still
  view a steady 60.0 against 58.1.

The cost is two more refreshes between a button and the picture than the
ordinary loop, which games that draw through the host's calls keep. The
browser host has one loop for every game.

Declare `gpu=1` in `game.conf`. The catalog carries it as `gpu: true`; the
scripted-play host, which has no GPU, leaves such a game out, and it has no
scripted scenarios. The Pi build's GL headers are a Pi's own, from its
`libgles-dev` package, which provisioning installs (`provision/provision-pi.sh`)
and `tools/setup.sh` copies to the developer's machine.

GPU Check (`games/gpu-check`, a diagnostic in the Settings menu) is the
reference consumer and the service's test: it draws into a target of its own,
places that 1:1 in the picture with an outline exactly on the picture's edge,
hands the context back in a deliberately hostile state with an unread error,
and lets the host draw squares and interface text over the result. Up and
Down (or `load=` in its `game.conf`) add GPU work the frame has to wait for,
which is how the presentation above is measured: the host's log reports
frames, updates and missed refreshes every 300 frames.
`tests/texture_renderer.c` asserts the same reset pixel for pixel on both
hosts' GL. Rebuild the host and every game module together for ABI 20.

## Sound a game makes (ABI 20)

`sound_play` plays a file. A game whose sound is not a file, a tone it
synthesises or one line out of a long recording, hands the host the samples:

```c
unsigned voice = api->sound_play_samples(api->context, samples, frames, 22050, 80);
...
api->sound_stop(api->context, voice);
```

- Mono signed 16-bit samples at 8000 to 48000 frames a second, at most
  `CHIRKY_SOUND_SAMPLES_MAX` frames (40 seconds at 48 kHz), at
  `sound_play_volume`'s gain.
- The host copies the samples before it returns. The memory is the game's
  again at once: a buffer on the stack, or one reused for the next sound, is
  correct.
- Every call is a voice of its own. Two calls with the same samples sound
  twice, unlike `sound_play`, whose repeats of a playing file are ignored.
  The voices are the host's eight, shared with `sound_play`; a ninth replaces
  the oldest.
- The result names the voice for `sound_stop`, and is 0 when nothing will
  sound: no output, the player muted or paused in a browser, an argument out
  of range, or the host's queue full. A game does not need to treat 0 as a
  failure.
- `sound_stop` ends the voice within a few milliseconds, faded so that it
  does not click. An ended or unknown voice and 0 are ignored. Voice numbers
  are not reused while the game is loaded; every voice ends when it is
  unloaded.
- Both calls are optional as a pair: test both for NULL. Call them from
  `update()` or `render()`, not from a thread of the game's own.

Buttonbrook is the consumer: the tones a step asks for are made into one run
of samples and played as one voice, and a spoken line is a slice of its
`voices.pak` asset. The scripted-play host writes each call to `sounds.txt`
(`docs/scripted-play.md`).

## Native audio and unload

The host resolves SOUND handles and pins each distinct sound used for playback.
The mixer copies a PCM pointer and metadata into a bounded 32-command queue;
it does not own or copy a file's sample allocation. Samples from
`sound_play_samples` are the exception: the host copies them and the mixer
owns the copy (`audio_mixer_play_owned`), freeing it when its voice ends, is
cancelled or replaced, and at reset. `audio_mixer_play` uses try-lock
enqueue without allocation, file reads, or process creation. Busy/full queues
can drop requests. One persistent audio worker owns ALSA and up to eight voices,
replacing the oldest voice on overload. Repeats of an active sample are ignored,
not restarted or layered; distinct samples can still mix. Output is 48 kHz stereo with linear
resampling and PCM16 clipping. ALSA is loaded from `libasound.so.2` at runtime;
the default device is `plughw:0,0`. Audio startup failure leaves the game usable.
The bounded command queue also accepts sounds during startup; setup failure
discards those commands. During startup, reset clears the queue immediately
because the worker has not consumed sample pointers yet. After readiness,
reset remains a synchronous ownership barrier. Stop/device replacement still
joins the old worker; teardown is not an asynchronous operation.

On normal game unload, the host resets the mixer synchronously, then releases
its sound pins and calls game shutdown. It unloads the module, deletes cached
textures on the main thread, and clears the asset store. Reset discards queued,
active, and buffered audio and acknowledges that sample references are no
longer in use. Only then may sample storage be released. Host exit also stops
and joins the audio worker and destroys the asset store before graphics teardown.

Unloading the module also destroys its global objects, as leaving a program
would: a C++ game's static containers are freed then, not in `shutdown`. Every
module `make pi` builds is linked with `src/platform/linux/module_end.c`,
which is what makes that happen with the Pi toolchain. The host then gives
the freed memory back to the system (`malloc_trim`), so a large game does not
leave the launcher and the next game holding its memory.

`play_sound(context, device, path)` remains in the ABI for compatibility. When the native host has an asset store, this callback
requests the path as SOUND, forwards the handle to `sound_play`, and releases
the temporary caller reference. The playback pin keeps ready sample data alive
until mixer reset. This route uses the same persistent mixer and its configured
`sound_device`; the per-call device argument does not open another device.
Only the no-asset-store legacy/test path retains the `fork`/`aplay` fallback.

The compatibility route expects an already-ready, prefetched sound path. Its
temporary request/release does not keep an unprefetched asynchronous load alive:
if the sound is still loading, playback is skipped and the final release can
discard that request. Phosphor Run and Rosey Chop instead keep SOUND handles
requested during init and call `sound_play` directly for game actions, with a
compatibility fallback for hosts lacking that callback.

## Browser loading and playback

`web/player.js` fetches the asset manifest and selected game's files
asynchronously, then writes the downloaded bytes into Emscripten MEMFS. The
persistent console is initialized once through `web_init`; each game starts
through `web_load` after its downloads finish. The browser asset-store implementation
then performs prefetch, reads, and PPM/WAV decoding synchronously against MEMFS
on the browser main thread. There is no browser asset worker. Game init/parsing
and WebGL texture uploads also run on that thread, with uploads lazy as above.

A game's files larger than 4 MB are not waited for. `tools/web-assets.js`
names them in the game's descriptor (`background`), and the page fetches them
once the game has started. Until one arrives its asset is
`CHIRKY_ASSET_LOADING` (`asset_platform_awaited`), which a game already has
to expect because every asset loads in the background on a Pi; it becomes
ready, or failed, the next time the game reads its state. A file that has
arrived stays for the next launch. Buttonbrook's 20 MB of recorded voices
load this way.

When the browser host requests a ready SOUND, it calls the JavaScript
`onAssetReady` bridge. JavaScript copies the interleaved PCM16 into an
`AudioBuffer` cached by handle. Later `sound_play` calls reach `onAssetSound` and
create WebAudio sources from that buffer, with at most eight active sources on
this path. As on native, repeats of an active sample are ignored without
restarting it; distinct buffers can overlap. The copied buffer does not borrow
WASM sample memory. User interaction
creates/resumes the `AudioContext`; playback is skipped before audio is unlocked
or while muted, paused, or leaving the page. The legacy path uses cached WAV
bytes and `decodeAudioData` instead.

Page teardown stops WebAudio sources before calling `web_destroy` for an
initialized game. The C teardown releases game assets, textures, the asset store,
and WebGL resources; JavaScript closes the audio context. Games use the same
asset handles and callbacks in both hosts; native mixer/store lifecycle functions
and the JavaScript bridge remain platform internals.

## GPU meshes (introduced in ABI 14)

`draw_mesh(context, vertices, count, ambient)` renders an opaque, unindexed
triangle list. Both Linux GLES2 and browser WebGL 2 support it. A vertex contains
logical pixel x/y, depth z in [-1,1] (larger is nearer), a screen-space normal,
RGB bytes and an emissive byte (0 or 255). Count must be a multiple of three,
from 3 through 12,288; ambient is a finite value in [0,1]. Inputs are consumed
synchronously. The host applies calibrated offsets and the logical viewport
scissor, so games must not add them. The GPU applies a shared directional light,
depth-tests triangles within the call, and composites the call in drawing order
with 2D content. Separate calls have independent depth layers. Rectangles and
sprites after a mesh cover it normally. The callback returns false if unavailable
or invalid; hosts do not rasterize triangles in software.

Phosphor Run evaluates its small rigid skeleton on the CPU and submits the actor
once. Lighting, triangle coverage and depth resolution run on the GPU. All hosts
and game modules must be rebuilt together for ABI 20.

## Load-time images and atlas text (ABI 15)

`image_create(context, width, height, rgba, size)` copies tightly packed top-down
straight-alpha RGBA8 into a READY, immutable IMAGE handle. Dimensions must be
1–2048 and size must equal width × height × 4. Invalid input, exhausted handles
or the shared 64 MiB asset budget return zero. The source buffer can be freed
immediately. These assets support the normal status/data/release callbacks,
are invalidated on game unload, and upload lazily once through the image cache.
Use this for load-time atlas construction, not streaming pixels every frame.

`draw_text_outlined` uses the same 5×7 font and advance as `draw_text`, with a
black one-logical-pixel outline independent of font scale. Both hosts cache
plain/outlined glyph atlases in the shared renderer for scales 1–8. Each visible
character is one textured quad; foreground tint leaves the black outline black.
Unsupported larger scales retain the pixel helper. Fonts persist across game
switches and are released when the renderer/context is destroyed.

`draw_sprite_projected` accepts finite logical x/y and a uniform scale from
0.25 to 16, plus the same source rectangle, tint and horizontal flip as
`draw_sprite`. Each source texel boundary is rounded after the camera transform;
it does not stretch a pre-rounded destination. The host adds calibrated offsets
and clips coverage while preserving the original UV mapping. This preserves
Phosphor Run's fractional level-start zoom. Ordinary integer sprites continue
to use `draw_sprite` unchanged. Textures use nearest filtering, explicit texel
centres, no mipmaps, clamp-to-edge and transparent atlas gutters on both hosts.

## Local device input (ABI 16)

`chirky_input.buttons` and `button_pressed` retain their combined input semantics.
New `device_count` and `devices[CHIRKY_INPUT_DEVICES]` expose up to eight independent
logical sources. Each `chirky_device_input` supplies a nonzero opaque connection
`id`, a `kind` (keyboard/controller/touch), held buttons, press edges, and eight
NUL-terminated physical `labels`, each at most 23 UTF-8 bytes. Snapshots are valid
only for the current update; copy any state needed for rendering. Array positions
can change. Use IDs, never array positions or kinds, to assign players.

A missing ID means disconnected; reconnecting a pad gets a new ID even at the same
USB/Gamepad index. Keyboard interfaces feed two logical sources with independently saved player
layouts (browser APIs cannot distinguish physical keyboards). Both have keyboard
kind and distinct opaque IDs; browser touch is one source. IDs are
local to this host session, not persistent identities or network player IDs.

A press edge can be true while held is false for a tap between ticks. Hosts
consume these edges every console tick, including pause/loading, rather than
queuing stale actions for the game. Opposite directions may both be held; games
choose their conflict rule. Combined controls and console pause remain available
from unassigned sources too. P1 keyboard movement/actions also drive combined input for menus and solo
games; P2 adds only its Start/Menu bindings to combined input. Start/Menu may share keys across player layouts; other keys cannot overlap.
No network service is introduced.

Player assignment, joining and disconnect policy belong to the consuming game.
Rebuild the host and all modules together for ABI 20.

Circuit Clash claims devices only after a neutral observation followed by a
Primary or Secondary press. A device cannot own both slots. Disconnect freezes the local
match; an unassigned device can claim the missing slot, followed by release and
a countdown. This is the first consumer of the device snapshots.
