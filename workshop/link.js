"use strict";
// One link to every console (docs/workshop.md, stage 3). The lines and what
// they mean are the console's: src/link.h. This module keeps a link open to
// each one and gives every caller the same thing whatever the console is:
// a Pi, reached by an SSH session that runs build/chirky-link there, or a
// browser tab, which calls in when this workshop served its page.

const { spawn } = require("child_process");
const zlib = require("zlib");
const { sshArguments } = require("./devices");

const LOG_LINES = 400;
const TABS_REMEMBERED = 64;
const LINE_LIMIT = 8 * 1024 * 1024;

function gone(name, why) {
  return Object.assign(new Error(`${name} ${why}`), { status: 503 });
}

// What one console has said, and a way to ask it things.
class Console {
  constructor(name, target, host) {
    this.name = name; this.target = target; this.host = host;
    this.hello = null; this.status = null; this.logs = [];
    this.write = null; this.nextId = 1;
    this.waiting = new Map(); // "result 7", "snapshot 7", "profile ab12" -> { resolve, reject, timer }
    this.arrivals = [];
    this.onHello = null; // called each time the console says hello
  }

  get linked() { return this.hello !== null && this.write !== null; }

  expect(key, timeoutMs, what) {
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.waiting.delete(key);
        reject(gone(this.name, `did not ${what} within ${Math.round(timeoutMs / 1000)} s.`));
      }, timeoutMs);
      this.waiting.set(key, { resolve, reject, timer });
    });
  }

  settle(key, value, error) {
    const waiting = this.waiting.get(key);
    if (!waiting) return;
    this.waiting.delete(key); clearTimeout(waiting.timer);
    if (error) waiting.reject(error); else waiting.resolve(value);
  }

  // One line from the console.
  receive(line) {
    let message;
    try { message = JSON.parse(line); } catch { return; }
    if (!message || typeof message.type !== "string") return;
    if (message.type === "hello") {
      this.hello = message;
      for (const resolve of this.arrivals.splice(0)) resolve();
      this.onHello?.(this);
    } else if (message.type === "status") this.status = message;
    else if (message.type === "log") {
      this.logs.push(String(message.text));
      if (this.logs.length > LOG_LINES) this.logs.splice(0, this.logs.length - LOG_LINES);
    } else if (message.type === "result")
      this.settle(`result ${message.id}`, message, message.ok ? null :
        Object.assign(new Error(`${this.name}: ${message.error}`), { status: 422 }));
    else if (message.type === "snapshot") this.settle(`snapshot ${message.id}`, message);
    else if (message.type === "profile") this.settle(`profile ${message.id}`, message.profile);
  }

  closed() {
    this.write = null; this.hello = null; this.status = null;
    for (const key of [...this.waiting.keys()]) this.settle(key, null, gone(this.name, "went away before it answered."));
  }

  // Resolves once the console has said hello.
  arrived(timeoutMs) {
    if (this.linked) return Promise.resolve();
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.arrivals = this.arrivals.filter((entry) => entry !== done);
        reject(gone(this.name, "is not linked: its console is stopped or unreachable, or its build is older than the link. " +
          `Install the current build: node tools/device.cjs deploy ${this.name}`));
      }, timeoutMs);
      const done = () => { clearTimeout(timer); resolve(); };
      this.arrivals.push(done);
    });
  }

  // A control line ("launch bb-town"), with the bytes it carries if any.
  // Resolves with the console's result; rejects with what it said was wrong.
  command(text, { data, timeoutMs = 10_000 } = {}) {
    if (!this.linked) return Promise.reject(gone(this.name, "is not linked."));
    const id = this.nextId++;
    const result = this.expect(`result ${id}`, timeoutMs, `answer "${text.split(" ")[0]}"`);
    this.write(JSON.stringify({ type: "command", id, command: text, ...(data ? { data: data.toString("base64") } : {}) }) + "\n");
    return Object.assign(result, { id });
  }

  // The next frame the console draws: { width, height, rgb }.
  async snapshot() {
    if (!this.linked) throw gone(this.name, "is not linked.");
    const asked = this.command("snapshot");
    const frame = this.expect(`snapshot ${asked.id}`, 6_000, "draw a frame (a tab draws only while it is visible)");
    frame.catch(() => {});
    try { await asked; } catch (error) { this.settle(`snapshot ${asked.id}`, null, error); throw error; }
    const message = await frame;
    const rgb = Buffer.from(String(message.data), "base64");
    if (!Number.isInteger(message.width) || !Number.isInteger(message.height) || rgb.length !== message.width * message.height * 3)
      throw new Error(`${this.name} sent a snapshot that is not ${message.width}x${message.height}`);
    return { width: message.width, height: message.height, rgb };
  }

  // A recording of this many frames (docs/live-profiling.md).
  async capture(frames) {
    if (!this.linked) throw gone(this.name, "is not linked.");
    const id = [...Array(16)].map(() => Math.floor(Math.random() * 16).toString(16)).join("");
    const recording = this.expect(`profile ${id}`, frames / 30 * 1000 + 30_000, "finish recording");
    recording.catch(() => {});
    // A console that refuses will send no recording: stop waiting for one.
    try { await this.command(`capture ${frames} ${id}`); } catch (error) { this.settle(`profile ${id}`, null, error); throw error; }
    return recording;
  }
}

// Whole lines from a stream of bytes.
function lines(stream, each) {
  let held = "";
  stream.setEncoding("utf8");
  stream.on("data", (chunk) => {
    held += chunk;
    for (let at; (at = held.indexOf("\n")) >= 0; held = held.slice(at + 1)) each(held.slice(0, at));
    if (held.length > LINE_LIMIT) held = "";
  });
}

// A Pi: one SSH session, opened again whenever it ends.
function linkPi(device, run = spawn) {
  const entry = new Console(device.name, "pi", device.host);
  let child = null, timer = null, stopped = false, wait = 1000;
  const connect = () => {
    timer = null;
    if (stopped || child) return;
    const session = child = run("ssh", [...sshArguments(device, "-o", "ServerAliveInterval=10", "-o", "ServerAliveCountMax=3"),
      `cd ${device.remoteRoot} && test -S run/link.sock && exec build/chirky-link`], { windowsHide: true });
    session.stdin.on("error", () => { /* it ended; "close" follows */ });
    session.stderr.resume();
    entry.write = (text) => session.stdin.write(text);
    lines(session.stdout, (line) => { entry.receive(line); if (entry.hello) wait = 1000; });
    session.on("error", () => { /* no ssh; "close" follows */ });
    session.on("close", () => {
      if (child === session) child = null;
      entry.closed();
      if (!stopped) timer = setTimeout(connect, wait);
      wait = Math.min(wait * 2, 15_000);
    });
  };
  connect();
  return { entry,
    // Now, not after the wait: a console was just installed or restarted.
    retry() { wait = 1000; if (!child) { clearTimeout(timer); connect(); } },
    stop() { stopped = true; clearTimeout(timer); child?.kill(); } };
}

function agentName(agent) {
  const text = String(agent || "");
  const browser = /Edg\//.test(text) ? "Edge" : /Firefox\//.test(text) ? "Firefox" : /Chrome\//.test(text) ? "Chrome" : /Safari\//.test(text) ? "Safari" : "Browser";
  const system = /Android/.test(text) ? "Android" : /iPhone|iPad/.test(text) ? "iOS" : /Mac OS X/.test(text) ? "macOS" : /Windows/.test(text) ? "Windows" : /Linux/.test(text) ? "Linux" : "";
  return system ? `${browser} on ${system}` : browser;
}

// Every console this workshop is linked to.
class Links {
  constructor(devices = [], run = spawn) {
    this.pis = new Map(devices.map((device) => [device.name, linkPi(device, run)]));
    this.tabs = new Map(); // the id a page chose -> Console
    this.numbers = new Map(); // the key a tab keeps across its pages -> the number in its name
    this.onHello = null; // called with a console each time it says hello
    for (const pi of this.pis.values()) pi.entry.onHello = (entry) => this.onHello?.(entry);
  }

  // The number for a tab's name. A tab the workshop has seen keeps the one
  // it had, so "web-1" is still web-1 after its page loads again; a second
  // page showing the same key (a duplicated tab) is given its own.
  number(key) {
    const inUse = (number) => this.all().some((entry) => entry.name === `web-${number}`);
    const kept = this.numbers.get(key);
    if (kept && !inUse(kept)) return kept;
    const reserved = new Set(this.numbers.values());
    let number = 1;
    while (inUse(number) || reserved.has(number)) number++;
    if (!kept) {
      this.numbers.set(key, number);
      // Tabs long closed give their numbers back.
      for (const old of [...this.numbers.keys()].slice(0, -TABS_REMEMBERED)) this.numbers.delete(old);
    }
    return number;
  }

  all() { return [...[...this.pis.values()].map((pi) => pi.entry), ...this.tabs.values()]; }

  find(name) {
    const entry = this.all().find((candidate) => candidate.name === name);
    if (!entry) throw Object.assign(new Error(`No console named "${name}". Known: ${this.all().map((c) => c.name).join(", ") || "none"}.`), { status: 404 });
    return entry;
  }

  // The console, once it has said hello: at once when it is linked, and
  // otherwise after trying again for as long as a restart takes.
  async linked(name, timeoutMs = 8_000) {
    const entry = this.find(name);
    this.pis.get(name)?.retry();
    await entry.arrived(timeoutMs);
    return entry;
  }

  retry(name) { this.pis.get(name)?.retry(); }
  stop() {
    for (const pi of this.pis.values()) pi.stop();
    for (const tab of [...this.tabs.values()]) tab.end();
  }

  // GET <link>/stream?console=<id>&tab=<key>: a tab's commands, as
  // server-sent events. id: this page. key: the tab, whatever page it shows.
  stream(request, response, id, tab) {
    if (!/^[A-Za-z0-9-]{8,64}$/.test(id || "")) { response.writeHead(400); return response.end(); }
    const key = /^[A-Za-z0-9-]{8,64}$/.test(tab || "") ? tab : id;
    const entry = new Console(`web-${this.number(key)}`, "web", "a browser tab");
    entry.key = key;
    entry.onHello = (arrived) => this.onHello?.(arrived);
    response.writeHead(200, { "Content-Type": "text/event-stream", "Cache-Control": "no-store" });
    response.write(":\n\n");
    entry.write = (text) => response.write(`data: ${text.trimEnd()}\n\n`);
    const beat = setInterval(() => response.write(":\n\n"), 15_000);
    this.tabs.get(id)?.end();
    this.tabs.set(id, entry);
    entry.end = () => {
      clearInterval(beat); entry.closed(); response.end();
      if (this.tabs.get(id) === entry) this.tabs.delete(id);
    };
    request.on("close", entry.end);
  }

  // POST <link>/send?console=<id>: the lines a tab has for the workshop.
  async send(request, response, id) {
    const entry = this.tabs.get(id);
    if (!entry) { response.writeHead(410); return response.end(); }
    const chunks = [];
    let size = 0;
    for await (const chunk of request) {
      if ((size += chunk.length) > LINE_LIMIT) { response.writeHead(413); return response.end(); }
      chunks.push(chunk);
    }
    for (const line of Buffer.concat(chunks).toString("utf8").split("\n")) if (line) entry.receive(line);
    if (entry.hello) entry.host = agentName(entry.hello.agent);
    response.writeHead(204); response.end();
  }
}

// A PNG of RGB bytes, top row first.
const CRC = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n >>> 0; });
function png(width, height, rgb) {
  const chunk = (type, data) => {
    const body = Buffer.concat([Buffer.from(type, "latin1"), data]);
    let crc = 0xffffffff;
    for (const byte of body) crc = CRC[(crc ^ byte) & 255] ^ (crc >>> 8);
    const out = Buffer.alloc(body.length + 8);
    out.writeUInt32BE(data.length, 0); body.copy(out, 4); out.writeUInt32BE((crc ^ 0xffffffff) >>> 0, body.length + 4);
    return out;
  };
  const header = Buffer.alloc(13);
  header.writeUInt32BE(width, 0); header.writeUInt32BE(height, 4); header.set([8, 2, 0, 0, 0], 8);
  const rows = Buffer.alloc((width * 3 + 1) * height);
  for (let y = 0; y < height; y++) rgb.copy(rows, y * (width * 3 + 1) + 1, y * width * 3, (y + 1) * width * 3);
  return Buffer.concat([Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk("IHDR", header), chunk("IDAT", zlib.deflateSync(rows)), chunk("IEND", Buffer.alloc(0))]);
}

module.exports = { Console, Links, png, agentName };
