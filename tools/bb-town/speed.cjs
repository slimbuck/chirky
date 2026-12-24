// Buttonbrook's speed check. Plays a scripted route inside the console on a
// Pi at the speed of play, records every frame's timing, and holds the result
// to what was approved for that route in tests/bb-town/speed.json:
//
//   missed  refreshes the console did not have a frame for, per 1000
//   GPU     how long the GPU was working in a frame, on average (ms)
//   CPU     the console thread's time in a frame, on average (ms)
//
// Run it before and after a change to the scenery or the renderer. A picture
// can be unchanged and slower; this is the check for that.
//
//   node tools/bb-town/speed.cjs chirky-shed             every route
//   node tools/bb-town/speed.cjs chirky-shed lap         one route
//   node tools/bb-town/speed.cjs chirky-shed --record    approve what it measures now
//   node tools/bb-town/speed.cjs chirky-shed --take      end the game someone left running
//
// The workshop must be running and the console must have the build to be
// measured (node tools/device.cjs deploy <console>). The run takes the
// screen, keeps no progress and leaves the console at its launcher. A Pi that
// is showing a game is left alone unless --take is given: someone may be
// playing. The route is started by the lab's line in the console's
// games/bb-town/game.conf (README.md, "Checking"), which is taken out again
// whatever happens.
//
// A Pi 3 slows its processor at 60 C, and a Pi that has been playing
// Buttonbrook for a minute is there: that is the state a player has, and the
// state the approved figures were measured in. Each run prints its
// temperature and says when it was made in the other state, where the CPU
// figure is not comparable.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const { execFile } = require('node:child_process');
const { promisify } = require('node:util');

const ROOT = path.join(__dirname, '..', '..');
const APPROVED = path.join(ROOT, 'tests', 'bb-town', 'speed.json');
const { readConfig, findDevice, ssh } = require(path.join(ROOT, 'workshop', 'devices.js'));
const run = promisify(execFile);
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));

async function device(...words) {
  try {
    return (await run(process.execPath, [path.join(ROOT, 'tools', 'device.cjs'), ...words], { maxBuffer: 64 << 20 })).stdout;
  } catch (error) {
    throw new Error((error.stderr || error.stdout || error.message).trim());
  }
}

// What one recording says. Every frame counts for the refreshes it missed and
// its CPU time; GPU time only where it is known.
function measure(file) {
  const recording = JSON.parse(fs.readFileSync(file, 'utf8'));
  const frames = recording.traceEvents.filter(event => event.name === 'frame');
  if (!recording.valid || !frames.length) throw new Error(`The recording is not valid: ${file}`);
  const known = frames.map(frame => frame.args.gpu_us).filter(value => value !== null);
  const mean = values => values.reduce((sum, value) => sum + value, 0) / values.length;
  const round = (value, places) => Math.round(value * 10 ** places) / 10 ** places;
  if (known.length < frames.length * 0.9)
    throw new Error(`Only ${known.length} of ${frames.length} frames have a GPU time (${recording.gpu_attribution}). ` +
      'Is chirky-gpu.service running on the console? See docs/live-profiling.md.');
  return { frames: frames.length, missed: round(recording.missed * 1000 / frames.length, 1),
    gpu: round(mean(known) / 1000, 2), cpu: round(mean(frames.map(frame => frame.args.cpu_us)) / 1000, 2),
    busy: Math.round(mean(known) * 100 / recording.budget_us), file };
}

// Over the approved figure by more than its allowance. The allowances are in
// the file with the routes: they are what one run differs from the next by.
function verdict(now, approved, allowed) {
  const over = [];
  for (const [key, what, unit] of [['missed', 'missed refreshes per 1000', ''], ['gpu', 'GPU', ' ms'], ['cpu', 'CPU', ' ms']])
    if (now[key] > approved[key] + allowed[key]) over.push(`${what} ${now[key]}${unit}, approved ${approved[key]}${unit} (+${allowed[key]} allowed)`);
  return over;
}

async function play(pi, name, route, plan) {
  const game = `${pi.remoteRoot}/games/bb-town/game.conf`, log = `${pi.remoteRoot}/run/chirky.log`;
  // The low four bits of the throttle word are what is so now: under
  // voltage, frequency capped, throttled, at the soft temperature limit.
  const heat = async () => {
    const [temperature, word] = (await ssh(pi, 'vcgencmd measure_temp; vcgencmd get_throttled', 20000)).stdout.trim().split('\n').map(line => line.split('=')[1]);
    return { temperature: temperature.replace("'", ' '), slowed: (Number(word) & 15) !== 0 };
  };
  const line = `run=${plan.frames * 100} ${plan.size[0]} ${plan.size[1]} ${route.arguments}`;
  if (/['\n]/.test(line)) throw new Error(`Route ${name}: arguments may not hold a quote`);
  const before = await heat();
  const from = Number((await ssh(pi, `sed -i '/^run=/d' ${game} && echo '${line}' >> ${game} && wc -l < ${log}`, 20000)).stdout);
  try {
    await device('launch', pi.name, 'bb-town');
    const ready = (await ssh(pi, `for i in $(seq 1 90); do tail -n +${from + 1} ${log} | grep -q 'Town ready\\|Buttonbrook stopped' && break; sleep 1; done; ` +
      `tail -n +${from + 1} ${log} | grep 'Town ready\\|Buttonbrook stopped' | head -1`, 120000)).stdout.trim();
    if (!ready.startsWith('Town ready')) throw new Error(`Route ${name} did not start: ${ready || 'the town was not ready in 90 seconds'}`);
    await delay(plan.settle * 1000);
    const said = await device('capture', pi.name, '--frames', String(plan.frames));
    const file = /in (\S+\.json)\s*$/.exec(said.trim())?.[1];
    if (!file) throw new Error(`Route ${name}: ${said.trim()}`);
    const after = await heat();
    return { ...measure(file), slowed: before.slowed || after.slowed,
      heat: `${before.temperature} to ${after.temperature}${before.slowed || after.slowed ? ', slowed by heat or voltage' : ''}` };
  } finally {
    await ssh(pi, `sed -i '/^run=/d' ${game}`, 20000).catch(error => console.error(`Could not take the run= line out of ${game}: ${error.message}`));
    await device('menu', pi.name).catch(() => {});
  }
}

// Keep exploratory timings separate from the approval suite. Run the
// same walk with different renderer options on the Pi's own viewport.
function streamingTrial(routes) {
  const walk = '--pipe --start=0,-9,8.7 --hour=10 --input=100:1' + ',111:2,111:1'.repeat(6);
  return {
    road: { arguments: walk },
    full: { arguments: walk + ' --full-faces --full-leaves' },
    pages: { arguments: walk + ' --stream-stats' },
    resident: { arguments: walk + ' --resident-mesh' },
    ascent: { arguments: '--pipe --start=7,-4.5,6 --hour=10 --input=2:0,1:16,1100:0' },
    church: { arguments: '--pipe --start=0,-37,10 --hour=10 --input=1:0' },
    falls: { arguments: '--pipe --start=7,-5,-46 --hour=17 --input=1:0' },
    bridge: { arguments: '--pipe --start=0,1,-10 --hour=9 --input=1:0' },
    lap: { arguments: routes.lap.arguments },
    night: { arguments: routes.night.arguments }
  };
}

async function main() {
  const words = process.argv.slice(2), flags = new Set(words.filter(word => word.startsWith('--')));
  const [console_, ...wanted] = words.filter(word => !word.startsWith('--'));
  for (const flag of flags) if (!['--record', '--take', '--stream-trial'].includes(flag)) throw new Error(`Unknown option ${flag}`);
  if (!console_) throw new Error('usage: node tools/bb-town/speed.cjs <console> [route...] [--record | --stream-trial] [--take]');
  const plan = JSON.parse(fs.readFileSync(APPROVED, 'utf8'));
  const trial = flags.has('--stream-trial');
  if (trial && flags.has('--record')) throw new Error('A streaming trial cannot replace approved measurements');
  if (trial) plan.routes = streamingTrial(plan.routes);
  const names = wanted.length ? wanted : Object.keys(plan.routes);
  for (const name of names) if (!plan.routes[name]) throw new Error(`No route named ${name}. There is: ${Object.keys(plan.routes).join(', ')}`);
  const listed = JSON.parse(await device('list', '--json'));
  const entry = listed.devices.find(one => one.name === console_);
  if (!entry) throw new Error(`The workshop knows no console named ${console_}`);
  if (entry.target !== 'pi') throw new Error(`${console_} is not a Pi: the speed that matters is the Pi's`);
  if (!entry.online) throw new Error(`${console_} is not answering`);
  if (trial) {
    plan.size = [entry.status.viewport_width, entry.status.viewport_height];
    plan.frames = 900;
  }
  const mode = entry.status?.mode;
  if ((mode === 'game' || mode === 'paused') && !flags.has('--take'))
    throw new Error(`${console_} is showing ${entry.status.game}: someone may be playing. Give --take to end it and measure.`);
  const pi = findDevice(readConfig(path.join(ROOT, 'workshop')), console_);
  console.log(`${console_}, build ${entry.build}${entry.current ? '' : ' (not this checkout as it is now)'}: ${plan.frames} frames a route at ${plan.size.join(' x ')}`);
  let failed = false;
  for (const name of names) {
    const route = plan.routes[name];
    if (trial) plan.settle = ['lap', 'night', 'bridge'].includes(name) ? 5 : 2;
    const now = await play(pi, name, route, plan);
    console.log(`${name}: missed ${now.missed} per 1000, GPU ${now.gpu} ms (${now.busy}% of a frame), CPU ${now.cpu} ms; ${now.heat}`);
    if (trial) {
      console.log('  ' + path.relative(ROOT, now.file));
      continue;
    }
    if (flags.has('--record')) {
      route.approved = { missed: now.missed, gpu: now.gpu, cpu: now.cpu, slowed: now.slowed };
      continue;
    }
    if (!route.approved) { console.log('  nothing approved for this route yet: run with --record'); failed = true; continue; }
    const over = verdict(now, route.approved, plan.allowed);
    if (now.slowed !== route.approved.slowed)
      console.log(`  this run was made ${now.slowed ? 'slowed by heat' : 'cool'} and the approved one ${route.approved.slowed ? 'slowed by heat' : 'cool'}: the CPU figures are not comparable`);
    for (const one of over) console.log(`  slower: ${one}`);
    if (!over.length) console.log(`  as approved (missed ${route.approved.missed}, GPU ${route.approved.gpu} ms, CPU ${route.approved.cpu} ms)`);
    else console.log(`  the recording: ${path.relative(ROOT, now.file)} (python3 tools/profile-report.py <file>)`);
    failed ||= over.length > 0;
  }
  if (flags.has('--record')) {
    fs.writeFileSync(APPROVED, JSON.stringify(plan, null, 2) + '\n');
    console.log(`approved: ${path.relative(ROOT, APPROVED)}`);
  }
  process.exitCode = failed ? 1 : 0;
}

if (require.main === module) main().catch(error => { console.error(`speed.cjs: ${error.message}`); process.exitCode = 1; });
module.exports = { measure, verdict, streamingTrial };
