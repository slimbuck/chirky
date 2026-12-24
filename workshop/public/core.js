// What every workshop page shares: asking the workshop for things, what it
// knows about consoles and games, and how a button reports what it did.

export const $ = (selector, root = document) => root.querySelector(selector);
export const $$ = (selector, root = document) => [...root.querySelectorAll(selector)];
export const esc = (text) => String(text ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);

// Ask the workshop. query is added to the address; body is sent as JSON.
export async function api(path, { method = "GET", body, query } = {}) {
  const url = new URL(path, location.origin);
  for (const [key, value] of Object.entries(query || {})) if (value !== undefined && value !== "") url.searchParams.set(key, value);
  const response = await fetch(url, { method, headers: body === undefined ? undefined : { "Content-Type": "application/json" },
    body: body === undefined ? undefined : JSON.stringify(body) });
  let data;
  try { data = await response.json(); } catch { data = {}; }
  if (!response.ok) throw new Error(data.error || `The workshop answered ${response.status}.`);
  return data;
}

// What the workshop knows, as last asked.
export const state = { games: [], tree: null, devices: [] };

export async function loadGames() {
  state.games = (await api("/api/games")).games;
  return state.games;
}

export async function loadDevices() {
  const data = await api("/api/devices");
  state.tree = data.tree;
  state.devices = data.devices;
  $("#projectBuild").textContent = `This project is build ${data.tree.build}`;
  return data;
}

// The consoles themselves: Pis and browser tabs opened from this workshop.
// The two other entries are builds a browser can be given, not consoles.
export const consoles = () => state.devices.filter((device) => device.target === "pi" || !["play", "published"].includes(device.name));
export const pis = () => state.devices.filter((device) => device.target === "pi");
export const site = (name) => state.devices.find((device) => device.target === "web" && device.name === name);
export const game = (id) => state.games.find((entry) => entry.id === id);
export const gameName = (id) => game(id)?.name || id;
export const playable = () => state.games.filter((entry) => entry.role !== "diagnostic");

const SCREENS = { input: "Input settings", display: "Display area", settings: "Settings", setup: "Controller mapping", test: "Controller test", launcher: "The launcher" };
// What a console has on its screen, in words.
export function showing(device) {
  if (!device.online) return "Not reachable";
  const status = device.status;
  if (!status) return device.target === "pi" ? "Console not running" : "—";
  if (status.mode === "game" || status.mode === "paused") return gameName(status.game) + (status.mode === "paused" ? " (paused)" : "");
  return SCREENS[status.mode] || status.mode;
}

// Whether a console has this project's build, in words.
export function buildWords(device) {
  if (!device.build) return device.online ? `<span class="muted">Build not known</span>` : `<span class="muted">—</span>`;
  return `<span class="mono">${esc(device.build)}</span><br>` +
    (device.current ? `<small class="good">Up to date</small>` : `<small class="warn">Not this project’s build</small>`);
}

// Run what a button does. While it runs the button is marked busy and the
// note beside it says so; afterwards the note says what happened and stays.
// Whether the button is disabled stays the page's to decide.
// work() answers with the words to show, { html } for words with a link in
// them, or null to say nothing.
export async function run(button, work, { note, busy = "Working…" } = {}) {
  const place = note || $(".note", button.closest(".panel, tr, form") || document);
  if (button.getAttribute("aria-busy") === "true") return false;
  button.setAttribute("aria-busy", "true");
  if (place) { place.className = "note busy"; place.textContent = busy; }
  try {
    const said = await work();
    if (place) {
      place.className = "note ok";
      if (said?.html) place.innerHTML = said.html; else place.textContent = said === null ? "" : said || "Done.";
    }
    return true;
  } catch (error) {
    if (place) { place.className = "note error"; place.textContent = error.message; } else alert(error.message);
    return false;
  } finally { button.removeAttribute("aria-busy"); }
}

// The Pi that "play on a console" buttons use: the one last chosen.
const CHOSEN = "chirky.workshop.console";
export function chosenPi() {
  const names = pis().map((device) => device.name);
  const kept = localStorage.getItem(CHOSEN);
  return names.includes(kept) ? kept : names[0] || "";
}
// A list of Pis to choose from, which remembers the choice.
export function piPicker(select) {
  select.innerHTML = pis().map((device) => `<option value="${esc(device.name)}">${esc(device.name)}${device.online ? "" : " (not reachable)"}</option>`).join("");
  select.value = chosenPi();
  select.addEventListener("change", () => localStorage.setItem(CHOSEN, select.value));
  return select;
}

// ---- Moving between pages ---------------------------------------------------

let timers = [], cleanups = [], guard = null;
// Do something again and again for as long as this page is shown.
export function every(page, ms, work) {
  const tick = () => { if (page.isConnected && !document.hidden) Promise.resolve().then(work).catch(() => {}); };
  timers.push(setInterval(tick, ms));
}
// A page with unsaved work sets a question to ask before it is left.
export function setGuard(question) { guard = question; }
export const mayLeave = () => !guard || guard();
// Something to undo when this page is left, such as a key it listens for.
export function onLeave(undo) { cleanups.push(undo); }
export function left() { timers.forEach(clearInterval); cleanups.forEach((undo) => undo()); timers = []; cleanups = []; guard = null; }
export function go(path) { location.hash = `#/${path}`; }
window.addEventListener("beforeunload", (event) => { if (guard && !guard(true)) event.preventDefault(); });
