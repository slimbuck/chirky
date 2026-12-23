'use strict';
const assert = require('node:assert/strict'), fs = require('node:fs'), os = require('node:os'), path = require('node:path'), test = require('node:test');
const { hash, manifest } = require('../tools/build-manifest.cjs');
const store = require('../tools/build-store.cjs');
const toolchain = require('../tools/pi-toolchain.cjs');

function folder(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'chirky-store-test-'));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  return root;
}
const made = (id, source) => ({ id, sourceCommit: id.padEnd(40, '0'), sourceDirty: false, source: hash(source), games: {} });

test('a kept build can be read back after the build folder has moved on', t => {
  const root = folder(t), out = path.join(root, 'out'), kept = path.join(root, 'store');
  fs.mkdirSync(path.join(out, 'build'), { recursive: true });
  fs.writeFileSync(path.join(out, 'build', 'chirky-host'), 'first');
  fs.writeFileSync(path.join(out, 'shared.png'), 'shared');
  const files = () => ({ 'build/chirky-host': hash(fs.readFileSync(path.join(out, 'build', 'chirky-host'))), 'shared.png': hash('shared') });
  const first = manifest('pi', made('1111111', 'a'), files());
  store.keep(out, first, kept);
  fs.writeFileSync(path.join(out, 'build', 'chirky-host'), 'second');
  const second = manifest('pi', made('2222222', 'b'), files());
  store.keep(out, second, kept);
  assert.deepEqual(store.list('pi', kept), ['1111111', '2222222']);
  assert.deepEqual(store.list('web', kept), []);
  assert.deepEqual(store.read('pi', '1111111', kept), first);
  assert.equal(fs.readFileSync(store.filePath(first.files['build/chirky-host'], kept), 'utf8'), 'first');
  assert.equal(fs.readFileSync(store.filePath(second.files['build/chirky-host'], kept), 'utf8'), 'second');
  // One copy of a file two builds share.
  assert.equal(fs.readdirSync(path.join(kept, 'files')).length, 3);
  assert.throws(() => store.read('pi', '3333333', kept), /No pi build 3333333 is kept here\. Kept: 1111111, 2222222\./);
});

test('a file that changed under a build is not kept as that build', t => {
  const root = folder(t), out = path.join(root, 'out');
  fs.mkdirSync(out);
  fs.writeFileSync(path.join(out, 'a'), 'now');
  assert.throws(() => store.keep(out, manifest('pi', made('1111111', 'a'), { a: hash('then') }), path.join(root, 'store')), /changed while/);
});

test('the Pi toolchain check says what is missing', t => {
  const root = folder(t);
  const found = toolchain.problems(path.join(root, 'zig'), root);
  assert.equal(found.length, 2);
  assert.match(found[0], /^zig \d+\.\d+\.\d+ is not at /);
  assert.match(found[1], /lib\/libdrm\.so\.2.*include\/GLES2\/gl2\.h/);
});
