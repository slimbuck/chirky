"use strict";
// Make a Pi with a newly flashed card into a console (provision/README.md).
// Three things, each the workshop's to run and none compiled on the Pi:
//
//   the card    before its first boot: who the Pi is, how to reach it, and
//               the CRT's picture (provision/configure_card.py);
//   the system  over SSH: the packages the console runs on, the picture and
//               sound settings, groups, its name (provision/provision-pi.sh);
//   the console an ordinary deploy of this checkout's Pi build, then the
//               console's own graphics driver when this machine has built it.
//
// What is a console's own (config/ and saves/) is copied off and put back by
// backup() and restore(), so a card can be wiped without losing a picture
// calibration or a saved game.

const fs = require("fs");
const os = require("os");
const path = require("path");
const { command, sshArguments, describe } = require("./devices");
const { tar } = require("./deploy");

const ROOT = path.resolve(__dirname, "..");
// What the system step needs on the Pi. They stay there, in provision/ beside
// the console, for its --check and for setting the network up again by hand.
const SYSTEM_FILES = ["provision-pi.sh", "configure-hostname.py", "configure-ethernet.sh", "setup-wifi.sh", "rgbberry-config.txt"];
const MESA = path.join(ROOT, "build", "pi-mesa", "mesa");
const BACKUPS = path.join(ROOT, "build", "pi-backups");
const STEPS = [["reach", "Reach the Pi"], ["system", "Set up its system"], ["console", "Install the console"],
  ["driver", "Install the console's graphics driver"], ["restart", "Restart the Pi"], ["check", "Check the result"]];

const fail = (message, status = 400) => Object.assign(new Error(message), { status });
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));

// A Pi with a new card has a new host key and may not have its name yet: so
// the first key a host shows is taken, and the address may be a temporary one.
// ssh keeps the first value it is given for an option, so these go first.
function reach(device, remoteCommand, timeoutMs = 30_000, input) {
  return command("ssh", ["-o", "StrictHostKeyChecking=accept-new", "-o", "ConnectTimeout=8", ...sshArguments(device), remoteCommand], timeoutMs, { input });
}

// The last few things a long command said, for the page.
const tail = (text, lines = 3) => text.trim().split("\n").slice(-lines).join("\n");

class Provisioner {
  // tools.install(device): put this checkout's build on a console, as a deploy does.
  constructor(tools) { this.tools = tools; this.jobs = new Map(); }

  job(name) { return this.jobs.get(name) || null; }

  // Start setting a Pi up. Answers at once; job(name) says how it goes.
  start(device, options = {}) {
    const running = this.jobs.get(device.name);
    if (running && !running.finishedAt) throw fail(`${device.name} is already being set up.`, 409);
    const text = (key, shape) => {
      if (options[key] === undefined || options[key] === null || options[key] === "") return undefined;
      if (typeof options[key] !== "string" || !shape.test(options[key])) throw fail(`Not a usable ${key}: ${JSON.stringify(options[key])}`);
      return options[key];
    };
    const settings = { connect: text("connect", /^[A-Za-z0-9][A-Za-z0-9.-]*$/), address: text("address", /^(dhcp|[0-9.]+\/[0-9]{1,2})$/),
      newCard: options.newCard === true, skipNetwork: options.skipNetwork === true, offline: options.offline === true, reboot: options.reboot !== false };
    const job = { device: device.name, startedAt: new Date().toISOString(), finishedAt: null, ok: null, error: null, log: [],
      steps: STEPS.map(([id, title]) => ({ id, title, state: "pending", detail: "" })) };
    this.jobs.set(device.name, job);
    this.run(job, device, settings).then(() => { job.ok = true; }, (error) => {
      job.ok = false; job.error = error.message;
      for (const step of job.steps) if (step.state === "running") { step.state = "failed"; step.detail = error.message; }
    }).finally(() => { job.finishedAt = new Date().toISOString(); });
    return job;
  }

  async run(job, device, settings) {
    const note = (text) => { if (text && text.trim()) job.log.push(...text.trim().split("\n")); job.log.splice(0, Math.max(0, job.log.length - 400)); };
    const step = async (id, work) => {
      const entry = job.steps.find(candidate => candidate.id === id);
      entry.state = "running";
      const said = await work(entry);
      if (entry.state === "running") entry.state = "done";
      if (said) entry.detail = said;
      note(`${entry.title}: ${entry.detail || entry.state}`);
    };
    // Until it has been restarted the Pi may answer only at the address given.
    const now = settings.connect ? { ...device, host: settings.connect } : device;

    await step("reach", async () => {
      // A card flashed again is a new machine at an old name: forget the key
      // the old one showed, which ssh would otherwise refuse it for.
      if (settings.newCard) for (const host of new Set([now.host, device.host]))
        await command("ssh-keygen", [...(device.knownHostsFile ? ["-f", device.knownHostsFile] : []), "-R", host], 10_000).catch(() => { /* none was recorded */ });
      let found;
      try { found = (await reach(now, "sed -n 's/^VERSION_CODENAME=//p' /etc/os-release; uname -m; sudo -n true && echo sudo")).stdout.split("\n"); }
      catch (error) {
        if (/REMOTE HOST IDENTIFICATION HAS CHANGED/.test(error.message))
          throw fail(`${now.host} is not the machine this computer remembers at that address, as a Pi with a newly flashed card is not. If that is what it is, say it has a new card (--new-card) and its old key is forgotten.`, 409);
        throw fail(`${now.host} does not answer over SSH as ${device.user}: ${tail(error.message, 1)}\nA new card takes a few minutes over its first start. Its address can be given if its name is not known on the network yet.`, 502);
      }
      const [codename, machine, sudo] = found;
      if (codename !== "trixie") throw fail(`${now.host} runs "${codename || "an unknown system"}"; the console is made for Raspberry Pi OS Lite (64-bit) Trixie.`, 422);
      if (machine !== "aarch64") throw fail(`${now.host} is a ${machine} system; the console needs the 64-bit one (aarch64).`, 422);
      if (sudo !== "sudo") throw fail(`${device.user} on ${now.host} cannot use sudo without a password, which the card's preparation gives it.`, 422);
      return `${now.host}: Raspberry Pi OS Trixie, 64-bit`;
    });

    await step("system", async () => {
      const files = SYSTEM_FILES.map(name => [`provision/${name}`, fs.readFileSync(path.join(ROOT, "provision", name))]);
      await reach(now, `mkdir -p ${device.remoteRoot} && tar -xf - -C ${device.remoteRoot}`, 60_000, tar(files));
      const flags = ["--user", device.user, "--hostname", device.name, ...(settings.address ? ["--address", settings.address] : []),
        ...(settings.skipNetwork ? ["--skip-network"] : []), ...(settings.offline ? ["--offline"] : [])];
      // The packages come from the network: allow a slow one.
      const done = await reach(now, `cd ${device.remoteRoot} && sudo -n sh provision/provision-pi.sh ${flags.join(" ")} 2>&1`, 30 * 60_000)
        .catch(error => { note(error.result?.stdout); throw fail(`The system could not be set up.\n${tail(error.result?.stdout || error.message, 6)}`, 502); });
      note(done.stdout);
      return tail(done.stdout, 1);
    });

    await step("console", async () => (await this.tools.install(now)).output);

    await step("driver", async (entry) => {
      if (!fs.existsSync(path.join(MESA, "SHA256SUMS"))) {
        entry.state = "skipped";
        return "This machine has not built it (tools/pi-mesa/README.md). The console runs on the system's driver until it is installed.";
      }
      const done = await command("bash", [path.join(ROOT, "tools", "pi-mesa", "install.sh"), `${device.user}@${now.host}`, "--root", device.remoteRoot,
        ...(settings.reboot ? [] : ["--restart"]), "--", ...sshArguments(now).slice(0, -1)], 5 * 60_000);
      note(done.stdout);
      const installed = done.stdout.split("\n").find(line => line.startsWith("Installed"));
      return installed ? installed.replace(/, with these patches.*$/, ".") : tail(done.stdout, 1);
    });

    await step("restart", async (entry) => {
      if (!settings.reboot) { entry.state = "skipped"; return "Not asked for. The picture and sound settings take effect when the Pi next starts."; }
      await reach(now, "sudo -n systemctl reboot", 20_000).catch(() => { /* the connection ends with the system */ });
      await delay(15_000);
      // By its own name now, which it has had since the system step.
      for (const until = Date.now() + 5 * 60_000; ; await delay(5_000)) {
        try { await reach(device, "true", 15_000); return `${device.host} is back.`; }
        catch (error) { if (Date.now() > until) throw fail(`${device.host} did not come back within five minutes of restarting: ${tail(error.message, 1)}`, 504); }
      }
    });

    await step("check", async () => {
      const checked = await reach(device, `cd ${device.remoteRoot} && sudo -n sh provision/provision-pi.sh --check --user ${device.user} --hostname ${device.name} 2>&1`, 60_000)
        .catch(error => { throw fail(`The system is not as it should be.\n${tail(error.result?.stdout || error.message, 8)}`, 502); });
      note(checked.stdout);
      let console_;
      for (const until = Date.now() + 90_000; ; await delay(3_000)) {
        console_ = await describe(device);
        if (console_.status?.mode || Date.now() > until) break;
      }
      if (!console_.build) throw fail(`${device.name} does not say which build it has.`, 502);
      if (!console_.status?.mode) throw fail(`The console on ${device.name} has not started. Its log: node tools/device.cjs logs ${device.name}`, 502);
      const driver = (await reach(device, "grep -om1 '/[^ ]*libgallium[^ ]*' /proc/$(pidof chirky-host)/maps", 20_000).catch(() => ({ stdout: "" }))).stdout;
      const draws = !driver.trim() ? "a driver it does not name" : driver.startsWith(device.remoteRoot) ? "the console's own driver" : "the system's driver";
      return `Build ${console_.build}, showing its ${console_.status.mode}, drawing with ${draws}.`;
    });
  }
}

// ---- The card ---------------------------------------------------------------

// Where this machine mounts a card.
function mounts() {
  const user = os.userInfo().username;
  return process.platform === "darwin" ? ["/Volumes"] : [`/media/${user}`, `/run/media/${user}`, "/media", "/mnt"];
}

// Mounted volumes that are a newly flashed Raspberry Pi OS boot partition.
function cards(places = mounts()) {
  const found = [];
  for (const place of places) {
    let names = [];
    try { names = fs.readdirSync(place); } catch { /* no such place on this machine */ }
    for (const name of names) {
      const volume = path.join(place, name);
      if (["config.txt", "user-data", "network-config"].every(file => fs.existsSync(path.join(volume, file)))) {
        const hostname = /^hostname: (\S+)$/m.exec(fs.readFileSync(path.join(volume, "user-data"), "utf8"))?.[1] || null;
        found.push({ volume, hostname });
      }
    }
  }
  return found;
}

// The public half of the key the workshop reaches this Pi with.
function publicKey(device) {
  const candidates = [device.identityFile && `${device.identityFile}.pub`, path.join(os.homedir(), ".ssh", "id_ed25519.pub")].filter(Boolean);
  const file = candidates.find(candidate => fs.existsSync(candidate));
  if (!file) throw fail(`No public SSH key beside the one for ${device.name} (${candidates.join(", ")}). Make one with: ssh-keygen -t ed25519`, 422);
  return file;
}

// Write a card for a Pi: its name, its user and key, its network and the
// CRT's picture. wifi: { ssid, country, password } or nothing for a cable.
async function prepareCard(device, volume, wifi, places = mounts()) {
  if (!cards(places).some(card => card.volume === volume))
    throw fail(`${volume || "That"} is not a mounted, newly flashed Raspberry Pi OS card. Flash Raspberry Pi OS Lite (64-bit) with Raspberry Pi Imager, then put the card back in.`, 404);
  const args = [path.join(ROOT, "provision", "configure_card.py"), "--drive", volume, "--hostname", device.name, "--user", device.user, "--ssh-key", publicKey(device)];
  const env = { ...process.env };
  if (wifi?.ssid) {
    if (typeof wifi.ssid !== "string" || typeof wifi.country !== "string" || typeof wifi.password !== "string") throw fail("Wi-Fi needs a network name, a two-letter country and a password.");
    args.push("--wifi-ssid", wifi.ssid, "--wifi-country", wifi.country);
    env.CHIRKY_WIFI_PASSWORD = wifi.password;
  }
  let done;
  try { done = await command(process.platform === "win32" ? "py" : "python3", args, 60_000, { env }); }
  catch (error) { throw fail(tail(error.message, 3), 422); }
  return { output: `${done.stdout.split("\n")[0]} Eject the card, start the Pi with it, give it a few minutes, then set it up.` };
}

// ---- A console's own files ----------------------------------------------------

const STAMP = /^\d{8}-\d{6}$/;
const kept = name => (fs.existsSync(path.join(BACKUPS, name)) ? fs.readdirSync(path.join(BACKUPS, name)) : [])
  .map(file => /^(\d{8}-\d{6})\.tar\.gz$/.exec(file)?.[1]).filter(Boolean).sort()
  .map(stamp => ({ stamp, size: fs.statSync(path.join(BACKUPS, name, `${stamp}.tar.gz`)).size }));

// Copy a console's settings and saves here.
async function backup(device) {
  const packed = await reach(device, `cd ${device.remoteRoot} && set -- $(ls -d config saves 2>/dev/null) && [ $# -gt 0 ] && tar -czf - "$@" | base64 -w0`, 120_000)
    .catch(error => { throw fail(`${device.name} has no settings or saves to copy, or does not answer: ${tail(error.message, 1)}`, 502); });
  const bytes = Buffer.from(packed.stdout, "base64");
  const listed = await command("tar", ["-tzf", "-"], 30_000, { input: bytes });
  const stamp = new Date().toISOString().replace(/[-:]/g, "").replace("T", "-").slice(0, 15);
  fs.mkdirSync(path.join(BACKUPS, device.name), { recursive: true });
  const file = path.join(BACKUPS, device.name, `${stamp}.tar.gz`);
  fs.writeFileSync(file, bytes);
  const files = listed.stdout.split("\n").filter(name => name && !name.endsWith("/"));
  return { stamp, file, files, output: `Kept ${device.name}'s settings and saves (${files.length} files, ${Math.ceil(bytes.length / 1024)} KB) in ${path.relative(ROOT, file)}.` };
}

// Put a kept copy back: the latest, or the one named. The console is stopped
// while its files change, since it reads them when it starts and may write
// them as it goes.
async function restore(device, stamp) {
  const have = kept(device.name);
  if (stamp !== undefined && !STAMP.test(stamp)) throw fail("A kept copy is named by its time, such as 20261224-160500.");
  const chosen = stamp ? have.find(entry => entry.stamp === stamp) : have.at(-1);
  if (!chosen) throw fail(`No kept copy${stamp ? ` "${stamp}"` : ""} of ${device.name}'s settings and saves. Kept: ${have.map(entry => entry.stamp).join(", ") || "none"}.`, 404);
  const bytes = fs.readFileSync(path.join(BACKUPS, device.name, `${chosen.stamp}.tar.gz`));
  await reach(device, `cd ${device.remoteRoot} && { sudo -n systemctl stop chirky.service 2>/dev/null || true; } && tar -xzf - && ` +
    `{ ! systemctl is-enabled chirky.service >/dev/null 2>&1 || sudo -n systemctl start chirky.service; }`, 120_000, bytes);
  return { stamp: chosen.stamp, output: `Put ${device.name}'s settings and saves of ${chosen.stamp} back and started its console again.` };
}

module.exports = { Provisioner, STEPS, cards, prepareCard, backup, restore, kept, mesaBuilt: () => fs.existsSync(path.join(MESA, "SHA256SUMS")) };
