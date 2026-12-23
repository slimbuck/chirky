"use strict";
// Saved data over the link (docs/workshop.md, stage 3). A console's saves
// are its own; these copy them to and from named sets the workshop keeps in
// the ignored build/saves/<game>/<label>/, one file for each record, so a
// point in a game can be put on any console and a console's own save set
// aside and put back. Everything goes through the console's ordinary save
// store, so a Pi and a browser tab take the same records.

const fs = require("fs");
const path = require("path");

const KEPT = path.resolve(__dirname, "..", "build", "saves");
const NAME = /^[A-Za-z0-9_-]{1,95}$/;
const LABEL = /^[a-z0-9]+(?:-[a-z0-9]+)*$/;

function checked(game, label) {
  if (!NAME.test(game || "")) throw Object.assign(new Error("Name a game, such as phosphor-run."), { status: 400 });
  if (label !== undefined && (!LABEL.test(label || "") || label.length > 60))
    throw Object.assign(new Error("A kept save's name is lower-case words joined by hyphens, such as start-of-cave."), { status: 400 });
}

// What a console holds: { game: [{ name, size }] }, for the games given.
async function list(entry, games) {
  const found = {};
  for (const game of games) {
    checked(game);
    const records = (await entry.command(`saves ${game}`)).records;
    if (records.length) found[game] = records;
  }
  return found;
}

// What the workshop keeps: { game: { label: [{ name, size }] } }.
function kept(root = KEPT) {
  const found = {};
  const folders = (directory) => fs.existsSync(directory) ?
    fs.readdirSync(directory, { withFileTypes: true }).filter((entry) => entry.isDirectory()).map((entry) => entry.name) : [];
  for (const game of folders(root).filter((name) => NAME.test(name)))
    for (const label of folders(path.join(root, game)).filter((name) => LABEL.test(name))) {
      const records = fs.readdirSync(path.join(root, game, label)).filter((name) => NAME.test(name))
        .map((name) => ({ name, size: fs.statSync(path.join(root, game, label, name)).size }));
      if (records.length) (found[game] ??= {})[label] = records;
    }
  return found;
}

// A game reads its save when it starts, and may write it when it stops. So a
// change made under a running game is made with the game stopped, and the
// game started again afterwards.
async function around(entry, game, change) {
  const running = entry.status?.game === game;
  if (running) await entry.command("menu");
  const result = await change();
  if (running) await entry.command(`launch ${game}`);
  return { ...result, restarted: running };
}

// Copy a console's records for a game into a kept set, replacing that set.
async function keep(entry, game, label, root = KEPT) {
  checked(game, label);
  const records = (await entry.command(`saves ${game}`)).records;
  if (!records.length) throw Object.assign(new Error(`${entry.name} has no saves for ${game}.`), { status: 404 });
  const bytes = [];
  for (const record of records)
    bytes.push([record.name, Buffer.from((await entry.command(`save get ${game} ${record.name}`)).data, "base64")]);
  const directory = path.join(root, game, label);
  fs.rmSync(directory, { recursive: true, force: true });
  fs.mkdirSync(directory, { recursive: true });
  for (const [name, data] of bytes) fs.writeFileSync(path.join(directory, name), data);
  return { records: bytes.map(([name, data]) => ({ name, size: data.length })), directory };
}

// Make a console's records for a game exactly a kept set's.
function put(entry, game, label, root = KEPT) {
  checked(game, label);
  const directory = path.join(root, game, label);
  const names = fs.existsSync(directory) ? fs.readdirSync(directory).filter((name) => NAME.test(name)) : [];
  if (!names.length) {
    const known = Object.keys(kept(root)[game] || {});
    throw Object.assign(new Error(`No kept save "${label}" for ${game}. Kept: ${known.join(", ") || "none"}.`), { status: 404 });
  }
  return around(entry, game, async () => {
    for (const record of (await entry.command(`saves ${game}`)).records)
      if (!names.includes(record.name)) await entry.command(`save clear ${game} ${record.name}`);
    for (const name of names)
      await entry.command(`save put ${game} ${name}`, { data: fs.readFileSync(path.join(directory, name)) });
    return { records: names };
  });
}

// Remove a console's records for a game: the game then starts as new.
function clear(entry, game) {
  checked(game);
  return around(entry, game, async () => {
    const records = (await entry.command(`saves ${game}`)).records;
    for (const record of records) await entry.command(`save clear ${game} ${record.name}`);
    return { records: records.map((record) => record.name) };
  });
}

module.exports = { list, kept, keep, put, clear };
