// The last step of `make pi`: put the data files and the service's files
// beside the compiled console and modules in build/pi, so that folder is
// laid out exactly as an installed console, write its build.json, and keep
// every file in the build store.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const { assets, games, ROOT } = require('./web-assets.js');
const { SYSTEM, hash, identity, manifest } = require('./build-manifest.cjs');
const store = require('./build-store.cjs');

const OUT = path.join(ROOT, 'build', 'pi');

function listed(directory, relative = '') {
  const found = [];
  for (const entry of fs.readdirSync(path.join(directory, relative), { withFileTypes: true })) {
    const name = relative ? `${relative}/${entry.name}` : entry.name;
    if (entry.isDirectory()) found.push(...listed(directory, name));
    else found.push(name);
  }
  return found;
}

function main() {
  // Identity first: the tree as it is while these files are read.
  const data = assets(), made = identity({ root: ROOT, games, data });
  const compiled = ['build/chirky-host', 'build/chirky-link', ...games.map(id => `build/games/${id}.so`)];
  for (const name of compiled)
    if (!fs.existsSync(path.join(OUT, name))) throw new Error(`Missing ${path.join('build/pi', name)}: run make pi`);
  const copied = [...data, ...SYSTEM];
  for (const name of copied) {
    const target = path.join(OUT, name);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.copyFileSync(path.join(ROOT, name), target);
  }
  // Nothing left over from an earlier build: a removed game, a renamed file.
  const wanted = new Set([...compiled, ...copied]);
  for (const name of listed(OUT))
    if (!wanted.has(name)) fs.rmSync(path.join(OUT, name));
  const build = manifest('pi', made,
    Object.fromEntries([...wanted].map(name => [name, hash(fs.readFileSync(path.join(OUT, name)))])));
  fs.writeFileSync(path.join(OUT, 'build.json'), JSON.stringify(build, null, 2) + '\n');
  store.keep(OUT, build);
  console.log(`Pi build ${build.id}: ${Object.keys(build.files).length} files in build/pi`);
}

if (require.main === module) main();
