#!/usr/bin/env node
"use strict";
/* Reference frames for scripted play (docs/scripted-play.md).

   build/chirky-play produces frames.txt, sounds.txt and PPM frames. This tool
   only reads and writes files, so it also works as `NODE=node.exe` under WSL:
     check   <references> <captures>   compare every scenario, write visual diffs
     record  <reference> <capture> <second capture>   approve a capture as the reference
     compare <capture A> <capture B>   A/B two captured runs
     png     <capture>                 convert captured PPM frames to PNG for viewing
     sheet   <capture or reference>    one image of every frame in a directory, for review */
const fs = require("node:fs");
const path = require("node:path");
const zlib = require("node:zlib");

const CRC = new Int32Array(256).map((_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  return c;
});
function crc32(buffer) {
  let c = -1;
  for (const byte of buffer) c = CRC[(c ^ byte) & 255] ^ (c >>> 8);
  return (c ^ -1) >>> 0;
}

/* 8-bit RGB, no filtering: small for flat pixel art and trivially lossless. */
function encodePng({ width, height, rgb }) {
  const raw = Buffer.alloc((width * 3 + 1) * height);
  for (let y = 0; y < height; y++)
    rgb.copy(raw, y * (width * 3 + 1) + 1, y * width * 3, (y + 1) * width * 3);
  const chunk = (type, data) => {
    const body = Buffer.concat([Buffer.from(type, "latin1"), data]);
    const out = Buffer.alloc(body.length + 8);
    out.writeUInt32BE(data.length, 0);
    body.copy(out, 4);
    out.writeUInt32BE(crc32(body), body.length + 4);
    return out;
  };
  const header = Buffer.alloc(13);
  header.writeUInt32BE(width, 0);
  header.writeUInt32BE(height, 4);
  header.set([8, 2, 0, 0, 0], 8);
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", header),
    chunk("IDAT", zlib.deflateSync(raw, { level: 9 })), chunk("IEND", Buffer.alloc(0))]);
}

/* Any 8-bit RGB/RGBA non-interlaced PNG, so an optimised or re-saved reference still reads. */
function decodePng(file) {
  const data = fs.readFileSync(file);
  if (data.length < 8 || data.readUInt32BE(0) !== 0x89504e47) throw new Error(`${file}: not a PNG`);
  let width = 0, height = 0, channels = 0;
  const parts = [];
  for (let at = 8; at + 8 <= data.length;) {
    const length = data.readUInt32BE(at), type = data.toString("latin1", at + 4, at + 8);
    const body = data.subarray(at + 8, at + 8 + length);
    if (type === "IHDR") {
      width = body.readUInt32BE(0);
      height = body.readUInt32BE(4);
      channels = body[9] === 2 ? 3 : body[9] === 6 ? 4 : 0;
      if (body[8] !== 8 || !channels || body[12]) throw new Error(`${file}: only 8-bit RGB/RGBA, non-interlaced PNG is supported`);
    } else if (type === "IDAT") parts.push(body);
    at += length + 12;
  }
  const raw = zlib.inflateSync(Buffer.concat(parts)), stride = width * channels;
  const rows = Buffer.alloc(stride * height), rgb = Buffer.alloc(width * height * 3);
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (stride + 1)];
    for (let x = 0; x < stride; x++) {
      const left = x >= channels ? rows[y * stride + x - channels] : 0;
      const up = y ? rows[(y - 1) * stride + x] : 0;
      const corner = y && x >= channels ? rows[(y - 1) * stride + x - channels] : 0;
      let predicted = 0;
      if (filter === 1) predicted = left;
      else if (filter === 2) predicted = up;
      else if (filter === 3) predicted = (left + up) >> 1;
      else if (filter === 4) {
        const p = left + up - corner, a = Math.abs(p - left), b = Math.abs(p - up), c = Math.abs(p - corner);
        predicted = a <= b && a <= c ? left : b <= c ? up : corner;
      }
      rows[y * stride + x] = (raw[y * (stride + 1) + 1 + x] + predicted) & 255;
    }
  }
  for (let i = 0; i < width * height; i++) rows.copy(rgb, i * 3, i * channels, i * channels + 3);
  return { width, height, rgb };
}

function readPpm(file) {
  const data = fs.readFileSync(file);
  const header = /^P6\s+(\d+)\s+(\d+)\s+255\s/.exec(data.toString("latin1", 0, 32));
  if (!header) throw new Error(`${file}: not a binary PPM`);
  const width = Number(header[1]), height = Number(header[2]);
  const rgb = data.subarray(header[0].length, header[0].length + width * height * 3);
  if (rgb.length !== width * height * 3) throw new Error(`${file}: truncated`);
  return { width, height, rgb: Buffer.from(rgb) };
}

const frameName = (frame, extension) => `frame-${String(frame).padStart(6, "0")}.${extension}`;
const lines = file => fs.existsSync(file) ? fs.readFileSync(file, "utf8").split("\n").filter(Boolean) : null;
function framesIn(directory, extension) {
  if (!fs.existsSync(directory)) return [];
  return fs.readdirSync(directory).map(name => new RegExp(`^frame-(\\d{6})\\.${extension}$`).exec(name))
    .filter(Boolean).map(match => Number(match[1])).sort((a, b) => a - b);
}
function loadFrame(directory, frame) {
  const ppm = path.join(directory, frameName(frame, "ppm")), png = path.join(directory, frameName(frame, "png"));
  return fs.existsSync(ppm) ? readPpm(ppm) : fs.existsSync(png) ? decodePng(png) : null;
}
function firstDifference(a, b) {
  for (let i = 0; i < Math.max(a.length, b.length); i++) if (a[i] !== b[i]) return i;
  return -1;
}

function pixelDifference(reference, actual) {
  if (reference.width !== actual.width || reference.height !== actual.height)
    return { count: reference.width * reference.height, sized: true };
  let count = 0, left = Infinity, right = -1, top = Infinity, bottom = -1;
  for (let i = 0; i < reference.width * reference.height; i++)
    if (reference.rgb[i * 3] !== actual.rgb[i * 3] || reference.rgb[i * 3 + 1] !== actual.rgb[i * 3 + 1] ||
        reference.rgb[i * 3 + 2] !== actual.rgb[i * 3 + 2]) {
      const x = i % reference.width, y = (i / reference.width) | 0;
      count++;
      left = Math.min(left, x); right = Math.max(right, x); top = Math.min(top, y); bottom = Math.max(bottom, y);
    }
  return { count, left, right, top, bottom };
}

/* reference | actual | difference: changed pixels in magenta over the dimmed reference. */
function diffImage(reference, actual) {
  const { width, height } = reference, gap = 4, total = width * 3 + gap * 2;
  const rgb = Buffer.alloc(total * height * 3, 0x30);
  for (let y = 0; y < height; y++) for (let x = 0; x < width; x++) {
    const i = (y * width + x) * 3, row = y * total * 3;
    reference.rgb.copy(rgb, row + x * 3, i, i + 3);
    actual.rgb.copy(rgb, row + (width + gap + x) * 3, i, i + 3);
    const changed = reference.rgb[i] !== actual.rgb[i] || reference.rgb[i + 1] !== actual.rgb[i + 1] ||
      reference.rgb[i + 2] !== actual.rgb[i + 2];
    const grey = ((reference.rgb[i] * 3 + reference.rgb[i + 1] * 6 + reference.rgb[i + 2]) / 10 / 3) | 0;
    rgb.set(changed ? [255, 0, 255] : [grey, grey, grey], row + ((width + gap) * 2 + x) * 3);
  }
  /* A yellow box around the changed area, so that a single pixel can be found. */
  const { count, left, right, top, bottom } = pixelDifference(reference, actual);
  if (count) for (let y = top - 4; y <= bottom + 4; y++) for (let x = left - 4; x <= right + 4; x++) {
    const edge = y === top - 4 || y === bottom + 4 || x === left - 4 || x === right + 4;
    if (edge && x >= 0 && y >= 0 && x < width && y < height) rgb.set([255, 230, 0], (y * total + (width + gap) * 2 + x) * 3);
  }
  return encodePng({ width: total, height, rgb });
}

function describe(difference) {
  if (difference.sized) return "the image size changed";
  return `${difference.count} pixel${difference.count === 1 ? "" : "s"} differ, x ${difference.left}..${difference.right}, ` +
    `y ${difference.top}..${difference.bottom} from the top left`;
}

function toPng(directory) {
  const written = [];
  for (const frame of framesIn(directory, "ppm")) {
    const source = path.join(directory, frameName(frame, "ppm")), target = path.join(directory, frameName(frame, "png"));
    if (fs.existsSync(target) && fs.statSync(target).mtimeMs >= fs.statSync(source).mtimeMs) continue;
    const file = path.join(directory, frameName(frame, "png"));
    fs.writeFileSync(file, encodePng(readPpm(path.join(directory, frameName(frame, "ppm")))));
    written.push(file);
  }
  return written;
}

/* Every captured or reference frame of one run in a single image, in frame order, for review. */
function sheet(directory, columns = 3) {
  const frames = [...new Set(framesIn(directory, "png").concat(framesIn(directory, "ppm")))].sort((a, b) => a - b);
  if (!frames.length) throw new Error(`${directory}: no frames`);
  const images = frames.map(frame => loadFrame(directory, frame)), { width, height } = images[0], gap = 4;
  columns = Math.min(columns, images.length);
  const rows = Math.ceil(images.length / columns), total = columns * width + (columns - 1) * gap;
  const rgb = Buffer.alloc(total * (rows * height + (rows - 1) * gap) * 3, 0x30);
  images.forEach((image, index) => {
    const left = (index % columns) * (width + gap), top = ((index / columns) | 0) * (height + gap);
    for (let y = 0; y < height; y++) image.rgb.copy(rgb, ((top + y) * total + left) * 3, y * width * 3, (y + 1) * width * 3);
  });
  const file = path.join(directory, "sheet.png");
  fs.writeFileSync(file, encodePng({ width: total, height: rows * height + (rows - 1) * gap, rgb }));
  return { file, frames };
}

function scenarios(root) {
  const found = [];
  for (const group of fs.readdirSync(root, { withFileTypes: true }).filter(e => e.isDirectory()).map(e => e.name).sort())
    for (const name of fs.readdirSync(path.join(root, group), { withFileTypes: true }).filter(e => e.isDirectory()).map(e => e.name).sort())
      if (fs.existsSync(path.join(root, group, name, "scenario.conf"))) found.push(`${group}/${name}`);
  return found;
}

/* Returns the report lines for one scenario; empty means identical. */
function compareRun(reference, capture, label) {
  const report = [];
  const expected = lines(path.join(reference, "frames.txt")), actual = lines(path.join(capture, "frames.txt"));
  if (!actual) return [`${label}: no capture in ${capture} (run make play-test)`];
  if (!expected) return [`${label}: no reference yet. Review ${capture} and record it: make play-record SCENARIO=${label}`];
  toPng(capture);
  const frame = firstDifference(expected, actual);
  if (frame >= 0) {
    const describeLine = line => line ? `${line.split(" ")[1]} (${line.split(" ")[2]})` : "no such frame";
    report.push(`${label}: first differing frame ${frame} of ${actual.length}` +
      (expected.length !== actual.length ? ` (the reference has ${expected.length} frames)` : ""));
    report.push(`  reference ${describeLine(expected[frame])}, now ${describeLine(actual[frame])}`);
    if (fs.existsSync(path.join(capture, frameName(frame, "png"))))
      report.push(`  frame ${frame} as it is now: ${path.join(capture, frameName(frame, "png"))}`);
    if (frame > 0) report.push(`  frames 0..${frame - 1} are identical to the reference`);
  }
  let shown = false;
  for (const key of framesIn(reference, "png")) {
    const approved = decodePng(path.join(reference, frameName(key, "png"))), now = loadFrame(capture, key);
    if (!now) { report.push(`  key frame ${key}: not captured (is it beyond the end of the run?)`); continue; }
    const difference = pixelDifference(approved, now);
    if (!difference.count) continue;
    if (frame < 0) report.push(`${label}: key frame ${key} does not match frames.txt; the reference images are stale or were edited by hand`);
    if (shown) continue;
    shown = true;
    const file = path.join(capture, `diff-${String(key).padStart(6, "0")}.png`);
    fs.writeFileSync(file, diffImage(approved, now));
    report.push(`  first differing key frame ${key}: ${describe(difference)}`);
    report.push(`  reference | now | difference: ${file}`);
  }
  if (frame >= 0 && !shown)
    report.push("  no stored key frame differs: the change is between key frames. Add the frame to keys= at the last good commit, or A/B two runs with tools/play.cjs compare");
  const sounds = firstDifference(lines(path.join(reference, "sounds.txt")) || [], lines(path.join(capture, "sounds.txt")) || []);
  if (sounds >= 0) {
    const was = (lines(path.join(reference, "sounds.txt")) || [])[sounds], now = (lines(path.join(capture, "sounds.txt")) || [])[sounds];
    if (frame < 0) report.push(`${label}: every frame matches, sound events differ`);
    report.push(`  sound event ${sounds + 1} (frame volume path): reference "${was || "none"}", now "${now || "none"}"`);
  }
  return report;
}

function check(referenceRoot, captureRoot, only) {
  const all = scenarios(referenceRoot).filter(name => !only.length || only.includes(name));
  if (!all.length) throw new Error(`no scenarios under ${referenceRoot}`);
  let failed = 0;
  for (const name of all) {
    const report = compareRun(path.join(referenceRoot, name), path.join(captureRoot, name), name);
    if (report.length) { failed++; console.error("FAIL " + report.join("\n")); }
    else console.log(`ok   ${name}: ${lines(path.join(captureRoot, name, "frames.txt")).length} frames and ` +
      `${framesIn(path.join(referenceRoot, name), "png").length} key images identical`);
  }
  if (failed) {
    console.error(`\n${failed} of ${all.length} scripted-play scenarios differ from their approved reference.`);
    console.error("If the change is intended, look at the images above, then: make play-record SCENARIO=<group>/<name> (AGENTS.md, Scripted play).");
    return 1;
  }
  console.log(`Scripted play: ${all.length} scenarios identical to their references.`);
  return 0;
}

function record(reference, capture, again) {
  const first = lines(path.join(capture, "frames.txt")), second = lines(path.join(again, "frames.txt"));
  if (!first || !second) throw new Error("capture the scenario twice first (make play-record does)");
  const unstable = firstDifference(first, second);
  const soundsDiffer = firstDifference(lines(path.join(capture, "sounds.txt")) || [], lines(path.join(again, "sounds.txt")) || []) >= 0;
  if (unstable >= 0 || soundsDiffer) {
    console.error(`Not recorded: two identical runs disagree${unstable >= 0 ? ` from frame ${unstable}` : " on sound events"}.`);
    console.error(`The game or the host is not deterministic for this script. Compare ${capture} with ${again}.`);
    return 1;
  }
  const before = lines(path.join(reference, "frames.txt"));
  const keys = (lines(path.join(capture, "keys.txt")) || []).map(Number);
  for (const stale of framesIn(reference, "png").filter(frame => !keys.includes(frame)))
    fs.unlinkSync(path.join(reference, frameName(stale, "png")));
  const images = [];
  for (const key of keys) {
    const file = path.join(reference, frameName(key, "png")), image = readPpm(path.join(capture, frameName(key, "ppm")));
    /* Leave an identical image untouched so its bytes do not churn in git. */
    if (!fs.existsSync(file) || pixelDifference(decodePng(file), image).count) { fs.writeFileSync(file, encodePng(image)); images.push(file); }
  }
  fs.copyFileSync(path.join(capture, "frames.txt"), path.join(reference, "frames.txt"));
  fs.copyFileSync(path.join(capture, "sounds.txt"), path.join(reference, "sounds.txt"));
  const changed = before ? firstDifference(before, first) : 0;
  console.log(`Recorded ${reference}: ${first.length} frames, ${keys.length} key images` +
    (before ? changed < 0 ? ", unchanged" : `, changed from frame ${changed}` : ", new"));
  for (const file of images) console.log(`  review ${file}`);
  return 0;
}

function compare(a, b) {
  const first = lines(path.join(a, "frames.txt")), second = lines(path.join(b, "frames.txt"));
  if (!first || !second) throw new Error("both directories need a frames.txt written by chirky-play");
  const frame = firstDifference(first, second);
  if (frame < 0) { console.log(`Identical: ${first.length} frames.`); return 0; }
  console.error(`First differing frame ${frame} (${a}: ${first[frame] || "none"}; ${b}: ${second[frame] || "none"})`);
  const common = framesIn(a, "ppm").concat(framesIn(a, "png")).filter(f => loadFrame(b, f));
  for (const key of [...new Set(common)].sort((x, y) => x - y)) {
    const difference = pixelDifference(loadFrame(a, key), loadFrame(b, key));
    if (!difference.count) continue;
    const file = path.join(b, `diff-${String(key).padStart(6, "0")}.png`);
    fs.writeFileSync(file, diffImage(loadFrame(a, key), loadFrame(b, key)));
    console.error(`First differing captured frame ${key}: ${describe(difference)}\n  A | B | difference: ${file}`);
    return 1;
  }
  console.error("No frame captured in both runs differs; capture both with --capture=all or include that frame.");
  return 1;
}

function main(argv) {
  const [command, ...rest] = argv;
  if (command === "check" && rest.length >= 2) return check(rest[0], rest[1], rest.slice(2));
  if (command === "record" && rest.length === 3) return record(...rest);
  if (command === "compare" && rest.length === 2) return compare(...rest);
  if (command === "sheet" && rest.length === 1) {
    const { file, frames } = sheet(rest[0]);
    console.log(`${file}: frames ${frames.join(", ")} (left to right, top to bottom)`);
    return 0;
  }
  if (command === "png" && rest.length === 1) { for (const file of toPng(rest[0])) console.log(file); return 0; }
  console.error("usage: play.cjs check <references> <captures> [group/name...] | record <reference> <capture> <second capture> | compare <A> <B> | png <capture> | sheet <capture or reference>");
  return 2;
}

if (require.main === module) {
  try { process.exitCode = main(process.argv.slice(2)); }
  catch (error) { console.error(`play.cjs: ${error.message}`); process.exitCode = 2; }
}
module.exports = { encodePng, decodePng, readPpm, pixelDifference, diffImage, compareRun, scenarios };
