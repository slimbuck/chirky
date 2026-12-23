'use strict';
// The browser's installed copy: web/install.js keeps a release, web/sw.js
// serves it. Both run here against a site and a browser store that exist
// only in this file. tools/install-browser.cjs checks the same in Chrome.
const assert = require('node:assert/strict'), fs = require('node:fs'), os = require('node:os'), path = require('node:path'), vm = require('node:vm');
const { pathToFileURL } = require('node:url');
const test = require('node:test');
const { hash } = require('../tools/build-manifest.cjs');

const SITE = 'https://chirky.test/play/';
// The page's module, loaded as a module whatever this Node makes of a .js
// file: a copy under a name that says so.
const copy = fs.mkdtempSync(path.join(os.tmpdir(), 'chirky-install-test-'));
fs.copyFileSync(path.join(__dirname, '../web/install.js'), path.join(copy, 'install.mjs'));
const installer = import(pathToFileURL(path.join(copy, 'install.mjs')).href);
test.after(() => fs.rmSync(copy, { recursive: true, force: true }));

// A browser: its Cache Storage, and a network that serves what a test puts
// in `served` (bytes, { status, body } or an Error to throw).
function browser() {
  const kept = new Map(), served = new Map(), asked = [];
  const cache = {
    async match(request) { const entry = kept.get(String(request.url || request)); return entry ? new Response(entry.body, { headers: entry.headers }) : undefined; },
    async put(request, response) { kept.set(String(request.url || request), { body: Buffer.from(await response.arrayBuffer()), headers: Object.fromEntries(response.headers) }); },
    async delete(request) { return kept.delete(String(request.url || request)); },
    async keys() { return [...kept.keys()].map(url => ({ url })); },
  };
  const fetch = async request => {
    const url = String(request.url || request); asked.push(url);
    const answer = served.get(url.split('?')[0]); // a site serves its page whatever the query
    if (answer instanceof Error) throw answer;
    if (answer === undefined) return new Response('not found', { status: 404 });
    return new Response(answer.body ?? answer, { status: answer.status || 200 });
  };
  return { env: { fetch, caches: { open: async () => cache }, crypto: globalThis.crypto }, kept, served, asked };
}

// Put a release on the site: its files, its build.json under its own
// fingerprint, and the entry page that names it.
const FILES = { 'index.html': 'page', 'player.js': 'player', 'launcher.wasm': 'launcher', 'catalog.json': 'catalog',
  'assets.json': 'list', 'configs.json': 'confs', 'runtime/assets/launcher/mascot.ppm': 'mascot',
  'alpha.js': 'alpha descriptor', 'alpha.wasm': 'alpha code', 'runtime/games/alpha/assets/level.txt': 'alpha level',
  'runtime/games/alpha/game.conf': 'alpha conf',
  'beta.js': 'beta descriptor', 'beta.wasm': 'beta code', 'runtime/games/beta/assets/level.txt': 'beta level' };
function release(served, id, changes = {}, games = ['alpha', 'beta']) {
  const files = { ...FILES, ...changes };
  const build = { id, games: Object.fromEntries(games.map(game => [game, {}])),
    files: Object.fromEntries(Object.entries(files).map(([name, text]) => [name, hash(text)])) };
  const text = JSON.stringify(build), identity = hash(text), prefix = `${SITE}releases/${identity}/`;
  for (const [name, body] of Object.entries(files)) if (!name.endsWith('.conf')) served.set(prefix + name, body);
  served.set(prefix + 'build.json', text);
  served.set(SITE, `<!doctype html><html><head>\n<base href="/play/releases/${identity}/">\n</head><body>${id}</body></html>`);
  return { build, identity, prefix };
}
const fileKey = digest => `${SITE}~install/file/${digest}`;

test('a page does the least that runs what changed', async () => {
  const { updatePlan, gameOf, releaseOf } = await installer;
  const web = (id, files = {}, games = ['alpha', 'beta']) => ({ id, games: Object.fromEntries(games.map(game => [game, {}])), files: { ...FILES, ...files } });
  const from = web('a1');
  assert.equal(updatePlan(from, from, 'alpha'), 'nothing');
  // The game on screen: its data, or its module.
  assert.equal(updatePlan(from, web('a2', { 'runtime/games/alpha/assets/level.txt': 'new', 'assets.json': 'new list' }), 'alpha'), 'game');
  assert.equal(updatePlan(from, web('a2', { 'alpha.wasm': 'new' }), 'alpha'), 'game');
  assert.equal(updatePlan(from, web('a2', { 'alpha.js': 'new' }), 'alpha'), 'game');
  // Another game's, or nobody in a game: only which build this is.
  assert.equal(updatePlan(from, web('a2', { 'alpha.wasm': 'new' }), 'beta'), 'adopt');
  assert.equal(updatePlan(from, web('a2', { 'runtime/games/alpha/game.conf': 'new', 'configs.json': 'new' }), null), 'adopt');
  assert.equal(updatePlan(from, { ...from, id: 'a2' }, 'alpha'), 'adopt');
  // The console's own files or the set of games: the page.
  for (const name of ['player.js', 'index.html', 'launcher.wasm', 'catalog.json', 'runtime/assets/launcher/mascot.ppm', 'install.js'])
    assert.equal(updatePlan(from, web('a2', { [name]: 'new' }), 'alpha'), 'page', name);
  assert.equal(updatePlan(from, web('a2', { 'gamma.wasm': 'code' }, ['alpha', 'beta', 'gamma']), 'alpha'), 'page');
  assert.equal(updatePlan(null, from, 'alpha'), 'page');

  assert.equal(gameOf(from, 'alpha.wasm'), 'alpha');
  assert.equal(gameOf(from, 'runtime/games/beta/assets/level.txt'), 'beta');
  for (const name of ['launcher.wasm', 'player.js', 'runtime/assets/launcher/mascot.ppm', 'constructor.js']) assert.equal(gameOf(from, name), null, name);
  const identity = 'ab'.repeat(32);
  assert.deepEqual(releaseOf(`${SITE}releases/${identity}/`), { prefix: `${SITE}releases/${identity}/`, identity });
  for (const base of [SITE, `${SITE}releases/short/`, `${SITE}releases/${identity}/runtime/`]) assert.equal(releaseOf(base), null, base);
});

test('a published console keeps its own files and each game that has been played', async () => {
  const { take, installed } = await installer, b = browser();
  const one = release(b.served, 'a1');
  const first = await take({ site: SITE }, b.env);
  assert.deepEqual([first.identity, first.changed, first.build.id], [one.identity, true, 'a1']);
  const record = await installed(SITE, b.env);
  assert.deepEqual([record.identity, record.prefix, record.id, record.held, record.games], [one.identity, one.prefix, 'a1', false, []]);
  assert.match(record.entry, /<base href="\/play\/releases\//);
  // The console's files and the build's own list; no game's, and never a .conf.
  const held = name => b.kept.has(fileKey(one.build.files[name]));
  for (const name of ['index.html', 'player.js', 'launcher.wasm', 'catalog.json', 'runtime/assets/launcher/mascot.ppm']) assert.ok(held(name), name);
  for (const name of ['alpha.wasm', 'beta.js', 'runtime/games/alpha/assets/level.txt']) assert.ok(!held(name), name);
  assert.ok(b.kept.has(fileKey(one.identity)));
  assert.ok(!b.asked.some(url => url.endsWith('.conf')));
  // Played: that game is kept, and stays kept when the next release comes.
  const again = await take({ site: SITE, also: ['alpha'] }, b.env);
  assert.equal(again.changed, false);
  assert.ok(held('alpha.wasm') && held('runtime/games/alpha/assets/level.txt') && !held('beta.wasm'));
  b.asked.length = 0;
  const two = release(b.served, 'a2', { 'alpha.wasm': 'alpha code 2', 'beta.wasm': 'beta code 2' });
  const next = await take({ site: SITE }, b.env);
  assert.deepEqual([next.changed, (await installed(SITE, b.env)).games], [true, ['alpha']]);
  // Only what differs was fetched: the page, the list of files and one module.
  assert.deepEqual(b.asked.sort(), [SITE, two.prefix + 'alpha.wasm', two.prefix + 'build.json'].sort());
  // What only the earlier release listed is gone.
  assert.ok(!b.kept.has(fileKey(one.build.files['alpha.wasm'])) && !b.kept.has(fileKey(one.identity)));
  assert.ok(b.kept.has(fileKey(two.build.files['alpha.wasm'])));
});

test('a held console keeps every game', async () => {
  const { take, installed } = await installer, b = browser();
  const one = release(b.served, 'a1');
  await take({ site: SITE, held: true }, b.env);
  const record = await installed(SITE, b.env);
  assert.deepEqual([record.held, record.games], [true, ['alpha', 'beta']]);
  for (const [name, digest] of Object.entries(one.build.files)) assert.equal(b.kept.has(fileKey(digest)), !name.endsWith('.conf'), name);
});

test('an install is whole or it did not happen', async () => {
  const { take, installed } = await installer, b = browser();
  const one = release(b.served, 'a1');
  await take({ site: SITE, held: true }, b.env);
  const before = new Map(b.kept);
  // A file that is not the one its build lists.
  const two = release(b.served, 'a2', { 'player.js': 'player 2', 'alpha.wasm': 'alpha 2' });
  b.served.set(two.prefix + 'player.js', 'something else');
  await assert.rejects(take({ site: SITE, held: true }, b.env), /player\.js is not the file its build lists/);
  assert.equal((await installed(SITE, b.env)).identity, one.identity);
  for (const [key, entry] of before) assert.deepEqual(b.kept.get(key), entry, key);
  // The connection goes part-way.
  b.served.set(two.prefix + 'player.js', new Error('network down'));
  await assert.rejects(take({ site: SITE, held: true }, b.env), /network down/);
  assert.equal((await installed(SITE, b.env)).identity, one.identity);
  // A build.json that is not the one the page names.
  b.served.set(two.prefix + 'player.js', 'player 2');
  const list = b.served.get(two.prefix + 'build.json');
  b.kept.delete(fileKey(two.identity)); b.served.set(two.prefix + 'build.json', list.replace('a2', 'a3'));
  await assert.rejects(take({ site: SITE, held: true }, b.env), /build\.json is not the file its build lists/);
  // Whole: now it is the second.
  b.served.set(two.prefix + 'build.json', list);
  assert.equal((await take({ site: SITE, held: true }, b.env)).changed, true);
  assert.equal((await installed(SITE, b.env)).identity, two.identity);
});

test('a site that cannot serve its page says why', async () => {
  const { take, serving } = await installer, b = browser();
  b.served.set(SITE, { status: 422, body: 'This workshop could not build the browser console.\n\ngame.c:3:1: error' });
  await assert.rejects(take({ site: SITE }, b.env), /could not build the browser console\.\n\ngame\.c:3:1: error/);
  b.served.set(SITE, '<html><head></head></html>');
  await assert.rejects(serving(SITE, b.env), /names no release/);
});

// The service worker, run as a browser would with the store `take` filled.
function worker(b, site = SITE) {
  const listeners = {}, timers = [];
  const context = vm.createContext({ URL, Response, Promise, Error, Object, Map,
    caches: b.env.caches, fetch: b.env.fetch, setTimeout: fn => { timers.push(fn); },
    self: { registration: { scope: site }, addEventListener: (name, fn) => { listeners[name] = fn; }, skipWaiting() {}, clients: { claim() {} } } });
  vm.runInContext(fs.readFileSync(path.join(__dirname, '../web/sw.js'), 'utf8'), context);
  // What the worker answers, or undefined when it leaves the request alone.
  const ask = (url, mode = 'cors', method = 'GET') => {
    let answer;
    listeners.fetch({ request: { url, mode, method }, respondWith(promise) { answer = promise; } });
    return answer;
  };
  return { ask, timers, page: async url => (await ask(url, 'navigate')).text() };
}

test('the service worker starts a held console from what is installed', async () => {
  const { take } = await installer, b = browser();
  const w = worker(b);
  // Nothing installed: the site.
  release(b.served, 'a1');
  assert.match(await w.page(SITE), /<body>a1</);
  await take({ site: SITE, held: true }, b.env);
  release(b.served, 'a2', { 'player.js': 'player 2' });
  b.asked.length = 0;
  assert.match(await w.page(SITE), /<body>a1</);
  assert.match(await w.page(SITE + '?game=alpha'), /<body>a1</);
  assert.match(await w.page(SITE + 'index.html'), /<body>a1</);
  assert.deepEqual(b.asked, []);
  // Asked for, the site's page: even when it is a refusal.
  assert.match(await w.page(SITE + '?update'), /<body>a2</);
  b.served.set(SITE, { status: 422, body: 'could not build' });
  assert.equal(await w.page(SITE + '?update&game=alpha'), 'could not build');
  // And with no site to ask, what is installed.
  b.served.set(SITE, new Error('offline'));
  assert.match(await w.page(SITE + '?update'), /<body>a1</);
});

test('the service worker starts a published console from its site, and from what is installed when the site does not answer', async () => {
  const { take } = await installer, b = browser();
  const w = worker(b);
  release(b.served, 'a1');
  await take({ site: SITE }, b.env);
  assert.match(await w.page(SITE), /<body>a1</);
  // A new release is what starts next.
  release(b.served, 'a2', { 'player.js': 'player 2' });
  assert.match(await w.page(SITE + '?game=alpha'), /<body>a2</);
  // No network, a failing site, a site that takes too long: the installed one.
  b.served.set(SITE, new Error('offline'));
  assert.match(await w.page(SITE), /<body>a1</);
  b.served.set(SITE, { status: 503, body: 'unavailable' });
  assert.match(await w.page(SITE), /<body>a1</);
  const fetch = b.env.fetch; let slow;
  const slowWorker = worker({ ...b, env: { ...b.env, fetch: request => new Promise(resolve => { slow = () => resolve(fetch(request)); }) } });
  const waiting = slowWorker.page(SITE);
  await new Promise(resolve => setImmediate(resolve));
  slowWorker.timers.forEach(fire => fire());
  assert.match(await waiting, /<body>a1</);
  slow();
});

test('the service worker serves a kept release by fingerprint and leaves the rest to the site', async () => {
  const { take } = await installer, b = browser();
  const w = worker(b), one = release(b.served, 'a1');
  await take({ site: SITE, also: ['alpha'] }, b.env);
  b.asked.length = 0;
  const wasm = await w.ask(one.prefix + 'alpha.wasm');
  assert.deepEqual([await wasm.text(), wasm.headers.get('Content-Type'), wasm.headers.get('Content-Length')], ['alpha code', 'application/wasm', '10']);
  assert.equal((await w.ask(one.prefix + 'player.js')).headers.get('Content-Type'), 'text/javascript; charset=utf-8');
  assert.equal((await w.ask(one.prefix + 'runtime/assets/launcher/mascot.ppm')).headers.get('Content-Type'), 'application/octet-stream');
  assert.equal(JSON.parse(await (await w.ask(one.prefix + 'build.json')).text()).id, 'a1');
  assert.deepEqual(b.asked, []);
  // A game that is not kept, a path the build does not list, a release that
  // is not here: the site.
  assert.equal(await (await w.ask(one.prefix + 'beta.wasm')).text(), 'beta code');
  assert.equal((await w.ask(one.prefix + 'nothing.js')).status, 404);
  const other = `${SITE}releases/${'cd'.repeat(32)}/player.js`;
  b.served.set(other, 'another release');
  assert.equal(await (await w.ask(other)).text(), 'another release');
  assert.deepEqual(b.asked, [one.prefix + 'beta.wasm', one.prefix + 'nothing.js', other]);
  // Not its business: another address, another method, the store's own keys.
  for (const [url, mode, method] of [['https://chirky.test/api/link/stream', 'cors', 'GET'], ['https://chirky.test/', 'navigate', 'GET'],
    [SITE + 'build.json', 'cors', 'GET'], [SITE + 'sw.js', 'cors', 'GET'], [one.prefix + 'alpha.wasm', 'cors', 'POST'], [SITE + 'other.html', 'navigate', 'GET']])
    assert.equal(w.ask(url, mode, method), undefined, url);
});

test('the installer and the service worker name the store the same way', () => {
  const source = name => fs.readFileSync(path.join(__dirname, '../web', name), 'utf8');
  const name = text => /const STORE="([^"]+)"/.exec(text)[1];
  assert.equal(name(source('install.js')), name(source('sw.js')));
  for (const file of ['install.js', 'sw.js']) assert.match(source(file), /new URL\("~install\/"\+name,site\)\.href/, file);
  // The worker only reads: an install is a page's to make, whole.
  assert.doesNotMatch(source('sw.js'), /\.put\(|\.delete\(/);
  // Saves are not the installed copy's to touch.
  for (const file of ['install.js', 'sw.js']) assert.doesNotMatch(source(file), /localStorage|chirky\.save/, file);
});
