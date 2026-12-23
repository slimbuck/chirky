// The build's identity: one id for one tree, on every target.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const test = require('node:test');
const { execFileSync } = require('node:child_process');
const { identity, manifest, check, hash } = require('../tools/build-manifest.cjs');

function tree(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'chirky-identity-test-'));
  t.after(() => {
    assert.equal(path.dirname(fs.realpathSync(root)), fs.realpathSync(os.tmpdir()));
    fs.rmSync(root, { recursive:true, force:true });
  });
  const write = (name, text) => {
    const file = path.join(root, name);
    fs.mkdirSync(path.dirname(file), { recursive:true }); fs.writeFileSync(file, text);
  };
  const git = (...args) => execFileSync('git', ['-c', 'user.name=test', '-c', 'user.email=test@example.invalid',
    '-c', 'commit.gpgsign=false', ...args], { cwd:root, encoding:'utf8' });
  write('Makefile', 'all:\n'); write('src/console.c', 'int console;\n');
  write('games/one/game.c', 'int one;\n'); write('games/one/game.conf', 'id=one\n');
  write('games/one/assets/level.txt', '#\n'); write('games/one/README.md', 'One\n');
  write('games/two/game.c', 'int two;\n'); write('games/two/game.conf', 'id=two\n');
  write('games/one/art/source.png', 'large'); write('games/one/editor.json', '{}');
  write('web/player.js', '// player\n'); write('web/README.md', 'Web\n');
  write('tools/web-assets.js', '// packs\n'); write('tools/browser-check.cjs', '// checks\n');
  write('docs/notes.md', 'notes\n'); write('.gitignore', '/build/\n');
  git('init', '-q'); git('add', '-A'); git('commit', '-q', '-m', 'first');
  const data = ['games/one/game.conf', 'games/one/assets/level.txt', 'games/two/game.conf'];
  return { root, write, read:() => identity({ root, games:['one', 'two'], data }) };
}

test('a clean tree is identified by its commit alone', t => {
  const f = tree(t), made = f.read();
  assert.equal(made.sourceDirty, false);
  assert.equal(made.id, made.sourceCommit.slice(0, 7));
  assert.deepEqual(Object.keys(made.games), ['one', 'two']);
  assert.deepEqual(f.read(), made, 'reading twice gives the same identity');
});

test('files that are not build inputs do not change the identity', t => {
  const f = tree(t), made = f.read();
  f.write('docs/notes.md', 'more notes\n'); f.write('build/web/out.wasm', 'built'); f.write('workshop/config.local.json', '{}');
  f.write('web/README.md', 'Web, described\n'); f.write('tools/browser-check.cjs', '// checks more\n'); f.write('tools/new-tool.cjs', '// new\n');
  f.write('games/one/README.md', 'One, described\n'); f.write('games/one/art/source.png', 'larger'); f.write('games/one/editor.json', '{"a":1}');
  assert.deepEqual(f.read(), made);
  for (const [name, text] of [['web/player.js', '// player 2\n'], ['tools/web-assets.js', '// packs more\n'], ['Makefile', 'all: more\n']]) {
    const before = fs.readFileSync(path.join(f.root, name), 'utf8');
    f.write(name, text);
    assert.equal(f.read().sourceDirty, true, name); assert.notEqual(f.read().id, made.id, name);
    f.write(name, before);
  }
  assert.deepEqual(f.read(), made);
});

test('a modified tree says so, and two different modifications read differently', t => {
  const f = tree(t), clean = f.read();
  f.write('src/console.c', 'int console=1;\n');
  const first = f.read();
  assert.equal(first.sourceDirty, true);
  assert.match(first.id, new RegExp(`^${clean.id}\\+[a-f0-9]{4}$`));
  assert.deepEqual(first.games, clean.games, 'console code is not a game');
  f.write('src/console.c', 'int console=2;\n');
  assert.notEqual(f.read().id, first.id);
  f.write('src/console.c', 'int console;\n');
  assert.deepEqual(f.read(), clean, 'restoring the file restores the identity');
});

test('a game has its own source and data digests', t => {
  const f = tree(t), clean = f.read();
  f.write('games/one/assets/level.txt', '##\n');
  const data = f.read();
  assert.notEqual(data.games.one.data, clean.games.one.data);
  assert.equal(data.games.one.source, clean.games.one.source);
  assert.deepEqual(data.games.two, clean.games.two);
  f.write('games/one/assets/level.txt', '#\n'); f.write('games/one/game.c', 'int one=1;\n');
  const source = f.read();
  assert.notEqual(source.games.one.source, clean.games.one.source);
  assert.equal(source.games.one.data, clean.games.one.data);
  f.write('games/one/game.c', 'int one;\n'); f.write('games/one/README.md', 'One, described\n');
  assert.deepEqual(f.read().games, clean.games, 'a game\'s documents are neither');
  f.write('games/one/new.h', '#define NEW 1\n');
  assert.notEqual(f.read().games.one.source, clean.games.one.source, 'a file not yet committed counts');
});

test('the manifest carries the identity for either target and rejects a mismatch', t => {
  const f = tree(t), made = f.read(), files = { 'b.wasm':hash('b'), 'a.js':hash('a') };
  const web = manifest('web', made, files), pi = manifest('pi', made, { 'build/chirky-host':hash('host') });
  assert.equal(web.id, pi.id); assert.equal(web.source, pi.source); assert.deepEqual(web.games, pi.games);
  assert.deepEqual(Object.keys(web.files), ['a.js', 'b.wasm']);
  assert.deepEqual(Object.keys(web).slice(0, 3), ['version', 'target', 'id'], 'a console reads the id from the start of the file');
  assert.throws(() => check({ ...web, id:'0000000' }), /does not match/);
  assert.throws(() => check({ ...web, version:1 }), /version 1/);
  assert.throws(() => check({ ...web, target:'desktop' }), /target/);
  assert.throws(() => manifest('web', made, { 'a.js':'not a digest' }), /Bad digest/);
});
