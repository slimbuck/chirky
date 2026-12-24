"use strict";

const http = require("http");
const fs = require("fs");
const path = require("path");
const os = require("os");
const manifests = require("../tools/build-manifest.cjs");
const store = require("../tools/build-store.cjs");
const deploy = require("./deploy");
const {Links, png} = require("./link");
const saves = require("./saves");
const provision = require("./provision");
const {Live, watch} = require("./live");
const {Site} = require("./site");
const {readConfig, findDevice, command, ssh, scp, remote, describe} = require("./devices");
const {assets: browserAssets, games: browserGames} = require("../tools/web-assets");

const WORKSHOP = __dirname;
const ROOT = path.resolve(WORKSHOP, "..");
const PUBLIC = path.join(WORKSHOP, "public");
const CAPTURES = path.join(WORKSHOP, "captures");
const HOST_CONFIG = path.join(ROOT, "config", "host.conf");
const config = readConfig(WORKSHOP);
if (process.env.CHIRKY_WORKSHOP_PORT) config.port=Number(process.env.CHIRKY_WORKSHOP_PORT);
fs.mkdirSync(CAPTURES, { recursive: true });
// The link to every console (./link.js). Sessions to the Pis open when the
// server starts, not when this file is loaded.
let links = new Links();
const LINK = "/api/link";
// Which consoles follow the tree, and what was last sent them (./live.js).
let live = null;

// The browser console as this workshop serves it (./site.js): /play/ is a
// page that names one release, and /play/releases/<identity>/ holds that
// release's files and those of the builds before it.
const site = new Site(path.join(ROOT, "build", "web"));
const RELEASES = "/play/releases/";

function parseConfig(text) {
  const values = {};
  for (const line of text.split(/\r?\n/)) {
    const clean = line.trim();
    if (!clean || clean.startsWith("#") || clean.startsWith(";")) continue;
    const index = clean.indexOf("=");
    if (index > 0) values[clean.slice(0, index).trim()] = clean.slice(index + 1).trim();
  }
  return values;
}

const {gameDirectory, editorAssetPath, loadEditors, findEditor, textHash, validateEditorText,
  writeAtomic, readCatalog, createEditor, reorderLevels, renameLevel} = require("./editors");

function listGames() {
  const root = path.join(ROOT, "games");
  if (!fs.existsSync(root)) return [];
  return fs.readdirSync(root, { withFileTypes: true })
    .filter((entry) => entry.isDirectory())
    .map((entry) => {
      const file = path.join(root, entry.name, "game.conf");
      if (!fs.existsSync(file)) return null;
      const text = fs.readFileSync(file, "utf8");
      const values = parseConfig(text);
      const assetsPath = path.join(root, entry.name, "assets");
      const assets = fs.existsSync(assetsPath)
        ? fs.readdirSync(assetsPath, { withFileTypes: true })
          .filter((asset) => asset.isFile())
          .map((asset) => ({
            name: asset.name,
            size: fs.statSync(path.join(assetsPath, asset.name)).size,
            url: `/api/games/${encodeURIComponent(entry.name)}/assets/${encodeURIComponent(asset.name)}`,
          }))
        : [];
      const editors = loadEditors(entry.name).map(({ id, name, type, catalogKind, catalogId }) => ({ id, name, type, catalogKind, catalogId }));
      return { id: values.id || entry.name, name: values.name || entry.name,
        role: values.role || "game",
        characterTuning: fs.existsSync(path.join(root,entry.name,"content-schema.json")) && fs.existsSync(path.join(assetsPath,"characters")),
        animationWorkbench: fs.existsSync(path.join(root,entry.name,"workbench.json")),
        order: Number(values.launcher_order ?? 1000),
        description: values.description || "", artwork: fs.existsSync(path.join(assetsPath,"artwork","splash.png")) ? `/api/games/${encodeURIComponent(entry.name)}/artwork` : null, values, assets, editors, robotPreview: fs.existsSync(path.join(assetsPath,"models","robot.conf")) };
    }).filter(Boolean);
}

const launcherConfig=require("./launcher");
const characterTuning=require("./character-tuning");
const LAUNCHER_CONFIG=path.join(ROOT,"config","launcher.conf");
let launcherSaving=false;
async function readLauncher(device) {
  const available=listGames();
  let text,source="pi";
  try {text=(await ssh(device,`cat ${device.remoteRoot}/config/launcher.conf`)).stdout;}
  catch {source="local";text=fs.existsSync(LAUNCHER_CONFIG)?fs.readFileSync(LAUNCHER_CONFIG,"utf8"):"";}
  try {return {items:launcherConfig.parse(text,available),source};}
  catch {return {items:launcherConfig.defaults(available),source,defaults:true};}
}
async function saveLauncher(request,response,device) {
  if(launcherSaving)return json(response,409,{error:"A launcher update is already in progress."});
  launcherSaving=true;
  try {
    const body=await requestBody(request);let text;
    try {text=launcherConfig.serialize(body.items,listGames());}
    catch(error){return json(response,400,{error:error.message});}
    // Upload separately, then atomically replace the Pi's configuration.
    const temporary=path.join(ROOT,"build","launcher-upload.conf");
    fs.mkdirSync(path.dirname(temporary),{recursive:true});fs.writeFileSync(temporary,text);
    await scp(device,temporary,remote(device,"config/launcher.conf.next"));
    await ssh(device,`cd ${device.remoteRoot} && mv config/launcher.conf.next config/launcher.conf`);
    writeAtomic(LAUNCHER_CONFIG,text);
    await sendControl(device.name,"launcher-reload");
    json(response,200,{ok:true,items:launcherConfig.parse(text,listGames()),source:"pi"});
  } finally {launcherSaving=false;}
}

function readBootGame() {
  if (!fs.existsSync(HOST_CONFIG)) return "launcher";
  return parseConfig(fs.readFileSync(HOST_CONFIG, "utf8")).boot_game || "launcher";
}

// A Pi's settings with a different game to start with. The settings are that
// Pi's own (its controller mappings, picture and sound), so the project's
// copy, which is only what a new Pi starts from, is neither read into them
// when the Pi has its own nor changed.
function withBootGame(game, sourceText) {
  let text = sourceText !== undefined ? sourceText
    : (fs.existsSync(HOST_CONFIG) ? fs.readFileSync(HOST_CONFIG, "utf8") : "");
  if (/^boot_game=.*$/m.test(text)) text = text.replace(/^boot_game=.*$/m, `boot_game=${game}`);
  else text = `${text.trimEnd()}\nboot_game=${game}\n`;
  return text.endsWith("\n") ? text : `${text}\n`;
}

async function requestBody(request) {
  const chunks = [];
  let size = 0;
  for await (const chunk of request) {
    size += chunk.length;
    if (size > 2 * 1024 * 1024) throw new Error("request too large");
    chunks.push(chunk);
  }
  return JSON.parse(Buffer.concat(chunks).toString("utf8") || "{}");
}

function json(response, status, body) {
  const data = Buffer.from(JSON.stringify(body));
  response.writeHead(status, { "Content-Type": "application/json", "Content-Length": data.length,
    "Cache-Control": "no-store" });
  response.end(data);
}

function contentType(file) {
  const extension = path.extname(file).toLowerCase();
  return ({ ".html":"text/html; charset=utf-8", ".css":"text/css; charset=utf-8",
    ".wasm":"application/wasm", ".json":"application/json", ".png":"image/png", ".svg":"image/svg+xml", ".ico":"image/x-icon", ".js":"text/javascript; charset=utf-8", ".mjs":"text/javascript; charset=utf-8", ".wav":"audio/wav", ".ppm":"image/x-portable-pixmap" })[extension]
    || "application/octet-stream";
}

function sendFile(response, file, type = contentType(file)) {
  if (!fs.existsSync(file) || !fs.statSync(file).isFile()) return json(response, 404, { error: "not found" });
  response.writeHead(200, { "Content-Type": type, "Content-Length": fs.statSync(file).size,
    "Cache-Control": "no-store" });
  fs.createReadStream(file).pipe(response);
}

// A control line for a console, by name: a Pi or a linked tab. Waits for a
// console that has just been installed or restarted to come back.
async function sendControl(name, commandText) {
  if (typeof commandText !== "string" || !/^[A-Za-z0-9][A-Za-z0-9 _+-]{0,199}$/.test(commandText))
    throw Object.assign(new Error("A command is one line of words, such as: launch phosphor-run"), {status:400});
  return (await links.linked(name)).command(commandText);
}

// What this checkout would build now, the browser build it last made, and
// what is published.
const treeIdentity=()=>manifests.identity({root:ROOT,games:browserGames,data:browserAssets()});
function webBuild() {
  try { return manifests.check(JSON.parse(fs.readFileSync(path.join(ROOT,"build","web","build.json"),"utf8"))).id; }
  catch { return null; }
}
const PUBLISHED="https://chirky.org/";
let published={at:0,build:null};
async function publishedBuild() {
  if(Date.now()-published.at<60_000)return published.build;
  let build=null;
  try {
    const response=await fetch(new URL("build.json",PUBLISHED),{cache:"no-store",signal:AbortSignal.timeout(3000)});
    const document=await response.json();
    // A release published before build ids existed names only its commit.
    if(response.ok && /^[a-f0-9]{40}$/.test(document.sourceCommit))
      build=typeof document.id==="string"?document.id:document.sourceCommit.slice(0,7);
  } catch { /* offline: unknown */ }
  published={at:Date.now(),build};
  return build;
}
// What a linked console has said of itself, in the shape describe() gives
// for a Pi that is not linked.
const linkedEntry=entry=>({name:entry.name,target:entry.target,host:entry.host,online:true,linked:true,
  build:entry.status?.build || entry.hello.build || null,status:entry.status,driver:entry.hello.driver});
async function listDevices() {
  const tree=treeIdentity();
  // A linked Pi has already said what it runs. One that is not (stopped, or
  // a build older than the link) is asked over SSH, as before.
  const pi=device=>{const entry=links.find(device.name);return entry.linked?linkedEntry(entry):describe(device);};
  const [consoles,online]=await Promise.all([Promise.all(config.devices.map(pi)),publishedBuild()]);
  const tabs=links.all().filter(entry=>entry.target==="web" && entry.linked).map(linkedEntry);
  const web=webBuild();
  return {tree:{build:tree.id,sourceCommit:tree.sourceCommit,sourceDirty:tree.sourceDirty},
    devices:[...[...consoles,...tabs].map(entry=>({...entry,current:entry.build===tree.id,
        following:live?live.isFollowing(links.find(entry.name)):false})),
      {name:"play",target:"web",host:`127.0.0.1:${config.port}/play/`,online:true,build:web,current:web===tree.id},
      {name:"published",target:"web",host:new URL(PUBLISHED).host,online:online!==null,build:online,current:online===tree.id}]};
}

// One build or one install at a time: a second request waits its turn.
let turn=Promise.resolve();
function inTurn(work) {
  const result=turn.then(work);
  turn=result.catch(()=>{});
  return result;
}
// The Pi build of the tree as it is now. Nothing is compiled when nothing
// has changed.
async function buildPi() {
  try { await command("make",["pi",`NODE=${process.execPath}`],600_000,{cwd:ROOT}); }
  catch(error) { throw Object.assign(new Error(`The Pi build failed.\n${error.message}`),{status:422}); }
  return manifests.check(JSON.parse(fs.readFileSync(path.join(ROOT,"build","pi","build.json"),"utf8")));
}
// The browser build of the tree as it is now.
const webManifest=()=>manifests.check(JSON.parse(fs.readFileSync(path.join(ROOT,"build","web","build.json"),"utf8")));
async function buildWeb() {
  try { await command("make",["web",`NODE=${process.execPath}`],600_000,{cwd:ROOT}); }
  catch(error) { throw Object.assign(new Error(`The browser build failed.\n${error.message}`),{status:422}); }
  return webManifest();
}
// What /play/ serves: the tree as it is now, kept as a release. Nothing is
// built, and no turn is waited for, when the build folder already holds the
// tree's build: a tab that has been told to update asks for this while the
// workshop waits for it.
async function currentWeb() {
  const made=()=>{ try { return webManifest().source; } catch { return null; /* no browser build yet */ } };
  if(made()!==treeIdentity().source)await inTurn(async()=>{ if(made()!==treeIdentity().source)await buildWeb(); });
  return site.current();
}
// Have a linked tab take what /play/ serves, and wait until it says it is
// that build. Its page may load again on the way, as a new link from the
// same tab. build: the browser build's manifest.
const delay=ms=>new Promise(resolve=>setTimeout(resolve,ms));
async function updateTab(entry, build, timeoutMs=60_000) {
  const now=()=>links.all().find(other=>other.target==="web" && other.linked && other.key===entry.key);
  const has=()=>{const tab=now();return tab && (tab.status?.build || tab.hello.build)===build.id;};
  if(has())return `${entry.name} already has build ${build.id}.`;
  const said=entry.logs.length;
  try { await entry.command("update"); }
  catch(error) {
    // A page from before `update` existed takes the site's page by loading again.
    if(!/Unknown command/.test(error.message))throw error;
    await entry.command("restart");
  }
  for(const until=Date.now()+timeoutMs;Date.now()<until;await delay(50)) {
    if(has())return `${entry.name} now has build ${build.id}.`;
    // What the page has said since: on this link, or on the one after it.
    const tab=now(),refused=(tab===entry?tab.logs.slice(said):tab?.logs || []).find(line=>line.startsWith("Could not take the new build"));
    if(refused)throw Object.assign(new Error(`${entry.name}: ${refused}`),{status:422});
  }
  // A page that went to load again and has not come back is most often one
  // nobody is looking at: a browser does not start a page it is not showing.
  throw Object.assign(new Error(now()?`${entry.name} has not taken build ${build.id}. Its log: node tools/device.cjs logs ${entry.name}`:
    `${entry.name} went to load build ${build.id} and has not started again. A browser holds back a page that is not on screen: bring the tab into view.`),{status:504});
}
// Bring a linked tab to the tree as it is now.
async function updateConsoleTab(entry) {
  return {output:await updateTab(entry,(await currentWeb()).build)};
}
// Put a build on a console: the one named, kept from an earlier `make pi`,
// or else the tree as it is now.
const DEFAULT_SETTINGS={"host.conf":HOST_CONFIG,"launcher.conf":path.join(ROOT,"config","launcher.conf")};
async function installBuild(device, build) {
  const done=await deploy.install(device,build,{defaults:Object.fromEntries(Object.entries(DEFAULT_SETTINGS).filter(([,file])=>fs.existsSync(file)))});
  links.retry(device.name); // a restarted console listens again
  return done;
}
function install(device, id) {
  return inTurn(async()=>{
    let build;
    if(id) { try { build=store.read("pi",id); } catch(error) { throw Object.assign(error,{status:404}); } }
    else build=await buildPi();
    const done=await installBuild(device,build);
    live?.noted(device.name,build);
    return done;
  });
}
// Setting a Pi up from a new card (./provision.js): its console is put on by
// the same install as any other.
const provisioner=new provision.Provisioner({install:device=>install(device)});

// A Pi whose files are about to stop matching any one build says so by
// having no build.json, rather than by naming a build it no longer is.
const unstampDevice=device=>ssh(device,`rm -f ${device.remoteRoot}/build.json`);

const routes = {
  async devices(_request, response) {
    json(response, 200, await listDevices());
  },

  async status(_request, response, device) {
    try {
      const result = await ssh(device, `cd ${device.remoteRoot} && cat run/status.json && printf '\\n---\\n' && vcgencmd measure_temp && vcgencmd get_throttled && uptime -p` +
        ` && printf '\\n---\\n' && { sed -n 's/^boot_game=//p' config/host.conf 2>/dev/null || true; }`);
      const [statusText, diagnostics = "", boot = ""] = result.stdout.split("\n---\n");
      // What this Pi starts with is its own setting, not the workshop's copy.
      json(response, 200, { online: true, name: device.name, host: device.host, status: JSON.parse(statusText), diagnostics,
        bootGame: boot.trim() || "launcher" });
    } catch (error) {
      json(response, 200, { online: false, name: device.name, host: device.host, error: error.message });
    }
  },

  async games(_request, response) {
    json(response, 200, { games: listGames(), bootGame: readBootGame() });
  },

  async boot(request, response, device) {
    const body = await requestBody(request);
    const available = new Set(["launcher", ...listGames().map((game) => game.id)]);
    if (!available.has(body.game)) return json(response, 400, { error: "unknown boot target" });
    let remoteConfig;
    try {
      remoteConfig = (await ssh(device, `cat ${device.remoteRoot}/config/host.conf`)).stdout;
    } catch {
      remoteConfig = undefined;
    }
    const folder = fs.mkdtempSync(path.join(os.tmpdir(), "chirky-boot-"));
    try {
      const file = path.join(folder, "host.conf");
      fs.writeFileSync(file, withBootGame(body.game, remoteConfig), "utf8");
      await scp(device, file, remote(device, "config/host.conf"));
    } finally {
      fs.rmSync(folder, { recursive: true, force: true });
    }
    json(response, 200, { ok: true, bootGame: body.game });
  },

  // {command:"timing on"}, or as the page sends it: {action:"launch",game:"x"}.
  async control(request, response, name) {
    const body = await requestBody(request);
    const commandText = typeof body.command === "string" ? body.command : body.action === "launch" ? `launch ${body.game}` : body.action;
    const result = await sendControl(name, commandText);
    json(response, 200, { ok: true, output: `${name}: ${commandText}`, result });
  },

  // A Pi is given the build; a tab is told to take the one /play/ serves.
  async deploy(_request, response, name, id) {
    if (id && !/^[a-f0-9]{7}(\+[a-f0-9]{4})?$/.test(id)) return json(response, 400, { error: "build must be an id such as 4852100 or 4852100+a61f" });
    const entry = links.find(name);
    if (entry.target !== "web") return json(response, 200, { ok: true, ...await install(findDevice(config, name), id) });
    if (id) return json(response, 400, { error: `${name} is a browser tab: it takes the build this workshop serves, which is the tree as it is now.` });
    json(response, 200, { ok: true, ...await updateConsoleTab(entry) });
  },

  async restart(_request, response, device) {
    await ssh(device, `cd ${device.remoteRoot} && if sudo -n systemctl cat chirky.service >/dev/null 2>&1; then sudo -n systemctl restart chirky.service; else (printf 'quit\\n' > run/control.fifo 2>/dev/null || true); sleep 1; mkdir -p run; setsid -f ./build/chirky-host > run/chirky.log 2>&1 </dev/null; fi`);
    json(response, 200, { ok: true });
  },

  // What the console has written: over the link, or for a Pi that is not
  // linked (stopped, perhaps, and the log says why) from its log file.
  async logs(_request, response, name) {
    const entry = links.find(name);
    if (entry.linked) return json(response, 200, { logs: entry.logs.join("\n") });
    if (entry.target !== "pi") return json(response, 503, { error: `${name} is not linked.` });
    const device = findDevice(config, name);
    try {
      const result = await ssh(device, `cd ${device.remoteRoot} && tail -n 160 run/chirky.log 2>/dev/null || true`);
      json(response, 200, { logs: result.stdout });
    } catch (error) { json(response, 502, { error: error.message }); }
  },

  // A picture of what the console is showing, as a PNG in workshop/captures.
  async snapshot(_request, response, name) {
    const frame = await (await links.linked(name)).snapshot();
    const stamp = new Date().toISOString().replace(/[-:]/g, "").replace("T", "-").slice(0, 15);
    let file, count = 0;
    do file = `${name}-${stamp}${count++ ? `-${count}` : ""}.png`; while (fs.existsSync(path.join(CAPTURES, file)));
    fs.writeFileSync(path.join(CAPTURES, file), png(frame.width, frame.height, frame.rgb));
    json(response, 200, { ok: true, name: file, file: path.join(CAPTURES, file), width: frame.width, height: frame.height,
      url: `/captures/${encodeURIComponent(file)}?t=${Date.now()}`, output: `${name}: ${frame.width}x${frame.height} snapshot in ${path.join(CAPTURES, file)}` });
  },

  // The same picture to look at, kept nowhere.
  async screen(_request, response, name) {
    const frame = await (await links.linked(name)).snapshot();
    const data = png(frame.width, frame.height, frame.rgb);
    response.writeHead(200, { "Content-Type": "image/png", "Content-Length": data.length, "Cache-Control": "no-store" });
    response.end(data);
  },

  // A recording of frames (docs/live-profiling.md), kept in build/live-profiles.
  async capture(_request, response, name, frames) {
    if (!Number.isInteger(frames) || frames < 1 || frames > 1800) return json(response, 400, { error: "frames must be 1 to 1800" });
    const profile = await (await links.linked(name)).capture(frames);
    const directory = path.join(ROOT, "build", "live-profiles");
    fs.mkdirSync(directory, { recursive: true });
    const file = path.join(directory, `${name}-${new Date().toISOString().replace(/[-:]/g, "").replace("T", "-").slice(0, 15)}.json`);
    fs.writeFileSync(file, JSON.stringify(profile) + "\n");
    json(response, 200, { ok: true, file, valid: profile.valid, frames: profile.frames, missed: profile.missed,
      output: `${name}: ${profile.frames} frames recorded${profile.valid ? "" : " (not valid: see the file)"}, ${profile.missed} missed, in ${file}` });
  },

  // A new Pi: its card, its system and console, and a console's own files
  // kept and put back (./provision.js).
  async provision(request, response, device, url) {
    const get = request.method === "GET", post = request.method === "POST";
    if (get && url.pathname === "/api/provision")
      return json(response, 200, { device: device.name, host: device.host, job: provisioner.job(device.name),
        driverBuilt: provision.mesaBuilt(), backups: provision.kept(device.name) });
    if (post && url.pathname === "/api/provision") {
      const job = provisioner.start(device, await requestBody(request));
      // When it ends the Pi has started again: listen to it again.
      const watch = setInterval(() => { if (job.finishedAt) { clearInterval(watch); links.retry(device.name); } }, 2000);
      return json(response, 202, { ok: true, job });
    }
    if (get && url.pathname === "/api/provision/cards") return json(response, 200, { cards: provision.cards() });
    if (post && url.pathname === "/api/provision/card") {
      const body = await requestBody(request);
      return json(response, 200, { ok: true, ...await provision.prepareCard(device, body.volume, body.wifi) });
    }
    if (post && url.pathname === "/api/backup") return json(response, 200, { ok: true, ...await provision.backup(device) });
    if (post && url.pathname === "/api/restore") {
      const done = await provision.restore(device, url.searchParams.get("stamp") || undefined);
      links.retry(device.name);
      return json(response, 200, { ok: true, ...done });
    }
    json(response, 404, { error: "not found" });
  },

  async saves(request, response, name, action, url) {
    const game = url.searchParams.get("game") || undefined, label = url.searchParams.get("label") || undefined;
    if (request.method === "GET" && action === "kept") return json(response, 200, { kept: saves.kept() });
    const entry = await links.linked(name);
    if (request.method === "GET" && !action) return json(response, 200, { saves: await saves.list(entry, game ? [game] : browserGames) });
    if (request.method !== "POST") return json(response, 405, { error: "Method not allowed" });
    if (action === "keep") {
      const done = await saves.keep(entry, game, label);
      return json(response, 200, { ok: true, ...done, output: `Kept ${name}'s ${game} saves as "${label}": ${done.records.map(r => r.name).join(", ")} in ${done.directory}` });
    }
    if (action === "put") {
      const done = await saves.put(entry, game, label);
      return json(response, 200, { ok: true, ...done, output: `Put "${label}" on ${name}: ${done.records.join(", ")}${done.restarted ? `; ${game} started again` : ""}` });
    }
    if (action === "clear") {
      const done = await saves.clear(entry, game);
      return json(response, 200, { ok: true, ...done, output: done.records.length ?
        `Cleared ${name}'s ${game} saves: ${done.records.join(", ")}${done.restarted ? `; ${game} started again` : ""}` : `${name} had no saves for ${game}`});
    }
    json(response, 404, { error: "not found" });
  },
};

// A playtest installs the tree as it is and starts the game at the selected
// level. The start level is on the Pi only, so its build is no longer the
// one recorded; local campaign settings stay intact.
async function playEditedGame(device, id, editor) {
  await install(device);
  if (editor.catalogKind === "level") {
    const directory=gameDirectory(id);
    const document=JSON.parse(fs.readFileSync(path.join(directory,"editor.json"),"utf8"));
    const index=readCatalog(directory,document.catalog).filter(e=>e.kind==="level").findIndex(e=>e.id===editor.catalogId);
    const configText=fs.readFileSync(path.join(directory,"game.conf"),"utf8").replace(/^start_level=.*\r?$/m, "")+`\nstart_level=${index}\n`;
    const temporary=fs.mkdtempSync(path.join(os.tmpdir(),"chirky-play-"));
    try {
      const configFile=path.join(temporary,"game.conf");
      fs.writeFileSync(configFile,configText);
      await unstampDevice(device);
      await scp(device,configFile,remote(device,`games/${id}/game.conf`));
    } finally {
      fs.rmSync(path.join(temporary,"game.conf"),{force:true}); fs.rmdirSync(temporary);
    }
  }
  await sendControl(device.name,`launch ${id}`);
}

async function handle(request, response) {
  const url = new URL(request.url, "http://localhost");
  // The console a request is about: ?device=<name>, or the first one listed.
  const device = () => findDevice(config, url.searchParams.get("device"));
  // By name, any console that is linked: a Pi or a browser tab.
  const consoleName = () => url.searchParams.get("device") || config.devices[0].name;
  try {
    if(request.method==="GET" && url.pathname==="/play") {
      response.writeHead(302,{Location:"/play/"+url.search});return response.end();
    }
    if(request.method==="GET" && url.pathname.startsWith("/play/")) {
      const relative=decodeURIComponent(url.pathname.slice(6)) || "index.html";
      if(relative==="index.html") {
        // The tree as it is now, built if the build folder holds something
        // else. A tree that does not build is answered with why, and a
        // console that asked keeps the build it has.
        let now;
        try { now=await currentWeb(); }
        catch(error) {
          response.writeHead(422,{"Content-Type":"text/plain; charset=utf-8","Cache-Control":"no-store"});
          return response.end(`This workshop could not build the browser console.\n\n${error.message}\n`);
        }
        // The mark that tells this page it may link back here. It is added as
        // the page is served: the built page, which is what gets published,
        // has none, and a page without it opens no link.
        const page=site.entry(now.identity,RELEASES,`\n<meta name="chirky-workshop" content="${LINK}">`);
        response.writeHead(200,{"Content-Type":"text/html; charset=utf-8","Cache-Control":"no-store"});
        return response.end(page);
      }
      const release=/^releases\/([0-9a-f]{64})\/(.+)$/.exec(relative);
      if(release) {
        const build=site.build(release[1]);
        if(!build)return json(response,404,{error:"This workshop no longer has that build"});
        if(release[2]==="build.json") {
          const text=Buffer.from(store.text(build));
          response.writeHead(200,{"Content-Type":"application/json","Content-Length":text.length,"Cache-Control":"no-store"});
          return response.end(text);
        }
        // As on the published site: configuration travels in configs.json.
        const file=release[2].endsWith(".conf")?null:site.file(release[1],release[2]);
        return file?sendFile(response,file,contentType(release[2])):json(response,404,{error:"not found"});
      }
      // What a site serves from its root beside the page: the service worker
      // that keeps a release in the browser, and what the build folder holds.
      if(relative==="sw.js" || relative==="build.json")return sendFile(response,path.join(ROOT,"build","web",relative));
      return json(response,404,{error:"not found"});
    }
    // The working tree's own files, for this workshop's tools. A console
    // reads a release.
    if(request.method==="GET" && url.pathname.startsWith("/api/files/")) {
      const asset=decodeURIComponent(url.pathname.slice(11));
      if(!browserAssets().includes(asset))return json(response,404,{error:"not found"});
      return sendFile(response,path.join(ROOT,asset));
    }
    if(url.pathname==="/api/robot-preview") {
      const preview=require("./robot-preview");
      if(request.method==="GET")return json(response,200,preview.read());
      if(request.method==="PUT")return json(response,200,preview.save(await requestBody(request)));
      return json(response,405,{error:"Method not allowed"});
    }
    const workbenchModule=/^\/animation-workbench\/([a-z0-9-]+)\/(preview\.(?:js|wasm))$/.exec(url.pathname);
    if(request.method==="GET" && workbenchModule) {
      characterTuning.workbench(workbenchModule[1]);
      return sendFile(response,path.join(ROOT,"build","animation-workbench",workbenchModule[1],workbenchModule[2]));
    }
    const workbenchRoute=/^\/api\/games\/([a-z0-9-]+)\/animation-workbench$/.exec(url.pathname);
    if(request.method==="GET" && workbenchRoute)return json(response,200,characterTuning.workbench(workbenchRoute[1]));
    if(request.method==="GET" && /^\/robot-preview\/(preview\.js|preview\.wasm)$/.test(url.pathname))
      return sendFile(response,path.join(ROOT,"build","robot-preview",path.basename(url.pathname)));
    if (request.method === "GET" && url.pathname === "/api/devices") return await routes.devices(request, response);
    if (request.method === "GET" && url.pathname === "/api/launcher") return json(response,200,await readLauncher(device()));
    if (request.method === "PUT" && url.pathname === "/api/launcher") return await saveLauncher(request,response,device());
    if (request.method === "GET" && url.pathname === "/api/status") return await routes.status(request, response, device());
    if (request.method === "GET" && url.pathname === "/api/games") return await routes.games(request, response);
    if (request.method === "PUT" && url.pathname === "/api/boot") return await routes.boot(request, response, device());
    if (request.method === "GET" && url.pathname === `${LINK}/stream`) return links.stream(request, response, url.searchParams.get("console"), url.searchParams.get("tab"));
    // Following: which consoles take the tree as it changes, and what was sent.
    if (request.method === "GET" && url.pathname === "/api/live") return json(response, 200, live.state());
    if (request.method === "POST" && (url.pathname === "/api/follow" || url.pathname === "/api/pin")) {
      const names = (await requestBody(request)).consoles;
      if (!Array.isArray(names) || !names.length || names.some(name => typeof name !== "string"))
        return json(response, 400, { error: 'Name the consoles: {"consoles":["chirky-2","web-1"]}' });
      return json(response, 200, url.pathname === "/api/follow" ? await live.follow(names) : live.pin(names));
    }
    if (request.method === "POST" && url.pathname === `${LINK}/send`) return await links.send(request, response, url.searchParams.get("console"));
    if (request.method === "POST" && url.pathname === "/api/control") return await routes.control(request, response, consoleName());
    if (request.method === "POST" && url.pathname === "/api/capture") return await routes.capture(request, response, consoleName(), Number(url.searchParams.get("frames") || 600));
    if (/^\/api\/saves(\/(kept|keep|put|clear))?$/.test(url.pathname)) return await routes.saves(request, response, consoleName(), url.pathname.split("/")[3], url);
    if (request.method === "POST" && url.pathname === "/api/deploy") return await routes.deploy(request, response, consoleName(), url.searchParams.get("build"));
    if (request.method === "POST" && url.pathname === "/api/restart") return await routes.restart(request, response, device());
    if (url.pathname.startsWith("/api/provision") || url.pathname === "/api/backup" || url.pathname === "/api/restore")
      return await routes.provision(request, response, device(), url);
    if (request.method === "GET" && url.pathname === "/api/logs") return await routes.logs(request, response, consoleName());
    if (request.method === "POST" && url.pathname === "/api/snapshot") return await routes.snapshot(request, response, consoleName());
    if (request.method === "GET" && url.pathname === "/api/screen") return await routes.screen(request, response, consoleName());

    let match = /^\/api\/games\/([^/]+)\/characters(?:\/([^/]+))?$/.exec(url.pathname);
    if(match && request.method === "GET")return json(response,200,match[2]?
      characterTuning.readCharacter(decodeURIComponent(match[1]),decodeURIComponent(match[2])):
      characterTuning.listCharacters(decodeURIComponent(match[1])));
    if(match && match[2] && request.method === "PUT")return json(response,200,
      characterTuning.saveCharacter(decodeURIComponent(match[1]),decodeURIComponent(match[2]),await requestBody(request)));

    match = /^\/api\/games\/([^/]+)\/config$/.exec(url.pathname);
    if (match && request.method === "GET") {
      const id = decodeURIComponent(match[1]);
      const file = path.join(gameDirectory(id), "game.conf");
      return json(response, 200, { id, text: fs.readFileSync(file, "utf8") });
    }
    if (match && request.method === "PUT") {
      const id = decodeURIComponent(match[1]);
      const body = await requestBody(request);
      if (typeof body.text !== "string" || body.text.length > 64 * 1024 || body.text.includes("\0"))
        return json(response, 400, { error: "invalid configuration" });
      const file = path.join(gameDirectory(id), "game.conf");
      fs.writeFileSync(file, body.text.endsWith("\n") ? body.text : `${body.text}\n`, "utf8");
      // Installing the tree reloads the game when it is the one running.
      const installed = body.deploy ? await install(device()) : undefined;
      return json(response, 200, { ok: true, installed });
    }

    match = /^\/api\/games\/([^/]+)\/editors\/([^/]+)\/name$/.exec(url.pathname);
    if (match && request.method === "PUT") {
      const body=await requestBody(request);
      renameLevel(decodeURIComponent(match[1]),decodeURIComponent(match[2]),body.name,body.hash);
      return json(response,200,{ok:true});
    }
    match = /^\/api\/games\/([^/]+)\/editors$/.exec(url.pathname);
    if (match && request.method === "POST") {
      const editorId = createEditor(decodeURIComponent(match[1]), await requestBody(request));
      return json(response, 201, {editorId});
    }
    match = /^\/api\/games\/([^/]+)\/campaign$/.exec(url.pathname);
    if (match && request.method === "PUT") {
      reorderLevels(decodeURIComponent(match[1]), (await requestBody(request)).ids);
      return json(response,200,{ok:true});
    }
    match = /^\/api\/games\/([^/]+)\/editors\/([^/]+)$/.exec(url.pathname);
    if (match && request.method === "GET") {
      const id = decodeURIComponent(match[1]);
      const editorId = decodeURIComponent(match[2]);
      const editor = findEditor(id, editorId);
      const text = fs.readFileSync(editorAssetPath(gameDirectory(id), editor.file), "utf8");
      return json(response, 200, { id, editor, text, hash: textHash(text),
        validation: validateEditorText(editor, text) });
    }
    if (match && request.method === "PUT") {
      const id = decodeURIComponent(match[1]);
      const editorId = decodeURIComponent(match[2]);
      const editor = findEditor(id, editorId);
      const file = editorAssetPath(gameDirectory(id), editor.file);
      const body = await requestBody(request);
      if (typeof body.text !== "string" || body.text.length > 2 * 1024 * 1024 || body.text.includes("\0"))
        return json(response, 400, { error: "invalid editor data" });
      const text = body.text.endsWith("\n") ? body.text : `${body.text}\n`;
      const current = fs.readFileSync(file, "utf8");
      if (body.hash && body.hash !== textHash(current))
        return json(response, 409, { error: "The asset changed on disk. Reopen it before saving." });
      const validation = validateEditorText(editor, text);
      if (!validation.valid) return json(response, 400,
        { error: validation.errors.join(" "), validation });
      writeAtomic(file, text);
      let playError;
      if (body.play) {
        try { await playEditedGame(device(), id, editor); }
        catch (error) { playError=`Saved locally, but playtesting failed: ${error.message}`; }
      }
      return json(response, 200, { ok: true, hash: textHash(text), validation, playError });
    }

    match = /^\/api\/games\/([^/]+)\/artwork$/.exec(url.pathname);
    if (match && request.method === "GET")
      return sendFile(response, path.join(gameDirectory(decodeURIComponent(match[1])), "assets", "artwork", "splash.png"));

    match = /^\/api\/games\/([^/]+)\/assets\/([^/]+)$/.exec(url.pathname);
    if (match && request.method === "GET") {
      const id = decodeURIComponent(match[1]);
      const name = decodeURIComponent(match[2]);
      if (path.basename(name) !== name) return json(response, 400, { error: "invalid asset" });
      return sendFile(response, path.join(gameDirectory(id), "assets", name));
    }

    match = /^\/captures\/([^/]+)$/.exec(url.pathname);
    if (match && request.method === "GET") {
      const name = decodeURIComponent(match[1]);
      if (path.basename(name) !== name) return json(response, 400, { error: "invalid capture" });
      return sendFile(response, path.join(CAPTURES, name));
    }

    if (request.method === "GET") {
      const relative = url.pathname === "/" ? "index.html" : url.pathname.slice(1);
      const file = path.resolve(PUBLIC, relative);
      if (file.startsWith(`${PUBLIC}${path.sep}`) || file === path.join(PUBLIC, "index.html"))
        return sendFile(response, file);
    }
    json(response, 404, { error: "not found" });
  } catch (error) {
    // A refusal is the caller's to read; only a fault is this server's news.
    if (!error.status || error.status >= 500) console.error(error);
    json(response, error.status || 500, { error: error.message });
  }
}

function startServer() {
  links = new Links(config.devices);
  live = new Live({identity:treeIdentity,buildPi,buildWeb,installPi:installBuild,updateTab,devices:config.devices,links,inTurn});
  // A following console that comes back may have missed a change.
  links.onHello = entry => { if(live.isFollowing(entry))live.changed(`${entry.name} arrived`); };
  watch(ROOT,()=>live.changed());
  http.createServer(handle).listen(config.port,"127.0.0.1",()=>{
    console.log(`Chirky Workshop: http://127.0.0.1:${config.port}`);
  });
}
if (require.main === module) startServer();
module.exports = {};
