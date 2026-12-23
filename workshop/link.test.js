"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const zlib = require("node:zlib");
const { EventEmitter } = require("node:events");
const { PassThrough } = require("node:stream");
const { Console, Links, png, agentName } = require("./link");
const saves = require("./saves");

// A console that answers as src/link.c does, holding saves in memory.
function fakeConsole(name = "pi-1", records = {}) {
  const entry = new Console(name, "pi", "pi-1.local"), sent = [];
  entry.status = { type: "status", mode: "launcher", game: "" };
  entry.write = (text) => {
    const message = JSON.parse(text); sent.push(message.command);
    const words = message.command.split(" "), reply = { type: "result", id: message.id, ok: true };
    const held = (game) => records[game] ??= {};
    if (words[0] === "saves") reply.records = Object.entries(held(words[1])).map(([name, data]) => ({ name, size: data.length }));
    else if (words[1] === "get") reply.data = held(words[2])[words[3]].toString("base64");
    else if (words[1] === "put") held(words[2])[words[3]] = Buffer.from(message.data, "base64");
    else if (words[1] === "clear") delete held(words[2])[words[3]];
    else if (words[0] === "launch" && words[1] === "nothing") Object.assign(reply, { ok: false, error: 'No game named "nothing"' });
    else if (words[0] === "launch") entry.status.game = words[1];
    else if (words[0] === "menu") entry.status.game = "";
    else if (words[0] === "snapshot") queueMicrotask(() => entry.receive(JSON.stringify(
      { type: "snapshot", id: message.id, width: 2, height: 1, data: Buffer.from([1, 2, 3, 4, 5, 6]).toString("base64") })));
    queueMicrotask(() => entry.receive(JSON.stringify(reply)));
  };
  entry.receive(JSON.stringify({ type: "hello", link: 1, target: "pi", name: "pi-1.local", build: "abc1234" }));
  return { entry, sent, records };
}

test("a console's lines become what it is, what it shows and what it wrote", () => {
  const entry = new Console("pi-1", "pi", "pi-1.local");
  entry.write = () => {};
  assert.equal(entry.linked, false);
  entry.receive('{"type":"hello","link":1,"build":"abc1234"}');
  entry.receive('{"type":"status","mode":"game","game":"alpha"}');
  entry.receive('{"type":"log","text":"Started game: Alpha"}');
  entry.receive('{"type":"something new","value":1}');
  entry.receive("not json");
  assert.equal(entry.linked, true);
  assert.equal(entry.hello.build, "abc1234");
  assert.equal(entry.status.game, "alpha");
  assert.deepEqual(entry.logs, ["Started game: Alpha"]);
  for (let line = 0; line < 500; line++) entry.receive(JSON.stringify({ type: "log", text: `line ${line}` }));
  assert.equal(entry.logs.length, 400);
  assert.equal(entry.logs.at(-1), "line 499");
});

test("a command resolves with its result, or rejects with what the console said", async () => {
  const { entry, sent } = fakeConsole();
  assert.equal((await entry.command("launch alpha")).ok, true);
  await assert.rejects(entry.command("launch nothing"), /pi-1: No game named "nothing"/);
  assert.deepEqual(sent, ["launch alpha", "launch nothing"]);
  const frame = await entry.snapshot();
  assert.deepEqual([frame.width, frame.height, [...frame.rgb]], [2, 1, [1, 2, 3, 4, 5, 6]]);
});

test("a recording comes back as the console's own lines, matched by its request", async () => {
  const entry = new Console("pi-1", "pi", "pi-1.local");
  let asked;
  entry.write = (text) => { asked = JSON.parse(text); };
  entry.receive('{"type":"hello","link":1}');
  const recording = entry.capture(120);
  const [, frames, id] = asked.command.match(/^capture (\d+) ([0-9a-f]{16})$/);
  assert.equal(frames, "120");
  entry.receive(JSON.stringify({ type: "result", id: asked.id, ok: true }));
  // Somebody else's recording, from the control pipe, is not this one.
  entry.receive(JSON.stringify({ type: "profile", id: "0000000000000000", profile: { target: 600 } }));
  entry.receive(JSON.stringify({ type: "profile", id, profile: { target: 120, frames: 120, missed_refreshes: 0 } }));
  assert.deepEqual(await recording, { target: 120, frames: 120, missed_refreshes: 0 });
  // A console that refuses says why, and nothing is left waiting.
  const refused = entry.capture(120);
  entry.receive(JSON.stringify({ type: "result", id: asked.id, ok: false, error: "A recording is already running" }));
  await assert.rejects(refused, /pi-1: A recording is already running/);
  assert.equal(entry.waiting.size, 0);
});

test("a console that goes away fails what was waiting on it, and says how to bring it back", async () => {
  const entry = new Console("pi-1", "pi", "pi-1.local");
  entry.write = () => {};
  entry.receive('{"type":"hello","link":1}');
  const waiting = entry.command("menu");
  entry.closed();
  await assert.rejects(waiting, /pi-1 went away/);
  assert.equal(entry.linked, false);
  await assert.rejects(entry.command("menu"), /pi-1 is not linked/);
  await assert.rejects(entry.arrived(20), /node tools\/device\.cjs deploy pi-1/);
  const arriving = entry.arrived(1000);
  entry.write = () => {};
  entry.receive('{"type":"hello","link":1}');
  await arriving;
});

test("a Pi is one SSH session, opened again when it ends", async () => {
  const sessions = [];
  const run = (program, args) => {
    const session = Object.assign(new EventEmitter(), { program, args, stdin: new PassThrough(), stdout: new PassThrough(), stderr: new PassThrough(), kill() { session.emit("close", null); } });
    sessions.push(session);
    return session;
  };
  const links = new Links([{ name: "pi-1", host: "pi-1.local", user: "retro", remoteRoot: "/home/retro/chirky" }], run);
  try {
    assert.equal(sessions.length, 1);
    assert.equal(sessions[0].program, "ssh");
    assert.equal(sessions[0].args.at(-2), "retro@pi-1.local");
    assert.equal(sessions[0].args.at(-1), "cd /home/retro/chirky && test -S run/link.sock && exec build/chirky-link");
    const arriving = links.linked("pi-1", 1000);
    sessions[0].stdout.write('{"type":"hello","link":1,"build":"abc1234"}\n{"type":"status","mo');
    sessions[0].stdout.write('de":"launcher","game":""}\n');
    const entry = await arriving;
    assert.equal(entry.status.mode, "launcher");
    const written = new Promise((resolve) => sessions[0].stdin.once("data", (chunk) => resolve(JSON.parse(chunk))));
    const result = entry.command("menu");
    const command = await written;
    assert.deepEqual([command.type, command.command], ["command", "menu"]);
    sessions[0].stdout.write(JSON.stringify({ type: "result", id: command.id, ok: true }) + "\n");
    assert.equal((await result).ok, true);
    // The console restarts: the session ends, and asking for it opens another.
    sessions[0].emit("close", 255);
    assert.equal(entry.linked, false);
    const back = links.linked("pi-1", 1000);
    assert.equal(sessions.length, 2);
    sessions[1].stdout.write('{"type":"hello","link":1,"build":"def5678"}\n');
    assert.equal((await back).hello.build, "def5678");
    await assert.rejects(links.linked("pi-9"), /No console named "pi-9". Known: pi-1/);
  } finally { links.stop(); }
});

test("a tab calls in: commands go out as events, its lines come in as requests", async () => {
  const links = new Links();
  const request = new EventEmitter(), written = [];
  const response = { writeHead(status) { this.status = status; }, write(text) { written.push(text); }, end() { this.ended = true; } };
  links.stream(request, response, "0b6f5c1e-tab");
  assert.equal(response.status, 200);
  const post = (lines) => {
    const answer = { writeHead(status) { this.status = status; }, end() {} };
    return links.send((async function* () { yield Buffer.from(lines); })(), answer, "0b6f5c1e-tab").then(() => answer.status);
  };
  assert.equal(await post('{"type":"hello","link":1,"target":"web","build":"abc1234","agent":"Mozilla/5.0 (Linux; Android 16) Chrome/140.0 Mobile Safari/537.36"}\n{"type":"status","mode":"launcher","game":""}\n'), 204);
  const entry = await links.linked("web-1", 100);
  assert.deepEqual([entry.target, entry.host, entry.status.mode], ["web", "Chrome on Android", "launcher"]);
  const result = entry.command("launch alpha");
  const event = written.at(-1);
  assert.match(event, /^data: \{"type":"command","id":1,"command":"launch alpha"\}\n\n$/);
  assert.equal(await post('{"type":"result","id":1,"ok":true}\n'), 204);
  assert.equal((await result).ok, true);
  // A second tab takes the next name; a closed one leaves the list.
  const other = new EventEmitter();
  links.stream(other, { writeHead() {}, write() {}, end() {} }, "7a1d2e3f-tab");
  assert.deepEqual(links.all().map((console) => console.name), ["web-1", "web-2"]);
  request.emit("close");
  assert.deepEqual(links.all().map((console) => console.name), ["web-2"]);
  assert.equal(await post("{}\n"), 410);
  other.emit("close");
  const refused = { writeHead(status) { this.status = status; }, end() {} };
  links.stream(new EventEmitter(), refused, "../x");
  assert.equal(refused.status, 400);
});

test("a snapshot becomes a PNG that holds the same pixels", () => {
  const rgb = Buffer.from([255, 0, 0, 0, 255, 0, 0, 0, 255, 9, 8, 7]);
  const file = png(2, 2, rgb);
  assert.deepEqual([...file.subarray(0, 8)], [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);
  assert.equal(file.toString("latin1", 12, 16), "IHDR");
  assert.deepEqual([file.readUInt32BE(16), file.readUInt32BE(20), file[24], file[25]], [2, 2, 8, 2]);
  assert.equal(file.readUInt32BE(29), zlib.crc32 ? zlib.crc32(file.subarray(12, 29)) : file.readUInt32BE(29));
  const length = file.readUInt32BE(33);
  assert.equal(file.toString("latin1", 37, 41), "IDAT");
  assert.deepEqual([...zlib.inflateSync(file.subarray(41, 41 + length))], [0, 255, 0, 0, 0, 255, 0, 0, 0, 0, 255, 9, 8, 7]);
  assert.equal(file.toString("latin1", file.length - 8, file.length - 4), "IEND");
});

test("saves are kept by name and put back exactly, with the game stopped", async () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "chirky-saves-"));
  try {
    const { entry, sent, records } = fakeConsole("pi-1", { alpha: { progress: Buffer.from("cave"), scores: Buffer.from([1, 2, 3]) } });
    assert.deepEqual(await saves.list(entry, ["alpha", "beta"]), { alpha: [{ name: "progress", size: 4 }, { name: "scores", size: 3 }] });
    const keptNow = await saves.keep(entry, "alpha", "start-of-cave", root);
    assert.deepEqual(keptNow.records, [{ name: "progress", size: 4 }, { name: "scores", size: 3 }]);
    assert.deepEqual(saves.kept(root), { alpha: { "start-of-cave": [{ name: "progress", size: 4 }, { name: "scores", size: 3 }] } });
    assert.equal(fs.readFileSync(path.join(root, "alpha", "start-of-cave", "progress"), "utf8"), "cave");
    // The console plays on: another record, a changed one, and the game running.
    records.alpha = { progress: Buffer.from("town"), extra: Buffer.from("x") };
    entry.status.game = "alpha";
    sent.length = 0;
    const put = await saves.put(entry, "alpha", "start-of-cave", root);
    assert.equal(put.restarted, true);
    assert.deepEqual(Object.keys(records.alpha).sort(), ["progress", "scores"]);
    assert.equal(records.alpha.progress.toString(), "cave");
    assert.deepEqual([sent[0], sent.at(-1)], ["menu", "launch alpha"]);
    // A game that is not running is left alone.
    entry.status.game = "";
    sent.length = 0;
    const cleared = await saves.clear(entry, "alpha");
    assert.deepEqual([cleared.records.sort(), cleared.restarted, records.alpha], [["progress", "scores"], false, {}]);
    assert.ok(!sent.includes("menu") && !sent.some((command) => command.startsWith("launch")));
    await assert.rejects(saves.keep(entry, "alpha", "empty", root), /pi-1 has no saves for alpha/);
    await assert.rejects(async () => saves.put(entry, "alpha", "missing", root), /No kept save "missing" for alpha. Kept: start-of-cave/);
    await assert.rejects(saves.keep(entry, "alpha", "../escape", root), /lower-case words/);
    await assert.rejects(saves.list(entry, ["../x"]), /Name a game/);
  } finally { fs.rmSync(root, { recursive: true, force: true }); }
});

test("a browser is named by what it is", () => {
  assert.equal(agentName("Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/19.0 Safari/605.1.15"), "Safari on macOS");
  assert.equal(agentName("Mozilla/5.0 (Windows NT 10.0; Win64; x64) Chrome/140.0.0.0 Safari/537.36 Edg/140.0"), "Edge on Windows");
  assert.equal(agentName(undefined), "Browser");
});
