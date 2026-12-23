// build/store: every file a build was made of, kept under its fingerprint,
// and every build's manifest. A deploy reads files from here, so an earlier
// build can be put back on a console after the build folder has moved on.
//
//   build/store/files/<sha256>
//   build/store/builds/<target>/<id>.json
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
  fs.writeFileSync(record, JSON.stringify(build, null, 2) + '\n');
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

module.exports = { ROOT, filePath, keep, read, list };
