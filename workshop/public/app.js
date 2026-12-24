"use strict";

const $ = (selector) => document.querySelector(selector);
let games = [];
let activeGame = "";
let editingGame = "";
let bootGame = "launcher";
let levelState = null;
let displayViewport = null;
let renderedGames = "";

let gamePageId="";
function showPage(route) {
  if(route==="play" || !route)route="console";
  if(route==="games")route="edit";
  if(route.startsWith("games/"))route="edit/"+route.slice(6);
  const id=route.startsWith("edit/")?route.slice(5):"";
  const game=games.find(game=>game.id===id && game.role!=="diagnostic");
  const page=game?"game":route==="edit" || id?"edit":route==="launcher"?"launcher":route==="setup"?"setup":"console";
  if(game) {
    $("#gameTitle").textContent=game.name;$("#gameBreadcrumb").textContent=game.name;
    if(gamePageId!==id) {
      $("#editorPanel").classList.add("hidden");$("#levelEditorPanel").classList.add("hidden");
      gamePageId=id;
    }
    renderGameTools(game);
  }
  document.querySelectorAll("[data-page]").forEach(element=>element.classList.toggle("hidden",element.dataset.page!==page));
  document.querySelectorAll("[data-page-link]").forEach(element=>{
    if(element.dataset.pageLink===(page==="game"?"edit":page))element.setAttribute("aria-current","page");
    else element.removeAttribute("aria-current");
  });
}
function renderGameTools(game) {
  const cover=$("#gameArtwork");
  cover.classList.toggle("hidden",!game.artwork);
  if(game.artwork) {cover.src=game.artwork;cover.alt=game.name+" artwork";}
  $("#gameTools").innerHTML=`<div class="button-row">${(game.editors || []).filter((editor,index,all)=>all.findIndex(e=>e.type===editor.type)===index).map(editor=>`<button class="button" data-level-editor="${editor.id}">${editor.type==="sprite"?"Sprites & animations":"Levels"}</button>`).join("")}${game.characterTuning?`<a class="button" href="/balance.html?game=${encodeURIComponent(game.id)}">Character balance</a>`:""}${game.robotPreview?`<a class="button" href="/robot-preview.html">Robot studio</a>`:""}<button class="button" data-edit="${game.id}">Game settings</button><a class="button" href="/play/?update&game=${encodeURIComponent(game.id)}" target="chirky-play">Play in browser</a></div><details class="asset-files"><summary>Browse asset files</summary><div class="assets">${game.assets.map(asset=>`<a class="asset" href="${asset.url}" target="_blank" rel="noopener">${escapeHtml(asset.name)}</a>`).join("")}</div></details>`;
  if(game.animationWorkbench){const link=document.createElement('a');link.className='button';link.href='/animation-workbench.html?game='+encodeURIComponent(game.id);link.textContent='Animation workbench';$("#gameTools .button-row").append(link);}
  $("#gameTools [data-edit]").onclick=()=>openEditor(game.id).catch(error=>setAction(error.message,true));
  document.querySelectorAll("#gameTools [data-level-editor]").forEach(button=>button.onclick=()=>openLevelEditor(game.id,button.dataset.levelEditor).catch(error=>setAction(error.message,true)));
  if (game.id === "phosphor-run") renderCampaign(game);
}
window.addEventListener("hashchange",()=>showPage(location.hash.slice(1)));
showPage(location.hash.slice(1));

// The Pi the page acts on. Every request about a console names it.
let selectedDevice = localStorage.getItem("chirky.workshop.device") || "";
async function api(url, options = {}) {
  const target = new URL(url, location.origin);
  if (selectedDevice && target.pathname.startsWith("/api/") && target.pathname !== "/api/devices")
    target.searchParams.set("device", selectedDevice);
  const response = await fetch(target, options);
  const data = await response.json();
  if (!response.ok) throw new Error(data.error || `Request failed (${response.status})`);
  return data;
}

function setAction(message, error = false) {
  const element = $("#actionStatus");
  element.textContent = message;
  element.style.color = error ? "var(--red)" : "var(--muted)";
}

async function act(button, label, callback) {
  const old = button.textContent;
  button.disabled = true;
  button.textContent = `${label}…`;
  try { await callback(); setAction(`${label} complete.`); }
  catch (error) { setAction(error.message, true); }
  finally { button.disabled = false; button.textContent = old; }
}

function parseDiagnostics(text) {
  const temperature = /temp=([^\n]+)/.exec(text)?.[1] || "—";
  const throttled = /throttled=([^\n]+)/.exec(text)?.[1] || "—";
  const uptime = /up .+/.exec(text)?.[0] || "—";
  return { temperature, throttled, uptime };
}

function decodeThrottle(value) {
  const flags = Number.parseInt(String(value).replace(/^0x/, ""), 16);
  if (!Number.isFinite(flags)) return "—";
  const current = [];
  if (flags & 0x1) current.push("Undervoltage");
  if (flags & 0x2) current.push("CPU capped");
  if (flags & 0x4) current.push("Throttled");
  if (flags & 0x8) current.push("Soft temp limit");
  if (current.length) return current.join(", ");
  return "Clean";
}

function selectDevice(name) {
  if (name === selectedDevice) return;
  selectedDevice = name;
  localStorage.setItem("chirky.workshop.device", name);
  displayViewport = null;
  refreshStatus();
  window.dispatchEvent(new CustomEvent("chirky-device", { detail: name }));
}

async function refreshDevices() {
  const data = await api("/api/devices");
  const consoles = data.devices.filter((device) => device.target === "pi");
  if (!consoles.some((device) => device.name === selectedDevice)) selectDevice(consoles[0]?.name || "");
  $("#selectedDeviceName").textContent = selectedDevice || "the Pi";
  $("#treeBuild").textContent = `Build ${data.tree.build}`;
  const showing = (status) => !status ? "stopped" : (status.mode === "game" || status.mode === "paused") ?
    (games.find((game) => game.id === status.game)?.name || status.game) + (status.mode === "paused" ? " (paused)" : "") : status.mode;
  $("#deviceRows").innerHTML = data.devices.map((device) => {
    const pi = device.target === "pi", status = device.status;
    const name = pi ? `<label><input type="radio" name="device" value="${escapeHtml(device.name)}"${device.name === selectedDevice ? " checked" : ""}><span>${escapeHtml(device.name)}<small>${escapeHtml(device.host)}</small></span></label>`
      : `<span>${escapeHtml(device.name)}<small>${escapeHtml(device.host)}</small></span>`;
    const build = device.build ? `${escapeHtml(device.build)}<span class="pill ${device.current ? "online" : "behind"}">${device.current ? "current" : "differs"}</span>`
      : (device.online ? "not recorded" : "—");
    const follows = "following" in device ? `<label><input type="checkbox" data-follow="${escapeHtml(device.name)}"${device.following ? " checked" : ""}><span>${device.following ? "following" : "pinned"}</span></label>` : "—";
    return `<tr class="${device.online ? "" : "offline"}"><td>${name}</td><td>${build}</td><td>${follows}</td>` +
      `<td>${device.online ? (pi || status ? escapeHtml(showing(status)) : "—") : "unreachable"}</td>` +
      `<td>${escapeHtml(status?.tv || "—")}</td><td>${escapeHtml(status?.sound_output || "—")}</td>` +
      `<td>${status ? `${status.viewport_width}×${status.viewport_height}` : "—"}</td></tr>`;
  }).join("");
  document.querySelectorAll("#deviceRows input[type=radio]").forEach((input) => input.addEventListener("change", () => {
    selectDevice(input.value); $("#selectedDeviceName").textContent = input.value;
  }));
  document.querySelectorAll("#deviceRows input[data-follow]").forEach((input) => input.addEventListener("change", async () => {
    input.disabled = true;
    try {
      await api(input.checked ? "/api/follow" : "/api/pin", { method:"POST", headers:{"Content-Type":"application/json"}, body:JSON.stringify({consoles:[input.dataset.follow]}) });
      setAction(input.checked ? `${input.dataset.follow} is following this checkout.` : `${input.dataset.follow} is pinned to the build it has.`);
    } catch (error) { setAction(error.message, true); }
    await refreshDevices().catch(() => {});
  }));
  await refreshLive();
}

// The last change sent to the consoles that are following, or why it was not.
async function refreshLive() {
  const state = await api("/api/live"), last = state.updates.at(-1), element = $("#liveStatus");
  element.hidden = !last;
  if (!last) return;
  element.classList.toggle("failed", !last.ok);
  element.textContent = `${new Date(last.at).toLocaleTimeString()}  build ${last.build}  ${last.reason}\n` +
    (last.error ? `Nothing was sent.\n${last.error}` : Object.values(last.consoles).join("\n"));
}

async function refreshStatus() {
  try {
    const data = await api("/api/status");
    $("#statusDot").classList.toggle("online", data.online);
    $("#connectionText").textContent = `${data.online ? "Pi online" : "Pi unreachable"}${data.host ? ` · ${data.host}` : ""}`;
    $("#modePill").classList.toggle("online", data.online);
    if (!data.online) { $("#modeTitle").textContent="Pi unavailable"; $("#modePill").textContent="offline"; $("#reloadBtn").disabled=true; return; }
    const status = data.status;
    if (Number.isInteger(status.viewport_width) && Number.isInteger(status.viewport_height))
      displayViewport = {width:status.viewport_width, height:status.viewport_height};
    activeGame = status.game || "";
    $("#reloadBtn").disabled=!activeGame;
    $("#modeTitle").textContent = (status.mode === "game" || status.mode === "paused") ?
      (games.find((game) => game.id === status.game)?.name || status.game) + (status.mode === "paused" ? " — paused" : "") : ({input:"Input settings",display:"Display area",settings:"Settings",setup:"Input mapping",test:"Input test"}[status.mode] || "Game launcher");
    $("#modePill").textContent = status.mode;
    $("#outputMode").textContent = `${status.width}×${status.height} @ ${status.refresh}Hz`;
    const diagnostics = parseDiagnostics(data.diagnostics);
    $("#temperature").textContent = diagnostics.temperature;
    $("#powerState").textContent = decodeThrottle(diagnostics.throttled);
    $("#uptime").textContent = diagnostics.uptime;
    renderGames();
  } catch {
    $("#statusDot").classList.remove("online");
    $("#connectionText").textContent = "Pi unreachable";
  }
}

function renderGames() {
  const signature=JSON.stringify([games,activeGame]);
  if(signature===renderedGames)return;
  renderedGames=signature;
  const playable=games.filter(game=>game.role!=="diagnostic");
  $("#editGames").innerHTML=playable.map(game=>`<a class="game-card game-link" href="#edit/${game.id}">${game.artwork?`<img class="game-cover" src="${escapeHtml(game.artwork)}" alt="" width="288" height="216" loading="lazy">`:""}<h3>${escapeHtml(game.name)}</h3><p>${escapeHtml(game.description || "")}</p><span class="text-link">Open game editor →</span></a>`).join("");

}

function escapeHtml(text) {
  return String(text).replace(/[&<>"']/g, (character) => ({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"})[character]);
}

async function loadGames() {
  const data = await api("/api/games");
  games = data.games;
  bootGame = data.bootGame || "launcher";
  const select = $("#bootGameSelect");
  select.innerHTML = '<option value="launcher">Game launcher</option>' + games.map((game) =>
    `<option value="${game.id}">${escapeHtml(game.name)}</option>`).join("");
  select.value = bootGame;
  renderGames();
  showPage(location.hash.slice(1));
}

async function openEditor(id) {
  const data = await api(`/api/games/${encodeURIComponent(id)}/config`);
  editingGame = id;
  $("#editorTitle").textContent = `${games.find((game) => game.id === id)?.name || id} configuration`;
  $("#configEditor").value = data.text;
  $("#levelEditorPanel").classList.add("hidden");
  $("#editorPanel").classList.remove("hidden");
  location.hash=`edit/${id}`;showPage(`edit/${id}`);
  $("#editorPanel").scrollIntoView({ behavior:"smooth", block:"start" });
}

async function saveConfig(deploy) {
  if (!editingGame) return;
  await api(`/api/games/${encodeURIComponent(editingGame)}/config`, {
    method:"PUT", headers:{"Content-Type":"application/json"},
    body:JSON.stringify({ text:$("#configEditor").value, deploy }),
  });
  await loadGames();
}

async function drawCapture(url) {
  const picture = await createImageBitmap(await (await fetch(url)).blob());
  const canvas = $("#snapshotCanvas");
  canvas.width = picture.width; canvas.height = picture.height;
  canvas.parentElement.style.aspectRatio = `${picture.width} / ${picture.height}`;
  canvas.getContext("2d").drawImage(picture, 0, 0);
  $("#screenEmpty").classList.add("hidden");
}

$("#snapshotBtn").addEventListener("click", () => act($("#snapshotBtn"), "Capturing", async () => {
  const result = await api("/api/snapshot", { method:"POST" });
  await drawCapture(result.url);
  $("#captureName").textContent = result.name;
  $("#downloadCapture").href = result.url;
  $("#downloadCapture").classList.remove("hidden");
}));
$("#menuBtn").addEventListener("click", () => act($("#menuBtn"), "Returning", async () => {
  await api("/api/control", { method:"POST", headers:{"Content-Type":"application/json"}, body:JSON.stringify({action:"menu"}) });
  await new Promise((resolve) => setTimeout(resolve, 200)); await refreshStatus();
}));
$("#reloadBtn").addEventListener("click", () => act($("#reloadBtn"), "Reloading", async () => {
  await api("/api/control", { method:"POST", headers:{"Content-Type":"application/json"}, body:JSON.stringify({action:"reload"}) });
}));
$("#deployBtn").addEventListener("click", () => act($("#deployBtn"), "Deploying", async () => {
  const result = await api("/api/deploy", { method:"POST" }); setAction(result.output || "Deploy complete.");
}));
$("#restartBtn").addEventListener("click", () => act($("#restartBtn"), "Restarting", async () => {
  await api("/api/restart", { method:"POST" }); await new Promise((resolve) => setTimeout(resolve, 900)); await refreshStatus();
}));
$("#poweroffBtn").addEventListener("click", async () => {
  if (!confirm("Power down the Chirky Pi?\n\nThe CRT output and workshop connection will stop. A physical power cycle is required to start it again.")) return;
  await act($("#poweroffBtn"), "Powering down", async () => {
    await api("/api/control", { method:"POST", headers:{"Content-Type":"application/json"}, body:JSON.stringify({action:"poweroff"}) });
    $("#connectionText").textContent = "Power-down requested";
  });
});
$("#bootGameSelect").addEventListener("change", async (event) => {
  const chosen = event.target.value;
  try {
    const result = await api("/api/boot", { method:"PUT", headers:{"Content-Type":"application/json"}, body:JSON.stringify({game:chosen}) });
    bootGame = result.bootGame;
    setAction(`Next boot will start ${chosen === "launcher" ? "the launcher" : games.find((game) => game.id === chosen)?.name || chosen}.`);
  } catch (error) {
    event.target.value = bootGame;
    setAction(error.message, true);
  }
});
$("#closeEditor").addEventListener("click", () => $("#editorPanel").classList.add("hidden"));
$("#saveLocalBtn").addEventListener("click", () => act($("#saveLocalBtn"), "Saving", () => saveConfig(false)));
$("#saveReloadBtn").addEventListener("click", () => act($("#saveReloadBtn"), "Saving", () => saveConfig(true)));
$("#refreshLogsBtn").addEventListener("click", async () => {
  try { $("#logs").textContent = (await api("/api/logs")).logs || "The host log is empty."; }
  catch (error) { $("#logs").textContent = error.message; }
});

$("#refreshDevicesBtn").addEventListener("click", () => act($("#refreshDevicesBtn"), "Refreshing", refreshDevices));

(async function init() {
  try { await loadGames(); await refreshDevices(); await refreshStatus(); }
  catch (error) { setAction(error.message, true); }
  setInterval(refreshStatus, 4000);
  setInterval(() => refreshDevices().catch(() => {}), 15000);
  setInterval(() => { if ($("#deviceRows input[data-follow]:checked")) refreshDevices().catch(() => {}); }, 3000);
})();
