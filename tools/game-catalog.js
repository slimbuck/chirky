"use strict";

const fs = require("node:fs");
const path = require("node:path");
const ROOT = path.resolve(__dirname, "..");
const ID = /^[a-z0-9]+(?:-[a-z0-9]+)*$/;
const PROGRAM = /^web\/[a-z0-9][a-z0-9-]*\.mjs$/;

function parseManifest(text) {
  const values = {};
  for (const line of text.split(/\r?\n/)) {
    const clean = line.trim();
    if (!clean || clean.startsWith("#") || clean.startsWith(";")) continue;
    const separator = clean.indexOf("=");
    if (separator > 0)
      values[clean.slice(0, separator).trim()] = clean.slice(separator + 1).trim();
  }
  return values;
}

function gameCatalog(root = ROOT) {
  const directory = path.join(root, "games");
  const games = fs.readdirSync(directory, { withFileTypes: true })
    .filter(entry => entry.isDirectory())
    .map(entry => {
      const manifest = path.join(directory, entry.name, "game.conf");
      if (!fs.existsSync(manifest)) return null;
      const values = parseManifest(fs.readFileSync(manifest, "utf8"));
      // A game is a module built from game.c or game.cpp, or in the browser a program
      // that presents its own frames (docs/platform-api.md). A manifest
      // naming a program that is not installed describes no browser game.
      const program = values.browser_program || "";
      if (program && !PROGRAM.test(program))
        throw new Error(`Invalid browser program for ${entry.name}`);
      const installed = program && fs.existsSync(path.join(directory, entry.name, program));
      if (!installed && !["game.c", "game.cpp"].some(source => fs.existsSync(path.join(directory, entry.name, source)))) return null;
      if (!ID.test(values.id || "") || values.id !== entry.name)
        throw new Error(`Game id must match its directory: ${entry.name}`);
      if (!values.name || !values.description || !values.module)
        throw new Error(`Incomplete game manifest: ${entry.name}`);
      const role = values.role || "game";
      if (!new Set(["game", "diagnostic"]).has(role))
        throw new Error(`Unknown game role for ${entry.name}: ${role}`);
      const levelSetting = values.browser_level_setting || "";
      // gpu=1: the game draws with the host's GL context (include/chirky_gpu.h).
      if (!new Set([undefined, "0", "1"]).has(values.gpu))
        throw new Error(`Invalid gpu setting for ${entry.name}`);
      const order = values.launcher_order === undefined ? 1000 : Number(values.launcher_order);
      if (!/^\d+$/.test(values.launcher_order ?? "1000") || !Number.isSafeInteger(order) || order>1000000)
        throw new Error(`Invalid launcher order for ${entry.name}`);
      const icon = values.launcher_icon;
      if (icon && (!/^assets\/launcher\/icons\/[a-z0-9-]+\.png$/.test(icon) || !fs.existsSync(path.join(root,icon))))
        throw new Error(`Invalid launcher icon for ${entry.name}`);
      if (levelSetting && !/^[a-z][a-z0-9_]*$/.test(levelSetting))
        throw new Error(`Invalid browser level setting for ${entry.name}`);
      return { id: values.id, name: values.name, description: values.description, role, order,
        ...(icon ? { icon } : {}),
        ...(levelSetting ? { levelSetting } : {}),
        ...(values.gpu === "1" ? { gpu: true } : {}),
        ...(installed ? { program } : {}) };
    })
    .filter(Boolean);
  games.sort((left, right) =>
    (left.role === "diagnostic") - (right.role === "diagnostic") ||
    left.order - right.order ||
    left.name.localeCompare(right.name));
  if (new Set(games.map(game => game.id)).size !== games.length)
    throw new Error("Game ids must be unique");
  return { version: 1, games };
}

module.exports = { ROOT, gameCatalog, parseManifest };
