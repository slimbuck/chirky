"use strict";
// Put a Pi build on a console. The console is asked what it holds; the files
// that differ travel in one stream, are copied beside their places and
// renamed in; files the last build had and this one lacks are removed;
// build.json is written last; then the least is restarted that makes the
// console run what was installed: the service, the console, the game on
// screen, or nothing at all, in which case the console is only told to read
// which build it now is.
//
// A build's files live under OWNED. Everything else in the console's folder
// (config/, saves/, run/, snapshots/, mesa/) belongs to that console and is
// never read, written or removed here, except that a console with no
// settings at all is given the checkout's defaults.

const fs = require("fs");
const path = require("path");
const store = require("../tools/build-store.cjs");
const manifests = require("../tools/build-manifest.cjs");
const { ssh } = require("./devices");

const OWNED = ["build/", "games/", "assets/", "deploy/", "tools/"];
const NAME = /^[A-Za-z0-9._-]+(?:\/[A-Za-z0-9._-]+)*$/;
const owned = name => NAME.test(name) && !name.split("/").includes("..") && OWNED.some(root => name.startsWith(root));
// The service, its installer and what it installs outside the console's folder.
const isSystem = name => name.startsWith("deploy/") || name.startsWith("tools/");
const CONSOLE = "build/chirky-host";
// The link's relay: each session starts it afresh, so nothing restarts for it.
const RELAY = "build/chirky-link";
// What a running console at its launcher does not hold: a game's module and
// its files, read when that game starts (but not the manifest the launcher
// lists it from), and the relay.
const gameOwned = name => name === RELAY || /^build\/games\/[^/]+\.so$/.test(name) || (/^games\/[^/]+\//.test(name) && !/^games\/[^/]+\/game\.conf$/.test(name));
// Where a console is asked what it holds. A build's file outside these would
// look absent on every install and be copied each time, so plan() refuses it.
const SURVEYED = [CONSOLE, RELAY, "build/games", "games", "assets", "deploy", "tools"];
const surveyed = name => SURVEYED.some(root => name === root || name.startsWith(`${root}/`));
const MARK = "==chirky-workshop==";
const INCOMING = ".incoming";

// What to do to turn a console holding `held` (path -> digest, as it reports
// them) into `build`. installed: the manifest it had, or null. status: its
// run/status.json, or null when the console has never run.
function plan(build, installed, held, status, serviceInstalled = true) {
  for (const name of Object.keys(build.files))
    if (!owned(name) || !surveyed(name)) throw new Error(`Build ${build.id} lists a file a deploy does not look for (${SURVEYED.join(", ")}): ${name}`);
  const copy = Object.keys(build.files).filter(name => held[name] !== build.files[name]);
  const remove = Object.keys(installed?.files ?? {}).filter(name => owned(name) && !(name in build.files) && name in held);
  const touched = [...copy, ...remove];
  const modules = files => Object.keys(files).filter(name => /^build\/games\/[^/]+\.so$/.test(name)).sort().join(" ");
  const running = status?.mode === "game" && typeof status.game === "string" ? status.game : null;
  let action = null;
  if (!serviceInstalled || touched.some(isSystem)) action = "service";
  // The console reads which games it has when it starts.
  else if (touched.includes(CONSOLE) || modules(held) !== modules(build.files)) action = "console";
  else if (running && touched.some(name => name === `build/games/${running}.so` || name.startsWith(`games/${running}/`))) action = "game";
  // Nobody is in a game: the launcher's own files and the games' manifests
  // are read at start, so a change to one starts the console again.
  else if (!running && touched.some(name => !gameOwned(name))) action = "console";
  // Nothing on screen is affected. The console still becomes this build.
  else if (touched.length || installed?.id !== build.id) action = "refresh";
  return { copy, remove, action, running,
    relaunch: running && (action === "service" || action === "console") && `build/games/${running}.so` in build.files ? running : null };
}

// One file of a tar stream (ustar), so the console's own tar unpacks what
// any developer machine sends.
function tarEntry(name, bytes, mode = 0o644) {
  const header = Buffer.alloc(512);
  const field = (text, offset) => header.write(text, offset, "latin1");
  const octal = (value, width) => value.toString(8).padStart(width - 1, "0") + "\0";
  if (Buffer.byteLength(name) > 99) throw new Error(`Too long a name for the stream: ${name}`);
  field(name, 0); field(octal(mode, 8), 100); field(octal(0, 8), 108); field(octal(0, 8), 116);
  field(octal(bytes.length, 12), 124); field(octal(Math.floor(Date.now() / 1000), 12), 136);
  field("        ", 148); field("0", 156); field("ustar\0" + "00", 257);
  let sum = 0;
  for (const byte of header) sum += byte;
  field(sum.toString(8).padStart(6, "0") + "\0 ", 148);
  return [header, bytes, Buffer.alloc((512 - bytes.length % 512) % 512)];
}
// entries: [name, bytes] or [name, bytes, mode].
const tar = entries => Buffer.concat([...entries.flatMap(entry => tarEntry(...entry)), Buffer.alloc(1024)]);

const quote = name => `'${name}'`;
// A command for the running console. Only ever into its pipe: a plain file
// of that name would stop the next console from making one.
const say = text => `if [ -p run/control.fifo ]; then timeout 3 sh -c "printf '%s\\n' '${text}' > run/control.fifo" || true; fi`;

// The shell text that applies a plan inside the console's folder. Files to
// copy are already in INCOMING, named by digest; settings by their names.
function applyScript(device, build, steps, settings = []) {
  const lines = ["set -eu", "rm -f build.json"];
  for (const name of steps.copy) {
    const mode = name.startsWith("build/") ? "755" : "644";
    lines.push(`mkdir -p ${quote(path.posix.dirname(name))}`,
      `cp ${INCOMING}/${build.files[name]} ${quote(name + ".next")}`, `chmod ${mode} ${quote(name + ".next")}`,
      `mv -f ${quote(name + ".next")} ${quote(name)}`);
  }
  for (const name of steps.remove) lines.push(`rm -f -- ${quote(name)}`);
  // Folders a removed game leaves empty; a folder holding anything stays.
  const folders = new Set(steps.remove.map(name => path.posix.dirname(name)));
  for (const folder of [...folders].sort((a, b) => b.length - a.length)) lines.push(`rmdir ${quote(folder)} 2>/dev/null || true`);
  for (const name of settings) lines.push("mkdir -p config", `[ -e config/${name} ] || cp ${INCOMING}/${name} config/${name}`);
  const text = JSON.stringify(build, null, 2);
  if (text.includes(MARK)) throw new Error("build.json contains the deploy marker");
  lines.push(`cat > build.json.next <<'${MARK}'`, text, MARK, "mv -f build.json.next build.json");
  const started = ["pid=$(systemctl show -p MainPID --value chirky.service)", "i=0",
    `until { grep -Eq "\\"pid\\": ?$pid," run/status.json 2>/dev/null && [ -p run/control.fifo ]; } || [ $i -ge 150 ]; do sleep 0.1; i=$((i+1)); done`];
  if (steps.action === "service") lines.push(`sudo -n sh deploy/install-service.sh --user ${device.user} >/dev/null`, ...started);
  if (steps.action === "console") lines.push("sudo -n systemctl restart chirky.service", ...started);
  if (steps.action === "game") lines.push(say("reload"));
  if (steps.action === "refresh") lines.push(say("refresh"));
  if (steps.relaunch) lines.push(say(`launch ${steps.relaunch}`));
  return lines.join("\n") + "\n";
}

// What the console holds: its manifest, its status, whether its service is
// installed, which settings it lacks, and the digest of every file under the
// folders a build owns.
async function survey(device, settings) {
  const script = [`cd ${device.remoteRoot} 2>/dev/null || exit 0`,
    "cat build.json 2>/dev/null", `printf '\\n%s\\n' '${MARK}'`,
    "cat run/status.json 2>/dev/null", `printf '\\n%s\\n' '${MARK}'`,
    "systemctl is-enabled chirky.service 2>/dev/null", `printf '\\n%s\\n' '${MARK}'`,
    ...settings.map(name => `[ -e config/${name} ] && echo ${name}`), `printf '\\n%s\\n' '${MARK}'`,
    `find ${SURVEYED.join(" ")} -type f -exec sha256sum {} + 2>/dev/null`, "true"].join("\n");
  const output = (await ssh(device, script, 60_000)).stdout;
  const [buildText = "", statusText = "", service = "", present = "", sums = ""] = output.split(MARK);
  let installed = null, status = null;
  try { installed = manifests.check(JSON.parse(buildText)); } catch { /* none, or not one this checkout reads */ }
  try { status = JSON.parse(statusText); } catch { /* never ran */ }
  const held = {};
  for (const line of sums.split("\n")) {
    const match = /^([a-f0-9]{64})\s+\*?(.+)$/.exec(line.trim());
    if (match && owned(match[2])) held[match[2]] = match[1];
  }
  const has = new Set(present.split("\n").map(line => line.trim()));
  return { installed, status, held, serviceInstalled: service.trim() === "enabled", missing: settings.filter(name => !has.has(name)) };
}

// defaults: settings file name -> local file, given only to a console that
// has none. restart: false puts the files in place and starts nothing, for a
// folder that is not a console's. Returns what was done.
async function install(device, build, { defaults = {}, restart = true } = {}) {
  const started = Date.now();
  manifests.check(build);
  if (build.target !== "pi") throw new Error(`Build ${build.id} is a ${build.target} build; a Pi needs a Pi build.`);
  const found = await survey(device, Object.keys(defaults));
  const steps = plan(build, found.installed, found.held, found.status, found.serviceInstalled);
  if (!restart) Object.assign(steps, { action: null, relaunch: null });
  const report = fields => ({ device: device.name, build: build.id, copied: 0, bytes: 0, removed: 0, action: null, relaunched: null,
    ...fields, seconds: Math.round((Date.now() - started) / 100) / 10 });
  if (!steps.copy.length && !steps.remove.length && !steps.action && !found.missing.length &&
      JSON.stringify(found.installed) === JSON.stringify(build))
    return report({ output: `${device.name} already has build ${build.id}. Nothing copied.` });
  const digests = [...new Set(steps.copy.map(name => build.files[name]))];
  for (const digest of digests)
    if (!fs.existsSync(store.filePath(digest))) throw new Error(`Build ${build.id} is incomplete in build/store. Run make pi.`);
  const entries = [...digests.map(digest => [digest, fs.readFileSync(store.filePath(digest))]),
    ...found.missing.map(name => [name, fs.readFileSync(defaults[name])]),
    ["apply.sh", Buffer.from(applyScript(device, build, steps, found.missing))]];
  const bytes = entries.slice(0, digests.length).reduce((sum, [, content]) => sum + content.length, 0);
  // Whatever happens to the script, nothing of the stream is left behind.
  await ssh(device, `mkdir -p ${device.remoteRoot} && cd ${device.remoteRoot} && rm -rf ${INCOMING} && mkdir ${INCOMING} && ` +
    `tar -xf - -C ${INCOMING} && { sh ${INCOMING}/apply.sh; code=$?; rm -rf ${INCOMING}; exit $code; }`, 300_000, tar(entries));
  const did = { service: "service installed and console restarted", console: "console restarted", game: `${steps.running} reloaded` }[steps.action] ?? "nothing restarted";
  const untouched = steps.action === "refresh" && steps.running && steps.copy.length ? ` ${steps.running} is running and none of its files changed.` : "";
  return report({ copied: steps.copy.length, bytes, removed: steps.remove.length, action: steps.action, relaunched: steps.relaunch,
    output: `Installed build ${build.id} on ${device.name}: ${steps.copy.length} copied (${Math.ceil(bytes / 1024)} KB), ${steps.remove.length} removed, ${did}` +
      `${steps.relaunch ? `, ${steps.relaunch} started again` : ""}.${untouched}` });
}

module.exports = { OWNED, owned, plan, applyScript, tar, install };
