// The frame: what the renderer is handed each time round, the town's files,
// and the loop that reads the buttons, steps the game and draws.
// (Script lines 657-668, 706-864, 4913-4941 and 5735-6041.)
#pragma once
#include "model.h"
#include "json.h"
#include "vista.h"
#include "valley.h"

namespace bb { namespace {
// ---- The command line (script lines 21-23, 4913-4919) -----------------------
// The engine uses Chirky's calibrated logical viewport.
static bool tv = false;
double innerWidth = 298, innerHeight = 222;
static bool travel = false, lap = false, realDrive = false, pipelined = false;
static double driveTime = 0;
bool interfaceOn = true;
Json fresh;

// What the game logs: beside the console's own log there, to the terminal otherwise.
static void logLine(const Text &line) { fprintf(tv ? stderr : stdout, "%s\n", line.c_str()); fflush(tv ? stderr : stdout); }
// Number(text) || otherwise.
static double numberOr(const Text &text, double otherwise) { char *end; double v = strtod(text.c_str(), &end); return end == text.c_str() || *end || v == 0 || v != v ? otherwise : v; }
static double number(const Text &text) { return text.empty() ? 0 : strtod(text.c_str(), nullptr); }

// The speech clock: the wall clock on the console, where the voice plays in
// real time; stepped with the frame otherwise, so a scripted run repeats.
static double frameClock = 0;
double speechClock() { return tv ? wallClock() : frameClock; }

// ---- What the camera sees -------------------------------------------------
Mat vp = mat4::create();
Vec3 eye = {0, 0, 0}, focus = {0, 0, 0};
// Where a point in the world is on the screen: x, y in pixels and its depth.
Vec3 project(double x, double y, double z) {
  Vec4 p = vec4::transformMat4({x, y, z, 1}, vp);
  return {((1 + p[0] / p[3]) * innerWidth) / 2, ((1 - p[1] / p[3]) * innerHeight) / 2, p[3]};
}

static std::vector<uint8_t> pixels;

// A room or the cave is a few hundred parts. The renderer keeps the town
// resident and takes every other scene's scenery with the live parts.
const std::vector<float> &liveScenery(World &w) {
  if (!w.packed) {
    std::vector<Item *> all;
    for (auto &type : w.byType) all.insert(all.end(), type.second.begin(), type.second.end());
    w.live.assign(all.size() * 24, 0);
    pack(all, 0, w.live.data());
    w.packed = true;
  }
  return w.live;
}

// ---- One frame to the renderer ---------------------------------------------
struct FrameResult { bool refresh = false; double ms[7] = {}, triangles = 0, shadow = 0, geometry = 0, upload = 0; };
// Why the renderer stopped, in its words if it gave any.
static Text rendererSaid(const char *otherwise) { const char *why = bb_error(); return why && *why ? why : otherwise; }
static World *lastScene = nullptr;
static int frameCount = 0;
static double lastHour = -1;
static float uni[380 + 4];
static uint8_t hiddenIds[4096];
static double times[16];

FrameResult renderFrame(World &world, double hour, double t, const std::vector<Group> &hidden, double poseStep) {
  if (world.lights.size() > 64) { fail("Too many lamps"); return {}; }
  double a = ((hour - 6) * TAU) / 24, elev = sin(a), day = clamp(elev * 5 + 0.52), high = clamp(elev * 1.58),
         lamps = world.room ? 1 : clamp(1.13 - 3.6 * elev, 0.02, 1);
  Vec3 sun = vec3::normalize({-cos(a) * 0.92, max(0.28, abs(elev) * 1.19), 0.46 + 0.38 * sin(a)});
  MatD ortho, view, shadowVP, inverse;
  mat4::orthoZO(ortho, -22, 22, -22, 22, 0.1, 100);
  Vec3 center = {round(focus[0] * 5) / 5, round(focus[1] * 5) / 5, round(focus[2] * 5) / 5};
  mat4::lookAt(view, vec3::scaleAndAdd(center, sun, 48), center, {0, 1, 0});
  mat4::multiply(shadowVP, ortho, view);
  for (int i = 0; i < 16; i++) uni[i] = vp[i];
  for (int i = 0; i < 16; i++) uni[16 + i] = shadowVP[i];
  if (!mat4::invert(inverse, vp)) { fail("The view cannot be inverted"); return {}; }
  for (int i = 0; i < 16; i++) uni[32 + i] = inverse[i];
  const double block[16] = {eye[0], eye[1], eye[2], t, sun[0], sun[1], sun[2], day, high, lamps, (double)world.room, (double)world.lights.size(),
                            innerWidth, innerHeight, roughness, (double)silverFinish};
  for (int i = 0; i < 16; i++) uni[48 + i] = block[i];
  for (size_t i = 0; i < world.lights.size(); i++) {
    const Vec4 &l = world.lights[i];
    uni[64 + i * 4] = l[0]; uni[65 + i * 4] = l[1]; uni[66 + i * 4] = l[2]; uni[67 + i * 4] = l[3] * lamps;
  }
  bool refresh = &world != lastScene || abs(hour - lastHour) > 0.045 || frameCount % 30 == 0;
  // The script counted a frame only when it got as far as asking (`frame++ % 30`).
  if (&world == lastScene && !(abs(hour - lastHour) > 0.045)) frameCount++;
  uni[380] = focus[0]; uni[381] = focus[1]; uni[382] = focus[2]; uni[383] = yaw;
  if (!lastScene) {
    // The renderer is built around the town, with the town's lamps.
    if (&world != exterior) { fail("The first frame must be the town"); return {}; }
    std::vector<uint8_t> atlas = uiPixels();
    bb_uiAtlas(atlas.data(), uiAtlasWidth, uiAtlasHeight);
    std::vector<float> points(vertices.begin(), vertices.end());
    std::vector<unsigned> shapes;
    for (const Shape &m : meshes)
      for (int v : {m.start, m.count, m.low < 0 ? m.start : m.low, m.nLow < 0 ? m.count : m.nLow, m.flags}) shapes.push_back((unsigned)v);
    unsigned lab = 0;
    if (!hasArg("--resident-mesh")) lab |= BB_STREAM_MESH;
    if (hasArg("--stream-stats")) lab |= BB_STREAM_TRACE;
    if (bb_start((int)innerWidth, (int)innerHeight, points.data(), indices.data(), shapes.data(), (unsigned)meshes.size(), parts.data(), (unsigned)world.fixed,
                     world.vox.data(), uni, pipelined ? 2 : hasArg("--stages"), lab) != 1) {
      fail(rendererSaid("init failed"));
      return {};
    }
    lastScene = &world;
  }
  if (&world != lastScene) {
    bb_scene(world.vox.data(), &world == exterior);
    lastScene = &world;
  }
  if (refresh) lastHour = hour;
  memset(hiddenIds, 0, sizeof hiddenIds);
  for (const Group &id : hidden) hiddenIds[groupIndex(id)] = 1;
  bb_beginTown(uni, hiddenIds, refresh);
  populate(poseStep);
  framePose = false;
  if (&world != exterior) {
    const std::vector<float> &scenery = liveScenery(world);
    if (batch.size() + scenery.size() / 24 > (size_t)partLimit) { fail("Too many parts"); return {}; }
    std::copy(scenery.begin(), scenery.end(), parts.begin() + batch.size() * 24);
    batch.resize(batch.size() + scenery.size() / 24);
  }
  // Where each character and ride stands, for the soft shadow under it.
  {
    int i = 0;
    auto contact = [&](double x, double z, bool car) {
      // Slots 320..379 hold 15 contacts. The last four floats are camera data.
      if (i >= 15) return;
      float *c = uni + 320 + i * 4;
      if ((world.room || battle) && i > 0) { c[0] = 400; c[1] = 400; c[2] = 1; c[3] = 1; }
      else { c[0] = x; c[1] = z; c[2] = car ? 0.64 : 1.03; c[3] = car ? 0.59 : 1.34; }
      i++;
    };
    Critter h = pose(hero);
    if (playtime.active()) {
      Point p = playtime.centre();
      if (playtime.spinning()) contact(400, 400, false);
      else contact(p.x, p.z + 3.6*sin(playtime.angle()), false);
    } else contact(h.x, h.z, false);
    for (const Critter &r : residents) {
      if (dist(r, hero) > 19) continue;
      Critter p = pose(r);
      contact(p.x, p.z, false);
    }
    for (const Ride &v : rides) contact(v.x, v.z, v.type == "car");
    while (i < 15) contact(400, 400, false);
  }
  // The interface is laid out last, from this frame's camera and poses.
  // What is in reach changes slowly: look every fourth frame.
  if (!(nearTick++ & 3)) near = battle || playtime.active() ? std::optional<Option>() : nearest();
  drawInterface();
  // Whatever went wrong while the frame was posed, the renderer is not
  // handed what came of it.
  if (ending.over) return {};
  bb_uiQuads(uiData, (unsigned)uiCount);
  bb_uiCaps(capData, (unsigned)capCount);
  const int drawn = bb_paint(uni, parts.data(), (unsigned)batch.size(), hiddenIds, refresh, pixels.data(), times);
  if (drawn != 1) {
    // No reason given: the module is stopping the game.
    const char *why = bb_error();
    if (why && *why) fail(why);
    else leave(0);
    return {};
  }
  FrameResult r;
  r.refresh = refresh;
  for (int i = 0; i < 7; i++) r.ms[i] = times[i];
  r.triangles = times[7]; r.shadow = times[8]; r.geometry = times[9]; r.upload = times[10];
  return r;
}

// ---- The town's files (script lines 4920-4941) -------------------------------
// Compile the procedural town once per scene source change. Transform
// records are binary32, the same layout used by the native scene loader.
static Json groupJson(const Group &g) { return g[0] == '#' ? Json(atoi(g.c_str() + 1)) : Json(g); }
static Group jsonGroup(const Json &g) { return g.isNumber() ? groupNumber((int)g.number()) : g.str(); }
void compileTown() {
  World *w = town();
  std::vector<Item *> all;
  for (auto &type : w->byType) all.insert(all.end(), type.second.begin(), type.second.end());
  if (all.size() > partLimit) { fail("Too many scenery parts"); return; }
  const int fixed = pack(all, 0);
  Json state = Json::record(), obstacles = Json::list(), boxes = Json::list(), lights = Json::list(), names = Json::list(), shapes = Json::list();
  for (const Obstacle &o : w->obstacles) obstacles.push(Json::record().set("x", o.x).set("z", o.z).set("w", o.w).set("d", o.d).set("g", groupJson(o.g)));
  for (const GroupBox &g : w->groups) boxes.push(Json::record().set("x", g.x).set("z", g.z).set("w", g.w).set("d", g.d).set("h", g.h).set("id", groupJson(g.id)));
  for (const Vec4 &l : w->lights) lights.push(Json::list().push(l[0]).push(l[1]).push(l[2]).push(l[3]));
  state.set("obstacles", obstacles).set("groups", boxes).set("lights", lights).set("room", w->room).set("size", w->size);
  for (const Group &g : groups) names.push(groupJson(g));
  for (const Shape &m : meshes) shapes.push(m.name);
  Json manifest = Json::record();
  manifest.set("version", 2).set("story", townStamp()).set("state", state).set("fixed", fixed).set("seed", (double)seed).set("serial", serial).set("groups", names).set("meshes", shapes);
  writeFile("town.poses", parts.data(), (size_t)96 * fixed);
  writeFile("town.vox", w->vox.data(), w->vox.size());
  Text text = manifest.text();
  writeFile("town.json", text.data(), text.size());
  logLine("Compiled " + str(fixed) + " scenery parts and " + str((double)w->lights.size()) + " lights");
}
World *loadTown() {
  std::vector<uint8_t> text = readFile("town.json"), poses = readFile("town.poses"), vox = readFile("town.vox");
  Json meta = Json::parse(std::string_view((const char *)text.data(), text.size()));
  bool same = meta["meshes"].size() == meshes.size();
  for (size_t i = 0; same && i < meshes.size(); i++) same = meta["meshes"][i].str() == meshes[i].name;
  if (meta.bad() || meta["version"].number() != 2 || poses.size() > parts.size() * sizeof(float) ||
      meta["fixed"].number() * 96 != poses.size() || vox.size() != 3 * townTileBytes || !same) {
    fail("Recompile town");
    return nullptr;
  }
  // The files are the town of the buildings they were made from.
  if (meta["story"].str() != townStamp()) {
    fail("The town's files were made for other buildings than story.json has now: run make bb-town");
    return nullptr;
  }
  memcpy(parts.data(), poses.data(), poses.size());
  for (const Json &g : meta["groups"].items) groupIndex(jsonGroup(g));
  seed = (uint32_t)meta["seed"].number();
  serial = (int)meta["serial"].number();
  const Json &state = meta["state"];
  World *w = &worldsMade.emplace_back();
  for (const Json &o : state["obstacles"].items) w->obstacles.push_back({o["x"].number(), o["z"].number(), o["w"].number(), o["d"].number(), jsonGroup(o["g"])});
  for (const Json &g : state["groups"].items) w->groups.push_back({g["x"].number(), g["z"].number(), g["w"].number(), g["d"].number(), g["h"].number(), jsonGroup(g["id"])});
  for (const Json &l : state["lights"].items) w->lights.push_back({l[0].number(), l[1].number(), l[2].number(), l[3].number()});
  w->room = state["room"].truth();
  w->size = (int)state["size"].number();
  w->fixed = (int)meta["fixed"].number();
  w->vox = vox;
  return world = w;
}

// ---- Buttons and one step of play (script lines 5735-5750, 5825-5834) ---------
void uiAct() {
  if (dialog && !wish && !speechDone()) lineSkipped = true;
  else {
    if (!dialog && !battle) near = nearest();
    act();
  }
}
// One step of play, by the browser game's rules: the world waits while
// someone is talking.
void simulate(double dt) {
  if (panel.empty() && !dialog) {
    if (playtime.active()) playgroundStep(dt);
    else if (battle) updateEncounter(dt);
    else if (!mining) motion(dt);
    if (mining) finishMining();
  } else hero.speed = 0;
}
static int held = 0, pressed = 0;
static unsigned char controlBytes[256];
void consumeControls(int n) {
  // The console has gone: the run is over.
  if (n < 0) { leave(0); return; }
  for (int i = 0; i < n; i++) {
    pressed |= controlBytes[i] & ~held;
    held = controlBytes[i];
  }
}

// ---- Setting up (script lines 706-767, 5751-5824) -----------------------------
static std::vector<int> inputScript;
static std::vector<double> startAt;
static std::vector<Text> enterAt;

// Whether this run's game layer is to have a thread of its own, with the
// renderer drawing a frame while the next is prepared: play on the console.
// From the arguments alone, so that the module can ask before setup().
bool ownThread() {
  return (!args.empty() && args[0] == "tv") || (hasArg("--drive") && !hasArg("--stages")) || hasArg("--pipe");
}
void setup() {
  tv = !args.empty() && args[0] == "tv";
  innerWidth = args.size() > 1 ? numberOr(args[1], 298) : 298;
  innerHeight = args.size() > 2 ? numberOr(args[2], 222) : 222;
  pixels.assign((size_t)(innerWidth * innerHeight * 4), 0);
  // The story first: the town, the cast and the hero are made from it.
  if (!loadStory()) return;
  styleHero();
  plainMeshes();
  setup_faces();
  setup_armour();
  setup_battle();
  finishMeshes();
  ridgeMeshes();
  if (!hasArg("--full-leaves")) level("bud", "seed");
  travel = hasArg("--drive");
  // --lap repeats the scripted drive so a console can be measured in steady state.
  lap = travel && hasArg("--lap");
  realDrive = lap && hasArg("--real");
  pipelined = ownThread();
  if (hasArg("--compile-town")) {
    // That is all this run is for.
    compileTown();
    leave(0);
    return;
  }
  // Out loud on the console; into a file for a scripted run that names one
  // (--sound=<file>: 48 kHz stereo, 16-bit); otherwise not at all.
  const Text tape = argValue("--sound=");
  if (tv || !tape.empty()) {
    sound.on = bb_soundStart("voices.pak", tape.c_str()) != 0;
    sound.wired = true;
    sound.taped = !tape.empty();
  }
  exterior = loadTown();
  if (!exterior) return;
  // Distant faces follow the compiled town's immutable shape table.
  if (!hasArg("--full-faces")) setup_faces(true);
  // --silver equips the finished armour, which the renderer shades as metal.
  // Options after "=": sculpted (the crafted set), grey (steel), close (the
  // browser's look-development framing). --hour=<h> sets the starting time.
  if (const Text *silverArg = argStarting("--silver")) {
    auto has = [&](const char *word) { return silverArg->find(word) != Text::npos; };
    armour = 3;
    crafted = has("sculpted");
    silverFinish = !has("grey");
    // Diagnostic: paint every silver part one flat colour to find its pixels.
    if (has("mask")) for (Metal *metal : {&plate, &polished, &silverShell, &brightRim}) metal->colour = "7a007a";
    if (has("close")) {
      hero.z = 7.55;
      hero.yaw = -0.1;
      orbit = 0.11;
      zoomSet = 6.12;
      tilt = 0.185;
      hour = 8.8;
    }
  }
  if (const Text *hourArg = argStarting("--hour=")) hour = number(hourArg->substr(7));
  // Scripted captures of the 3D picture leave the interface out; --ui keeps it.
  interfaceOn = !hasArg("--capture") || hasArg("--ui");
  // --input=frames:buttons,... holds each button mask for that many frames,
  // to play a scene in a headless capture.
  for (const Text &step : split(argValue("--input="), ',')) {
    if (step.empty()) continue;
    std::vector<Text> pair = split(step, ':');
    int n = (int)number(pair[0]), mask = pair.size() > 1 ? (int)number(pair[1]) : 0;
    inputScript.insert(inputScript.end(), n, mask);
  }
  // --start=stage,x,z begins a scripted play further into the story.
  for (const Text &v : split(argValue("--start="), ',')) if (!v.empty()) startAt.push_back(number(v));
  if (startAt.size() >= 3) {
    stage = (int)startAt[0]; hero.x = startAt[1]; hero.z = startAt[2];
    if (stage > 1) mined = 7;
    if (stage > 3) armour = 3;
    opening = hasMoved = true;
  }
  // --enter=<place>[,in[,out]] steps into a building, or "cave" for Ember's
  // lair (which needs --start=7,... for the armour), on frame "in" (3 unless
  // given) and back out on frame "out".
  for (const Text &v : split(argValue("--enter="), ',')) if (!v.empty()) enterAt.push_back(v);
  // A scripted or measured run starts from the beginning and keeps nothing;
  // so does --fresh.
  saveOff = false;
  for (const Text &a : args)
    for (const char *flag : {"--fresh", "--resident-mesh", "--stream-stats", "--full-faces", "--full-leaves", "--no-residents", "--capture", "--drive", "--route", "--sweep", "--input=", "--start=", "--enter=", "--silver", "--hour="}) saveOff |= startsWith(a, flag);
  fresh = Json::parse(progress().text());
  if (!saveOff) {
    std::vector<uint8_t> record(65536);
    const int n = bb_saveLoad(record.data(), (unsigned)record.size());
    if (n < 0) saveOff = true;
    fprintf(stderr, "%s\n", n < 0 ? "No host to keep progress" : n ? ("Stored progress: " + str(n) + " bytes").c_str() : "No stored progress");
    if (n > 0) {
      Json stored = Json::parse(std::string_view((const char *)record.data(), (size_t)n));
      if (!stored.bad() && load(stored)) fprintf(stderr, "Progress restored: stage %d\n", stage);
      else fprintf(stderr, "Stored progress ignored\n");
    }
  }
  // A scripted play repeats exactly, shuffled answers included.
  if (!inputScript.empty()) seedRandom(12345);
  logLine("Town ready " + str((double)world->vox.size()) + " " + str((double)world->lights.size()) + " " + str(innerWidth) + " " + str(innerHeight));
}

// ---- The loop (script lines 5839-6041) ----------------------------------------
// One turn is one frame. On the console play() turns it until the run ends;
// a host that paces the frames itself, a browser, calls step() for each one
// (main.cpp).
static void writeIfPossible(const Text &name, const std::vector<uint8_t> &data) {
  if (FILE *f = fopen(name.c_str(), "wb")) { fwrite(data.data(), 1, data.size(), f); fclose(f); }
}
// Where a scripted run leaves a picture (keptAs: host.h).
static Text keptName(const Text &name) { return "/tmp/bb-town/" + keptAs + name; }
struct Loop {
  int lighting = 0;
  double prevTime = 0, anim = 1.75, settled = 0, menuHeld = 0;
  bool unsettled = true;
  const bool route_ = hasArg("--route"), sweep = hasArg("--sweep"), capture = hasArg("--capture");
  const int frames = args.empty() ? 4 : (int)numberOr(args[0], 4);
  int frame = 0;
  bool turn();
};
// False once a scripted run has played its frames, and once the game is
// over (ending, in js.h, then says how).
bool Loop::turn() {
  if (ending.over || (!tv && frame >= frames)) return false;
  const double before = wallClock(), interval = before - prevTime,
               dt = tv && (!travel || realDrive) && frame >= 5 ? clamp(interval / 1000, .01, .125) : .05;
  prevTime = before;
  if (tv) {
    int n;
    do {
      n = bb_pollControls(controlBytes, sizeof controlBytes);
      consumeControls(n);
    } while (n == (int)sizeof controlBytes);
    if (ending.over) return false;
  }
  if (travel) {
    // --real plays the same route at wall-clock speed: script steps follow
    // simulated time instead of the frame count.
    int step = lap ? frame % 126 : frame;
    long last = 0, now = 0;
    if (realDrive) {
      last = (long)floor(driveTime / .05);
      driveTime += dt;
      now = (long)floor(driveTime / .05);
      step = (int)(now % 126);
    }
    auto crossed = [&](int k) {
      if (!realDrive) return step == k;
      for (long j = last + 1; j <= now; j++) if (j % 126 == k) return true;
      return false;
    };
    held = step >= 10 && step < 28 ? 8 : step >= 28 && step < 50 ? 2 : step >= 50 && step < 80 ? 16 : 0;
    pressed = crossed(81) || crossed(101) ? 32 : crossed(125) ? 64 : 0;
  }
  if (!inputScript.empty()) {
    const int now = inputScript[(size_t)min(frame, (double)inputScript.size() - 1)];
    pressed = now & ~held;
    held = now;
  }
  if (tv || travel || !inputScript.empty()) {
    const int controls = pressed | held;
    // START is the menu. On the measured route it starts the lap again.
    if (pressed & 64 && !travel && !playtime.active()) {
      if (!panel.empty()) closePanel();
      else openPanel(lastPage);
      pressed = 0;
    }
    // Up and down repeat while held in a list.
    menuHeld = !panel.empty() && held & 12 ? menuHeld + dt : 0;
    if (menuHeld > 0.4) {
      menuHeld -= 0.11;
      pressed |= held & 12;
    }
    if (pressed & 64 && travel && !dialog && !indoor && !battle) {
      hero.x = -9; hero.z = 6.23; hero.yaw = 0.34; hero.speed = 0; hero.step = 0;
      orbit = 0.335;
      tilt = 0.31;
      opening = true;
      hasMoved = false;
      hour = 8.74;
      lighting = 0;
    }
    if (travel) {
      // The measured route keeps its original script: orbit, then two
      // changes of light.
      if (pressed & 32) { static const double hours[3] = {8.74, 17.62, 21.4}; hour = hours[lighting = (lighting + 1) % 3]; }
      keys = Keys();
      keys.ArrowLeft = controls & 1; keys.ArrowRight = controls & 2; keys.ArrowUp = controls & 4; keys.ArrowDown = controls & 8; keys.KeyQ = controls & 16;
    } else if (playtime.active()) {
      keys = Keys();
      playgroundInput(pressed);
    } else if (!panel.empty()) {
      keys = Keys();
      menuInput(pressed);
    } else if (wish) {
      keys = Keys();
      wishInput(pressed);
    } else {
      // A acts. B goes back, and held with the D-pad turns the camera.
      if (pressed & 16) uiAct();
      if (pressed & 32) {
        if (dialog) uiAct();
        else if (battle) { if (battle->mode != "won") leaveBattle(); }
        else route.clear();
      }
      const bool look = held & 32 && !dialog && !battle;
      keys = Keys();
      if (look) { keys.KeyR = held & 1; keys.KeyQ = held & 2; }
      else { keys.ArrowLeft = held & 1; keys.ArrowRight = held & 2; keys.ArrowUp = held & 4; keys.ArrowDown = held & 8; }
      if (look) tilt = clamp(tilt + ((held & 4 ? 1 : 0) - (held & 8 ? 1 : 0)) * dt * 0.8, 0.142, 1.14);
    }
    pressed = 0;
    if (!panel.empty()) updateMenu();
    updateWish();
    const int steps = (int)ceil(dt / .05);
    for (int j = 0; j < steps; j++) simulate(dt / steps);
  }
  t = anim;
  anim += dt;
  frameClock += dt * 1000;
  if (sound.taped) bb_soundAdvance(dt);
  if (panel.empty() && !dialog && !frozen) hour = mod(hour + dt * 0.02667, 24);
  if (route_) {
    if (frame >= 4 && frame < 12) {
      hero.x = -9 + (frame - 3) * .26;
      hero.z = 6.23 + (frame - 3) * .09;
      hero.yaw = .34 + .12 * (frame - 3);
      orbit = .335 + .043 * (frame - 3);
      hasMoved = true;
    } else if (frame >= 12) {
      hero.x = 14.1183017;
      hero.z = 6.6289383;
      hero.yaw = -.31;
      orbit = .335;
      hasMoved = true;
      hour = frame >= 16 ? 21.4 : 11.98;
    }
    opening = true;
  }
  if (sweep) {
    // Unpredicted cuts both within and across GI refresh windows.
    hero.x = ((frame * 13 + 7) % 41) - 20.19;
    hero.z = ((frame * 29 + 1) % 37) - 17.63;
    orbit = frame * 2.399963;
    tilt = .25 + (frame % 6) * .087;
    opening = hasMoved = true;
    if (frame == 69) hour = 21.4;
  }
  if (resumeIndoor && frame == 1) {
    enter(resumeIndoor);
    resumeIndoor = nullptr;
  }
  // Where Pip has got to is kept once he has stood still for a moment,
  // when a frame spent writing to the card will not be seen.
  if (hero.speed > 0.05 || dialog || wish) {
    settled = t;
    unsettled = true;
  } else if (unsettled && t - settled > 1.5) {
    unsettled = false;
    save();
  }
  if (!enterAt.empty()) {
    const bool cave = enterAt[0] == "cave";
    const double in = enterAt.size() > 1 ? numberOr(enterAt[1], 3) : 3;
    if (frame == in) {
      if (cave) enterBattle();
      else {
        const Place *found = nullptr;
        for (const Place &b : places) if (b.id == enterAt[0]) { found = &b; break; }
        enter(found);
      }
    }
    if (enterAt.size() > 2 && frame == number(enterAt[2])) { if (cave) leaveBattle(); else enter(nullptr); }
  }
  camera(dt);
  const std::vector<Group> hidden = cutaways();
  const FrameResult result = renderFrame(*world, hour, t, hidden, dt);
  // Something in this step failed, or the console has gone: there is no frame.
  if (ending.over) return false;
  if (capture) writeFile(keptName("raw-" + std::to_string(frame) + ".rgba"), pixels.data(), pixels.size());
  const double end = wallClock();
  if (!tv && travel && (frame == 49 || frame == 97 || frame == 120)) writeFile(keptName("drive-" + std::to_string(frame) + ".rgba"), pixels.data(), pixels.size());
  if (!tv) {
    Json ms = Json::list(), heard = Json(0);
    for (double v : result.ms) ms.push(v);
    if (sound.wired) { unsigned gaps = 0; int state = bb_soundState(&gaps); heard = Json::list().push(state).push((double)gaps); }
    logLine(Json::record().set("frame", frame).set("interval", interval).set("x", hero.x).set("z", hero.z).set("yaw", yaw).set("wall", end - before).set("hour", hour)
              .set("sound", heard).set("refresh", result.refresh).set("ms", ms).set("triangles", result.triangles).set("shadow", result.shadow)
              .set("geometry", result.geometry).set("upload", result.upload).text());
  }
  frame++;
  return !ending.over;
}
// The run's loop, made by its first step.
static std::optional<Loop> loop;
bool step() {
  if (ending.over) return false;
  if (!loop) loop.emplace();
  return loop->turn();
}
void endPlay() {
  bb_drain(pixels.data());
  writeIfPossible(keptName("bb-test.rgba"), pixels);
}
// Everything undone, whether the run ended, failed or is being cut short:
// the renderer and the console's services stopped (their threads over, what
// they made on the GPU deleted), the worlds freed, and every variable of the
// game's as it was when the program was loaded (keep.h). setup() may follow,
// in this process, and starts as the first one did. That includes `ending`:
// read why the game stopped before calling this.
void stop() {
  bb_stop();
  putBack();
}

// What stop() puts back (keep.h).
static const Kept kept_frame{
  tv, innerWidth, innerHeight, travel, lap, realDrive, pipelined, driveTime, interfaceOn, fresh, frameClock, vp, eye, focus, pixels,
  lastScene, frameCount, lastHour, held, pressed, inputScript, startAt, enterAt};
static const Emptied emptied_frame{loop};
static const Zeroed zeroed_frame{uni, hiddenIds, times, controlBytes};
} }  // namespace bb
