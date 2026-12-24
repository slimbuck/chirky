// What is running where, and everything the workshop can do to a console.
// Asks the workshop, which must be running:
//   npm start --prefix workshop
//
// A console is named as `list` shows it: a Pi from the workshop's
// configuration, or a browser tab playing the workshop's /play/ (web-1, ...).
// Every command prints what it did and exits non-zero when it did not.
'use strict';
const fs = require('node:fs');
const path = require('node:path');

const USAGE = `usage: node tools/device.cjs <command>

  list [--json]                         every console, its build and what it shows
  deploy <console>... | --all [--build <id>]
                                        build the tree and install what differs on a Pi; a
                                        browser tab (web-1) is told to take what the workshop
                                        serves. --all is every Pi. --build puts back a Pi
                                        build this checkout made earlier
  follow <console>... | --all           keep these consoles on the tree as it changes: each
                                        save is built and sent, and what it changed restarts
  pin <console>... | --all              stop: a pinned console keeps the build it has
  updates [--json]                      who is following, and what was last sent
  launch <console> <game>               start a game
  menu <console>                        back to the launcher
  reload <console>                      start the running game again from its files
  snapshot <console> [file.png]         a picture of what the console is showing
  logs <console> [--lines <n>]          what the console has written
  timing <console> on|off               the frame-timing overlay
  capture <console> [--frames <n>]      record frames for tools/profile-report.py
  command <console> <words>...          any control line: tv sony, sound jack, settings input
  saves list <console> [game]           the saves a console holds
  saves kept                            the saves this checkout keeps, in build/saves
  saves keep <console> <game> <label>   copy a console's saves for a game into a kept set
  saves put <console> <game> <label>    make a console's saves for a game a kept set's
  saves clear <console> <game>          remove a console's saves for a game
  cards                                 newly flashed Raspberry Pi OS cards mounted here
  card <pi> <volume> [--wifi <name> --country <GB>]
                                        write a card for a Pi: its name, key, network and the
                                        CRT's picture. The Wi-Fi password is read from
                                        CHIRKY_WIFI_PASSWORD
  provision <pi> [--connect <address>] [--new-card] [--no-reboot] [--skip-network]
                                        set a Pi up from its first start: system, console,
                                        graphics driver. Safe to run again on a working Pi.
                                        --new-card forgets the key its last card showed
  backup <pi>                           keep a Pi's settings and saves in build/pi-backups
  restore <pi> [stamp]                  put the latest kept copy back, or the one named`;

function address() {
  const directory = path.join(__dirname, '..', 'workshop');
  const read = name => { try { return JSON.parse(fs.readFileSync(path.join(directory, name), 'utf8')); } catch { return {}; } };
  const port = Number(process.env.CHIRKY_WORKSHOP_PORT) || read('config.local.json').port || read('config.json').port;
  return `http://127.0.0.1:${port}`;
}

async function request(route, { method = 'GET', timeout = 30000, body } = {}) {
  let response;
  try {
    response = await fetch(address() + route, { method, signal: AbortSignal.timeout(timeout),
      ...(body ? { body: JSON.stringify(body), headers: { 'Content-Type': 'application/json' } } : {}) });
  } catch (error) {
    throw new Error(`The workshop is not answering at ${address()} (${error.cause?.code || error.message}). Start it with: npm start --prefix workshop`);
  }
  const answer = await response.json();
  if (!response.ok) throw new Error(answer.error || `Request failed (${response.status})`);
  return answer;
}
const query = values => new URLSearchParams(Object.entries(values).filter(([, value]) => value !== undefined && value !== null));

function showing(device) {
  if (!device.online) return 'unreachable';
  const status = device.status;
  if (!status) return device.target === 'pi' ? 'stopped' : '-';
  return status.mode === 'game' || status.mode === 'paused' ? `${status.game}${status.mode === 'paused' ? ' (paused)' : ''}` : status.mode;
}

function table(rows) {
  const widths = rows[0].map((_, column) => Math.max(...rows.map(row => String(row[column]).length)));
  return rows.map(row => row.map((cell, column) => String(cell).padEnd(widths[column])).join('  ').trimEnd()).join('\n');
}

async function list(json) {
  const data = await request('/api/devices');
  if (json) return console.log(JSON.stringify(data, null, 2));
  console.log(`This checkout: build ${data.tree.build}${data.tree.sourceDirty ? ' (modified since its commit)' : ''}\n`);
  console.log(table([['DEVICE', 'TARGET', 'BUILD', '', 'UPDATES', 'SHOWING', 'TV', 'SOUND', 'PICTURE', 'ADDRESS'],
    ...data.devices.map(device => [device.name, device.target,
      device.build || (device.online ? 'not recorded' : '-'), device.build ? (device.current ? 'current' : 'differs') : '',
      'following' in device ? (device.following ? 'following' : 'pinned') : '-',
      showing(device), device.status?.tv || '-', device.status?.sound_output || '-',
      device.status ? `${device.status.viewport_width}x${device.status.viewport_height}` : '-', device.host])]));
}

// One console after another: a failure names its console and the rest go on.
async function deploy(names, build) {
  if (!names) names = (await request('/api/devices')).devices.filter(device => device.target === 'pi').map(device => device.name);
  for (const name of names) {
    try { console.log((await request(`/api/deploy?${query({ device: name, build })}`, { method: 'POST', timeout: 900000 })).output); }
    catch (error) { console.error(`${name}: ${error.message}`); process.exitCode = 1; }
  }
}

// What one live update did, a line for each console it reached.
function printUpdate(update) {
  if (update.error) { console.error(`Nothing was sent to any console.\n${update.error}`); process.exitCode = 1; return; }
  for (const text of Object.values(update.consoles)) console.log(text);
  if (!update.ok) process.exitCode = 1;
}

// names: null for every console that can follow.
async function following(route, names) {
  if (!names) names = (await request('/api/devices')).devices.filter(device => 'following' in device).map(device => device.name);
  const answer = await request(`/api/${route}`, { method: 'POST', timeout: 900000, body: { consoles: names } });
  if (route === 'pin') return console.log(`Pinned: ${names.join(', ')}. ${answer.following.length ? `Still following: ${answer.following.join(', ')}.` : 'Nothing is following.'}`);
  console.log(`Following: ${answer.following.join(', ')}.`);
  if (answer.update) printUpdate(answer.update);
  else console.log('Each already has the build of the tree as it is.');
}

async function updates(json) {
  const state = await request('/api/live');
  if (json) return console.log(JSON.stringify(state, null, 2));
  console.log(state.following.length ? `Following: ${state.following.join(', ')}.` : 'Nothing is following. Start with: node tools/device.cjs follow <console>');
  for (const update of state.updates.slice(-10)) {
    console.log(`\n${update.at.slice(11, 19)}  build ${update.build}  ${update.reason}  (${update.seconds} s)`);
    if (update.error) console.log(update.error.split('\n').map(line => `  ${line}`).join('\n'));
    for (const text of Object.values(update.consoles)) console.log(`  ${text}`);
  }
}

// --name <value> out of the arguments; what is left are the positions.
function options(rest, ...names) {
  const found = {}, positions = [];
  for (let index = 0; index < rest.length; index++) {
    const name = names.find(candidate => `--${candidate}` === rest[index]);
    if (name && index + 1 < rest.length) found[name] = rest[++index];
    else if (rest[index].startsWith('--')) return null;
    else positions.push(rest[index]);
  }
  return { found, positions };
}

const control = (device, command) => request(`/api/control?${query({ device })}`, { method: 'POST', body: { command } });

function records(saves, indent = '') {
  return Object.entries(saves).map(([game, held]) =>
    `${indent}${game}: ${held.map(record => `${record.name} (${record.size} bytes)`).join(', ')}`).join('\n');
}

async function saves([action, ...rest]) {
  const [device, game, label] = rest;
  if (action === 'list' && device && rest.length <= 2) {
    const found = (await request(`/api/saves?${query({ device, game })}`)).saves;
    return console.log(Object.keys(found).length ? records(found) : `${device} holds no saves${game ? ` for ${game}` : ''}.`);
  }
  if (action === 'kept' && !rest.length) {
    const kept = (await request('/api/saves/kept')).kept;
    if (!Object.keys(kept).length) return console.log('No kept saves. Keep one with: node tools/device.cjs saves keep <console> <game> <label>');
    return console.log(Object.entries(kept).map(([name, labels]) =>
      `${name}\n${Object.entries(labels).map(([name, held]) => records({ [name]: held }, '  ')).join('\n')}`).join('\n'));
  }
  if ((action === 'keep' || action === 'put') && rest.length === 3)
    return console.log((await request(`/api/saves/${action}?${query({ device, game, label })}`, { method: 'POST' })).output);
  if (action === 'clear' && rest.length === 2)
    return console.log((await request(`/api/saves/clear?${query({ device, game })}`, { method: 'POST' })).output);
  return false;
}

// Start setting a Pi up, then say each step as it ends.
async function provision(device, flags, connect) {
  const body = { connect, newCard: flags.has('--new-card'), reboot: !flags.has('--no-reboot'), skipNetwork: flags.has('--skip-network') };
  let job = (await request(`/api/provision?${query({ device })}`, { method: 'POST', body })).job;
  const said = new Set();
  for (;;) {
    for (const step of job.steps)
      if (!said.has(step.id) && !['pending', 'running'].includes(step.state)) {
        said.add(step.id);
        console.log(`${step.state === 'done' ? 'ok     ' : step.state === 'skipped' ? 'skipped' : 'FAILED '} ${step.title}${step.detail ? `\n        ${step.detail.split('\n').join('\n        ')}` : ''}`);
      }
    if (job.finishedAt) break;
    await new Promise(resolve => setTimeout(resolve, 2000));
    job = (await request(`/api/provision?${query({ device })}`)).job;
  }
  if (!job.ok) { process.exitCode = 1; return console.error(`${device} is not set up: ${job.error.split('\n')[0]}`); }
  console.log(`${device} is set up.`);
}

async function run([name, ...rest]) {
  if (name === 'list' && rest.every(argument => argument === '--json')) return list(rest.includes('--json'));
  if (name === 'deploy') {
    const parsed = options(rest.filter(argument => argument !== '--all'), 'build'), all = rest.includes('--all');
    if (parsed && (all ? !parsed.positions.length : parsed.positions.length)) return deploy(all ? null : parsed.positions, parsed.found.build);
    return false;
  }
  if (name === 'follow' || name === 'pin') {
    const all = rest.includes('--all'), names = rest.filter(argument => argument !== '--all');
    if (names.some(argument => argument.startsWith('--')) || (all ? names.length : !names.length)) return false;
    return following(name, all ? null : names);
  }
  if (name === 'updates' && rest.every(argument => argument === '--json')) return updates(rest.includes('--json'));
  const [device, ...words] = rest;
  if (name === 'saves') return saves(rest);
  if (name === 'cards' && !rest.length) {
    const found = (await request('/api/provision/cards')).cards;
    return console.log(found.length ? found.map(card => `${card.volume}${card.hostname ? `  (written for ${card.hostname})` : ''}`).join('\n') :
      'No newly flashed Raspberry Pi OS card is mounted. Flash Raspberry Pi OS Lite (64-bit) with Raspberry Pi Imager, then put the card back in.');
  }
  if (!device || device.startsWith('--')) return false;
  if (name === 'card') {
    const parsed = options(words, 'wifi', 'country');
    if (!parsed || parsed.positions.length !== 1 || !parsed.found.wifi !== !parsed.found.country) return false;
    if (parsed.found.wifi && !process.env.CHIRKY_WIFI_PASSWORD) throw new Error('Give the Wi-Fi password in CHIRKY_WIFI_PASSWORD, or prepare the card from the workshop page.');
    const wifi = parsed.found.wifi ? { ssid: parsed.found.wifi, country: parsed.found.country, password: process.env.CHIRKY_WIFI_PASSWORD } : undefined;
    return console.log((await request(`/api/provision/card?${query({ device })}`, { method: 'POST', timeout: 90000, body: { volume: parsed.positions[0], wifi } })).output);
  }
  if (name === 'provision') {
    const flags = new Set(words.filter(word => ['--new-card', '--no-reboot', '--skip-network'].includes(word)));
    const parsed = options(words.filter(word => !flags.has(word)), 'connect');
    if (!parsed || parsed.positions.length) return false;
    return provision(device, flags, parsed.found.connect);
  }
  if (name === 'backup' && !words.length) return console.log((await request(`/api/backup?${query({ device })}`, { method: 'POST', timeout: 150000 })).output);
  if (name === 'restore' && words.length <= 1)
    return console.log((await request(`/api/restore?${query({ device, stamp: words[0] })}`, { method: 'POST', timeout: 150000 })).output);
  if (name === 'launch' && words.length === 1) return console.log((await control(device, `launch ${words[0]}`)).output);
  if ((name === 'menu' || name === 'reload') && !words.length) return console.log((await control(device, name)).output);
  if (name === 'timing' && words.length === 1 && ['on', 'off'].includes(words[0])) return console.log((await control(device, `timing ${words[0]}`)).output);
  if (name === 'command' && words.length) return console.log((await control(device, words.join(' '))).output);
  if (name === 'snapshot' && words.length <= 1) {
    const taken = await request(`/api/snapshot?${query({ device })}`, { method: 'POST' });
    if (!words.length) return console.log(taken.output);
    fs.copyFileSync(taken.file, words[0]);
    return console.log(`${device}: ${taken.width}x${taken.height} snapshot in ${path.resolve(words[0])}`);
  }
  if (name === 'logs') {
    const parsed = options(words, 'lines'), count = parsed ? Number(parsed.found.lines ?? 40) : NaN;
    if (!parsed || parsed.positions.length || !Number.isInteger(count) || count < 1) return false;
    const lines = (await request(`/api/logs?${query({ device })}`)).logs.split('\n');
    return console.log(lines.slice(-count).join('\n'));
  }
  if (name === 'capture') {
    const parsed = options(words, 'frames'), frames = parsed ? Number(parsed.found.frames ?? 600) : NaN;
    if (!parsed || parsed.positions.length || !Number.isInteger(frames)) return false;
    return console.log((await request(`/api/capture?${query({ device, frames })}`, { method: 'POST', timeout: frames / 30 * 1000 + 60000 })).output);
  }
  return false;
}

run(process.argv.slice(2)).then(done => {
  if (done === false) { console.error(USAGE); process.exitCode = 2; }
}).catch(error => { console.error(error.message); process.exitCode = 1; });
