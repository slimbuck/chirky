// build.json: what a build is and what it was made from. One format for the
// browser build and the Pi build (docs/workshop.md, "Decisions"); this file
// is its only definition.
//
// {
//   "version": 2,
//   "target": "web" | "pi",
//   "id": "464c614" | "464c614+a3f2",   what a console shows
//   "sourceCommit": "<40 hex>",
//   "sourceDirty": false,                the build's inputs differ from that commit
//   "source": "<sha256>",                every input, the same on every target
//   "games": { "<id>": { "source": "<sha256>", "data": "<sha256>" } },
//   "files": { "<path>": "<sha256>" }    the build itself; differs by target
// }
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const assert = require('node:assert/strict');
const { execFileSync } = require('node:child_process');

const VERSION = 2;
const TARGETS = ['web', 'pi'];
// Where a build's inputs are. Of a game's folder only its source and its
// data count (isInput): not its documents, source artwork or editor
// descriptions. Tests, the workshop and tools that do not run during a build
// are outside the list, so changing them does not change a build's id. Add a
// tool here when a build starts running it. SYSTEM is what a Pi build
// carries to install the console's service.
const SYSTEM = ['deploy/chirky.service', 'deploy/chirky-gpu.service', 'deploy/install-service.sh', 'tools/gpu-profiler.py'];
const INPUTS = ['Makefile', '.emscripten-version', '.zig-version', 'include', 'src', 'assets', 'games', 'web', ...SYSTEM,
  'tools/web-assets.js', 'tools/pi-package.cjs', 'tools/game-catalog.js', 'tools/build-manifest.cjs'];
const hash = bytes => crypto.createHash('sha256').update(bytes).digest('hex');
const HEX = /^[a-f0-9]{64}$/;

// One digest for a set of files: their paths and contents, in path order.
function digest(entries) {
  const sum = crypto.createHash('sha256');
  for (const [name, value] of [...entries].sort(([a], [b]) => a < b ? -1 : a > b ? 1 : 0)) sum.update(`${name}\n${value}\n`);
  return sum.digest('hex');
}

// A file's digest is kept while its size and modification time stay the same,
// so asking again after a one-file edit reads one file.
const remembered = new Map();
function fileDigest(file) {
  const stat = fs.lstatSync(file), key = `${stat.size}:${stat.mtimeMs}`, known = remembered.get(file);
  if (known && known.key === key) return known.value;
  const value = hash(stat.isSymbolicLink() ? fs.readlinkSync(file) : fs.readFileSync(file));
  remembered.set(file, { key, value });
  return value;
}

function git(root, ...args) {
  return execFileSync('git', args, { cwd: root, encoding: 'utf8', maxBuffer: 64 * 1024 * 1024 });
}

const shortId = (commit, dirty, source) => commit.slice(0, 7) + (dirty ? '+' + source.slice(0, 4) : '');
const isGameSource = name => /\.(c|cc|cpp|h|hpp)$/.test(name) && !/^games\/[^/]+\/assets\//.test(name);
const isInput = (name, data) => name.startsWith('games/') ? data.has(name) || isGameSource(name) : !name.endsWith('.md');

// The inputs present in the working tree: committed or not, never ignored.
function inputFiles(root, data) {
  return git(root, 'ls-files', '-co', '--exclude-standard', '-z', '--', ...INPUTS).split('\0')
    .filter(name => name && isInput(name, data) && fs.existsSync(path.join(root, name)) && !fs.lstatSync(path.join(root, name)).isDirectory());
}

// Whether any input differs from the commit: changed, added, removed or renamed.
function inputsChanged(root, data) {
  const entries = git(root, 'status', '--porcelain', '--untracked-files=all', '-z', '--', ...INPUTS).split('\0');
  for (let i = 0; i < entries.length; i++) {
    if (!entries[i]) continue;
    const status = entries[i].slice(0, 2), name = entries[i].slice(3);
    // A rename or copy is followed by the path it came from.
    const from = /[RC]/.test(status) ? entries[++i] : null;
    if (isInput(name, data) || (from && isInput(from, data))) return true;
  }
  return false;
}

// games: the catalog's game ids. data: the runtime files a console loads
// (tools/web-assets.js, assets()), which decides what counts as a game's data.
function identity({ root, games, data }) {
  const dataFiles = new Set(data);
  const digests = new Map(inputFiles(root, dataFiles).map(name => [name, fileDigest(path.join(root, name))]));
  const sourceCommit = git(root, 'rev-parse', 'HEAD').trim();
  const sourceDirty = inputsChanged(root, dataFiles);
  const source = digest(digests);
  const perGame = {};
  for (const id of [...games].sort()) {
    const mine = [...digests].filter(([name]) => name.startsWith(`games/${id}/`));
    perGame[id] = {
      source: digest(mine.filter(([name]) => isGameSource(name))),
      data: digest(mine.filter(([name]) => dataFiles.has(name))),
    };
  }
  return { id: shortId(sourceCommit, sourceDirty, source), sourceCommit, sourceDirty, source, games: perGame };
}

// files: path to digest for every file of the build.
function manifest(target, made, files) {
  const build = { version: VERSION, target, id: made.id, sourceCommit: made.sourceCommit, sourceDirty: made.sourceDirty,
    source: made.source, games: made.games,
    files: Object.fromEntries(Object.entries(files).sort(([a], [b]) => a < b ? -1 : a > b ? 1 : 0)) };
  return check(build);
}

function check(build) {
  assert(build && typeof build === 'object' && !Array.isArray(build), 'build.json is not an object');
  assert.equal(build.version, VERSION, `build.json version ${build.version}; this checkout reads version ${VERSION}. Rebuild.`);
  assert(TARGETS.includes(build.target), `Unknown build target: ${build.target}`);
  assert.match(build.sourceCommit, /^[a-f0-9]{40}$/);
  assert.equal(typeof build.sourceDirty, 'boolean');
  assert.match(build.source, HEX);
  assert.equal(build.id, shortId(build.sourceCommit, build.sourceDirty, build.source), 'Build id does not match its source');
  assert(build.games && typeof build.games === 'object' && !Array.isArray(build.games));
  for (const [id, game] of Object.entries(build.games)) {
    assert.match(id, /^[a-z0-9]+(?:-[a-z0-9]+)*$/);
    assert.match(game?.source, HEX, `Missing source digest: ${id}`);
    assert.match(game?.data, HEX, `Missing data digest: ${id}`);
  }
  assert(build.files && typeof build.files === 'object' && !Array.isArray(build.files));
  for (const [name, value] of Object.entries(build.files)) assert.match(value, HEX, `Bad digest: ${name}`);
  return build;
}

module.exports = { VERSION, INPUTS, SYSTEM, hash, digest, identity, manifest, check, shortId };
