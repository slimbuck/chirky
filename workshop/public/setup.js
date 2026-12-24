// Set up a Pi: the steps that make a Pi with a newly flashed card into a
// console, in the order they are done. The work is the workshop's
// (workshop/provision.js); this page starts each step and shows how it goes.

import { $, esc, api, state, loadDevices, pis, run, every } from "/core.js";

export async function setupPage(page, wanted) {
  await loadDevices();
  const list = pis();
  if (!list.length) {
    page.innerHTML = `<h1>Set up a Pi</h1><p>The workshop has no Pi listed. Give the new Pi a name in <code>workshop/config.local.json</code>, restart the workshop, then come back here.</p>`;
    return;
  }
  let name = list.some((device) => device.name === wanted) ? wanted : list[0].name;
  page.innerHTML = `
    <h1>Set up a Pi</h1>
    <p class="lead">Make a Raspberry Pi with a newly flashed card into a console. Nothing is compiled on the Pi. To set up a working console again, go straight to step 5.</p>

    <section class="panel">
      <label class="field"><span>Which Pi</span><select data-k="which">${list.map((device) => `<option value="${esc(device.name)}">${esc(device.name)}${device.online ? " (a working console)" : ""}</option>`).join("")}</select></label>
      <p class="hint">A Pi that is not in this list needs a name first. Add a line such as <code>{ "name": "chirky-den", "host": "chirky-den.local" }</code> to the devices in <code>workshop/config.local.json</code> and restart the workshop.</p>
    </section>

    <div class="numbered">
      <section class="panel">
        <h2>Keep its settings and saves</h2>
        <p class="hint">Only for a Pi that is a console already. Its picture calibration, TV and sound choices, controller mappings and saved games are on the card you are about to erase.</p>
        <div class="row"><button data-k="backup">Keep a copy on this computer</button><span class="muted" data-k="backups"></span></div>
        <p class="note"></p>
      </section>

      <section class="panel">
        <h2>Flash the card</h2>
        <p>With Raspberry Pi Imager, write <strong>Raspberry Pi OS Lite (64-bit)</strong> to the card. Skip Imager’s own settings: the next step replaces them. Then take the card out and put it back into this computer.</p>
      </section>

      <section class="panel">
        <h2>Write the Pi’s details onto the card</h2>
        <p class="hint">Its name, your SSH key, its network and the CRT’s picture settings. Do this before the card’s first start in the Pi.</p>
        <div class="field"><span>Card</span><span class="row"><select data-k="card" aria-label="Card"></select><button data-k="findCards">Look again</button></span></div>
        <label class="field"><span>Wi-Fi network</span><input type="text" data-k="ssid" placeholder="Leave empty to use a network cable" autocomplete="off"></label>
        <label class="field"><span>Wi-Fi password</span><input type="password" data-k="password" autocomplete="off"></label>
        <label class="field"><span>Country</span><input type="text" data-k="country" value="GB" maxlength="2" style="max-width:5em"></label>
        <div class="row"><button class="primary" data-k="writeCard">Write the card</button></div>
        <p class="note"></p>
      </section>

      <section class="panel">
        <h2>Start the Pi</h2>
        <p>Eject the card, put it in the Pi and switch the Pi on. Its first start takes a few minutes, and the television may stay dark until the next step is done.</p>
      </section>

      <section class="panel">
        <div class="panel-head"><h2>Install the console</h2><strong data-k="jobState"></strong></div>
        <p class="hint">Installs what the console runs on, sets its picture, sound and name, puts this project’s build and graphics driver on it, restarts it and checks the result. It needs the internet, and takes a few minutes.</p>
        <label class="field"><span>Find it at</span><input type="text" data-k="connect" autocomplete="off"></label>
        <label class="check" style="margin-bottom:12px"><input type="checkbox" data-k="newCard"> Its card has been flashed since the workshop last reached it</label>
        <div class="row"><button class="primary" data-k="install">Install the console</button></div>
        <p class="note" data-k="jobNote"></p>
        <ol class="steps" data-k="steps"></ol>
        <details data-k="logBlock" hidden><summary>Everything it said</summary><pre class="output" data-k="log"></pre></details>
      </section>

      <section class="panel">
        <h2>Put its settings and saves back</h2>
        <p class="hint">Only if you kept a copy in step 1.</p>
        <div class="row"><button data-k="restore">Put the latest copy back</button></div>
        <p class="note"></p>
      </section>
    </div>`;
  const el = (key) => $(`[data-k="${key}"]`, page);
  const query = () => ({ device: name });
  el("which").value = name;

  function showJob(job) {
    const running = Boolean(job && !job.finishedAt);
    el("jobState").textContent = !job ? "" : running ? "Working…" : job.ok ? "Done" : "Stopped";
    el("jobState").className = !job || running ? "muted" : job.ok ? "good" : "bad";
    el("install").disabled = running;
    const WORDS = { pending: "", running: "Working…", done: "Done", skipped: "Skipped", failed: "Failed" };
    el("steps").innerHTML = (job?.steps || []).map((step) =>
      `<li><span class="${step.state === "done" ? "good" : step.state === "failed" ? "bad" : "muted"}">${WORDS[step.state] ?? esc(step.state)}</span><strong>${esc(step.title)}</strong>${step.detail ? `<p>${esc(step.detail)}</p>` : ""}</li>`).join("");
    el("logBlock").hidden = !job?.log.length;
    el("log").textContent = job?.log.join("\n") || "";
    if (job?.finishedAt) {
      el("jobNote").className = job.ok ? "note ok" : "note error";
      el("jobNote").innerHTML = job.ok ? `${esc(name)} is set up. <a href="#/consoles/${encodeURIComponent(name)}">Open it</a>` : esc(`${name} is not set up: ${job.error.split("\n")[0]}`);
    }
    return running;
  }

  let watching = false;
  async function refresh() {
    const data = await api("/api/provision", { query: query() });
    if (data.device !== name) return;
    el("connect").placeholder = `${data.host} — or its address, if that name is not known on the network yet`;
    el("backups").textContent = data.backups.length ? `Latest copy: ${data.backups.at(-1).stamp}` : "No copy is kept yet.";
    el("restore").disabled = !data.backups.length;
    el("backup").disabled = !state.devices.find((device) => device.name === name)?.online;
    watching = showJob(data.job);
  }
  async function findCards() {
    const cards = (await api("/api/provision/cards")).cards;
    el("card").innerHTML = cards.length ? cards.map((card) => `<option value="${esc(card.volume)}">${esc(card.volume)}${card.hostname ? ` (written for ${esc(card.hostname)})` : ""}</option>`).join("")
      : `<option value="">No newly flashed card is in this computer</option>`;
    el("writeCard").disabled = !cards.length;
  }

  el("which").addEventListener("change", () => {
    name = el("which").value;
    history.replaceState(null, "", `#/setup/${encodeURIComponent(name)}`);
    el("jobNote").textContent = "";
    refresh().catch(() => {});
  });
  el("findCards").addEventListener("click", () => run(el("findCards"), async () => { await findCards(); return null; }, { busy: "" }));
  el("writeCard").addEventListener("click", () => run(el("writeCard"), async () => {
    const ssid = el("ssid").value.trim();
    const wifi = ssid ? { ssid, country: el("country").value.trim().toUpperCase(), password: el("password").value } : undefined;
    const done = await api("/api/provision/card", { method: "POST", query: query(), body: { volume: el("card").value, wifi } });
    el("password").value = "";
    el("newCard").checked = true;
    await findCards();
    return done.output;
  }, { busy: "Writing the card…" }));
  el("backup").addEventListener("click", () => run(el("backup"), async () => { const done = await api("/api/backup", { method: "POST", query: query() }); await refresh(); return done.output; }));
  el("restore").addEventListener("click", () => {
    if (!confirm(`Put the latest kept settings and saves back on ${name}?\n\nWhat it has now is replaced, and its console restarts.`)) return;
    run(el("restore"), async () => (await api("/api/restore", { method: "POST", query: query() })).output);
  });
  el("install").addEventListener("click", () => {
    if (!confirm(`Install the console on ${name}?\n\nThe Pi restarts when it is done, so a game being played on it ends.`)) return;
    run(el("install"), async () => {
      await api("/api/provision", { method: "POST", query: query(), body: { connect: el("connect").value.trim() || undefined, newCard: el("newCard").checked } });
      await refresh();
      return null;
    }, { note: el("jobNote"), busy: "Starting…" });
  });

  every(page, 2000, () => { if (watching) return refresh(); });
  await Promise.all([refresh(), findCards()]);
}
