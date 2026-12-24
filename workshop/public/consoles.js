// The consoles: the list of them, and one console's own page.

import { $, $$, esc, api, state, loadDevices, consoles, site, playable, gameName, showing, buildWords, run, every } from "/core.js";

const UPDATING = "Building this project and installing it. The first build can take a few minutes.";

// ---- Every console ----------------------------------------------------------

export async function consolesPage(page) {
  page.innerHTML = `
    <h1>Consoles</h1>
    <p class="lead">Open a console to see its screen, start a game on it or change its settings.</p>
    <section class="panel">
      <div class="scroll"><table>
        <thead><tr><th>Console</th><th>Showing now</th><th>Build</th><th>Update on every change</th><th class="actions"></th></tr></thead>
        <tbody data-k="rows"><tr><td colspan="5" class="muted">Looking for consoles…</td></tr></tbody>
      </table></div>
      <p class="note" data-k="note"></p>
    </section>
    <section class="panel" data-k="live" hidden>
      <h2>Last automatic update</h2>
      <p data-k="liveWhat"></p>
      <pre class="output" data-k="liveDetail"></pre>
    </section>
    <section class="panel">
      <h2>Play in a browser</h2>
      <p><a class="button" href="/play/?update" target="chirky-play">Open the browser console</a></p>
      <p class="hint">It opens in a new tab with this project’s build. While the tab is open it is listed above with the other consoles.</p>
      <p class="hint" data-k="published"></p>
    </section>`;
  const el = (key) => $(`[data-k="${key}"]`, page);
  let busy = 0;

  function draw() {
    if (busy) return;   // Leave a button alone while it is working.
    const list = consoles();
    el("rows").innerHTML = list.map((device) => {
      const name = encodeURIComponent(device.name), pi = device.target === "pi";
      return `<tr>
        <td><a class="console-name" href="#/consoles/${name}">${esc(device.name)}</a><small>${pi ? esc(device.host) : "Browser tab"}</small></td>
        <td>${esc(showing(device))}</td>
        <td>${buildWords(device)}</td>
        <td>${"following" in device && device.online ? `<label class="check"><input type="checkbox" data-follow="${esc(device.name)}"${device.following ? " checked" : ""}> <span>${device.following ? "On" : "Off"}</span></label>` : `<span class="muted">—</span>`}</td>
        <td class="actions"><span class="row">${device.online ? `<button data-update="${esc(device.name)}">Update</button>` : ""}<a class="button" href="#/consoles/${name}">Open</a></span></td>
      </tr>`;
    }).join("") || `<tr><td colspan="5">No console is listed. Add a Pi under <a href="#/setup">Set up a Pi</a>.</td></tr>`;
    $$("[data-update]", page).forEach((button) => button.addEventListener("click", async () => {
      busy++;
      await run(button, async () => (await api("/api/deploy", { method: "POST", query: { device: button.dataset.update } })).output, { note: el("note"), busy: `${button.dataset.update}: ${UPDATING}` });
      busy--;
      await refresh();
    }));
    $$("[data-follow]", page).forEach((box) => box.addEventListener("change", async () => {
      busy++;
      await run(box, async () => {
        await api(box.checked ? "/api/follow" : "/api/pin", { method: "POST", body: { consoles: [box.dataset.follow] } });
        return box.checked ? `${box.dataset.follow} will be updated every time the project changes, until the workshop is restarted.` : `${box.dataset.follow} keeps the build it has.`;
      }, { note: el("note") });
      busy--;
      await refresh();
    }));
    const published = site("published");
    el("published").textContent = published?.build ? `The public site, ${published.host}, has build ${published.build}${published.current ? ", the same as this project" : ""}.` : "";
  }

  async function refresh() {
    await loadDevices();
    draw();
    const last = (await api("/api/live")).updates.at(-1);
    el("live").hidden = !last;
    if (last) {
      el("liveWhat").innerHTML = `${esc(new Date(last.at).toLocaleTimeString())}: build <span class="mono">${esc(last.build)}</span>, after ${esc(last.reason)}. ` +
        (last.ok ? "" : `<span class="bad">Nothing was sent.</span>`);
      el("liveDetail").textContent = last.error || Object.values(last.consoles).join("\n");
    }
  }
  every(page, 5000, refresh);
  draw();
  await refresh();
}

// ---- One console -------------------------------------------------------------

function throttleWords(value) {
  const flags = Number.parseInt(String(value).replace(/^0x/, ""), 16);
  if (!Number.isFinite(flags)) return "";
  const now = [flags & 1 && "the power supply is too weak", flags & 2 && "the processor is being held back", flags & 4 && "it is slowed down", flags & 8 && "it is too hot"].filter(Boolean);
  return now.length ? `Problem: ${now.join(", ")}.` : "";
}

export async function consolePage(page, name) {
  await loadDevices();
  let device = state.devices.find((entry) => entry.name === name);
  if (!device || !consoles().includes(device)) {
    page.innerHTML = `<p class="crumbs"><a href="#/consoles">Consoles</a></p><h1>${esc(name)}</h1><p>The workshop has no console called ${esc(name)}. A browser tab is listed only while it is open.</p>`;
    return;
  }
  const pi = device.target === "pi", query = { device: name };
  page.innerHTML = `
    <p class="crumbs"><a href="#/consoles">Consoles</a> › ${esc(name)}</p>
    <h1>${esc(name)}</h1>
    <p class="status-line" data-k="status"></p>

    <div class="columns">
      <section class="panel">
        <div class="panel-head"><h2>Screen</h2><label class="check"><input type="checkbox" data-k="live"> Refresh every 2 seconds</label></div>
        <div class="screen-frame" data-k="screen"><p>Fetching the picture…</p></div>
        <div class="row" style="margin-top:10px"><button data-k="look">Refresh the picture</button><button data-k="keep">Save this picture</button></div>
        <p class="note"></p>
      </section>
      <div>
        <section class="panel">
          <h2>Build</h2>
          <dl class="facts"><dt>On ${esc(name)}</dt><dd data-k="build"></dd><dt>This project</dt><dd data-k="tree"></dd></dl>
          <div class="row" style="margin-top:12px"><button class="primary" data-k="update">Update ${esc(name)}</button></div>
          <label class="check" style="margin-top:10px"><input type="checkbox" data-k="follow"> Update it automatically every time the project changes</label>
          <p class="note"></p>
        </section>
        <section class="panel">
          <h2>Play</h2>
          <p data-k="now"></p>
          <div class="row"><button data-k="menu">Back to the launcher</button><button data-k="reload">Restart the game</button></div>
          <h3>Start a game</h3>
          <div class="play-list" data-k="games"></div>
          <div data-k="screensBlock" hidden><h3>Open a settings screen</h3><div class="play-list" data-k="screens"></div></div>
          <p class="note"></p>
        </section>
      </div>
    </div>

    <section class="panel">
      <h2>Saved games</h2>
      <p class="hint">A copy kept here can be put on any console, so you can return to a point in a game or move a save between consoles.</p>
      <div class="scroll" data-k="saves"><p class="muted">Reading its saves…</p></div>
      <p class="note"></p>
    </section>

    ${pi ? `<div class="columns">
      <section class="panel">
        <h2>Startup and launcher menu</h2>
        <label class="field"><span>Starts with</span><select data-k="boot" disabled></select></label>
        <p class="note" data-k="bootNote"></p>
        <h3>The launcher’s menu</h3>
        <p class="hint">Rename, hide or reorder what the launcher lists. Nothing changes on the console until you save.</p>
        <div data-k="menuEdit"><p class="muted">Reading its menu…</p></div>
        <div class="row" style="margin-top:10px"><button class="primary" data-k="saveMenu" disabled>Save the menu</button><button data-k="undoMenu" disabled>Undo my changes</button></div>
        <p class="note" data-k="menuNote"></p>
      </section>
      <div>
        <section class="panel">
          <h2>About ${esc(name)}</h2>
          <dl class="facts" data-k="about"></dl>
        </section>
        <section class="panel">
          <h2>Maintenance</h2>
          <ul class="plain">
            <li><span>Restart the launcher and games. The Pi stays on.</span><button data-k="restart">Restart the console</button></li>
            <li><span>Keep a copy of its settings and saves on this computer.<br><small data-k="backups"></small></span><button data-k="backup">Keep a copy</button></li>
            <li><span>Put the latest kept copy back on it.</span><button data-k="restore" disabled>Put it back</button></li>
            <li><span>Install its system, build and graphics driver again.</span><a class="button" href="#/setup/${encodeURIComponent(name)}">Set it up again…</a></li>
            <li><span>Shut the Pi down. Switch its power off and on to start it again.</span><button class="danger" data-k="power">Power down</button></li>
          </ul>
          <p class="note"></p>
        </section>
      </div>
    </div>` : ""}

    <section class="panel">
      <div class="panel-head"><h2>Log</h2><button data-k="log">Show the log</button></div>
      <p class="hint">What the console has written while running: the place to look when a game will not start.</p>
      <pre class="output" data-k="logText" hidden></pre>
      <p class="note"></p>
    </section>`;
  const el = (key) => $(`[data-k="${key}"]`, page);
  const control = (action, game) => api("/api/control", { method: "POST", query, body: { action, game } });
  let health = null, menu = null, menuSaved = "";

  // ---- What changes as the console does
  function update() {
    device = state.devices.find((entry) => entry.name === name) || { ...device, online: false, status: null };
    const status = device.status, facts = [];
    el("status").innerHTML = device.online ? `<strong class="good">On.</strong> Showing: ${esc(showing(device))}.` + (health?.problem ? ` <strong class="bad">${esc(health.problem)}</strong>` : "")
      : `<strong class="bad">Not reachable.</strong> ${pi ? `The workshop cannot reach ${esc(device.host)}. Check that it is switched on and on this network.` : "The tab has been closed."}`;
    el("build").innerHTML = buildWords(device).replace("<br>", " ");
    el("tree").innerHTML = `<span class="mono">${esc(state.tree.build)}</span>`;
    el("update").disabled = !device.online;
    el("follow").disabled = !device.online;
    if (document.activeElement !== el("follow")) el("follow").checked = Boolean(device.following);
    const playing = status && (status.mode === "game" || status.mode === "paused");
    el("now").textContent = device.online ? `Showing now: ${showing(device)}.` : "Nothing can be started while it is not reachable.";
    el("menu").disabled = !device.online || status?.mode === "launcher";
    el("reload").disabled = !playing;
    el("reload").textContent = playing ? `Restart ${gameName(status.game)}` : "Restart the game";
    $$("[data-launch], [data-screen]", page).forEach((button) => { button.disabled = !device.online; });
    if (!pi) return;
    if (status) facts.push(["Address", device.host], ["Television", { sony: "Sony", standard: "Standard" }[status.tv] || status.tv], ["Sound comes from", status.sound_output === "tv" ? "the television" : status.sound_output === "jack" ? "the headphone socket" : status.sound_output],
      ["Picture area", `${status.viewport_width}×${status.viewport_height} of ${status.width}×${status.height}, ${status.refresh} Hz`]);
    else facts.push(["Address", device.host]);
    if (health) facts.push(["Temperature", health.temperature], ["Running for", health.uptime]);
    if (device.driver) facts.push(["Graphics driver", device.driver]);
    el("about").innerHTML = facts.filter(([, value]) => value).map(([label, value]) => `<dt>${esc(label)}</dt><dd>${esc(value)}</dd>`).join("");
  }

  async function readHealth() {
    if (!pi) return;
    const data = await api("/api/status", { query });
    if (!data.online) { health = null; return update(); }
    health = { temperature: (/temp=([^\n]+)/.exec(data.diagnostics)?.[1] || "").replace("'C", " °C"), uptime: (/up (.+)/.exec(data.diagnostics)?.[1] || ""),
      problem: throttleWords(/throttled=([^\n]+)/.exec(data.diagnostics)?.[1]) };
    const boot = el("boot");
    if (document.activeElement !== boot) {
      boot.innerHTML = `<option value="launcher">The launcher</option>` + state.games.map((entry) => `<option value="${esc(entry.id)}">${esc(entry.name)}</option>`).join("");
      boot.value = data.bootGame;
      boot.dataset.now = data.bootGame;
      boot.disabled = false;
    }
    update();
  }

  // ---- Screen
  let picture = null, looking = false;
  async function look() {
    if (looking) return;
    looking = true;
    try {
      const response = await fetch(`/api/screen?device=${encodeURIComponent(name)}`);
      if (!response.ok) throw new Error((await response.json().catch(() => ({}))).error || "No picture came back.");
      if (picture) URL.revokeObjectURL(picture);
      picture = URL.createObjectURL(await response.blob());
      const image = $("img", el("screen")) || Object.assign(document.createElement("img"), { alt: `What ${name} is showing` });
      image.src = picture;
      if (!image.isConnected) el("screen").replaceChildren(image);
    } catch (error) {
      el("screen").innerHTML = `<p>No picture.<br>${esc(error.message)}</p>`;
    } finally { looking = false; }
  }
  const lookSoon = () => setTimeout(() => { loadDevices().then(update).catch(() => {}); look(); }, 1200);
  el("look").addEventListener("click", () => run(el("look"), async () => { await look(); return null; }, { busy: "" }));
  el("keep").addEventListener("click", () => run(el("keep"), async () => {
    const saved = await api("/api/snapshot", { method: "POST", query });
    return { html: `Saved as <a href="${esc(saved.url)}" download="${esc(saved.name)}">${esc(saved.name)}</a> in workshop/captures.` };
  }));
  every(page, 2000, () => { if (el("live").checked && device.online) return look(); });

  // ---- Build
  el("update").addEventListener("click", async () => {
    await run(el("update"), async () => (await api("/api/deploy", { method: "POST", query })).output, { busy: UPDATING });
    await loadDevices(); update(); lookSoon();
  });
  el("follow").addEventListener("change", () => run(el("follow"), async () => {
    await api(el("follow").checked ? "/api/follow" : "/api/pin", { method: "POST", body: { consoles: [name] } });
    await loadDevices(); update();
    return el("follow").checked ? `${name} will be updated every time the project changes, until the workshop is restarted.` : `${name} keeps the build it has.`;
  }));

  // ---- Play
  const play = (button, work) => run(button, async () => { await work(); lookSoon(); return null; }, { busy: "" });
  el("menu").addEventListener("click", () => play(el("menu"), () => control("menu")));
  el("reload").addEventListener("click", () => play(el("reload"), () => control("reload")));
  function drawPlayList(items) {
    // A Pi's own launcher says what it lists and under which names.
    const games = items ? items.filter((item) => item.section === "root" && !["settings", "power"].includes(item.id)).map((item) => ({ id: item.id, name: item.label }))
      : playable().map((entry) => ({ id: entry.id, name: entry.name }));
    el("games").innerHTML = games.map((entry) => `<button data-launch="${esc(entry.id)}">${esc(entry.name)}</button>`).join("");
    const screens = items ? items.filter((item) => item.section === "settings") : [];
    el("screensBlock").hidden = !screens.length;
    el("screens").innerHTML = screens.map((item) => `<button data-screen="${esc(item.id)}">${esc(item.label)}</button>`).join("");
    $$("[data-launch]", page).forEach((button) => button.addEventListener("click", () => play(button, () => control("launch", button.dataset.launch))));
    $$("[data-screen]", page).forEach((button) => button.addEventListener("click", () => play(button, () => control(`settings ${button.dataset.screen}`, button.dataset.screen))));
    update();
  }
  drawPlayList(null);

  // ---- Saved games
  async function readSaves() {
    const place = el("saves");
    let held, kept;
    try { [held, kept] = await Promise.all([api("/api/saves", { query }).then((data) => data.saves), api("/api/saves/kept").then((data) => data.kept)]); }
    catch (error) { place.innerHTML = `<p class="bad">${esc(error.message)}</p>`; return; }
    const ids = [...new Set([...Object.keys(held), ...Object.keys(kept)])].sort((a, b) => gameName(a).localeCompare(gameName(b)));
    if (!ids.length) { place.innerHTML = `<p class="muted">${esc(name)} has no saved games, and no copies are kept here.</p>`; return; }
    const stamp = new Date().toISOString().slice(0, 10);
    place.innerHTML = `<table><thead><tr><th>Game</th><th>On ${esc(name)}</th><th>Keep a copy here</th><th>Put a kept copy on ${esc(name)}</th></tr></thead><tbody>${ids.map((id) => {
      const records = held[id] || [], labels = Object.keys(kept[id] || {}).sort();
      return `<tr data-game="${esc(id)}">
        <td><strong>${esc(gameName(id))}</strong></td>
        <td>${records.length ? `${records.length === 1 ? "1 record" : `${records.length} records`} <button class="small danger" data-erase>Erase</button>` : `<span class="muted">Nothing saved</span>`}</td>
        <td>${records.length ? `<span class="row"><input type="text" data-label value="${esc(`${name}-${stamp}`)}" size="22" aria-label="Name for the copy"><button class="small" data-keep>Keep a copy</button></span>` : `<span class="muted">—</span>`}</td>
        <td>${labels.length ? `<span class="row"><select data-kept aria-label="Kept copy">${labels.map((label) => `<option>${esc(label)}</option>`).join("")}</select><button class="small" data-put>Put it on</button></span>` : `<span class="muted">No copies kept</span>`}</td>
      </tr>`;
    }).join("")}</tbody></table>`;
    const note = place.closest(".panel").querySelector(".note");
    const act = (selector, work) => $$(selector, place).forEach((button) => button.addEventListener("click", async () => {
      const row = button.closest("tr"), id = row.dataset.game;
      const done = await run(button, () => work(id, row), { note });
      if (done) { const said = note.textContent; await readSaves(); note.className = "note ok"; note.textContent = said; lookSoon(); }
    }));
    act("[data-keep]", async (id, row) => {
      const label = $("[data-label]", row).value.trim().toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");
      if (!label) throw new Error("Give the copy a name.");
      if (kept[id]?.[label] && !confirm(`Replace the kept copy "${label}"?`)) throw new Error("Nothing was changed.");
      await api("/api/saves/keep", { method: "POST", query: { ...query, game: id, label } });
      return `Kept a copy of ${name}'s ${gameName(id)} save as “${label}”.`;
    });
    act("[data-put]", async (id, row) => {
      const label = $("[data-kept]", row).value;
      if (!confirm(`Replace ${name}'s saved ${gameName(id)} game with the kept copy "${label}"?\n\nWhat ${name} has now is lost unless you keep a copy of it first.`)) throw new Error("Nothing was changed.");
      const done = await api("/api/saves/put", { method: "POST", query: { ...query, game: id, label } });
      return `“${label}” is now ${name}'s ${gameName(id)} save.${done.restarted ? ` ${gameName(id)} was started again.` : ""}`;
    });
    act("[data-erase]", async (id) => {
      if (!confirm(`Erase ${name}'s saved ${gameName(id)} game?\n\nIt cannot be brought back unless you kept a copy.`)) throw new Error("Nothing was changed.");
      const done = await api("/api/saves/clear", { method: "POST", query: { ...query, game: id } });
      return `Erased ${name}'s ${gameName(id)} save.${done.restarted ? ` ${gameName(id)} was started again.` : ""}`;
    });
  }

  // ---- Log
  el("log").addEventListener("click", () => run(el("log"), async () => {
    const text = (await api("/api/logs", { query })).logs || "The log is empty.";
    el("logText").hidden = false;
    el("logText").textContent = text;
    el("logText").scrollTop = el("logText").scrollHeight;
    el("log").textContent = "Read it again";
    return null;
  }, { busy: "Reading…" }));

  every(page, 5000, async () => { await loadDevices(); update(); });
  update();
  look();
  if (device.online) readSaves(); else el("saves").innerHTML = `<p class="muted">Its saves can be read when it is reachable.</p>`;
  if (!pi) return;

  // ---- A Pi's own settings
  every(page, 20000, readHealth);
  readHealth().catch(() => {});

  el("boot").addEventListener("change", () => run(el("boot"), async () => {
    const chosen = el("boot").value;
    try { await api("/api/boot", { method: "PUT", query, body: { game: chosen } }); }
    catch (error) { el("boot").value = el("boot").dataset.now; throw error; }
    el("boot").dataset.now = chosen;
    return `${name} will show ${chosen === "launcher" ? "the launcher" : gameName(chosen)} the next time it starts.`;
  }, { note: el("bootNote") }));

  function drawMenu() {
    const changed = JSON.stringify(menu) !== menuSaved;
    el("saveMenu").disabled = el("undoMenu").disabled = !changed;
    el("menuEdit").innerHTML = `<table class="menu-edit">${["root", "settings"].map((section) => {
      const rows = menu.map((item, index) => ({ item, index })).filter(({ item }) => item.section === section);
      return `<thead><tr><th>${section === "root" ? "Main menu" : "Settings menu"}</th><th>Shown</th><th class="actions">Order</th></tr></thead><tbody>` +
        rows.map(({ item, index }, place) => `<tr>
          <td><input type="text" maxlength="24" value="${esc(item.label)}" data-label="${index}" aria-label="Name"></td>
          <td><input type="checkbox" data-visible="${index}"${item.visible ? " checked" : ""} aria-label="Shown"></td>
          <td class="actions"><button class="small" data-move="${index}" data-by="-1"${place === 0 ? " disabled" : ""} aria-label="Move up">↑</button> <button class="small" data-move="${index}" data-by="1"${place === rows.length - 1 ? " disabled" : ""} aria-label="Move down">↓</button></td>
        </tr>`).join("") + `</tbody>`;
    }).join("")}</table>`;
    $$("[data-label]", el("menuEdit")).forEach((input) => input.addEventListener("input", () => {
      menu[Number(input.dataset.label)].label = input.value;
      el("saveMenu").disabled = el("undoMenu").disabled = JSON.stringify(menu) === menuSaved;
    }));
    $$("[data-visible]", el("menuEdit")).forEach((box) => box.addEventListener("change", () => { menu[Number(box.dataset.visible)].visible = box.checked; drawMenu(); }));
    $$("[data-move]", el("menuEdit")).forEach((button) => button.addEventListener("click", () => {
      const index = Number(button.dataset.move), same = menu.map((item, at) => item.section === menu[index].section ? at : -1).filter((at) => at >= 0);
      const other = same[same.indexOf(index) + Number(button.dataset.by)];
      [menu[index], menu[other]] = [menu[other], menu[index]];
      drawMenu();
    }));
  }
  async function readMenu() {
    try {
      const data = await api("/api/launcher", { query });
      menu = data.items; menuSaved = JSON.stringify(menu);
      drawMenu(); drawPlayList(menu);
      if (data.source !== "pi") { el("menuNote").className = "note busy"; el("menuNote").textContent = `${name} is not reachable, so this is the menu a new console starts with.`; }
    } catch (error) { el("menuEdit").innerHTML = `<p class="bad">${esc(error.message)}</p>`; }
  }
  el("saveMenu").addEventListener("click", () => run(el("saveMenu"), async () => {
    const data = await api("/api/launcher", { method: "PUT", query, body: { items: menu } });
    menu = data.items; menuSaved = JSON.stringify(menu);
    drawMenu(); drawPlayList(menu); lookSoon();
    return `The menu is saved on ${name}.`;
  }, { note: el("menuNote") }));
  el("undoMenu").addEventListener("click", () => { menu = JSON.parse(menuSaved); drawMenu(); });
  readMenu();

  // ---- Maintenance
  async function readBackups() {
    const kept = (await api("/api/provision", { query })).backups;
    el("backups").textContent = kept.length ? `Latest copy: ${kept.at(-1).stamp}${kept.length > 1 ? `, and ${kept.length - 1} older` : ""}.` : "No copy is kept yet.";
    el("restore").disabled = !kept.length;
  }
  readBackups().catch(() => {});
  el("restart").addEventListener("click", () => run(el("restart"), async () => { await api("/api/restart", { method: "POST", query }); lookSoon(); return `${name}'s console software is restarting.`; }));
  el("backup").addEventListener("click", () => run(el("backup"), async () => { const done = await api("/api/backup", { method: "POST", query }); await readBackups(); return done.output; }));
  el("restore").addEventListener("click", () => {
    if (!confirm(`Put the latest kept settings and saves back on ${name}?\n\nWhat it has now is replaced, and its console restarts.`)) return;
    run(el("restore"), async () => { const done = await api("/api/restore", { method: "POST", query }); lookSoon(); readSaves(); return done.output; });
  });
  el("power").addEventListener("click", () => {
    if (!confirm(`Power down ${name}?\n\nIts screen goes dark and the workshop loses it. Switch its power off and on to start it again.`)) return;
    run(el("power"), async () => { await control("poweroff"); return `${name} is shutting down.`; });
  });
}
