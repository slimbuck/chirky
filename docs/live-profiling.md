# Live frame profiling

See [the first live Pi measurements](performance-live-pi3.md) for deployment
validation, gameplay costs, spike examples and measurement limitations.

Install the current build first (`node tools/device.cjs deploy <name>`): the
console and every game are built together against the current
[game ABI](platform-api.md), and a console from before the developer link
cannot be asked for a recording this way.

With the workshop running, start a recording while playing normally:

```sh
node tools/device.cjs capture chirky-2 --frames 600
```

This records the next 600 complete frames and writes them to
`build/live-profiles/<console>-<time>.json` on this machine. At 60fps that
is about ten seconds; at 30fps it is twenty seconds. The command neither
restarts the console nor supplies input. The maximum is 1,800 frames. Only
one recording can run at a time; a second is refused. `capture` is one of
the console's [commands](console-guide.md#commands) and only a Pi has it.

Summarise a recording (Python standard library only):

```sh
python3 tools/profile-report.py build/live-profiles/chirky-2-20261223-155644.json
python3 tools/profile-report.py build/live-profiles/chirky-2-20261223-155644.json --json
```

The capture is also a Chrome Trace Event JSON file. Its nested duration events
can be opened in a compatible timeline viewer. Event arguments contain frame
number, active CPU microseconds, rectangle calls, presentation interval, missed
refreshes, and whole-frame GPU microseconds when available. GPU totals are event
arguments, not invented GPU execution spans. The command-line report is sufficient
to compare captures without a viewer.

## What the report measures

- CPU scopes use main-thread CPU time independently of elapsed wall time.
  `present.wait` makes display waits visible without counting sleep as CPU work.
- The host records update, render, final rectangle flush, EGL swap, GBM buffer
  acquisition, submission and presentation wait. Input/control handling during
  a presentation wait contributes CPU time to that scope.
- Phosphor records scene state, background, world, particles, player, and HUD.
  The robot records animation clip, pose, transform, rasterisation, resolve and
  rectangle submission. Names are copied so unloading a game cannot invalidate
  a recording.
- Rosey records scene state, world, rain, HUD and result drawing. The platform
  records `assets.activate`, `assets.module`, `assets.game_init`, `assets.upload`,
  `audio.startup` and `audio.enqueue`. The report includes total sprites and
  batches per frame. See [API9 measurements](performance-platform-pi3.md).
- Inclusive CPU includes children; self CPU subtracts direct children. Do not
  add inclusive rows together. Statistics aggregate each scope per frame and
  include zero for frames where it is absent; a rare animation can have zero p95.
- Worst frames are ranked by missed refreshes, then elapsed time, with their
  scene and largest self CPU costs. Misses use DRM presentation sequence gaps.
  A separate highest-CPU list exposes workload spikes even when presentation
  remains on time and the elapsed ranking is dominated by display waits.
  Recorded wall time ends after handling the flip and releasing the old buffer;
  it is not a physical input-to-photon measurement.
- Whole-frame GPU timings use asynchronous elapsed queries when supported,
  otherwise the VC4 collector's kernel estimate. Capture activates the
  collector without showing the overlay. On VC4 a frame's GPU time is how long
  the GPU was working during that frame: the union of every span its binner or
  its renderer spent on a job, each cut to the frame's own time, so it is never
  more than the frame is long. A game that draws in several passes has jobs
  running across the frame's end, dispatched by the kernel from whatever
  thread the last job's interrupt arrived in, so a job is not tied to a frame
  or a process: the part of it inside a frame counts for that frame. A GPU
  that is busy for the whole of every frame is a console about to miss
  refreshes; the mean over a run, against the frame's length, is how much room
  is left. Spans include dispatch/IRQ latency. A frame with lost trace events,
  or one that began before tracing did, has no GPU time: valid coverage is
  reported, and an unavailable sample is `null`, never zero. No GPU completion
  waits are added.
- Drawing scopes measure CPU construction/submission, not individual GPU costs.
  Batches can span several scopes and may flush inside a scope. Rectangle counts
  help explain workload but are not GPU time. Use the existing controlled GPU
  benchmark when investigating GPU cost or scheduling.

## Capture overhead and limits

Disabled game hooks are null checks; no clocks or allocations occur in them.
Enabled capture uses a preallocated bounded buffer (about 6 MB at 600 frames),
two clock reads per scope boundary, and GPU snapshot reads at most ten times
per second. The collector adds its own overhead. The `profiler.gpu_poll` scope
exposes snapshot processing cost. Clock resolution does not establish accuracy.

The host continues playing for 300 ms after the requested frames to collect late
GPU results, then writes the file atomically. A file-write hitch can occur after
the recording. Capture allocation can also affect the frame before recording
starts; that gap can affect the first recorded presentation interval even though
allocation is outside the recorded CPU scopes. Do not compare tiny timing
differences without repeat captures and checking instrumentation overhead.
Buffer overflow, unbalanced scopes or interrupted presentation invalidate the
capture; the report rejects it. Abrupt host termination can leave no output.

For a useful baseline, capture the title, stationary play, movement/jumping,
dashing, death/restart and level transitions separately. Keep the same overlay
setting, scene and hardware conditions between comparisons. Record the build
revision and Pi temperature/throttling alongside captures. These tools expose
costs; measurements still need representative play before choosing an optimisation.

## Frame timing overlay (Pi)

The overlay starts disabled. Hold **Start for two seconds** to toggle it from
any screen on the Pi (Enter with the default keyboard bindings). It has two running bars:

- **CPU**: main-thread CPU time for game updates, rendering and frame submission.
  Sleeping, blocked driver waits and waiting for the display flip are excluded.
- **GPU**: on VC4, how long the GPU was working during the frame, from kernel
  dispatch/completion events for its binner and its renderer. Overlapping
  spans are counted once and a job running across the frame's end counts in
  each frame for the part inside it. Interrupt and dispatch latency is
  included. If OpenGL elapsed timer queries are available, they supply the
  timing instead.

The overlay occupies **24 pixels**: two compact rows.
Each row reads `CPU 3.1 A2.5 M4.8` (or `GPU`): latest time, **A**verage over the
last wall-clock second, and **M**aximum over that same second, all in milliseconds.
This is a time window, not a fixed frame count, so it remains one second when
frames are dropped. Unavailable/pending GPU samples are excluded; `--` means no
valid samples in the last second. GPU values on VC4 remain kernel estimates even
though the compact row label is simply `GPU`.

Both thin bars use the same fixed scale: zero to two display refresh periods
(about 33.3 ms at 60 Hz). The white tick marks the one-frame budget, **16.7 ms**,
also printed at the right of the GPU row. Current fill turns red above that
budget; the amber marker shows the maximum from the last second and falls again
when that sample expires. GPU samples arrive asynchronously, so displayed CPU
and GPU values need not describe the same frame. These bars measure workload,
not the complete presentation deadline; bars below budget do not guarantee 60 FPS.

The **D** counter at the right of the CPU row counts missed display refreshes
since enabling the overlay. Its background flashes red for one second on a new
miss. It uses actual DRM presentation sequence gaps. Toggle off/on to reset the
counter; averages and maxima roll continuously without needing a reset.

`deploy/install-service.sh` also installs the small root-owned
`chirky-gpu.service` collector. It uses a dedicated tracefs instance and a bounded
ring of atomically published snapshots in `/run/chirky-gpu/samples`, without
waiting for GPU completion or collector results in the game. The collector
batches reads at 10 Hz and disables tracing when neither the overlay nor a live
capture is active. Collection adds some CPU/trace overhead. It requires Python 3
and the VC4 kernel tracepoints;
without it, CPU and dropped-frame diagnostics continue to work. The game itself
still runs as the normal unprivileged user. On other drivers, native OpenGL timer
queries are used when supported.

For remote diagnostics, send `timing on` or `timing off` to `run/control.fifo`.
Old `frame_timing` configuration entries are ignored. Work/submission time,
display intervals and dropped refreshes are still logged every 300 frames.

## Offscreen rendering benchmark

`tools/render_benchmark.c` compares the reference and batched paths on an offscreen
EGL surface without touching the CRT or the running game. On the connected Pi,
the initial Rosey Chop garden measured 20.8 ms versus 2.0 ms per render on average,
including GPU completion, with byte-identical framebuffer pixels. This is an
offscreen rendering comparison, not a claim that every live frame meets its deadline.
Run `make benchmark` on Linux/Pi to repeat the measurement and pixel comparison,
including a stress check that overflows the rectangle batch multiple times.
