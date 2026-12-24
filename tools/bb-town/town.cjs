#!/usr/bin/env node
// Buttonbrook's story and town, on the developer's machine.
//
//   node tools/bb-town/town.cjs            (make bb-town) read the story as the
//                                          game will, make the town from it and
//                                          write whichever of the town's files
//                                          differ
//   node tools/bb-town/town.cjs --build    what every build runs first: the
//                                          same reading when the story or the
//                                          game layer has changed since the
//                                          last one, and the town written only
//                                          when it was made for other buildings
//   node tools/bb-town/town.cjs --stamp    print the stamp of the story's town
//
// games/bb-town/assets/story.json is the story. The game layer reads it when
// the game starts (loadStory, play/story.h) and stops, saying which entry is
// wrong, if it is not one its code can play. A console compiles nothing, so
// that reading is done here first, by the game layer itself built for this
// machine: a story the game would refuse fails the build and reaches no
// console.
//
// town.json, town.poses and town.vox are the town made from the story's
// buildings, deposits and sites (compileTown, play/frame.h). They are made
// here and committed, not made on a console, so that every console has the
// same town to the last bit whatever its C library. town.json carries a
// stamp of what it was made from (townStamp, play/story.h); the game refuses
// a town whose stamp is not its story's, and this file works out the same
// stamp to know when the town must be made again.
'use strict';
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const crypto = require('node:crypto');
const { spawnSync } = require('node:child_process');

const ROOT = path.resolve(__dirname, '..', '..');
const ASSETS = path.join(ROOT, 'games', 'bb-town', 'assets');
const OUT = path.join(ROOT, 'build', 'bb-town');
const TOOL = path.join(OUT, 'story-tool');
const MEMO = path.join(OUT, 'story.checked');
const TOWN = ['town.json', 'town.poses', 'town.vox'];
// The game layer as a program (tests/bb-town/main.cpp), with the arithmetic
// flags every build of it has. Unoptimised: it is built in seconds and makes
// the same town.
const SOURCES = ['tests/bb-town/main.cpp', 'tests/bb-town/trace.cpp'];
const FLAGS = ['-std=c++17', '-O0', '-ffp-contract=off', '-fno-math-errno', '-w', '-Igames/bb-town/play'];

// The stamp of a story's town: FNV-1a, 64 bits, of the text townStamp() makes.
function stamp(story) {
  const made = [
    ...story.places.map((b) => [b.id, b.x, b.z, b.wall, b.roof, b.trim, b.theme, b.sign ?? '']),
    [story.park.x, story.park.z],
    ...story.deposits.map((d) => [d.x, d.z]),
    ...[story.sites.forge, story.sites.cave].map((p) => [p.x, p.z]),
  ];
  let h = 0xcbf29ce484222325n;
  for (const byte of Buffer.from(JSON.stringify(made), 'utf8')) h = ((h ^ BigInt(byte)) * 0x100000001b3n) & 0xffffffffffffffffn;
  return h.toString(16).padStart(16, '0');
}

function readStory(file = path.join(ASSETS, 'story.json')) {
  const text = fs.readFileSync(file, 'utf8');
  try { return { text, story: JSON.parse(text) }; } catch (error) { throw new Error(`games/bb-town/assets/story.json is not JSON: ${error.message}`); }
}

const newest = () => Math.max(...[...SOURCES, 'tests/bb-town/outing.h', 'games/bb-town/world.h'].map((name) => path.join(ROOT, name))
  .concat(fs.readdirSync(path.join(ROOT, 'games', 'bb-town', 'play')).map((name) => path.join(ROOT, 'games', 'bb-town', 'play', name)))
  .map((file) => fs.statSync(file).mtimeMs));

function tool() {
  if (fs.existsSync(TOOL) && fs.statSync(TOOL).mtimeMs >= newest()) return;
  fs.mkdirSync(OUT, { recursive: true });
  const made = spawnSync(process.env.CXX || 'c++', [...FLAGS, ...SOURCES, '-o', TOOL], { cwd: ROOT, encoding: 'utf8' });
  if (made.status !== 0) throw new Error(`Buttonbrook's game layer did not build for this machine.\n${made.stderr || made.error?.message || ''}`.trim());
}

// Read the story as the game does and make its town, in a folder of its own.
// Returns the three files; throws what the game said if it refused the story.
function make(storyText) {
  tool();
  const work = fs.mkdtempSync(path.join(os.tmpdir(), 'bb-town-'));
  try {
    fs.writeFileSync(path.join(work, 'story.json'), storyText);
    const ran = spawnSync(TOOL, ['0', '298', '222', '--compile-town'], { cwd: work, encoding: 'utf8' });
    if (ran.status !== 0) {
      const said = /Buttonbrook stopped: (.*)/.exec(ran.stderr || '');
      throw new Error(said ? `games/bb-town/assets/${said[1]}` : `The town could not be made.\n${ran.stderr || ran.error?.message || ''}`.trim());
    }
    return Object.fromEntries(TOWN.map((name) => [name, fs.readFileSync(path.join(work, name))]));
  } finally { fs.rmSync(work, { recursive: true, force: true }); }
}

function write(town) {
  const written = [];
  for (const name of TOWN) {
    const file = path.join(ASSETS, name);
    if (fs.existsSync(file) && fs.readFileSync(file).equals(town[name])) continue;
    fs.writeFileSync(file, town[name]);
    written.push(name);
  }
  return written;
}

// The story's spoken lines that have no recording (play/data.h keeps the
// recordings by the line's text): they are spoken by rule instead.
function unvoiced(story) {
  const bank = fs.readFileSync(path.join(ROOT, 'games', 'bb-town', 'play', 'data.h'), 'utf8');
  const lines = [
    ...story.residents.flatMap((r) => [r.hint, r.chat]),
    ...story.quests.flatMap((q) => q.speech.map((line) => (typeof line === 'string' ? line : story.puzzles[line.puzzle]?.line))),
    ...story.puzzles.map((w) => w.line), ...story.ember.lines, story.ember.verse, ...story.encore.lines,
  ];
  return [...new Set(lines)].filter((line) => typeof line === 'string' && !bank.includes(`{${JSON.stringify(line)}, {"`));
}

function main(mode) {
  const { text, story } = readStory();
  if (mode === '--stamp') { console.log(stamp(story)); return; }
  const digest = crypto.createHash('sha256').update(text).digest('hex');
  if (mode === '--build') {
    // Nothing to do when this story has been read by this game layer already.
    let memo = {};
    try { memo = JSON.parse(fs.readFileSync(MEMO, 'utf8')); } catch { /* not checked yet */ }
    if (memo.story === digest && memo.sources === newest() && fs.existsSync(TOOL)) return;
  }
  const town = make(text);
  // A build writes the town only when the one here is another story's: a town
  // made by this machine's C library for the same story is left as committed.
  let held;
  try { held = JSON.parse(fs.readFileSync(path.join(ASSETS, 'town.json'), 'utf8')); } catch { /* none, or not JSON */ }
  const written = mode === '--build' && held?.version === 2 && held.story === stamp(story) ? [] : write(town);
  fs.mkdirSync(OUT, { recursive: true });
  fs.writeFileSync(MEMO, JSON.stringify({ story: digest, sources: newest() }));
  if (written.length) console.log(`Buttonbrook's town made again from story.json: ${written.join(', ')}`);
  else if (mode !== '--build') console.log("Buttonbrook's story reads as the game needs it, and the town's files are the town it makes.");
  if (mode !== '--build') {
    const silent = unvoiced(story);
    if (silent.length) console.log(`${silent.length} of the story's lines have no recording and are spoken by rule:\n${silent.map((line) => `  ${line}`).join('\n')}`);
  }
}

if (require.main === module) {
  const mode = process.argv[2] || '';
  if (!['', '--build', '--stamp'].includes(mode)) { console.error('Usage: node tools/bb-town/town.cjs [--build|--stamp]'); process.exit(2); }
  try { main(mode); } catch (error) { console.error(error.message); process.exit(1); }
}

module.exports = { stamp, readStory, make, unvoiced, ASSETS, TOWN };
