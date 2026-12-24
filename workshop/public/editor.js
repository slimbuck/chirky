// The level and sprite editor: a grid of tiles or pixels drawn with a
// palette. A level is one grid; a sprite is a row of frames with a timing.
// The file is text, one character for each cell (games/<id>/editor.json
// names the characters), and is saved into this project.

import { $, $$, esc, api, state, loadGames, loadDevices, game, pis, piPicker, run, setGuard, onLeave } from "/core.js";

const TOOLS = [["pencil", "Pencil"], ["erase", "Erase"], ["line", "Line"], ["rectangle", "Box"], ["fill", "Fill"]];

export async function editorPage(page, gameId, editorId) {
  $("#page").className = "wide";
  await Promise.all([loadGames(), loadDevices()]);
  const entry = game(gameId), base = `/api/games/${encodeURIComponent(gameId)}`, back = `#/games/${encodeURIComponent(gameId)}`;
  if (!entry) { page.innerHTML = `<p class="crumbs"><a href="#/games">Games</a></p><h1>${esc(gameId)}</h1><p>This project has no game called ${esc(gameId)}.</p>`; return; }
  let data;
  try { data = await api(`${base}/editors/${encodeURIComponent(editorId)}`); }
  catch (error) { page.innerHTML = `<p class="crumbs"><a href="#/games">Games</a> › <a href="${back}">${esc(entry.name)}</a></p><h1>This cannot be opened</h1><p class="bad">${esc(error.message)}</p>`; return; }
  const editor = data.editor, sprite = editor.type === "sprite", empty = editor.empty, most = sprite ? 128 : 512;
  if (!data.validation.valid) { page.innerHTML = `<p class="crumbs"><a href="#/games">Games</a> › <a href="${back}">${esc(entry.name)}</a></p><h1>${esc(editor.name)}</h1><p class="bad">The file is not one this editor can open: ${esc(data.validation.errors.join(" "))}</p>`; return; }
  const palette = new Map(editor.palette.map((tile) => [tile.value, tile]));
  const levels = (entry.editors || []).filter((other) => other.catalogKind === "level"), levelIndex = levels.findIndex((other) => other.id === editorId);

  // The dashed lines on a level mark one screen of the console chosen below.
  function screenTiles() {
    const status = state.devices.find((device) => device.name === $('[data-k="pi"]', page)?.value)?.status;
    const width = status?.viewport_width || 320, height = status?.viewport_height || 240;
    return { width: width / editor.tileSize, height: height / editor.tileSize, pixels: `${width}×${height}` };
  }

  // ---- The drawing, and its history
  const S = { comments: [], frames: [[]], frame: 0, ticks: 6, cell: sprite ? 32 : 16, tool: "pencil",
    tile: editor.palette.find((tile) => tile.value !== empty)?.value || empty, undo: [], redo: [], drawing: false, start: null, last: null,
    preview: false, previewStart: 0, hash: data.hash, saved: "" };
  (function read(text) {
    const lines = text.replace(/\r/g, "").split("\n");
    S.comments = lines.filter((line) => line.startsWith("# ") && !line.startsWith("# ticks="));
    for (const line of lines) {
      if (line.startsWith("# ticks=")) { S.ticks = Number(line.slice(8)); continue; }
      if (!line || line.startsWith("# ")) continue;
      if (line === "---" && sprite) S.frames.push([]); else S.frames.at(-1).push([...line]);
    }
  })(data.text);
  const rows = () => S.frames[S.frame];
  function text() {
    const comments = [...S.comments];
    if (sprite) comments.push(`# ticks=${S.ticks}`);
    return `${comments.length ? comments.join("\n") + "\n" : ""}${S.frames.map((frame) => frame.map((row) => row.join("")).join("\n")).join("\n---\n")}\n`;
  }
  S.saved = text();
  const changed = () => text() !== S.saved;
  const snapshot = () => ({ frames: S.frames.map((frame) => frame.map((row) => [...row])), frame: S.frame, ticks: S.ticks });
  function checkpoint() { S.undo.push(snapshot()); if (S.undo.length > 100) S.undo.shift(); S.redo = []; }
  function history(from, to) { if (!S[from].length) return; S[to].push(snapshot()); Object.assign(S, S[from].pop()); draw(); }

  function problems() {
    const found = [], counts = Object.fromEntries(editor.palette.map((tile) => [tile.value, 0]));
    S.frames.forEach((frame) => frame.forEach((row, y) => row.forEach((value, x) => {
      if (!palette.has(value)) found.push(`Unknown ${sprite ? "colour" : "tile"} ${JSON.stringify(value)} at ${x + 1}, ${y + 1}.`); else counts[value]++;
    })));
    for (const tile of editor.palette) {
      if (tile.minimum !== undefined && counts[tile.value] < tile.minimum) found.push(`${tile.name}: at least ${tile.minimum} needed, ${counts[tile.value]} placed.`);
      if (tile.maximum !== undefined && counts[tile.value] > tile.maximum) found.push(`${tile.name}: at most ${tile.maximum} allowed, ${counts[tile.value]} placed.`);
    }
    const width = rows()[0]?.length, height = rows().length;
    if (!width || !height || width > most || height > most || S.frames.some((frame) => frame.length !== height || frame.some((row) => row.length !== width)))
      found.push("Every frame must be a rectangle of the same size.");
    if (!Number.isInteger(S.ticks) || S.ticks < 1 || S.ticks > 600) found.push("The timing must be 1 to 600 ticks.");
    return found;
  }

  // ---- The page
  page.innerHTML = `
    <p class="crumbs"><a href="#/games">Games</a> › <a href="${back}">${esc(entry.name)}</a> › ${esc(editor.name)}</p>
    <div class="editor-bar">
      <h1>${esc(editor.name)} <small>${sprite ? "sprite" : "level"}</small></h1>
      <div class="row">
        <span data-k="state"></span>
        <button class="primary" data-k="save">Save</button>
        <button data-k="browser">Save and play in browser</button>
        ${pis().length ? `<button data-k="play">Save and play on</button><select data-k="pi" aria-label="Console"></select>` : ""}
      </div>
    </div>
    <p class="note" data-k="note"></p>
    <div class="editor-layout">
      <aside class="panel editor-side">
        <h3>${sprite ? "Colours" : "Tiles"}</h3>
        <div class="tile-palette" data-k="palette"></div>
        ${sprite ? `<h3>At real size</h3><div class="sprite-preview"><canvas data-k="preview" aria-label="The sprite at real size"></canvas></div><small data-k="previewSize"></small>` : ""}
        <h3>${sprite ? "Image size" : "Level size"}</h3>
        <div class="size-fields">
          <label>Width <input type="number" min="1" max="${most}" data-k="width"></label>
          <label>Height <input type="number" min="1" max="${most}" data-k="height"></label>
          <button data-k="resize">Change the size</button>
        </div>
        <p class="hint" style="margin-top:12px" data-k="help"></p>
      </aside>
      <section class="panel">
        <div class="editor-tools">
          <span class="segmented" data-k="tools">${TOOLS.map(([id, name]) => `<button data-tool="${id}">${name}</button>`).join("")}</span>
          <span class="row"><button data-k="undo">Undo</button><button data-k="redo">Redo</button>${sprite ? `<button data-k="flip">Flip left to right</button>` : ""}</span>
          <label>Zoom <select data-k="zoom">${[[8, "1×"], [12, "1.5×"], [16, "2×"], [24, "3×"], [32, "4×"]].map(([cell, name]) => `<option value="${cell}">${name}</option>`).join("")}</select></label>
          <span class="muted" data-k="where"></span>
        </div>
        ${sprite ? `<div class="editor-tools">
          <label>Frame <select data-k="frame"></select></label>
          <span class="row"><button data-k="addFrame">Add an empty frame</button><button data-k="copyFrame">Copy this frame</button><button data-k="dropFrame">Delete it</button>
            <button data-k="frameLeft" aria-label="Move this frame earlier">←</button><button data-k="frameRight" aria-label="Move this frame later">→</button></span>
          <label>Each frame lasts <input type="number" min="1" max="600" data-k="ticks"> sixtieths of a second</label>
          <button data-k="animate" aria-pressed="false">Play the animation</button>
        </div>` : ""}
        <div class="canvas-well${sprite ? " sprite" : ""}"><canvas data-k="canvas" aria-label="${sprite ? "The sprite, to draw on" : "The level, to draw on"}"></canvas></div>
        <p data-k="valid" style="margin-top:10px"></p>
      </section>
    </div>`;
  const el = (key) => $(`[data-k="${key}"]`, page), canvas = el("canvas");
  if (el("pi")) { piPicker(el("pi")); el("pi").addEventListener("change", draw); }
  el("zoom").value = String(S.cell);
  el("help").textContent = sprite
    ? (gameId === "phosphor-run" && editor.catalogId?.startsWith("player-") ? "The player is drawn as an animated 3D robot. These pixels are only shown where that is not possible." : "The checked pattern is see-through.")
    : "";

  function drawPreview(frame = rows()) {
    const view = el("preview"), width = frame[0].length, height = frame.length;
    view.width = width; view.height = height;
    const scale = Math.max(1, Math.min(8, Math.floor(180 / width), Math.floor(112 / height)));
    view.style.width = `${width * scale}px`; view.style.height = `${height * scale}px`;
    const context = view.getContext("2d");
    context.clearRect(0, 0, width, height);
    frame.forEach((row, y) => row.forEach((value, x) => {
      if (value === empty) return;
      context.fillStyle = palette.get(value)?.color || "#ff00ff";
      context.fillRect(x, y, 1, 1);
    }));
    el("previewSize").textContent = `${width}×${height} pixels, shown ${scale}× here`;
  }

  function draw() {
    const cell = S.cell, grid = rows(), width = grid[0].length, height = grid.length;
    canvas.width = width * cell; canvas.height = height * cell;
    const context = canvas.getContext("2d");
    context.textAlign = "center"; context.textBaseline = "middle";
    context.font = `700 ${Math.max(8, cell - 7)}px ui-monospace, monospace`;
    grid.forEach((row, y) => row.forEach((value, x) => {
      if (sprite && value === empty) return;   // The checked pattern behind shows through.
      context.fillStyle = palette.get(value)?.color || "#ff00ff";
      context.fillRect(x * cell, y * cell, cell, cell);
      if (!sprite && value !== empty && cell >= 16) { context.fillStyle = "rgba(0,0,0,.68)"; context.fillText(value, x * cell + cell / 2, y * cell + cell / 2 + .5); }
    }));
    if (cell >= 12) {
      context.beginPath();
      for (let x = 0; x <= width; x++) { context.moveTo(x * cell + .5, 0); context.lineTo(x * cell + .5, height * cell); }
      for (let y = 0; y <= height; y++) { context.moveTo(0, y * cell + .5); context.lineTo(width * cell, y * cell + .5); }
      context.strokeStyle = sprite ? "rgba(0,0,0,.12)" : "rgba(255,255,255,.08)"; context.lineWidth = 1; context.stroke();
    }
    if (!sprite) {
      const screen = screenTiles();
      context.save(); context.setLineDash([7, 5]); context.strokeStyle = "rgba(243,184,69,.9)"; context.lineWidth = 2;
      for (let x = screen.width; x < width; x += screen.width) { context.beginPath(); context.moveTo(x * cell, 0); context.lineTo(x * cell, height * cell); context.stroke(); }
      for (let y = screen.height; y < height; y += screen.height) { context.beginPath(); context.moveTo(0, y * cell); context.lineTo(width * cell, y * cell); context.stroke(); }
      context.restore();
      el("help").textContent = `Each dashed box is one screen: ${screen.pixels} pixels${el("pi") ? ` on ${el("pi").value}` : ""}.`;
    } else drawPreview();
    report();
  }

  // Everything around the drawing that depends on it.
  function report() {
    const found = problems(), ok = !found.length, dirty = changed();
    el("valid").textContent = ok ? "" : found[0] + (found.length > 1 ? ` (and ${found.length - 1} more)` : "");
    el("valid").className = ok ? "" : "invalid";
    el("valid").title = found.join("\n");
    el("state").textContent = dirty ? "Unsaved changes" : "No unsaved changes";
    el("state").className = dirty ? "state-unsaved" : "state-saved";
    el("width").value = rows()[0].length; el("height").value = rows().length;
    el("undo").disabled = !S.undo.length; el("redo").disabled = !S.redo.length;
    for (const key of ["save", "browser", "play"]) if (el(key)) el(key).disabled = !ok;
    if (!sprite) return;
    el("frame").innerHTML = S.frames.map((_, index) => `<option value="${index}">${index + 1} of ${S.frames.length}</option>`).join("");
    el("frame").value = String(S.frame);
    el("ticks").value = S.ticks;
    el("dropFrame").disabled = S.frames.length === 1;
    el("addFrame").disabled = el("copyFrame").disabled = S.frames.length >= 64;
    el("frameLeft").disabled = S.frame === 0; el("frameRight").disabled = S.frame === S.frames.length - 1;
    el("animate").textContent = S.preview ? "Stop the animation" : "Play the animation";
    el("animate").setAttribute("aria-pressed", String(S.preview));
  }

  function drawPalette() {
    el("palette").innerHTML = editor.palette.map((tile) => `<button class="tile-choice${tile.value === S.tile ? " active" : ""}" data-tile="${esc(tile.value)}">
      <span class="tile-swatch${sprite && tile.value === empty ? " clear" : ""}" style="background-color:${esc(tile.color)}">${sprite ? "" : esc(tile.value)}</span><span>${esc(tile.name)}</span></button>`).join("");
    $$("[data-tile]", el("palette")).forEach((button) => button.addEventListener("click", () => {
      S.tile = button.dataset.tile;
      if (S.tool === "erase") pick("pencil");
      drawPalette();
    }));
  }
  function pick(tool) { S.tool = tool; $$("[data-tool]", page).forEach((button) => button.classList.toggle("active", button.dataset.tool === tool)); }
  $$("[data-tool]", page).forEach((button) => button.addEventListener("click", () => pick(button.dataset.tool)));

  // ---- Drawing
  const inside = (point) => point.x >= 0 && point.y >= 0 && point.y < rows().length && point.x < rows()[0].length;
  const paint = (point, value) => { if (inside(point)) rows()[point.y][point.x] = value; };
  function at(event) {
    const bounds = canvas.getBoundingClientRect();
    return { x: Math.floor((event.clientX - bounds.left) * canvas.width / bounds.width / S.cell), y: Math.floor((event.clientY - bounds.top) * canvas.height / bounds.height / S.cell) };
  }
  function line(from, to, value) {
    let x = from.x, y = from.y;
    const dx = Math.abs(to.x - x), sx = x < to.x ? 1 : -1, dy = -Math.abs(to.y - y), sy = y < to.y ? 1 : -1;
    for (let error = dx + dy; ;) {
      paint({ x, y }, value);
      if (x === to.x && y === to.y) break;
      const doubled = 2 * error;
      if (doubled >= dy) { error += dy; x += sx; }
      if (doubled <= dx) { error += dx; y += sy; }
    }
  }
  function box(from, to, value) {
    const left = Math.min(from.x, to.x), right = Math.max(from.x, to.x), top = Math.min(from.y, to.y), bottom = Math.max(from.y, to.y);
    for (let x = left; x <= right; x++) { paint({ x, y: top }, value); paint({ x, y: bottom }, value); }
    for (let y = top; y <= bottom; y++) { paint({ x: left, y }, value); paint({ x: right, y }, value); }
  }
  function fill(start, value) {
    const target = rows()[start.y][start.x];
    if (target === value) return;
    for (const pending = [start]; pending.length;) {
      const point = pending.pop();
      if (!inside(point) || rows()[point.y][point.x] !== target) continue;
      rows()[point.y][point.x] = value;
      pending.push({ x: point.x - 1, y: point.y }, { x: point.x + 1, y: point.y }, { x: point.x, y: point.y - 1 }, { x: point.x, y: point.y + 1 });
    }
  }
  const ink = () => S.tool === "erase" ? empty : S.tile;
  canvas.addEventListener("pointerdown", (event) => {
    const point = at(event);
    if (event.button !== 0 || !inside(point)) return;
    event.preventDefault();
    try { canvas.setPointerCapture(event.pointerId); } catch { /* a pointer that cannot be held still draws */ }
    S.drawing = true; S.start = S.last = point;
    checkpoint();
    if (S.tool === "fill") { fill(point, ink()); S.drawing = false; draw(); }
    else if (S.tool === "pencil" || S.tool === "erase") { paint(point, ink()); draw(); }
  });
  canvas.addEventListener("pointermove", (event) => {
    const point = at(event);
    el("where").textContent = inside(point) ? `${sprite ? "Pixel" : "Tile"} ${point.x}, ${point.y}` : "";
    if (!S.drawing || !inside(point) || (point.x === S.last.x && point.y === S.last.y)) return;
    if (S.tool === "pencil" || S.tool === "erase") { line(S.last, point, ink()); S.last = point; draw(); }
  });
  function finish(event) {
    if (!S.drawing) return;
    const point = at(event), end = inside(point) ? point : S.last;
    if (S.tool === "line") line(S.start, end, ink()); else if (S.tool === "rectangle") box(S.start, end, ink());
    S.drawing = false;
    draw();
  }
  canvas.addEventListener("pointerup", finish);
  canvas.addEventListener("pointercancel", finish);

  el("undo").addEventListener("click", () => history("undo", "redo"));
  el("redo").addEventListener("click", () => history("redo", "undo"));
  el("zoom").addEventListener("change", () => { S.cell = Number(el("zoom").value); draw(); });
  el("resize").addEventListener("click", () => {
    const width = Number(el("width").value), height = Number(el("height").value), note = el("note");
    if (!Number.isInteger(width) || !Number.isInteger(height) || width < 1 || height < 1 || width > most || height > most) {
      note.className = "note error"; note.textContent = `The width and height must be whole numbers from 1 to ${most}.`; return;
    }
    if (width === rows()[0].length && height === rows().length) return;
    const loses = S.frames.some((frame) => frame.some((row, y) => y >= height ? row.some((value) => value !== empty) : row.slice(width).some((value) => value !== empty)));
    if (loses && !confirm("Making it smaller will cut off part of the drawing. Continue?")) return;
    checkpoint();
    S.frames = S.frames.map((frame) => Array.from({ length: height }, (_, y) => Array.from({ length: width }, (_, x) => frame[y]?.[x] ?? empty)));
    draw();
  });

  if (sprite) {
    el("flip").addEventListener("click", () => { checkpoint(); rows().forEach((row) => row.reverse()); draw(); });
    el("frame").addEventListener("change", () => { S.frame = Number(el("frame").value); draw(); });
    const add = (copy) => { checkpoint(); S.frames.splice(S.frame + 1, 0, rows().map((row) => row.map((value) => copy ? value : empty))); S.frame++; draw(); };
    el("addFrame").addEventListener("click", () => add(false));
    el("copyFrame").addEventListener("click", () => add(true));
    el("dropFrame").addEventListener("click", () => { checkpoint(); S.frames.splice(S.frame, 1); S.frame = Math.min(S.frame, S.frames.length - 1); draw(); });
    const move = (by) => { checkpoint(); const next = S.frame + by; [S.frames[S.frame], S.frames[next]] = [S.frames[next], S.frames[S.frame]]; S.frame = next; draw(); };
    el("frameLeft").addEventListener("click", () => move(-1));
    el("frameRight").addEventListener("click", () => move(1));
    el("ticks").addEventListener("change", () => {
      const ticks = Number(el("ticks").value);
      if (!Number.isInteger(ticks) || ticks < 1 || ticks > 600) { el("ticks").value = S.ticks; return; }
      checkpoint(); S.ticks = ticks; draw();
    });
    el("animate").addEventListener("click", () => { S.preview = !S.preview; S.previewStart = performance.now(); draw(); });
    (function animate(now) {
      if (!page.isConnected) return;
      if (S.preview) drawPreview(S.frames[Math.floor(Math.floor((now - S.previewStart) * 60 / 1000) / S.ticks) % S.frames.length]);
      requestAnimationFrame(animate);
    })(performance.now());
  }

  // ---- Saving
  async function save(playOn) {
    const sent = text();
    const result = await api(`${base}/editors/${encodeURIComponent(editorId)}`, { method: "PUT", query: playOn ? { device: playOn } : {}, body: { text: sent, hash: S.hash, play: Boolean(playOn) } });
    S.hash = result.hash; S.saved = sent;
    report();
    if (result.playError) throw new Error(result.playError);
  }
  el("save").addEventListener("click", () => run(el("save"), async () => { await save(); return "Saved in this project."; }, { note: el("note") }));
  el("browser").addEventListener("click", () => {
    // Opened now, while the click allows it; pointed at the game once saved.
    const player = window.open("about:blank", "chirky-play");
    run(el("browser"), async () => {
      try { await save(); } catch (error) { player?.close(); throw error; }
      if (!player) throw new Error("Saved. Your browser stopped the new tab: allow pop-ups for this page, then try again.");
      player.location.href = `/play/?update&game=${encodeURIComponent(gameId)}${levelIndex >= 0 ? `&level=${levelIndex}` : ""}`;
      return "Saved. The game is opening in the browser tab.";
    }, { note: el("note") });
  });
  el("play")?.addEventListener("click", () => run(el("play"), async () => {
    const name = el("pi").value;
    await save(name);
    return { html: `Saved, installed and started on ${esc(name)}. <a href="#/consoles/${encodeURIComponent(name)}">See its screen</a>` };
  }, { note: el("note"), busy: "Saving, building and installing…" }));

  const keys = (event) => {
    if (!(event.ctrlKey || event.metaKey)) return;
    const key = event.key.toLowerCase();
    if (key === "z") { event.preventDefault(); history(event.shiftKey ? "redo" : "undo", event.shiftKey ? "undo" : "redo"); }
    else if (key === "y") { event.preventDefault(); history("redo", "undo"); }
    else if (key === "s") { event.preventDefault(); if (!el("save").disabled) el("save").click(); }
  };
  window.addEventListener("keydown", keys);
  onLeave(() => window.removeEventListener("keydown", keys));
  setGuard((quiet) => !changed() || (!quiet && confirm(`Leave without saving your changes to ${editor.name}?`)));

  pick("pencil");
  drawPalette();
  draw();
}
