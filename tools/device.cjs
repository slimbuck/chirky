// What is running where. Asks the workshop, which must be running:
//   npm start --prefix workshop
//
//   node tools/device.cjs list [--json]
'use strict';
const fs = require('node:fs');
const path = require('node:path');

const USAGE = 'usage: node tools/device.cjs list [--json]';

function address() {
  const directory = path.join(__dirname, '..', 'workshop');
  const read = name => { try { return JSON.parse(fs.readFileSync(path.join(directory, name), 'utf8')); } catch { return {}; } };
  const port = Number(process.env.CHIRKY_WORKSHOP_PORT) || read('config.local.json').port || read('config.json').port;
  return `http://127.0.0.1:${port}`;
}

async function request(route) {
  let response;
  try { response = await fetch(address() + route, { signal: AbortSignal.timeout(30000) }); }
  catch (error) {
    throw new Error(`The workshop is not answering at ${address()} (${error.cause?.code || error.message}). Start it with: npm start --prefix workshop`);
  }
  const body = await response.json();
  if (!response.ok) throw new Error(body.error || `Request failed (${response.status})`);
  return body;
}

function showing(device) {
  if (!device.online) return 'unreachable';
  if (device.target !== 'pi') return '-';
  const status = device.status;
  if (!status) return 'stopped';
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
  console.log(table([['DEVICE', 'TARGET', 'BUILD', '', 'SHOWING', 'TV', 'SOUND', 'PICTURE', 'ADDRESS'],
    ...data.devices.map(device => [device.name, device.target,
      device.build || (device.online ? 'not recorded' : '-'), device.build ? (device.current ? 'current' : 'differs') : '',
      showing(device), device.status?.tv || '-', device.status?.sound_output || '-',
      device.status ? `${device.status.viewport_width}x${device.status.viewport_height}` : '-', device.host])]));
}

async function main() {
  const [name, ...rest] = process.argv.slice(2);
  if (name === 'list' && rest.every(argument => argument === '--json')) return list(rest.includes('--json'));
  console.error(USAGE);
  process.exitCode = 2;
}
main().catch(error => { console.error(error.message); process.exitCode = 1; });
