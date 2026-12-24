// The speed check's arithmetic and its file of routes (tools/bb-town/speed.cjs).
// The measuring itself needs a Pi.
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { measure, verdict, streamingTrial } = require('../../tools/bb-town/speed.cjs');

function recording(frames, { valid = true, missed = 0 } = {}) {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'bb-speed-'));
  const file = path.join(directory, 'run.json');
  const events = [];
  frames.forEach(([cpu, gpu], frame) => {
    events.push({ name: 'frame', ts: frame * 16661, dur: 16000, args: { frame, cpu_us: cpu, gpu_us: gpu, missed: 0 } });
    events.push({ name: 'render', ts: frame * 16661, dur: cpu, args: { frame, cpu_us: cpu, gpu_us: null, missed: 0 } });
  });
  fs.writeFileSync(file, JSON.stringify({ valid, frames: frames.length, missed, budget_us: 16661, gpu_attribution: 'kernel-estimate', traceEvents: events }));
  return file;
}

test('a recording is measured over its frames, and its GPU time over the frames that have one', () => {
  const frames = Array.from({ length: 100 }, (_, i) => [8000, i < 5 ? null : 12000]);
  const now = measure(recording(frames, { missed: 3 }));
  assert.deepEqual({ frames: now.frames, missed: now.missed, gpu: now.gpu, cpu: now.cpu, busy: now.busy },
    { frames: 100, missed: 30, gpu: 12, cpu: 8, busy: 72 });
});

test('a recording with few GPU times, or one the console calls invalid, is refused', () => {
  assert.throws(() => measure(recording(Array.from({ length: 100 }, (_, i) => [8000, i < 20 ? null : 12000]))), /80 of 100 frames have a GPU time/);
  assert.throws(() => measure(recording([[8000, 12000]], { valid: false })), /not valid/);
});

test('a run is slower when a figure is over the approved one by more than its allowance', () => {
  const approved = { missed: 10, gpu: 14, cpu: 8 }, allowed = { missed: 5, gpu: 0.3, cpu: 0.5 };
  assert.deepEqual(verdict({ missed: 15, gpu: 14.3, cpu: 8.5 }, approved, allowed), []);
  assert.deepEqual(verdict({ missed: 0, gpu: 9, cpu: 2 }, approved, allowed), []);
  const over = verdict({ missed: 15.1, gpu: 14.31, cpu: 8.6 }, approved, allowed);
  assert.equal(over.length, 3);
  assert.match(over[0], /missed refreshes per 1000 15.1, approved 10/);
  assert.match(over[1], /GPU 14.31 ms, approved 14 ms/);
});

test('every route names a scripted run that keeps no progress, and what was approved for it', () => {
  const plan = JSON.parse(fs.readFileSync(path.join(__dirname, 'speed.json'), 'utf8'));
  assert.ok(plan.frames >= 600 && plan.frames <= 1800, 'one recording holds 1 to 1800 frames');
  assert.deepEqual(plan.size, [298, 222], 'the size the approved pictures are at');
  for (const key of ['missed', 'gpu', 'cpu']) assert.ok(plan.allowed[key] > 0);
  for (const [name, route] of Object.entries(plan.routes)) {
    assert.match(route.arguments, /--(drive|input=|start=)/, `${name} is scripted, so it keeps no progress`);
    assert.doesNotMatch(route.arguments, /['\n]|--capture|--stages/, `${name} plays at the speed of play`);
    assert.ok(route.what.length > 20, `${name} says what it is`);
    for (const key of ['missed', 'gpu', 'cpu']) assert.equal(typeof route.approved?.[key], 'number', `${name} has an approved ${key}`);
    assert.equal(typeof route.approved.slowed, 'boolean');
  }
});

test('streaming trials repeat one walk without modifying approved routes or progress', () => {
  const routes = JSON.parse(fs.readFileSync(path.join(__dirname, 'speed.json'), 'utf8')).routes;
  const before = JSON.stringify(routes);
  const trial = streamingTrial(routes);
  assert.equal(JSON.stringify(routes), before);
  for (const route of Object.values(trial)) {
    assert.match(route.arguments, /--(drive|input=)/);
    assert.ok(!route.approved);
  }
  assert.equal(trial.resident.arguments, trial.road.arguments + ' --resident-mesh');
  assert.equal(trial.full.arguments, trial.road.arguments + ' --full-faces --full-leaves');
  assert.equal(trial.pages.arguments, trial.road.arguments + ' --stream-stats');
  assert.equal(trial.lap.arguments, routes.lap.arguments);
  assert.equal(trial.night.arguments, routes.night.arguments);
});
