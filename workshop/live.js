"use strict";
// Live updates (docs/workshop.md, stage 4). The workshop watches the tree.
// When what a build is made from changes, each console that is following is
// brought to the tree as it is now: the targets with a follower are built,
// and only if every build succeeds is anything sent. A Pi gets the files
// that differ (./deploy.js); a tab is told to take what this workshop now
// serves. Each restarts the least that runs the change. A console that is
// not following is pinned: nothing here ever touches it.

const fs = require("fs");
const path = require("path");

const HISTORY = 30;
const SETTLE_MS = 250;
// Never a build's input, and busy: what a build writes, and git's own files.
const IGNORED = /^(build|\.git|\.claude|node_modules)(\/|$)|^workshop\/captures\//;

// What a tab running the browser build `from` does to run `to`:
//   "nothing"  it is that build already
//   "refresh"  nothing it has on screen changed; it reads which build it is
//   "reload"   the game on screen changed: its files and module again
//   "restart"  the console itself changed, or the set of games: the page again
// showing: the game the tab is in, or null. from: null when this workshop
// does not know the build the tab is running.
function tabPlan(from, to, showing) {
  if (!from) return "restart";
  if (from.id === to.id) return "nothing";
  const changed = new Set();
  for (const name of new Set([...Object.keys(from.files), ...Object.keys(to.files)])) {
    if (from.files[name] === to.files[name]) continue;
    // Lists made from the games' files; the tab asks for them again.
    if (name === "assets.json" || name === "configs.json") continue;
    const game = /^runtime\/games\/([^/]+)\//.exec(name)?.[1] ?? /^([^/]+)\.wasm$/.exec(name)?.[1];
    if (!game || !(game in from.games) || !(game in to.games)) return "restart";
    changed.add(game);
  }
  return showing && changed.has(showing) ? "reload" : "refresh";
}

// Calls `changed` when a file that could be a build's input is written.
function watch(root, changed) {
  const watcher = fs.watch(root, { recursive: true }, (_event, name) => {
    if (!name || !IGNORED.test(name.split(path.sep).join("/"))) changed();
  });
  watcher.on("error", (error) => console.error(`Watching ${root} stopped: ${error.message}`));
  return watcher;
}

// What a console is called here for as long as it matters: a Pi by its
// name; a tab by the key it keeps across reloads, so a tab the workshop has
// just reloaded is still the one that was following.
const keyOf = (entry) => entry.target === "web" ? `tab:${entry.key}` : entry.name;
const buildOf = (entry) => entry.status?.build || entry.hello?.build || null;

class Live {
  // identity(): what the tree would build now ({ id, source }).
  // buildPi(), buildWeb(): make that target and resolve with its manifest;
  //   reject with the compiler's message.
  // installPi(device, build): put a Pi build on a Pi; resolves with { output }.
  // devices: the configured Pis. links: ./link.js. inTurn: runs one build or
  // install at a time, shared with everything else that builds.
  constructor({ identity, buildPi, buildWeb, installPi, devices, links, inTurn, say = console.log, settleMs = SETTLE_MS }) {
    Object.assign(this, { identity, buildPi, buildWeb, installPi, devices, links, inTurn, say, settleMs });
    this.following = new Set(); // keyOf
    this.sent = new Map();      // keyOf -> the source digest last sent there
    this.webBuilds = new Map(); // id -> manifest: the browser builds seen here
    this.updates = [];
    this.timer = null;
  }

  isFollowing(entry) { return this.following.has(keyOf(entry)); }

  // The consoles named, or a refusal that names the ones there are.
  entries(names) {
    return names.map((name) => this.links.find(name));
  }

  // Start following: each console is brought to the tree now.
  async follow(names) {
    const entries = this.entries(names);
    for (const entry of entries) {
      if (entry.target === "web" && !entry.linked) throw Object.assign(new Error(`${entry.name} is not linked.`), { status: 503 });
      this.following.add(keyOf(entry));
    }
    const update = await this.pass(`following ${entries.map((entry) => entry.name).join(", ")}`);
    return { following: this.names(), update };
  }

  pin(names) {
    for (const entry of this.entries(names)) { this.following.delete(keyOf(entry)); this.sent.delete(keyOf(entry)); }
    return { following: this.names() };
  }

  names() { return this.links.all().filter((entry) => this.isFollowing(entry)).map((entry) => entry.name); }

  // A build put on a Pi by some other route (Install, a playtest): it is
  // what that Pi has, so the next pass sends it nothing it already holds.
  noted(name, build) { if (this.following.has(name)) this.sent.set(name, build.source); }

  // A browser build this workshop has seen, so a tab running it can be
  // compared with the next one.
  remember(build) {
    if (!build || build.target !== "web") return;
    this.webBuilds.delete(build.id); this.webBuilds.set(build.id, build);
    for (const id of [...this.webBuilds.keys()].slice(0, -HISTORY)) this.webBuilds.delete(id);
  }

  // A file changed, or a console arrived: look once things are quiet.
  changed(reason = "files changed") {
    if (!this.following.size) return;
    clearTimeout(this.timer);
    this.timer = setTimeout(() => { this.pass(reason).catch((error) => this.say(`Live update failed: ${error.message}`)); }, this.settleMs);
  }

  stop() { clearTimeout(this.timer); }

  // Bring every following console that is not on the tree's build to it.
  // Resolves with what was done, or null when there was nothing to do.
  pass(reason) {
    return this.inTurn(async () => {
      if (!this.following.size) return null;
      const tree = this.identity();
      const pis = this.devices.filter((device) => this.following.has(device.name) && this.sent.get(device.name) !== tree.source);
      const tabs = this.links.all().filter((entry) => entry.target === "web" && entry.linked && this.isFollowing(entry) &&
        buildOf(entry) !== tree.id && this.sent.get(keyOf(entry)) !== tree.source);
      if (!pis.length && !tabs.length) return null;
      const started = Date.now();
      const update = { at: new Date().toISOString(), reason, build: tree.id, ok: true, error: null, consoles: {} };
      let pi = null, web = null;
      try {
        // Every target first: an edit that does not compile reaches nobody.
        if (pis.length) pi = await this.buildPi();
        if (tabs.length) { web = await this.buildWeb(); this.remember(web); }
      } catch (error) {
        Object.assign(update, { ok: false, error: error.message });
        return this.record(update, started);
      }
      update.build = (pi || web).id;
      const done = (name, text, ok = true) => { update.consoles[name] = text; if (!ok) update.ok = false; };
      await Promise.all([
        ...pis.map(async (device) => {
          try {
            const result = await this.installPi(device, pi);
            this.sent.set(device.name, pi.source);
            done(device.name, result.output);
          } catch (error) { done(device.name, `Not updated: ${error.message}`, false); }
        }),
        ...tabs.map(async (entry) => {
          const showing = entry.status?.game || null;
          const action = tabPlan(this.webBuilds.get(buildOf(entry)), web, showing);
          try {
            // A page from before `restart` existed loads again on `reload`.
            if (action === "restart") await entry.command("restart").catch(() => entry.command("reload"));
            else if (action !== "nothing") await entry.command(action);
            this.sent.set(keyOf(entry), web.source);
            done(entry.name, { nothing: `${entry.name} already has build ${web.id}.`,
              refresh: `${entry.name} now has build ${web.id}: nothing it is showing changed.`,
              reload: `${entry.name} now has build ${web.id}: ${showing} started again.`,
              restart: `${entry.name} is loading build ${web.id}: the page started again.` }[action]);
          } catch (error) { done(entry.name, `Not updated: ${error.message}`, false); }
        })]);
      return this.record(update, started);
    });
  }

  record(update, started) {
    update.seconds = Math.round((Date.now() - started) / 100) / 10;
    this.updates.push(update);
    if (this.updates.length > HISTORY) this.updates.shift();
    this.say(update.error ? `Live update (${update.reason}): nothing sent.\n${update.error}` :
      `Live update (${update.reason}), build ${update.build}, ${update.seconds} s:\n${Object.values(update.consoles).map((text) => `  ${text}`).join("\n")}`);
    return update;
  }

  state() { return { following: this.names(), updates: this.updates }; }
}

module.exports = { Live, tabPlan, watch, keyOf, IGNORED };
