"use strict";
// The consoles this workshop knows: which they are, how to reach each one,
// and what each is running. A device is a Pi reached over SSH.

const fs = require("fs");
const path = require("path");
const { spawn } = require("child_process");
const manifests = require("../tools/build-manifest.cjs");

const DEVICE_KEYS = ["host", "user", "remoteRoot", "identityFile", "knownHostsFile"];

function readJson(file, optional) {
  let text;
  try { text = fs.readFileSync(file, "utf8"); }
  catch (error) { if (optional && error.code === "ENOENT") return {}; throw error; }
  try { return JSON.parse(text); }
  catch (error) { throw new Error(`${file}: ${error.message}`); }
}

// config.json is the checked-in default; the ignored config.local.json
// replaces any of its keys, "devices" as a whole list.
function readConfig(directory) {
  const sources = [["config.json", readJson(path.join(directory, "config.json"))],
    ["config.local.json", readJson(path.join(directory, "config.local.json"), true)]];
  for (const [name, values] of sources)
    for (const key of DEVICE_KEYS)
      if (key in values) throw new Error(`workshop/${name}: "${key}" belongs to a device. ` +
        `Write "devices": [{ "name": "chirky", "host": "chirky.local" }] instead; see workshop/config.local.example.json.`);
  return checkConfig({ ...sources[0][1], ...sources[1][1] });
}

function checkConfig(config) {
  if (!Number.isInteger(config.port) || config.port < 1 || config.port > 65535) throw new Error("workshop configuration: port must be a number");
  if (!Array.isArray(config.devices) || !config.devices.length) throw new Error("workshop configuration: devices must list at least one console");
  const names = new Set();
  const devices = config.devices.map((entry) => {
    const user = entry.user ?? "retro";
    const device = { name: entry.name, host: entry.host, user, remoteRoot: entry.remoteRoot ?? `/home/${user}/chirky`,
      identityFile: entry.identityFile, knownHostsFile: entry.knownHostsFile };
    // These reach a remote shell, so they are held to what a name can be.
    const shapes = { name: /^[a-z0-9]+(?:-[a-z0-9]+)*$/, host: /^[A-Za-z0-9][A-Za-z0-9.-]*$/,
      user: /^[a-z_][a-z0-9_-]*$/, remoteRoot: /^\/[A-Za-z0-9._/-]+$/ };
    for (const [key, shape] of Object.entries(shapes))
      if (typeof device[key] !== "string" || !shape.test(device[key]))
        throw new Error(`workshop configuration: device ${JSON.stringify(entry.name ?? "")} has an invalid ${key}`);
    for (const key of ["identityFile", "knownHostsFile"])
      if (device[key] !== undefined && typeof device[key] !== "string")
        throw new Error(`workshop configuration: device "${device.name}" has an invalid ${key}`);
    if (names.has(device.name)) throw new Error(`workshop configuration: two devices are named "${device.name}"`);
    names.add(device.name);
    return device;
  });
  return { ...config, devices };
}

// The device a request names, or the first one.
function findDevice(config, name) {
  if (name === null || name === undefined || name === "") return config.devices[0];
  const device = config.devices.find((candidate) => candidate.name === name);
  if (!device) throw Object.assign(new Error(`No device named "${name}". Known: ${config.devices.map((d) => d.name).join(", ")}.`), { status: 404 });
  return device;
}

// input: bytes for the program's standard input, when it reads any.
function command(program, args, timeoutMs = 20_000, { input, cwd, env } = {}) {
  return new Promise((resolve, reject) => {
    const child = spawn(program, args, { windowsHide: true, cwd, env });
    child.stdin.on("error", () => { /* the program ended without reading it all */ });
    child.stdin.end(input ?? "");
    const stdout = [];
    const stderr = [];
    const timer = setTimeout(() => {
      child.kill();
      reject(new Error(`${program} timed out`));
    }, timeoutMs);
    child.stdout.on("data", (chunk) => stdout.push(chunk));
    child.stderr.on("data", (chunk) => stderr.push(chunk));
    child.on("error", (error) => { clearTimeout(timer); reject(error); });
    child.on("close", (code) => {
      clearTimeout(timer);
      const result = {
        code,
        stdout: Buffer.concat(stdout).toString("utf8").trim(),
        stderr: Buffer.concat(stderr).toString("utf8").trim(),
      };
      if (code === 0) resolve(result);
      else reject(Object.assign(new Error(result.stderr || `${program} exited ${code}`), { result }));
    });
  });
}

function keyOptions(device) {
  const args = [];
  if (device.identityFile) args.push("-i", device.identityFile);
  if (device.knownHostsFile) args.push("-o", `UserKnownHostsFile=${device.knownHostsFile}`, "-o", "StrictHostKeyChecking=yes");
  return args;
}

// Everything ssh needs before the remote command; more options go before
// the console's address, where ssh reads them.
const sshArguments = (device, ...options) => ["-o", "BatchMode=yes", "-o", "ConnectTimeout=4", ...keyOptions(device), ...options, `${device.user}@${device.host}`];

function ssh(device, remoteCommand, timeoutMs, input) {
  return command("ssh", [...sshArguments(device), remoteCommand], timeoutMs, { input });
}

// Where a path under the console's folder is, as scp names it.
const remote = (device, relative = "") => `${device.user}@${device.host}:${device.remoteRoot}/${relative}`;

function scp(device, sources, destination, { recursive = false, timeoutMs } = {}) {
  return command("scp", ["-q", "-o", "BatchMode=yes", ...keyOptions(device), ...(recursive ? ["-r"] : []),
    ...[].concat(sources), destination], timeoutMs);
}

const MARK = "==chirky-workshop==";
// What one console reports: whether it answers, the build installed on it and
// what its screen is doing. Never throws; an unreachable console is offline.
async function describe(device) {
  const entry = { name: device.name, target: "pi", host: device.host, online: false, build: null, games: null, status: null };
  let output;
  try {
    output = (await ssh(device, `cd ${device.remoteRoot} && { cat build.json 2>/dev/null; printf '\\n%s\\n' '${MARK}'; cat run/status.json 2>/dev/null; }`)).stdout;
  } catch (error) { return { ...entry, error: error.message }; }
  entry.online = true;
  const [buildText = "", statusText = ""] = output.split(MARK);
  if (buildText.trim()) {
    try {
      const build = manifests.check(JSON.parse(buildText));
      entry.build = build.id; entry.games = build.games; entry.sourceCommit = build.sourceCommit;
    } catch (error) { entry.buildError = error.message; }
  }
  // The console writes its status while it runs; none means it is stopped.
  if (statusText.trim()) { try { entry.status = JSON.parse(statusText); } catch { /* being rewritten */ } }
  return entry;
}

module.exports = { readConfig, checkConfig, findDevice, command, ssh, sshArguments, scp, remote, describe };
