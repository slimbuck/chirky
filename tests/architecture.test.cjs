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
    for(const name of ['chirky_console_update','chirky_console_render','chirky_console_launch','chirky_console_capture'])
      assert(text.includes(name),`${file} must consume ${name}`);
    assert.doesNotMatch(text,/\b(console_menu_update|setup_begin|setup_release)\s*\(/,'platform adapters must not duplicate console transitions');
  }
  // A command from outside (the control pipe, the developer link) changes
  // screens in the one shared place, for both hosts.
  for(const name of ['chirky_console_home','chirky_console_launch','chirky_console_open'])
    assert(source('src/link.c').includes(name),`src/link.c must consume ${name}`);
  assert.doesNotMatch(source('web/index.html'),/<nav|<dialog/,'console menus belong inside the framebuffer');
  assert.match(source('Makefile'),/-sMAIN_MODULE=1/);
  assert.match(source('Makefile'),/-sSIDE_MODULE=2/);
  assert.match(source('web/player.js'),/preinitializedWebGLContext:displayContext/);
  assert.doesNotMatch(source('web/player.js'),/createModule\(nextId\)|runtime!==shell/,'games use the persistent host');
});

test("a console is linked to a workshop only where a workshop says so", () => {
  // The page as built and published names no workshop; the workshop adds the
  // one line as it serves the page, and the player opens nothing without it.
  assert.doesNotMatch(source("web/index.html"), /chirky-workshop/);
  assert.match(source("workshop/server.js"), /<meta name="chirky-workshop" content="\$\{LINK\}">/);
  const player = source("web/player.js");
  assert.match(player, /const workshopLink=document\.querySelector\('meta\[name="chirky-workshop"\]'\)\?\.content;/);
  assert.match(player, /function startLink\(\)\{\s*if\(!workshopLink\)return;/);
  assert.equal([...player.matchAll(/\/api\//g)].length, 0, "the player holds no workshop address of its own");
  // One command language: the control pipe, the socket and the browser all
  // go through the shared code, and neither host parses a command itself.
  assert.match(source("src/platform/linux/host.c"), /chirky_link_command\(host_link\(host\),line,0,NULL,0,&reply\)/);
  for (const file of ["src/platform/linux/host.c", "src/platform/web/host.c", "src/platform/web/link_bridge.h"])
    assert.doesNotMatch(source(file), /strcmp\([a-z_]+,"(launch|menu|reload|snapshot)"\)/, file);
  for (const file of ["src/link.c", "src/link.h"])
    assert.doesNotMatch(source(file), /#include <(sys\/|unistd|emscripten|poll|fcntl)/, file);
});

test("live updates build before they send, and only to consoles that follow", () => {
  const live = source("workshop/live.js");
  // Both builds, then the consoles: an edit that does not compile reaches nobody.
  const builds = live.indexOf("await this.buildWeb()"), sends = live.indexOf("await this.installPi(");
  assert.ok(builds > 0 && live.indexOf("await this.buildPi()") < builds && builds < sends);
  assert.match(live, /this\.following = new Set\(\)/, "every console starts pinned");
  // One way onto a Pi, and a tab is only ever told to take what is served.
  assert.doesNotMatch(live, /\bssh\b|\bscp\b|child_process/);
  assert.match(source("workshop/server.js"), /installPi:installBuild,updateTab/);
  // The player takes a new build through the link's services, and a
  // published page has no way to be told to.
  assert.match(source("web/player.js"), /onLinkRefresh:startAgain,onLinkUpdate:update/);
  assert.match(source("src/platform/web/link_bridge.h"), /\.refresh=link_refresh_service,\s*\.reload=link_reload_service,\.restart=link_restart_service,\.update=link_update_service/);
});

test("production browser plumbing contains no hand-maintained game ids", () => {
  const plumbing = ["web/player.js", "tools/web-assets.js", "tools/web-package.cjs",
    "workshop/server.js"];
  for (const file of plumbing) {
    const text = source(file);
    for (const game of gameCatalog().games)
      assert(!text.includes(`"${game.id}"`) && !text.includes(`'${game.id}'`),
        `${file} hardcodes ${game.id}`);
  }
});

test("a game has one way to the screen: the host's calls, in the host's context", () => {
  // No game presents its own frames: there is no buffer a module flips to on
  // the Pi and no program in the page that hands the console finished frames.
  // A game that needs more than the drawing calls uses the GPU service.
  const hosts = ["web/player.js", "tools/game-catalog.js", "tools/web-assets.js", "tools/web-package.cjs"];
  for (const directory of ["include", "src", "src/platform/web", "src/platform/linux", "src/platform/headless"])
    for (const name of fs.readdirSync(path.join(ROOT, directory)))
      if (/\.[ch]$/.test(name)) hosts.push(`${directory}/${name}`);
  for (const file of hosts)
    assert.doesNotMatch(source(file), /chirky_scanout|web_program|browser_program|onProgram/i,
      `${file} has a presentation path of a game's own`);
  for (const entry of fs.readdirSync(path.join(ROOT, "games"), { withFileTypes:true })) {
    if (!entry.isDirectory()) continue;
    assert(!fs.existsSync(path.join(ROOT, "games", entry.name, "web")), `games/${entry.name}/web: a game ships no browser code`);
    assert.doesNotMatch(source(`games/${entry.name}/game.conf`), /^browser_program=/m);
  }

  // The host decides from the manifest and its own state, never from which game is loaded.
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

  // A deploy touches only the folders a build owns, and the installer copies
  // named source directories. <root>/mesa is in neither list.
  const deploy = require("../workshop/deploy");
  assert.deepEqual(deploy.OWNED, ["build/", "games/", "assets/", "deploy/", "tools/"]);
  for (const name of ["mesa/environment", "mesa/libgbm.so.1", "config/host.conf", "saves/bb-town/progress"])
    assert.equal(deploy.owned(name), false, name);
  assert.doesNotMatch(source("provision/install.ps1"), /mesa/);
  const removals = [];
  for (const file of ["workshop/server.js", "workshop/deploy.js", "Makefile", "deploy/install-service.sh",
    "provision/install-chirky.sh", "provision/provision-pi.sh"])
    for (const match of source(file).matchAll(/\brm\s+-[a-zA-Z]*\s[^;&|`\n]*/g)) removals.push(`${file}: ${match[0].trim()}`);
  assert.ok(removals.length >= 3, "the removal commands were found");
  for (const removal of removals) {
    assert.doesNotMatch(removal, /mesa/, removal);
    assert.doesNotMatch(removal, /remoteRoot\}?\s*$|project_root"?\s*$/, removal);
  }
  assert.match(source("Makefile"), /^clean:\n\trm -rf build$/m);
});
