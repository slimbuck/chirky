// Chirky Workshop's pages. The address says which one is shown:
//
//   #/consoles                      every console, and its build
//   #/consoles/<name>               one console: its screen, build and settings
//   #/games                         every game
//   #/games/<id>                    one game: its levels, sprites and settings
//   #/games/<id>/edit/<asset>       the level and sprite editor
//   #/games/<id>/settings           the game's settings file
//   #/setup, #/setup/<name>         make a Pi with a new card into a console
//
// Each page is a function that fills the element it is given.

import { $, $$, esc, loadGames, loadDevices, mayLeave, left } from "/core.js";
import { consolesPage, consolePage } from "/consoles.js";
import { gamesPage, gamePage, gameSettingsPage } from "/games.js";
import { editorPage } from "/editor.js";
import { setupPage } from "/setup.js";

const ROUTES = [
  [/^consoles$/, consolesPage, "consoles"],
  [/^consoles\/([^/]+)$/, consolePage, "consoles"],
  [/^games$/, gamesPage, "games"],
  [/^games\/([^/]+)$/, gamePage, "games"],
  [/^games\/([^/]+)\/settings$/, gameSettingsPage, "games"],
  [/^games\/([^/]+)\/edit\/([^/]+)$/, editorPage, "games"],
  [/^setup(?:\/([^/]+))?$/, setupPage, "setup"],
];
// Addresses the workshop used before, so an old bookmark still lands.
const OLD = [[/^(console|play)?$/, "consoles"], [/^launcher$/, "consoles"], [/^(edit|games)$/, "games"], [/^edit\/(.+)$/, "games/$1"]];

let shown = null;
async function show() {
  let path = decodeURI(location.hash.replace(/^#\/?/, ""));
  for (const [pattern, to] of OLD) if (!location.hash.startsWith("#/") && pattern.test(path)) path = path.replace(pattern, to);
  const route = ROUTES.map(([pattern, page, nav]) => ({ match: pattern.exec(path), page, nav })).find((entry) => entry.match)
    || { match: [""], page: consolesPage, nav: "consoles" };
  if (shown !== null && shown !== location.hash && !mayLeave()) { history.replaceState(null, "", shown); return; }
  left();
  shown = location.hash;
  $$("[data-nav]").forEach((link) => link.toggleAttribute("aria-current", link.dataset.nav === route.nav));
  const main = $("#page");
  main.className = "";
  const page = document.createElement("div");
  main.replaceChildren(page);
  window.scrollTo(0, 0);
  try { await route.page(page, ...route.match.slice(1).map((part) => part && decodeURIComponent(part))); }
  catch (error) { page.innerHTML = `<h1>Something went wrong</h1><p class="bad">${esc(error.message)}</p><p><a href="#/consoles">Back to Consoles</a></p>`; }
}

window.addEventListener("hashchange", show);
(async () => {
  try { await Promise.all([loadGames(), loadDevices()]); }
  catch (error) { $("#page").innerHTML = `<h1>The workshop is not answering</h1><p class="bad">${esc(error.message)}</p><p>Start it with <code>npm start --prefix workshop</code>, then reload this page.</p>`; return; }
  show();
})();
