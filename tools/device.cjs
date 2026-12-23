// What is running where, and putting a build on a console. Asks the
// workshop, which must be running:
//   npm start --prefix workshop
//
//   node tools/device.cjs list [--json]
//   node tools/device.cjs deploy <name>... | --all  [--build <id>]
//
// deploy builds the tree as it is (make pi) and installs what differs.
// --build installs a build this checkout made earlier instead.
'use strict';
const fs = require('node:fs');
const path = require('node:path');

const USAGE = ['usage: node tools/device.cjs list [--json]',
  '       node tools/device.cjs deploy <name>... | --all  [--build <id>]'].join('\n');

function address() {
  const directory = path.join(__dirname, '..', 'workshop');
  const read = name => { try { return JSON.parse(fs.readFileSync(path.join(directory, name), 'utf8')); } catch { return {}; } };
  const port = Number(process.env.CHIRKY_WORKSHOP_PORT) || read('config.local.json').port || read('config.json').port;
  return `http://127.0.0.1:${port}`;
}

async function request(route, method = 'GET', timeout = 30000) {
  let response;
  try { response = await fetch(address() + route, { method, signal: AbortSignal.timeout(timeout) }); }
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

// One console after another: a failure names its console and the rest go on.
async function deploy(names, build) {
  if (!names) names = (await request('/api/devices')).devices.filter(device => device.target === 'pi').map(device => device.name);
  for (const name of names) {
    const query = new URLSearchParams({ device: name, ...(build ? { build } : {}) });
    try { console.log((await request(`/api/deploy?${query}`, 'POST', 900000)).output); }
    catch (error) { console.error(`${name}: ${error.message}`); process.exitCode = 1; }
  }
}

async function main() {
  const [name, ...rest] = process.argv.slice(2);
  if (name === 'list' && rest.every(argument => argument === '--json')) return list(rest.includes('--json'));
  if (name === 'deploy') {
    const at = rest.indexOf('--build'), build = at < 0 ? null : rest[at + 1];
    const names = rest.filter((argument, index) => at < 0 || (index !== at && index !== at + 1));
    const all = names.length === 1 && names[0] === '--all';
    if ((at < 0 || build) && names.length && (all || names.every(argument => !argument.startsWith('-'))))
      return deploy(all ? null : names, build);
  }
  console.error(USAGE);
  process.exitCode = 2;
}
main().catch(error => { console.error(error.message); process.exitCode = 1; });
