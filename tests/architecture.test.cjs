"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const test = require("node:test");
const { gameCatalog, ROOT } = require("../tools/game-catalog");

function source(relative) {
  return fs.readFileSync(path.join(ROOT, relative), "utf8");
}

test("portable ABI and games do not depend on platform headers", () => {
  const files = ["include/chirky.h",...fs.readdirSync(path.join(ROOT,"src")).filter(name=>/\.[ch]$/.test(name)).map(name=>"src/"+name)];
  for (const entry of fs.readdirSync(path.join(ROOT, "games"), { withFileTypes:true })) {
    if (!entry.isDirectory()) continue;
    for (const file of fs.readdirSync(path.join(ROOT, "games", entry.name)))
      if (/\.[ch]$/.test(file)) files.push(`games/${entry.name}/${file}`);
  }
  const forbidden = /__EMSCRIPTEN__|<emscripten(?:\/|\.h)|<linux\/|<pthread\.h>|<dlfcn\.h>|<sys\/socket\.h>/;
  for (const file of files)
    assert.doesNotMatch(source(file), forbidden, file);
});

test("every platform host uses the shared lifecycle and viewport", () => {
  for (const file of ["src/platform/linux/host.c", "src/platform/web/host.c", "src/platform/headless/host.c"]) {
    const text = source(file);
    assert.match(text, /#include "runtime\.h"/, file);
    assert.match(text, /#include "viewport\.h"/, file);
    for (const call of ["chirky_runtime_start", "chirky_runtime_stop",
      "chirky_runtime_update", "chirky_runtime_render"])
      assert.match(text, new RegExp(`\\b${call}\\b`), `${file}: ${call}`);
  }
});

test("a browser's picture is the whole frame and a Pi's is the calibrated part of it", () => {
  /* No overscan in a browser: no margin, no offset and no setting for one. */
  const web = source("src/platform/web/host.c");
  assert.match(web, /\.screen_width=CHIRKY_FRAMEBUFFER_WIDTH,\.screen_height=CHIRKY_FRAMEBUFFER_HEIGHT,/);
  assert.doesNotMatch(web, /CHIRKY_SAFE_|CHIRKY_VIEWPORT_|safe_x|safe_y/);
  assert.doesNotMatch(source("web/player.js") + source("web/shell.js"), /safe_x|safe_y|CONSOLE_CAN_DISPLAY/);
  assert.doesNotMatch(source("src/platform/web/console_bridge.h"), /CONSOLE_CAN_DISPLAY/);
  /* The Pi and scripted play keep the shared default margins. */
  assert.match(source("src/viewport.h"), /CHIRKY_SAFE_X = 16,\s*CHIRKY_SAFE_Y = 12,/);
  assert.match(source("src/platform/linux/host.c"), /host->safe_x=CHIRKY_SAFE_X; host->safe_y=CHIRKY_SAFE_Y;/);
  assert.match(source("src/platform/headless/host.c"), /safe_x=CHIRKY_SAFE_X,safe_y=CHIRKY_SAFE_Y/);
});

test("console decisions have one portable owner and both adapters consume it",()=>{
  for(const file of ['src/platform/linux/host.c','src/platform/web/console_bridge.h']) {
    const text=source(file);
    for(const name of ['chirky_console_update','chirky_console_render','chirky_console_launch','chirky_console_home','chirky_console_capture'])
      assert(text.includes(name),`${file} must consume ${name}`);
    assert.doesNotMatch(text,/\b(console_menu_update|setup_begin|setup_release)\s*\(/,'platform adapters must not duplicate console transitions');
  }
  assert.doesNotMatch(source('web/index.html'),/<nav|<dialog/,'console menus belong inside the framebuffer');
  assert.match(source('Makefile'),/-sMAIN_MODULE=1/);
  assert.match(source('Makefile'),/-sSIDE_MODULE=2/);
  assert.match(source('web/player.js'),/preinitializedWebGLContext:displayContext/);
  assert.doesNotMatch(source('web/player.js'),/createModule\(nextId\)|runtime!==shell/,'games use the persistent host');
});

test("production browser plumbing contains no hand-maintained game ids", () => {
  const plumbing = ["web/player.js", "tools/web-assets.js", "tools/web-package.cjs",
    "dashboard/server.js"];
  for (const file of plumbing) {
    const text = source(file);
    for (const game of gameCatalog().games)
      assert(!text.includes(`"${game.id}"`) && !text.includes(`'${game.id}'`),
        `${file} hardcodes ${game.id}`);
  }
});

test("direct presentation stays a Linux-only host extension", () => {
  const header = source("src/platform/linux/chirky_scanout.h");
  const includes = [...header.matchAll(/^\s*#\s*include\s+(\S+)/gm)].map(match => match[1]);
  assert.deepEqual(includes, ["<stdint.h>"], "modules built elsewhere include the header on its own");
  assert.match(header, /extern "C"/);
  assert.match(source("src/platform/linux/host.c"), /dlsym\(host->game_library, "chirky_scanout_v1"\)/);

  const portable = ["web/player.js"];
  for (const directory of ["include", "src", "src/platform/web"])
    for (const name of fs.readdirSync(path.join(ROOT, directory)))
      if (/\.[ch]$/.test(name)) portable.push(`${directory}/${name}`);
  for (const entry of fs.readdirSync(path.join(ROOT, "games"), { withFileTypes:true })) {
    if (!entry.isDirectory()) continue;
    for (const name of fs.readdirSync(path.join(ROOT, "games", entry.name)))
      if (/\.[ch]$/.test(name)) portable.push(`games/${entry.name}/${name}`);
  }
  for (const file of portable)
    assert.doesNotMatch(source(file), /chirky_scanout/i, `${file} must not depend on the Linux extension`);
  assert.doesNotMatch(source("include/chirky.h"), /scanout/i);

  // The host decides from the module's exports and its own state, never from which game is loaded.
  for (const name of fs.readdirSync(path.join(ROOT, "src/platform/linux"))) {
    const text = source(`src/platform/linux/${name}`);
    for (const game of gameCatalog().games)
      assert(!text.includes(`"${game.id}"`), `src/platform/linux/${name} names ${game.id}`);
  }
});

test("the console's Mesa is optional and no installation step removes it", () => {
  // The unit takes the library path from a file inside the Mesa directory and
  // names no path itself: with the directory gone the host starts on the
  // system's Mesa, with nothing else to undo.
  const unit = source("deploy/chirky.service");
  assert.match(unit, /^EnvironmentFile=-\/home\/retro\/chirky\/mesa\/environment$/m);
  assert.doesNotMatch(unit, /^Environment=|LD_LIBRARY_PATH|GBM_BACKENDS_PATH/m);
  assert.match(source("tools/pi-mesa/install.sh"), /LD_LIBRARY_PATH=%s\/mesa\\nGBM_BACKENDS_PATH=%s\/mesa\\n/);

  // The dashboard and the installer copy named source directories over the
  // checkout and delete only what they name. <root>/mesa is in neither list.
  const server = source("dashboard/server.js");
  const copied = server.match(/const sources = \[([^\]]*)\]/);
  assert.ok(copied, "the dashboard's deploy list");
  assert.doesNotMatch(copied[1], /mesa/);
  assert.doesNotMatch(source("provision/install.ps1"), /mesa/);
  const removals = [];
  for (const file of ["dashboard/server.js", "Makefile", "deploy/install-service.sh",
    "provision/install-chirky.sh", "provision/provision-pi.sh"])
    for (const match of source(file).matchAll(/\brm\s+-[a-zA-Z]*\s[^;&|`\n]*/g)) removals.push(`${file}: ${match[0].trim()}`);
  assert.ok(removals.length >= 3, "the removal commands were found");
  for (const removal of removals) {
    assert.doesNotMatch(removal, /mesa/, removal);
    assert.doesNotMatch(removal, /remoteRoot\}?\s*$|project_root"?\s*$/, removal);
  }
  assert.match(source("Makefile"), /^clean:\n\trm -rf build$/m);
});
