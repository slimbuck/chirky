"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { Live, watch, IGNORED } = require("./live");
const { Console, Links } = require("./link");

const web = (id, files, games = ["alpha", "beta"]) => ({ target: "web", id, source: `source of ${id}`,
  games: Object.fromEntries(games.map((game) => [game, {}])),
  files: { "index.html": "page", "player.js": "player", "launcher.wasm": "launcher", "catalog.json": "catalog", "assets.json": "list", "configs.json": "confs",
    "alpha.js": "descriptor", "alpha.wasm": "alpha code", "runtime/games/alpha/assets/level.txt": "alpha level",
    "beta.js": "descriptor", "beta.wasm": "beta code", "runtime/games/beta/game.conf": "beta conf", ...files } });

// A workshop with one Pi that is never reached and whatever tabs a test opens.
function fixture() {
  const links = new Links([{ name: "pi-1", host: "pi-1.local", user: "retro", remoteRoot: "/home/retro/chirky" }],
    () => Object.assign(new (require("node:events").EventEmitter)(), { stdin: new (require("node:stream").PassThrough)(),
      stdout: new (require("node:stream").PassThrough)(), stderr: new (require("node:stream").PassThrough)(), kill() {} }));
  const log = { builds: [], installs: [], said: [] };
  let turn = Promise.resolve();
  const state = { tree: { id: "a1", source: "s1" }, fail: null, files: {} };
  const live = new Live({ links, devices: [{ name: "pi-1" }], settleMs: 5, say: (text) => log.said.push(text),
    identity: () => state.tree,
    inTurn: (work) => { const result = turn.then(work); turn = result.catch(() => {}); return result; },
    buildPi: async () => { log.builds.push("pi"); if (state.fail) throw new Error(state.fail); return { target: "pi", ...state.tree }; },
    buildWeb: async () => { log.builds.push("web"); if (state.fail) throw new Error(state.fail); return web(state.tree.id, state.files); },
    installPi: async (device, build) => { log.installs.push(`${device.name} ${build.id}`); return { output: `Installed build ${build.id} on ${device.name}.` }; },
    // The server's waits until the tab says it is that build (server.js).
    updateTab: async (entry, build) => { await entry.command("update"); return `${entry.name} now has build ${build.id}.`; } });
  // A tab as the player would be: it answers commands. What it does to
  // take a build is its own (tests/install.test.cjs).
  const tab = (id, key, build = "a1") => {
    const sent = [], request = new (require("node:events").EventEmitter)();
    links.stream(request, { writeHead() {}, write(text) { if (text.startsWith("data: ")) sent.push(JSON.parse(text.slice(6))); }, end() {} }, id, key);
    const entry = links.tabs.get(id);
    const commands = [];
    const write = entry.write;
    entry.write = (text) => {
      write(text);
      const message = JSON.parse(text); commands.push(message.command);
      queueMicrotask(() => entry.receive(JSON.stringify({ type: "result", id: message.id, ok: true })));
    };
    entry.receive(JSON.stringify({ type: "hello", link: 1, target: "web", build }));
    entry.receive(JSON.stringify({ type: "status", mode: "launcher", game: "", build }));
    return { entry, commands, close: () => request.emit("close") };
  };
  return { links, live, log, state, tab, stop: () => { live.stop(); links.stop(); } };
}

test("a console is pinned until it is told to follow, and then is brought to the tree", async () => {
  const f = fixture();
  try {
    const one = f.tab("page-one-0001", "tab-key-0001");
    // Nobody follows: a change builds nothing and reaches nobody.
    f.state.tree = { id: "a2", source: "s2" };
    assert.equal(await f.live.pass("files changed"), null);
    assert.deepEqual([f.log.builds, f.log.installs, one.commands], [[], [], []]);
    // The Pi follows: only its target is built, and only it is sent anything.
    const first = await f.live.follow(["pi-1"]);
    assert.deepEqual(first.following, ["pi-1"]);
    assert.deepEqual([f.log.builds, f.log.installs, one.commands], [["pi"], ["pi-1 a2"], []]);
    assert.equal(first.update.consoles["pi-1"], "Installed build a2 on pi-1.");
    // Nothing new: nothing done.
    assert.equal(await f.live.pass("files changed"), null);
    // The tab follows too: its target is built, and it is told to take it.
    const second = await f.live.follow(["web-1"]);
    assert.deepEqual(second.following, ["pi-1", "web-1"]);
    assert.deepEqual([f.log.builds.slice(1), f.log.installs.length, one.commands], [["web"], 1, ["update"]]);
    assert.equal(second.update.consoles["web-1"], "web-1 now has build a2.");
    // Pinned again, it is left alone whatever changes.
    f.live.pin(["web-1", "pi-1"]);
    f.state.tree = { id: "a3", source: "s3" };
    assert.equal(await f.live.pass("files changed"), null);
    assert.deepEqual([f.log.installs.length, one.commands], [1, ["update"]]);
    await assert.rejects(f.live.follow(["web-9"]), /No console named "web-9"/);
  } finally { f.stop(); }
});

test("a tab that does not take the build is reported, and tried again", async () => {
  const f = fixture();
  try {
    const one = f.tab("page-one-0001", "tab-key-0001");
    await f.live.follow(["web-1"]);
    f.state.tree = { id: "a2", source: "s2" };
    const updateTab = f.live.updateTab;
    f.live.updateTab = async () => { throw new Error("web-1: Could not take the new build: network down"); };
    const failed = await f.live.pass("files changed");
    assert.deepEqual([failed.ok, failed.consoles["web-1"]], [false, "Not updated: web-1: Could not take the new build: network down"]);
    f.live.updateTab = updateTab;
    assert.equal((await f.live.pass("files changed")).consoles["web-1"], "web-1 now has build a2.");
    assert.ok(one.commands.length);
  } finally { f.stop(); }
});

test("a build that fails reaches no console, and says what the compiler said", async () => {
  const f = fixture();
  try {
    const one = f.tab("page-one-0001", "tab-key-0001");
    await f.live.follow(["pi-1", "web-1"]);
    f.log.installs.length = 0;
    f.state.tree = { id: "a2", source: "s2" };
    f.state.fail = "games/alpha/game.c:3:1: error: expected ';'";
    const failed = await f.live.pass("files changed");
    assert.deepEqual([failed.ok, failed.error, failed.consoles], [false, "games/alpha/game.c:3:1: error: expected ';'", {}]);
    assert.deepEqual([f.log.installs, one.commands], [[], []]);
    assert.match(f.log.said.at(-1), /nothing sent\.\ngames\/alpha\/game\.c:3:1: error/);
    // Mended: both get it.
    f.state.fail = null; f.state.tree = { id: "a3", source: "s3" };
    const mended = await f.live.pass("files changed");
    assert.equal(mended.ok, true);
    assert.deepEqual([f.log.installs, one.commands], [["pi-1 a3"], ["update"]]);
  } finally { f.stop(); }
});

test("a tab keeps its name and its following when its page loads again", async () => {
  const f = fixture();
  try {
    const one = f.tab("page-one-0001", "tab-key-0001");
    const two = f.tab("page-two-0001", "tab-key-0002");
    assert.deepEqual([one.entry.name, two.entry.name], ["web-1", "web-2"]);
    await f.live.follow(["web-1"]);
    // The console's own code changed: the tab is told, and loads its page.
    f.state.tree = { id: "a2", source: "s2" }; f.state.files = { "player.js": "new" };
    const update = await f.live.pass("files changed");
    assert.deepEqual([one.commands, two.commands], [["update"], []]);
    assert.equal(update.consoles["web-1"], "web-1 now has build a2.");
    // It goes, and comes back as a new page of the same tab on the new build.
    one.close();
    const again = f.tab("page-one-0002", "tab-key-0001", "a2");
    assert.equal(again.entry.name, "web-1");
    assert.equal(f.live.isFollowing(again.entry), true);
    assert.equal(await f.live.pass("web-1 arrived"), null);
    // A new tab takes a number of its own and starts pinned; so does a
    // second page showing a key that a live page already holds.
    const three = f.tab("page-three-001", "tab-key-0003"), copy = f.tab("page-copy-0001", "tab-key-0001");
    assert.deepEqual([three.entry.name, copy.entry.name], ["web-3", "web-4"]);
    assert.deepEqual([f.live.isFollowing(three.entry), f.live.names()], [false, ["web-1", "web-4"]]);
    assert.ok(new Console("x", "pi", "x"));
  } finally { f.stop(); }
});

test("a build put on a following Pi by another route is not sent again", async () => {
  const f = fixture();
  try {
    await f.live.follow(["pi-1"]);
    f.log.installs.length = 0;
    f.state.tree = { id: "a2", source: "s2" };
    f.live.noted("pi-1", { id: "a2", source: "s2" });
    assert.equal(await f.live.pass("files changed"), null);
    assert.deepEqual(f.log.installs, []);
  } finally { f.stop(); }
});

test("only files a build could be made from wake the watcher", async () => {
  for (const name of ["build/pi/build.json", ".git/index", "node_modules/x/y.js", "workshop/captures/a.png", ".claude/settings.json", "build"])
    assert.ok(IGNORED.test(name), name);
  for (const name of ["games/alpha/assets/level.txt", "src/console.c", "web/player.js", "Makefile", "workshop/server.js", "buildings.txt"])
    assert.ok(!IGNORED.test(name), name);
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "chirky-watch-"));
  fs.mkdirSync(path.join(root, "games", "alpha"), { recursive: true });
  fs.mkdirSync(path.join(root, "build"));
  let seen = 0;
  const watcher = watch(root, () => seen++);
  try {
    // The folders made a moment ago may still be reported; let that pass.
    await new Promise((resolve) => setTimeout(resolve, 400));
    seen = 0;
    fs.writeFileSync(path.join(root, "build", "made.o"), "x");
    await new Promise((resolve) => setTimeout(resolve, 300));
    assert.equal(seen, 0);
    fs.writeFileSync(path.join(root, "games", "alpha", "level.txt"), "x");
    for (let waited = 0; !seen && waited < 3000; waited += 50) await new Promise((resolve) => setTimeout(resolve, 50));
    assert.ok(seen > 0);
  } finally { watcher.close(); fs.rmSync(root, { recursive: true, force: true }); }
});
