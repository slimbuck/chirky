"use strict";
// The Set up a Pi page: a card for a new Pi, its system and console, and a
// console's own settings and saves kept and put back. The work is the
// workshop's (workshop/provision.js); this page starts it and shows how it
// goes. It is about the Pi selected on the Console page.

(function setup() {
  const json = (body) => ({ method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) });
  let watching = null;
  // Like act(), but what the workshop says it did is what stays on the page.
  async function work(button, label, callback) {
    const old = button.textContent;
    button.disabled = true; button.textContent = `${label}…`;
    try { setAction(await callback()); }
    catch (error) { setAction(error.message, true); }
    finally { button.textContent = old; button.disabled = false; }
  }

  function showJob(job) {
    const pill = $("#setupPill");
    pill.textContent = !job ? "not started" : !job.finishedAt ? "working" : job.ok ? "set up" : "failed";
    pill.className = `pill ${job?.ok ? "online" : job && job.ok === false ? "failed" : ""}`;
    $("#provisionBtn").disabled = Boolean(job && !job.finishedAt);
    $("#setupSteps").innerHTML = (job?.steps || []).map((step) =>
      `<li><span class="pill ${step.state === "done" ? "online" : step.state}">${escapeHtml(step.state)}</span>` +
      `<div><strong>${escapeHtml(step.title)}</strong>${step.detail ? `<p>${escapeHtml(step.detail)}</p>` : ""}</div></li>`).join("");
    $("#setupLog").textContent = job?.log.length ? job.log.join("\n") : "—";
  }

  async function refresh() {
    if (!selectedDevice) return;
    const state = await api("/api/provision");
    $("#setupDeviceName").textContent = `${state.device} (${state.host})`;
    $("#setupConnect").placeholder = `${state.host}; or an address, if that name is not known yet`;
    $("#backupList").textContent = state.backups.length ?
      `Kept here: ${state.backups.map((kept) => kept.stamp).join(", ")}.` : "No copy of this Pi’s settings and saves is kept here yet.";
    $("#restoreBtn").disabled = !state.backups.length;
    showJob(state.job);
    clearTimeout(watching);
    if (state.job && !state.job.finishedAt) watching = setTimeout(() => refresh().catch(() => {}), 2000);
  }

  async function refreshCards() {
    const cards = (await api("/api/provision/cards")).cards;
    $("#cardSelect").innerHTML = cards.length ? cards.map((card) =>
      `<option value="${escapeHtml(card.volume)}">${escapeHtml(card.volume)}${card.hostname ? ` (written for ${escapeHtml(card.hostname)})` : ""}</option>`).join("")
      : `<option value="">No new card found</option>`;
    $("#prepareCardBtn").disabled = !cards.length;
  }

  $("#refreshCardsBtn").addEventListener("click", () => act($("#refreshCardsBtn"), "Looking", refreshCards));
  $("#prepareCardBtn").addEventListener("click", () => work($("#prepareCardBtn"), "Writing the card", async () => {
    const ssid = $("#wifiSsid").value.trim();
    const wifi = ssid ? { ssid, country: $("#wifiCountry").value.trim().toUpperCase(), password: $("#wifiPassword").value } : undefined;
    const done = await api("/api/provision/card", json({ volume: $("#cardSelect").value, wifi }));
    $("#wifiPassword").value = "";
    await refreshCards();
    return done.output;
  }));
  $("#provisionBtn").addEventListener("click", async () => {
    const name = selectedDevice;
    if (!confirm(`Set up ${name}?\n\nIts system is brought to what a console needs, this checkout's build is installed and the Pi restarts. A game in progress on it ends.`)) return;
    try {
      await api("/api/provision", json({ connect: $("#setupConnect").value.trim() || undefined, newCard: $("#setupNewCard").checked }));
      setAction(`Setting ${name} up.`);
      await refresh();
    } catch (error) { setAction(error.message, true); }
  });
  $("#backupBtn").addEventListener("click", () => work($("#backupBtn"), "Keeping a copy", async () => {
    const done = await api("/api/backup", { method: "POST" });
    await refresh();
    return done.output;
  }));
  $("#restoreBtn").addEventListener("click", async () => {
    if (!confirm(`Put the latest kept settings and saves back on ${selectedDevice}?\n\nWhat it has now is replaced, and its console restarts.`)) return;
    await work($("#restoreBtn"), "Putting it back", async () => {
      const done = await api("/api/restore", { method: "POST" });
      await refresh();
      return done.output;
    });
  });

  const shown = () => location.hash === "#setup";
  const open = () => { if (shown()) { refresh().catch((error) => setAction(error.message, true)); refreshCards().catch(() => {}); } };
  window.addEventListener("hashchange", open);
  window.addEventListener("chirky-device", open);
  // The page's first look comes after the Pi to act on is known.
  setTimeout(open, 600);
})();
