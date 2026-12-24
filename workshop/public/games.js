// The games: the list of them, one game's own page, and its settings file.

import { $, $$, esc, api, state, loadGames, game, playable, pis, piPicker, run, setGuard, go } from "/core.js";

const playLink = (id) => `/play/?update&game=${encodeURIComponent(id)}`;
const art = (entry, size) => entry.artwork ? `<img src="${esc(entry.artwork)}" alt="" ${size}>` : `<div class="blank"></div>`;

// ---- Every game --------------------------------------------------------------

export async function gamesPage(page) {
  await loadGames();
  const rows = (list) => list.map((entry) => `<tr class="game-row">
      <td>${art(entry, 'width="96" height="72" loading="lazy"')}</td>
      <td><a class="game-title" href="#/games/${encodeURIComponent(entry.id)}">${esc(entry.name)}</a><br><span class="muted">${esc(entry.description || "")}</span></td>
      <td class="actions"><span class="row"><a class="button" href="${playLink(entry.id)}" target="chirky-play">Play in browser</a><a class="button" href="#/games/${encodeURIComponent(entry.id)}">Open</a></span></td>
    </tr>`).join("");
  const diagnostics = state.games.filter((entry) => entry.role === "diagnostic");
  page.innerHTML = `
    <h1>Games</h1>
    <p class="lead">Open a game to edit its levels, sprites and settings. Your changes are saved in this project; a console gets them when you update it.</p>
    <section class="panel"><table><tbody>${rows(playable())}</tbody></table></section>
    ${diagnostics.length ? `<section class="panel"><h2>Diagnostics</h2><p class="hint">Small programs that check the console itself.</p><table><tbody>${rows(diagnostics)}</tbody></table></section>` : ""}`;
}

// ---- One game ------------------------------------------------------------------

export async function gamePage(page, id) {
  await loadGames();
  if (!game(id)) { page.innerHTML = `<p class="crumbs"><a href="#/games">Games</a></p><h1>${esc(id)}</h1><p>This project has no game called ${esc(id)}.</p>`; return; }
  const base = `/api/games/${encodeURIComponent(id)}`, here = `#/games/${encodeURIComponent(id)}`;
  const editLink = (editor) => `${here}/edit/${encodeURIComponent(editor.id)}`;

  function draw(said) {
    const entry = game(id), editors = entry.editors || [];
    const maps = editors.filter((editor) => editor.type === "tilemap"), levels = maps.filter((editor) => editor.catalogKind === "level");
    const sprites = editors.filter((editor) => editor.type === "sprite"), copyable = sprites.filter((editor) => editor.catalogKind);
    const tools = [
      entry.characterTuning && [`/balance.html?game=${encodeURIComponent(id)}`, "Character balance", "Each fighter’s timings, damage and reach, compared side by side."],
      entry.animationWorkbench && [`/animation-workbench.html?game=${encodeURIComponent(id)}`, "Animation workbench", "Play a move frame by frame and tune how it feels."],
      entry.robotPreview && ["/robot-preview.html", "Robot studio", "The player’s 3D model: its animations, face and lighting."],
    ].filter(Boolean);

    page.innerHTML = `
      <p class="crumbs"><a href="#/games">Games</a> › ${esc(entry.name)}</p>
      <div class="game-head">
        ${entry.artwork ? art(entry, 'width="160" height="120"') : ""}
        <div>
          <h1>${esc(entry.name)}</h1>
          <p class="lead">${esc(entry.description || "")}</p>
          <div class="row">
            <a class="button primary" href="${playLink(id)}" target="chirky-play">Play in browser</a>
            ${pis().length ? `<button data-k="start">Start it on</button><select data-k="pi" aria-label="Console"></select>` : ""}
          </div>
          <p class="note" data-k="startNote"></p>
        </div>
      </div>

      ${levels.length ? `<section class="panel">
        <h2>Levels</h2>
        <p class="hint">Played in this order.</p>
        <table><tbody>${levels.map((level, index) => `<tr data-level="${esc(level.id)}">
          <td class="order">${index + 1}</td>
          <td><input class="level-name" type="text" maxlength="80" value="${esc(level.name)}" aria-label="Name of level ${index + 1}"></td>
          <td class="actions"><span class="row">
            <button class="small" data-rename disabled>Save name</button>
            <button class="small" data-move="-1"${index === 0 ? " disabled" : ""} aria-label="Move earlier">↑</button>
            <button class="small" data-move="1"${index === levels.length - 1 ? " disabled" : ""} aria-label="Move later">↓</button>
            <a class="button" href="${editLink(level)}">Edit</a></span></td>
        </tr>`).join("")}</tbody></table>
        <h3>Add a level</h3>
        <form class="row" data-k="addLevel">
          <input name="name" type="text" required maxlength="80" placeholder="Its name" aria-label="Name of the new level">
          <select name="source" aria-label="Start from"><option value="blank">Start empty</option>${levels.map((level) => `<option value="${esc(level.id)}">Copy of ${esc(level.name)}</option>`).join("")}</select>
          <button type="submit">Add the level</button>
        </form>
        <p class="note" data-k="levelNote"></p>
      </section>` : maps.length ? `<section class="panel">
        <h2>Levels</h2>
        <ul class="plain">${maps.map((map) => `<li><span>${esc(map.name)}</span><a class="button" href="${editLink(map)}">Edit</a></li>`).join("")}</ul>
      </section>` : ""}

      ${sprites.length ? `<section class="panel">
        <h2>Sprites and animations</h2>
        <div class="file-list">${sprites.map((sprite) => `<a href="${editLink(sprite)}">${esc(sprite.name)}</a>`).join("")}</div>
        ${copyable.length ? `<h3>Add a sprite</h3>
        <form class="row" data-k="addSprite">
          <input name="name" type="text" required maxlength="63" pattern="[a-z0-9]+(-[a-z0-9]+)*" placeholder="its-name" title="Lower-case letters, digits and hyphens" aria-label="Name of the new sprite">
          <select name="source" aria-label="Copy of">${copyable.map((sprite) => `<option value="${esc(sprite.id)}">Copy of ${esc(sprite.name)}</option>`).join("")}</select>
          <button type="submit">Add the sprite</button>
        </form>
        <p class="note" data-k="spriteNote"></p>` : ""}
      </section>` : ""}

      ${tools.length ? `<section class="panel">
        <h2>Tools</h2>
        <ul class="plain">${tools.map(([href, name, what]) => `<li><span><strong>${name}</strong><br><span class="muted">${what}</span></span><a class="button" href="${href}">Open</a></li>`).join("")}</ul>
      </section>` : ""}

      <section class="panel">
        <h2>Settings</h2>
        <ul class="plain"><li><span>The game’s name, description and tuning values, in <code>games/${esc(id)}/game.conf</code>.</span><a class="button" href="${here}/settings">Edit the settings</a></li></ul>
      </section>

      ${entry.assets.length ? `<section class="panel">
        <h2>Files</h2>
        <p class="hint">The game’s data, in <code>games/${esc(id)}/assets</code>. A file opens in a new tab.</p>
        <div class="file-list">${entry.assets.map((asset) => `<a href="${esc(asset.url)}" target="_blank" rel="noopener">${esc(asset.name)}</a>`).join("")}</div>
      </section>` : ""}`;

    const el = (key) => $(`[data-k="${key}"]`, page);
    if (said) { el("levelNote").className = "note ok"; el("levelNote").textContent = said; }
    if (el("pi")) {
      piPicker(el("pi"));
      el("start").addEventListener("click", () => run(el("start"), async () => {
        await api("/api/control", { method: "POST", query: { device: el("pi").value }, body: { action: "launch", game: id } });
        return { html: `Started on ${esc(el("pi").value)}, with the build it has. <a href="#/consoles/${encodeURIComponent(el("pi").value)}">See its screen</a>` };
      }, { note: el("startNote") }));
    }

    // Levels: rename, reorder, add.
    $$("[data-level]", page).forEach((row) => {
      const level = levels.find((entry) => entry.id === row.dataset.level), input = $("input", row), rename = $("[data-rename]", row);
      input.addEventListener("input", () => { rename.disabled = !input.value.trim() || input.value === level.name; });
      const change = (button, work, done) => run(button, async () => { await work(); await loadGames(); draw(done); return null; }, { note: el("levelNote") });
      rename.addEventListener("click", () => change(rename, async () => {
        const current = await api(`${base}/editors/${encodeURIComponent(level.id)}`);
        await api(`${base}/editors/${encodeURIComponent(level.id)}/name`, { method: "PUT", body: { name: input.value, hash: current.hash } });
      }, `Level ${levels.indexOf(level) + 1} is now called “${input.value.trim()}”.`));
      $$("[data-move]", row).forEach((button) => button.addEventListener("click", () => change(button, async () => {
        const ids = levels.map((entry) => entry.catalogId), from = levels.indexOf(level), to = from + Number(button.dataset.move);
        [ids[from], ids[to]] = [ids[to], ids[from]];
        await api(`${base}/campaign`, { method: "PUT", body: { ids } });
      }, `“${level.name}” moved ${button.dataset.move === "-1" ? "earlier" : "later"}.`)));
    });
    el("addLevel")?.addEventListener("submit", (event) => {
      event.preventDefault();
      const form = event.currentTarget, source = form.elements.source.value;
      run($("button", form), async () => {
        const made = await api(`${base}/editors`, { method: "POST", body: { id: `level-${crypto.randomUUID()}`, name: form.elements.name.value, source: source === "blank" ? levels[0].id : source, blank: source === "blank" } });
        await loadGames();
        go(`games/${encodeURIComponent(id)}/edit/${encodeURIComponent(made.editorId)}`);
        return null;
      }, { note: el("levelNote") });
    });
    el("addSprite")?.addEventListener("submit", (event) => {
      event.preventDefault();
      const form = event.currentTarget;
      run($("button", form), async () => {
        const made = await api(`${base}/editors`, { method: "POST", body: { source: form.elements.source.value, id: form.elements.name.value.trim() } });
        await loadGames();
        go(`games/${encodeURIComponent(id)}/edit/${encodeURIComponent(made.editorId)}`);
        return null;
      }, { note: el("spriteNote") });
    });
  }
  draw();
}

// ---- A game's settings file --------------------------------------------------------

export async function gameSettingsPage(page, id) {
  await loadGames();
  const entry = game(id);
  if (!entry) { page.innerHTML = `<p class="crumbs"><a href="#/games">Games</a></p><h1>${esc(id)}</h1><p>This project has no game called ${esc(id)}.</p>`; return; }
  const base = `/api/games/${encodeURIComponent(id)}`;
  let saved = (await api(`${base}/config`)).text;
  page.innerHTML = `
    <p class="crumbs"><a href="#/games">Games</a> › <a href="#/games/${encodeURIComponent(id)}">${esc(entry.name)}</a> › Settings</p>
    <h1>${esc(entry.name)} settings</h1>
    <p class="lead">The file <code>games/${esc(id)}/game.conf</code>: one <code>name=value</code> on each line. A game reads it when it starts.</p>
    <section class="panel">
      <textarea spellcheck="false" aria-label="${esc(entry.name)} settings"></textarea>
      <div class="row" style="margin-top:12px">
        <button class="primary" data-k="save">Save</button>
        ${pis().length ? `<button data-k="install">Save and update</button><select data-k="pi" aria-label="Console"></select>` : ""}
        <span data-k="state" class="state-saved">No unsaved changes</span>
      </div>
      <p class="note"></p>
    </section>`;
  const el = (key) => $(`[data-k="${key}"]`, page), text = $("textarea", page);
  text.value = saved;
  const changed = () => text.value !== saved;
  const mark = () => { el("state").textContent = changed() ? "Unsaved changes" : "No unsaved changes"; el("state").className = changed() ? "state-unsaved" : "state-saved"; };
  text.addEventListener("input", mark);
  setGuard((quiet) => !changed() || (!quiet && confirm("Leave without saving your changes to the settings?")));
  async function save(deploy) {
    const sent = text.value;
    const done = await api(`${base}/config`, { method: "PUT", query: deploy ? { device: el("pi").value } : {}, body: { text: sent, deploy } });
    saved = sent; mark();
    await loadGames();
    return deploy ? `Saved. ${done.installed?.output || ""}` : "Saved in this project.";
  }
  el("save").addEventListener("click", () => run(el("save"), () => save(false)));
  if (el("pi")) {
    piPicker(el("pi"));
    el("install").addEventListener("click", () => run(el("install"), () => save(true), { busy: "Saving, building and installing…" }));
  }
}
