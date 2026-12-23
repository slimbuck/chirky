"use strict";
// What /play/ serves: the build folder's build as a release, and the last
// few releases after the build folder has moved on (site.js).
const { test } = require("node:test"), assert = require("node:assert/strict");
const fs = require("node:fs"), os = require("node:os"), path = require("node:path");
const { hash, manifest } = require("../tools/build-manifest.cjs");
const store = require("../tools/build-store.cjs");
const { Site, KEPT } = require("./site");

function fixture(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "chirky-site-test-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const out = path.join(root, "web"), kept = path.join(root, "store");
  let made = 0;
  // Leave a build in the build folder, as `make web` does.
  const build = (id, files, target = "web") => {
    const digests = {};
    for (const [name, text] of Object.entries(files)) {
      fs.mkdirSync(path.dirname(path.join(out, name)), { recursive: true });
      fs.writeFileSync(path.join(out, name), text); digests[name] = hash(text);
    }
    const listed = manifest(target, { id, sourceCommit: id.padEnd(40, "0"), sourceDirty: false, source: hash(id), games: {} }, digests);
    fs.writeFileSync(path.join(out, "build.json"), store.text(listed));
    // A later build is later, whatever the clock's grain.
    const at = new Date(Date.now() + 1000 * ++made); fs.utimesSync(path.join(out, "build.json"), at, at);
    return listed;
  };
  return { site: new Site(out, kept), build, out, kept };
}
const PAGE = "<!doctype html>\n<html>\n<head>\n<title>Chirky</title>\n</head>\n<body></body>\n</html>\n";

test("the play page names the release of the build folder's build", t => {
  const f = fixture(t);
  const first = f.build("1111111", { "index.html": PAGE, "player.js": "one", "runtime/games/alpha/level.txt": "level" });
  const now = f.site.current();
  assert.deepEqual([now.build, now.identity], [first, hash(store.text(first))]);
  assert.equal(f.site.current(), now, "Nothing is read again while the build folder is the same");
  const page = f.site.entry(now.identity, "/play/releases/", '\n<meta name="chirky-workshop" content="/api/link">');
  assert.equal(page, PAGE.replace("<head>", `<head>\n<base href="/play/releases/${now.identity}/">\n<meta name="chirky-workshop" content="/api/link">`));
  assert.equal(fs.readFileSync(f.site.file(now.identity, "player.js"), "utf8"), "one");
  assert.equal(fs.readFileSync(f.site.file(now.identity, "runtime/games/alpha/level.txt"), "utf8"), "level");
  // Only what the build lists, by the name it lists it under.
  for (const name of ["build.json", "../web/player.js", "nothing.js", "constructor", "runtime"]) assert.equal(f.site.file(now.identity, name), null, name);
});

test("a page goes on finding its release after the build folder has moved on", t => {
  const f = fixture(t);
  f.build("1111111", { "index.html": PAGE, "player.js": "one" });
  const first = f.site.current();
  f.build("2222222", { "index.html": PAGE, "player.js": "two" });
  const second = f.site.current();
  assert.notEqual(second.identity, first.identity);
  assert.equal(fs.readFileSync(f.site.file(first.identity, "player.js"), "utf8"), "one");
  assert.equal(fs.readFileSync(f.site.file(second.identity, "player.js"), "utf8"), "two");
  // A workshop started later still has them; one it never made, it has not.
  const later = new Site(f.out, f.kept);
  assert.equal(later.build(first.identity).id, "1111111");
  assert.equal(fs.readFileSync(later.file(first.identity, "player.js"), "utf8"), "one");
  assert.equal(later.build("ab".repeat(32)), null);
  assert.equal(later.file("ab".repeat(32), "player.js"), null);
});

test("the workshop keeps its last releases and forgets older ones", t => {
  const f = fixture(t);
  const made = [];
  for (let n = 0; n < KEPT + 2; n++) {
    f.build(String(1000000 + n), { "index.html": PAGE, "player.js": `player ${n}` });
    made.push(f.site.current().identity);
  }
  assert.equal(store.list("web", f.kept).length, KEPT);
  assert.equal(f.site.build(made[0]), null);
  assert.equal(f.site.build(made[1]), null);
  assert.equal(f.site.build(made[2]).id, "1000002");
  assert.equal(f.site.build(made.at(-1)).id, String(1000000 + KEPT + 1));
});

test("a page that is already pinned, or a build for another target, is refused", t => {
  const f = fixture(t);
  f.build("1111111", { "index.html": PAGE.replace("<head>", '<head>\n<base href="/elsewhere/">') });
  const now = f.site.current();
  assert.throws(() => f.site.entry(now.identity, "/play/releases/"), /one unbased head/);
  f.build("2222222", { "index.html": PAGE }, "pi");
  assert.throws(() => f.site.current(), /is not a browser build/);
});
