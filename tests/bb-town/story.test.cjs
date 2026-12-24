'use strict';
// Buttonbrook's story as a file: the committed town is the committed story's,
// and the game layer, built for this machine, refuses a story its code could
// not play and says which entry is wrong (tools/bb-town/town.cjs).
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const { stamp, readStory, make, unvoiced, ASSETS, TOWN } = require('../../tools/bb-town/town.cjs');

const root = path.resolve(__dirname, '..', '..');
const story = () => readStory().story;
const town = () => JSON.parse(fs.readFileSync(path.join(ASSETS, 'town.json'), 'utf8'));
// The story with one change, as text.
const changed = (change) => { const s = story(); change(s); return JSON.stringify(s); };

test("the town's files were made from the story's buildings", () => {
  assert.equal(town().story, stamp(story()));
  // What the stamp covers, and what it leaves out.
  const s = story();
  for (const change of [(x) => { x.park.z -= 1; }, (x) => { x.places[1].sign = 'BUNS'; }, (x) => { x.places[2].x += 1; }, (x) => { x.places[2].roof = '112233'; }, (x) => { x.deposits[0].z -= 1; }, (x) => { x.sites.forge.x += 1; }]) {
    const other = story(); change(other);
    assert.notEqual(stamp(other), stamp(s));
  }
  for (const change of [(x) => { x.places[2].name = 'Elsewhere'; x.places[2].postcard = 'A card.'; }, (x) => { x.places[1].price++; x.coins[1].x++; }, (x) => { x.residents[0].x += 1; }, (x) => { x.quests[0].title = 'Another'; }]) {
    const other = story(); change(other);
    assert.equal(stamp(other), stamp(s));
  }
});

test('a build reads the committed story and leaves the town as committed', () => {
  const before = TOWN.map((name) => fs.readFileSync(path.join(ASSETS, name)));
  const ran = spawnSync(process.execPath, ['tools/bb-town/town.cjs', '--build'], { cwd: root, encoding: 'utf8' });
  assert.equal(ran.status, 0, ran.stderr);
  TOWN.forEach((name, i) => assert.ok(fs.readFileSync(path.join(ASSETS, name)).equals(before[i]), name));
});

test('the game layer makes a town from the story, with the stamp this tool works out', () => {
  const made = make(JSON.stringify(story()));
  assert.equal(JSON.parse(made['town.json'].toString()).story, stamp(story()));
  assert.equal(town().version, 2);
  assert.equal(made['town.vox'].length, 3 * 262144);
  // Another story, another town: a text change alone leaves the stamp.
  const moved = story(); moved.places[4].x = 11;
  assert.equal(JSON.parse(make(JSON.stringify(moved))['town.json'].toString()).story, stamp(moved));
  const reworded = story(); reworded.residents[0].chat = 'A new line.'; reworded.quests[3].news = 'News';
  assert.equal(JSON.parse(make(JSON.stringify(reworded))['town.json'].toString()).story, stamp(story()));
});

test('a story the code cannot play is refused, naming the entry', () => {
  const refused = [
    [(s) => { s.places[1].sign = 'buns'; }, /places\[1\]\.sign must be 1 to 8 capitals/],
    [(s) => { s.places[1].tool = ''; }, /places\[1\]\.tool must be text/],
    [(s) => { s.places[0].tool = 'brush'; }, /places\[0\]\.item must be text/],
    [(s) => { s.places[1].tool = 'paint-set'; }, /\.tool is already sold/],
    [(s) => { s.places[1].price = -1; }, /places\[1\]\.price must be a whole number/],
    [(s) => { delete s.park.z; }, /park\.z must be a number/],
    [(s) => { s.coins[1].id = s.coins[0].id; }, /coins\[1\]\.id must be unique/],
    [(s) => { s.residents[3].kind = 'owl'; }, /story\.json: residents\[3\]\.kind must be one of: bun, cat, bear, fox/],
    [(s) => { s.residents[1].name = s.residents[0].name; }, /residents\[1\]\.name is another resident's name too: Mum/],
    [(s) => { delete s.residents[2].hint; }, /residents\[2\]\.hint must be text, and not empty/],
    [(s) => { s.player.scale = 0; }, /player\.scale must be more than 0/],
    [(s) => { s.places[0].roof = 'red'; }, /places\[0\]\.roof must be a colour of six hex digits/],
    [(s) => { s.places[1].id = 'home'; }, /places\[1\]\.id is another place's id too: home/],
    [(s) => { s.places[3].x = '4'; }, /places\[3\]\.x must be a number/],
    [(s) => { s.rides[0].type = 'boat'; }, /rides\[0\]\.type must be one of: bike, car/],
    [(s) => { s.deposits.pop(); }, /story\.deposits must have 3 entries: the game's code plays that many/],
    [(s) => { s.quests.pop(); }, /story\.quests must have 10 entries: the game's code plays that many/],
    [(s) => { s.quests[2].goal = 'Nobody'; }, /quests\[2\]\.goal must be a resident's name, "ore", "forge", "cave" or ""; it is "Nobody"/],
    [(s) => { s.quests[0].speech[3] = { puzzle: 99 }; }, /quests\[0\]\.speech\[3\]\.puzzle must be a whole number from 0 to 8/],
    [(s) => { s.quests[0].speech[0] = 7; }, /quests\[0\]\.speech\[0\] must be a line of speech or \{"puzzle": n\}/],
    [(s) => { s.puzzles[0].b = 0; }, /puzzles\[0\] must have an answer from 1 to 10; this one's is -2/],
    [(s) => { s.puzzles.length = 8; }, /story\.puzzles must have at least 9 entries/],
    [(s) => { delete s.hints.fade; }, /hints\.fade must be text, and not empty/],
    [(s) => { s.numbers.pop(); }, /story\.numbers must have 10 entries/],
    [(s) => { s.encore.who = 'Nobody'; }, /encore\.who must be a resident's name/],
    [(s) => { s.version = 2; }, /story\.json: version must be 1/],
  ];
  for (const [change, message] of refused) assert.throws(() => make(changed(change)), message);
  assert.throws(() => make('{"version":1,'), /story\.json: the file is not JSON/);
});

test('a line with no recording is found, so that it can be said to whoever changed it', () => {
  const s = story();
  // Whatever the committed story has recorded, a new line has no recording
  // and every other line is as it was.
  const before = unvoiced(s);
  s.residents[0].chat = 'A line nobody has recorded.';
  s.quests[0].speech[0] = 'Nor this one.';
  assert.deepEqual(unvoiced(s).filter((line) => !before.includes(line)), ['A line nobody has recorded.', 'Nor this one.']);
});
