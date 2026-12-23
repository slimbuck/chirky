// build/store: every file a build was made of, kept under its fingerprint,
// and every build's manifest. A deploy reads files from here, so an earlier
// build can be put back on a console after the build folder has moved on.
//
//   build/store/files/<sha256>
//   build/store/builds/<target>/<id>.json
//
// A browser build is also served from here as a release (workshop/site.js):
// its name there is the fingerprint of its manifest's bytes, as on the
// published site.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const { check, hash } = require('./build-manifest.cjs');

const ROOT = path.join(__dirname, '..', 'build', 'store');
const filePath = (digest, root = ROOT) => path.join(root, 'files', digest);
const buildPath = (target, id, root = ROOT) => path.join(root, 'builds', target, `${id}.json`);

// Keep a build made in `directory`. Files already held are not copied again.
function keep(directory, build, root = ROOT) {
  fs.mkdirSync(path.join(root, 'files'), { recursive: true });
  for (const [name, digest] of Object.entries(build.files)) {
    const kept = filePath(digest, root);
    if (fs.existsSync(kept)) continue;
    const bytes = fs.readFileSync(path.join(directory, name));
    if (hash(bytes) !== digest) throw new Error(`${name} changed while its build was being kept`);
    const temporary = `${kept}.${process.pid}.next`;
    fs.writeFileSync(temporary, bytes, { mode: fs.statSync(path.join(directory, name)).mode });
    fs.renameSync(temporary, kept);
  }
  const record = buildPath(build.target, build.id, root);
  fs.mkdirSync(path.dirname(record), { recursive: true });
  fs.writeFileSync(record, text(build));
}

// A manifest's bytes as a build writes them, and their fingerprint.
const text = build => JSON.stringify(build, null, 2) + '\n';
const identity = build => hash(text(build));

// The kept build of a target whose manifest has this fingerprint, or null.
function find(target, wanted, root = ROOT) {
  for (const id of list(target, root)) {
    const bytes = fs.readFileSync(buildPath(target, id, root));
    if (hash(bytes) === wanted) return check(JSON.parse(bytes));
  }
  return null;
}

// Keep a target's newest `count` builds and forget its older ones, then
// remove every file no kept build of any target lists. A file newer than
// graceMs stays: a build being kept by another process writes its files
// before its manifest.
function prune(target, count, root = ROOT, graceMs = 10 * 60 * 1000) {
  const age = id => fs.statSync(buildPath(target, id, root)).mtimeMs;
  const old = list(target, root).sort((a, b) => age(b) - age(a)).slice(count);
  if (!old.length) return [];
  for (const id of old) fs.rmSync(buildPath(target, id, root), { force: true });
  const listed = new Set();
  let targets = [];
  try { targets = fs.readdirSync(path.join(root, 'builds')); } catch { /* nothing kept */ }
  for (const kept of targets) for (const id of list(kept, root))
    for (const digest of Object.values(JSON.parse(fs.readFileSync(buildPath(kept, id, root), 'utf8')).files)) listed.add(digest);
  for (const name of fs.readdirSync(path.join(root, 'files'))) {
    const file = path.join(root, 'files', name);
    if (!listed.has(name) && Date.now() - fs.statSync(file).mtimeMs > graceMs) fs.rmSync(file, { force: true });
  }
  return old;
}

// A kept build's manifest. Throws when this checkout has never made it.
function read(target, id, root = ROOT) {
  let text;
  try { text = fs.readFileSync(buildPath(target, id, root), 'utf8'); }
  catch { throw new Error(`No ${target} build ${id} is kept here. Kept: ${list(target, root).join(', ') || 'none'}.`); }
  return check(JSON.parse(text));
}

function list(target, root = ROOT) {
  try { return fs.readdirSync(path.join(root, 'builds', target)).filter(name => name.endsWith('.json')).map(name => name.slice(0, -5)).sort(); }
  catch { return []; }
}

module.exports = { ROOT, filePath, keep, read, list, text, identity, find, prune };
