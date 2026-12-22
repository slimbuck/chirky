"use strict";
/* The scripted-play comparison itself: a changed frame must fail, name the
   first differing frame and leave a visual diff. Uses synthetic captures so it
   does not depend on any game. */
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const test = require("node:test");
const { execFileSync, spawnSync } = require("node:child_process");
const play = require("../tools/play.cjs");

const TOOL = path.join(__dirname, "..", "tools", "play.cjs");
const W = 320, H = 240;

function image(marks = []) {
  const rgb = Buffer.alloc(W * H * 3, 20);
  for (const [x, y] of marks) rgb.set([250, 200, 10], (y * W + x) * 3);
  return { width: W, height: H, rgb };
}
function ppm(file, picture) {
  fs.writeFileSync(file, Buffer.concat([Buffer.from(`P6\n${W} ${H}\n255\n`), picture.rgb]));
}
/* A run of four frames in the files chirky-play writes; changed frames get a different hash. */
function capture(directory, { changedFrom = Infinity, marks = [], sound = "000002 100 games/x/jump.wav" } = {}) {
  fs.mkdirSync(directory, { recursive: true });
  const lines = [];
  for (let frame = 0; frame < 4; frame++) {
    lines.push(`${String(frame).padStart(6, "0")} ${(frame >= changedFrom ? "bad0" : "0000") + String(frame).padStart(12, "0")} game`);
    ppm(path.join(directory, `frame-00000${frame}.ppm`), image(frame >= changedFrom ? marks : []));
  }
  fs.writeFileSync(path.join(directory, "frames.txt"), lines.join("\n") + "\n");
  fs.writeFileSync(path.join(directory, "sounds.txt"), sound + "\n");
  fs.writeFileSync(path.join(directory, "keys.txt"), "0\n3\n");
}
function workspace(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "chirky-play-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const reference = path.join(root, "references", "demo", "run");
  fs.mkdirSync(reference, { recursive: true });
  fs.writeFileSync(path.join(reference, "scenario.conf"), "game=demo\ninput=4:0\nkeys=0,3\n");
  capture(path.join(root, "first"));
  capture(path.join(root, "second"));
  execFileSync(process.execPath, [TOOL, "record", reference, path.join(root, "first"), path.join(root, "second")]);
  return { root, reference };
}
const check = root => spawnSync(process.execPath, [TOOL, "check", path.join(root, "references"), path.join(root, "captures")], { encoding: "utf8" });

test("PNG round trip is lossless", () => {
  const picture = image([[0, 0], [319, 239], [7, 100]]);
  const file = path.join(fs.mkdtempSync(path.join(os.tmpdir(), "chirky-png-")), "a.png");
  fs.writeFileSync(file, play.encodePng(picture));
  const decoded = play.decodePng(file);
  assert.equal(decoded.width, W);
  assert.equal(decoded.height, H);
  assert.equal(Buffer.compare(decoded.rgb, picture.rgb), 0);
  fs.rmSync(path.dirname(file), { recursive: true, force: true });
});

test("an identical capture passes and a recorded reference keeps only its key frames", t => {
  const { root, reference } = workspace(t);
  assert.deepEqual(fs.readdirSync(reference).sort(),
    ["frame-000000.png", "frame-000003.png", "frames.txt", "scenario.conf", "sounds.txt"]);
  capture(path.join(root, "captures", "demo", "run"));
  const result = check(root);
  assert.equal(result.status, 0, result.stderr);
  assert.match(result.stdout, /ok {3}demo\/run: 4 frames and 2 key images identical/);
});

test("a changed frame fails with the first differing frame and a visual diff", t => {
  const { root } = workspace(t);
  const out = path.join(root, "captures", "demo", "run");
  capture(out, { changedFrom: 2, marks: [[40, 30], [41, 30]] });
  const result = check(root);
  assert.equal(result.status, 1);
  assert.match(result.stderr, /FAIL demo\/run: first differing frame 2 of 4/);
  assert.match(result.stderr, /frames 0\.\.1 are identical to the reference/);
  assert.match(result.stderr, /first differing key frame 3: 2 pixels differ, x 40\.\.41, y 30\.\.30/);
  assert.match(result.stderr, /make play-record SCENARIO=/);
  const diff = play.decodePng(path.join(out, "diff-000003.png"));
  assert.equal(diff.width, W * 3 + 8);
  const pixel = (x, y) => [...diff.rgb.subarray((y * diff.width + x) * 3, (y * diff.width + x) * 3 + 3)];
  assert.deepEqual(pixel(40, 30), [20, 20, 20], "reference panel");
  assert.deepEqual(pixel(W + 4 + 40, 30), [250, 200, 10], "current panel");
  assert.deepEqual(pixel((W + 4) * 2 + 40, 30), [255, 0, 255], "difference panel");
  assert.ok(fs.existsSync(path.join(out, "frame-000002.png")), "the first differing frame is converted for viewing");
});

test("sound events are part of the reference", t => {
  const { root } = workspace(t);
  capture(path.join(root, "captures", "demo", "run"), { sound: "000003 100 games/x/jump.wav" });
  const result = check(root);
  assert.equal(result.status, 1);
  assert.match(result.stderr, /every frame matches, sound events differ/);
  assert.match(result.stderr, /reference "000002 100 games\/x\/jump\.wav", now "000003 100 games\/x\/jump\.wav"/);
});

test("a hand-edited reference image is reported as stale", t => {
  const { root, reference } = workspace(t);
  fs.writeFileSync(path.join(reference, "frame-000003.png"), play.encodePng(image([[5, 5]])));
  capture(path.join(root, "captures", "demo", "run"));
  const result = check(root);
  assert.equal(result.status, 1);
  assert.match(result.stderr, /key frame 3 does not match frames\.txt/);
});

test("recording refuses a run that is not repeatable", t => {
  const { root, reference } = workspace(t);
  capture(path.join(root, "second"), { changedFrom: 1 });
  const result = spawnSync(process.execPath, [TOOL, "record", reference, path.join(root, "first"), path.join(root, "second")], { encoding: "utf8" });
  assert.equal(result.status, 1);
  assert.match(result.stderr, /Not recorded: two identical runs disagree from frame 1/);
});
