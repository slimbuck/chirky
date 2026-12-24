// Play: Pip and the state of the game (where Pip is, the stage of the story,
// what is being ridden, who is talking), the progress record and its saving
// and loading, what the action button can do here, dialogue, walking and
// riding, finding a path, the camera, what to hide in front of it, and
// posing everyone for a frame.
#pragma once
#include <unordered_set>
#include "model.h"
#include "json.h"
#include "park.h"

namespace bb { namespace {

std::unordered_map<const Ride *, Parked> vehicles;

// Pip starts here, and looks as the story says once it is read (styleHero).
Critter hero = [] {
  Critter o;
  o.x = -9;
  o.z = 6.23;
  o.yaw = 0.34;
  o.step = 0;
  o.speed = 0;
  return o;
}();
void styleHero() {
  hero.name = playerStyle.name;
  hero.kind = playerStyle.kind;
  hero.fur = playerStyle.fur;
  hero.coat = playerStyle.coat;
  hero.accent = playerStyle.accent;
  hero.scale = playerStyle.scale;
}
double rewardTime = -20,
  t = 0,
  hour = 8.74;
int stage = 0;
constexpr double porchYaw = .335;
double yaw = porchYaw,
  pitch = 0.31,
  zoom = 11.36,
  orbit = yaw,
  tilt = pitch,
  zoomSet = zoom;
const Place *indoor = nullptr;
Ride *ride = nullptr;
std::optional<Dialog> dialog;
Text panel = "";
std::vector<Point> route;
std::optional<Option> near;
std::vector<Text> met,
  cards;
bool frozen = false,
  hasMoved = false,
  muted = false;
Keys keys;
std::array<double, 2> stick = {0, 0};
bool opening = true;
// Progress is one record, kept by the console's host: the adapter hands the
// stored one over at the start and stores each one sent back. A run without
// the console (a capture, a bench) keeps nothing.
bool saveOff = false;
Text savedState = "";
static uint8_t saveBytes[65536];
// The record as it would be with Pip in the room `in` (null for outdoors).
// progress() is this for where Pip is; load() needs it for the room Pip will
// be in on the next frame (the script's `{ ...progress(), indoor: ... }`).
static Json play_record(const Place *in) {
  Json d = Json::record();
  d.set("v", 1);
  d.set("money", purse.money);
  Json picked = Json::list(), basket = Json::record();
  for (const Text &id : purse.found) picked.push(id);
  for (const auto &item : purse.food) basket.set(item.first, item.second);
  Json tools = Json::list();
  for (const Text &id : purse.tools) tools.push(id);
  d.set("picked", picked).set("basket", basket).set("tools", tools);
  d.set("reflective", reflective);
  d.set("roughness", roughness);
  d.set("stage", stage);
  d.set("mined", mined);
  d.set("armour", armour);
  d.set("swordReady", swordReady);
  d.set("hour", hour);
  Json metList = Json::list();
  for (const Text &name : met) metList.push(name);
  d.set("met", metList);
  Json cardList = Json::list();
  for (const Text &id : cards) cardList.push(id);
  d.set("cards", cardList);
  d.set("frozen", frozen);
  d.set("muted", muted);
  d.set("english", english);
  Json where = Json::list();
  if (battle) {
    where.push(special.cave.x);
    where.push(special.cave.z + .7);
    where.push(0.0);
  } else {
    where.push(hero.x);
    where.push(hero.z);
    where.push(hero.yaw);
  }
  d.set("hero", where);
  if (in) d.set("indoor", in->id);
  if (ride) d.set("ride", ride->i);
  Json parkedList = Json::list();
  for (const Ride &v : rides) {
    Json p = Json::list();
    p.push(v.x);
    p.push(v.z);
    p.push(v.yaw);
    parkedList.push(p);
  }
  d.set("vehicles", parkedList);
  d.set("orbit", orbit);
  d.set("tilt", tilt);
  d.set("zoomSet", zoomSet);
  d.set("hasMoved", hasMoved);
  return d;
}
Json progress() {
  return play_record(indoor);
}
void save() {
  if (saveOff) return;
  const Json d = progress();
  // The clock alone is not worth a write to the card.
  Json still = d;
  still.set("hour", 0.0);
  const Text state = still.text();
  if (state == savedState) return;
  // As much of the text as fits, and never part of a character.
  const Text record = d.text();
  size_t written = record.size();
  if (written > sizeof saveBytes) {
    written = sizeof saveBytes;
    while (written && !charStart(record[written])) written--;
  }
  memcpy(saveBytes, record.data(), written);
  if (bb_saveStore(saveBytes, (unsigned)written)) savedState = state;
}
// The script's `met = d.met` (4217) took the record's own list, not a copy.
// "Start over" loads `fresh`, so from then on the friends Pip met were added
// to fresh's list as well, and the next "start over" found them still there.
// True while met is fresh's list.
static bool play_metShared = false;
// What `value | 0` made of a field of the record.
static int play_whole(const Json &value) {
  return value.isNumber() ? toI32(value.n) : value.kind == Json::Bool ? (value.n ? 1 : 0) : 0;
}
// A record is taken whole or not at all: check everything it will set first.
bool load(const Json &d) {
  const auto number = [](const Json &value) { return value.isNumber() && std::isfinite(value.n); };
  const auto place = [&](const Json &p) { return p.isList() && p.size() == 3 && number(p[0]) && number(p[1]) && number(p[2]); };
  const auto every = [](const Json &list, const std::function<bool(const Json &)> &test) {
    for (const Json &item : list.items) if (!test(item)) return false;
    return true;
  };
  const Json &riding = d["ride"];
  if (
    !d.truth() || !(d["v"].isNumber() && d["v"].n == 1) || !(number(d["stage"]) && floor(d["stage"].n) == d["stage"].n) || d["stage"].n < 0 || d["stage"].n >= quests.size() ||
    !place(d["hero"]) || !d["vehicles"].isList() || d["vehicles"].size() != rides.size() || !every(d["vehicles"], place) ||
    !(number(d["hour"]) && number(d["orbit"]) && number(d["tilt"]) && number(d["zoomSet"])) || !d["met"].isList() || !d["cards"].isList() ||
    (!riding.isNull() && !(riding.isNumber() && floor(riding.n) == riding.n && riding.n >= 0 && riding.n < rides.size()))
  )
    return false;
  // Older saves predate the shops. Keep only ids still in this story.
  purse = Purse{};
  purse.money = (int)clamp(play_whole(d["money"]), 0, 999);
  // Keep postcards and indoor saves when a shop changes hands. Return the
  // three coins paid for each leftover roll or berry tart.
  auto placeId = [](const Text &id) -> Text {
    if (!postcards.count(id)) {
      if (id == "butcher") return "paintbox";
      if (id == "cafe") return "music";
    }
    return id;
  };
  for (const char *old : {"butcher", "cafe"}) {
    const int n = play_whole(d["basket"][old]);
    if (!postcards.count(old) && n > 0 && n <= 99) purse.money = (int)min(999, purse.money + 3*n);
  }
  for (const Json &id : d["picked"].items)
    for (const Coin &c : coins)
      if (id.str() == c.id && !includes(purse.found, c.id)) { purse.found.push_back(c.id); break; }
  for (const Place &b : places) if (b.price) {
    if (!b.tool.empty()) {
      for (const Json &id : d["tools"].items)
        if (id.str() == b.tool) { purse.tools.push_back(b.tool); break; }
      continue;
    }
    const int n = play_whole(d["basket"][b.id]);
    if (n > 0 && n <= 99) purse.food[b.id] = n;
  }
  playtime = Playground{};
  lunchUntil = 0;
  reflective = !(d["reflective"].kind == Json::Bool && !d["reflective"].n);
  if (number(d["roughness"])) roughness = clamp(d["roughness"].n);
  english = d["english"].truth();
  std::vector<Text> kept;
  for (const Json &id : d["cards"].items) {
    const Text key = placeId(id.str());
    if (postcards.count(key) && !includes(kept, key)) kept.push_back(key);
  }
  cards = kept;
  if (!(play_metShared && &d == &fresh)) {
    std::vector<Text> names;
    for (const Json &name : d["met"].items) if (name.isText()) names.push_back(name.str());
    met = names;
  }
  play_metShared = &d == &fresh;
  stage = (int)d["stage"].n;
  hour = d["hour"].n;
  orbit = d["orbit"].n;
  tilt = d["tilt"].n;
  zoomSet = d["zoomSet"].n;
  frozen = d["frozen"].truth();
  muted = d["muted"].truth();
  hasMoved = d["hasMoved"].truth();
  hero.x = d["hero"][0].n;
  hero.z = d["hero"][1].n;
  hero.yaw = d["hero"][2].n;
  for (size_t i = 0; i < rides.size(); i++) {
    const Json &p = d["vehicles"][i];
    rides[i].x = p[0].n;
    rides[i].z = p[1].n;
    rides[i].yaw = p[2].n;
  }
  ride = !riding.isNull() ? &rides[(size_t)riding.n] : nullptr;
  // The first frame is always the town; a room is entered on the next.
  resumeIndoor = nullptr;
  const Text roomId = placeId(d["indoor"].str());
  for (const Place &b : places)
    if (b.id == roomId) {
      resumeIndoor = &b;
      break;
    }
  // Scenery may have moved since this save. Never resume inside a new wall.
  if (!resumeIndoor && !indoor && !clear(hero.x, hero.z, .38)) {
    ride = nullptr;
    hero.x = -9;
    hero.z = 6.23;
  }
  swordReady = d["swordReady"].truth();
  mined = play_whole(d["mined"]);
  armour = (int)clamp(play_whole(d["armour"]), 0, 3);
  yaw = orbit;
  pitch = tilt;
  zoom = zoomSet;
  opening = true;
  Json still = play_record(resumeIndoor);
  still.set("hour", 0.0);
  savedState = still.text();
  return true;
}
const Place *resumeIndoor = nullptr;
std::optional<Spot> goal() {
  if (stage == 6 && swordReady) return Spot(special.forge);
  const Text &id = quests[stage].goal;
  if (id == "ore") {
    for (size_t i = 0; i < deposits.size(); i++) if (!(mined & (1 << i))) return Spot(deposits[i]);
    return std::nullopt;
  }
  if (id == "forge") return Spot(special.forge);
  if (id == "cave") return Spot(special.cave);
  for (const Critter &r : residents) if (r.name == id) return Spot(r);
  return std::nullopt;
}
// One thing the action button can do: where it is, what the button says,
// how near Pip must be and what happens. who and type are the resident's and
// the ride's, for those that have them (see Option).
static Option play_option(double x, double z, const Text &label, double range, const std::function<void()> &action, Critter *who = nullptr, const Text &type = Text()) {
  Option o;
  o.x = x;
  o.z = z;
  o.label = label;
  o.range = range;
  o.action = action;
  o.who = who;
  o.type = type;
  return o;
}
std::vector<Option> options() {
  if (indoor) {
    std::vector<Option> choices;
    choices.push_back(play_option(0, 4.016, "Go outside", 1.86, [] { enter(nullptr); }));
    // Keep the postcard side of the counter clear for the walk back to the exit.
    if (indoor->price && hero.z > -.25)
      choices.push_back(play_option(-.86, .74, ownsTool(*indoor) ? indoor->item + " in satchel" :
                                    "Buy " + indoor->item + " · " + coinsText(indoor->price),
                                    1.92, [] { buy(*indoor); }));
    if (!includes(cards, indoor->id))
      choices.push_back(play_option(
        0,
        -2.42,
        "Pick up postcard",
        2.07,
        [] {
          cards.push_back(indoor->id);
          chime(true);
          save();
          say(hero, {
            postcards.at(indoor->id),
            cards.size() == places.size()
              ? Text("Every postcard in Buttonbrook! My album is full.")
              : "Into my journal it goes! I’ve found " +
                str((double)cards.size()) +
                " of " +
                str((double)places.size()) +
                " postcards.",
          });
        }
      ));
    return choices;
  }
  if (ride)
    return {play_option(hero.x, hero.z, ride->type == "bike" ? "Hop off" : "Park & exit", 99, dismount)};
  std::vector<Option> list;
  for (Critter &r : residents) {
    Critter *who = &r;
    list.push_back(play_option(r.x, r.z, "Talk to " + r.name, 2.216, [who] { speak(*who); }, who));
  }
  for (const Place &b : places) {
    const Place *place = &b;
    list.push_back(play_option(b.x, b.door, "Enter " + b.name, 1.735, [place] { enter(place); }));
  }
  for (Ride &v : rides) {
    Ride *which = &v;
    list.push_back(play_option(
      v.x,
      v.z,
      v.type == "bike" ? "Ride bike" : "Drive car",
      v.type == "bike" ? 1.981 : 2.71,
      [which] { mount(*which); },
      nullptr,
      v.type
    ));
  }
  if (abs(hero.x-park.x) < 6.39 && abs(hero.z-park.z) < 4.1) {
    for (int i = 0; i < 2; i++) {
      Point seat = swingSeat(i);
      list.push_back(play_option(seat.x, seat.z, "Hop on swing", 2.17, [i] { board(i); }));
    }
    Point wheel = spinner(), rug = blanket();
    list.push_back(play_option(wheel.x, wheel.z, "Ride roundabout", 3.13, [] { board(2); }));
    list.push_back(play_option(rug.x, rug.z, purse.food.empty() ? "Check picnic basket" : "Eat a snack", 1.85, picnic));
  }
  for (const Option &o : adventureOptions()) list.push_back(o);
  return list;
}
std::optional<Option> nearest() {
  double score = 1.001;
  std::optional<Option> result;
  for (const Option &o : options()) {
    double n = dist(hero, o) / o.range;
    if (n > 1) continue;
    const std::optional<Spot> target = goal();
    if (target && dist(*target, o) < 0.01) n -= 1.02;
    if (startsWith(o.label, "Enter") && dist(hero, o) < 0.94) n -= 0.65;
    if (n < score) {
      score = n;
      result = o;
    }
  }
  return result;
}
void enter(const Place *b) {
  if (b) {
    indoor = b;
    auto made = worlds.find(b->id);
    World *room = made != worlds.end() ? made->second : nullptr;
    if (!room) worlds[b->id] = room = inside(*b);
    world = room;
    hero.x = 0;
    hero.z = 2.77;
    hero.yaw = PI;
  } else {
    hero.x = indoor->x;
    hero.z = indoor->door + indoor->dir * 0.62;
    hero.yaw = indoor->dir == 1 ? 0 : PI;
    indoor = nullptr;
    world = exterior;
  }
  orbit = yaw = indoor ? 0 : hero.yaw;
  tilt = indoor ? 0.53 : 0.406;
  zoomSet = indoor ? 10.7 : 11.36;
  opening = true;
  toast(b ? (ownsTool(*b) ? b->item + " in satchel" : b->price ? b->item + " · " + coinsText(b->price) + " at the till" : b->name) : "Buttonbrook");
  chime();
  save();
}
void mount(Ride &v) {
  ride = &v;
  hero.x = v.x;
  hero.z = v.z;
  hero.yaw = v.yaw;
  chime();
  save();
}
void dismount() {
  for (int j = 0; j < 20; j++) {
    double x = hero.x + sin(ride->yaw + PI / 2 + j * 2.399) * 1.62,
      z = hero.z + cos(ride->yaw + PI / 2 + j * 2.399) * 1.62;
    if (clear(x, z, 0.38)) {
      ride->speed = 0;
      ride->lean = 0;
      ride = nullptr;
      hero.x = x;
      hero.z = z;
      chime();
      save();
      return;
    }
  }
  toast("Find a little more space");
}
void say(Critter &who, const std::vector<Text> &lines, bool advance) {
  Dialog next;
  next.who = &who;
  next.lines = lines;
  next.i = 0;
  next.start = t;
  next.advance = advance;
  next.base = &who;
  dialog = std::move(next);
  route.clear();
  if (ride) ride->speed = 0;
  voice();
  showLine();
}
void speak(Critter &r) {
  if (!includes(met, r.name)) met.push_back(r.name);
  const std::optional<Spot> target = goal();
  if (target && target->is(&r) && stage == 5) openPanel("song");
  else if (target && target->is(&r)) story(r);
  else say(r, stage == 0 ? std::vector<Text>{r.hint, r.chat} : std::vector<Text>{r.chat});
}
void story(Critter &who) {
  say(who, speeches[stage], true);
}
void act() {
  if (!panel.empty() || mining || wish) return;
  if (battle) {
    battleAction();
    return;
  }
  if (dialog) {
    if (t - dialog->start < 0.17) return;
    if (++dialog->i < (int)dialog->lines.size()) {
      dialog->start = t;
      voice();
      showLine();
      return;
    }
    bool ending = dialog->advance && stage == 8;
    if (dialog->advance && stage == 6) {
      swordReady = true;
      chime();
      toast("Set the gem at the anvil");
    } else if (dialog->advance) advanceQuest();
    stopSpeech();
    dialog = std::nullopt;
    save();
    if (ending) openPanel("end");
  } else if (near) {
    route.clear();
    // The action may look again at what is near: call a copy.
    const std::function<void()> action = near->action;
    action();
  } else if (indoor || goal()) guide();
}
bool clear(double x, double z, double r) {
  if (battle) return abs(x) < battleWidth() && z > -0.2 && z < 5.15;
  if (indoor) {
    if (abs(x) > 4.72 - r || abs(z) > 4.37 - r) return false;
  } else {
    if (z < -22.72+r) {
      if(x < -10.3+r || x > -2.08-r || z < special.cave.z-.95+r)return false;
    } else if (x < -31.5+r) {
      if(x < -41+r || z < -6+r || z > 15-r)return false;
    } else if (x < -31.5 + r || x > 25.36 - r || abs(z) > 22.72 - r) return false;
  }
  for (const Obstacle &o : world->obstacles) if (abs(x - o.x) < r + o.w && abs(z - o.z) < r + o.d) return false;
  return true;
}
// Walk to a map destination using a half-unit grid, including bridges and fences.
void navigate(const Spot &dest) {
  if (route.size()) route.clear();
  if (ride) {
    toast("Park first to walk there");
    return;
  }
  // A cell of the grid and the number of the cell it was reached from.
  struct Cell { double x, z; int from; };
  double sx = round(hero.x * 2),
    sz = round(hero.z * 2);
  std::vector<Cell> queue = {{sx, sz, -1}};
  std::unordered_set<double> seen = {sx * 200 + sz};
  double best = INFINITY;
  int end = 0;
  static const double steps[4][2] = {
    {1, 0},
    {0, 1},
    {0, -1},
    {-1, 0},
  };
  for (int i = 0; i < (int)queue.size(); i++) {
    const double x = queue[i].x, z = queue[i].z,
      d = hypot(x / 2 - dest.x, z / 2 - dest.z);
    if (d < best) {
      best = d;
      end = i;
      if (
        d <
        (dest.resident
          ? 1.995
          : dest.forge
            ? 1.54
            : 0.789)
      )
        break;
    }
    for (const double *step : steps) {
      double a = x + step[0],
        b = z + step[1],
        k = a * 200 + b;
      if (seen.count(k) || !clear(a / 2, b / 2, 0.42)) continue;
      seen.insert(k);
      queue.push_back({a, b, i});
    }
  }
  route.clear();
  for (int i = end; i > 0; i = queue[i].from) route.insert(route.begin(), Point{queue[i].x / 2, queue[i].z / 2});
  if (!route.size() && !near) toast("You’re here");
  else if (route.size()) toast("Walking to " + (!dest.name.empty() ? dest.name : Text("your stop")));
}
void guide() {
  if (battle || mining) return;
  if (route.size()) {
    route.clear();
    toast("Stopped walking");
    return;
  }
  if (indoor) navigate(Spot(0, includes(cards, indoor->id) ? 4 : -2.42));
  else if (goal()) navigate(*goal());
  else openPanel("map");
}
void motion(double dt) {
  double x = (double)keys.ArrowRight - (double)keys.ArrowLeft + stick[0];
  double z = (double)keys.ArrowDown - (double)keys.ArrowUp + stick[1];
  if (!indoor && !battle) orbit += ((double)keys.KeyQ - (double)keys.KeyR) * dt * 1.924;
  double len = hypot(x, z),
    rx = (x * cos(yaw) + z * sin(yaw)) / max(1, len),
    rz = (-x * sin(yaw) + z * cos(yaw)) / max(1, len);
  if (len > 0.09) route.clear();
  double pace = 4.321;
  if (route.size()) {
    const Point p = route[0];
    double d = dist(hero, p);
    if (d < 0.046) {
      route.erase(route.begin());
      if (!route.size()) {
        hero.speed = 0;
      }
      return;
    }
    rx = (p.x - hero.x) / d;
    rz = (p.z - hero.z) / d;
    pace = min(d / dt, 4.875);
  }
  double dx = rx * pace,
    dz = rz * pace,
    r = 0.38;
  if (ride) {
    bool car = ride->type == "car";
    double power = clamp(len);
    double diff = atan2(sin(atan2(rx, rz) - ride->yaw), cos(atan2(rx, rz) - ride->yaw));
    double turn = len > 0.1 ? clamp(diff, -dt * 3.49, dt * 3.49) : 0;
    ride->yaw += turn;
    ride->lean = mix(ride->lean ? ride->lean : 0, turn * (car ? 1.01 : 2.6), ease(6, dt));
    ride->speed = mix(ride->speed, (car ? 10.474 : 7.42) * power * max(0, cos(diff)), ease(power ? 4 : 7, dt));
    dx = sin(ride->yaw) * ride->speed;
    dz = cos(ride->yaw) * ride->speed;
    r = car ? 1.159 : 0.529;
  }
  double ox = hero.x,
    oz = hero.z;
  if (clear(hero.x + dx * dt, hero.z, r)) hero.x += dx * dt;
  if (clear(hero.x, hero.z + dz * dt, r)) hero.z += dz * dt;
  double moved = hypot(hero.x - ox, hero.z - oz);
  if (!indoor && !ride) collectCoin();
  if (moved > 0.0001) hasMoved = true;
  if (route.size() && moved < 0.00001) route.clear();
  hero.speed = moved / dt;
  if (ride) {
    ride->x = hero.x;
    ride->z = hero.z;
    hero.yaw = ride->yaw;
    double before = ride->spin;
    ride->spin += moved / 0.405;
    hero.step = ride->spin;
    if (floor(before / 1.8) != floor(ride->spin / 1.8))
      tone(
        ride->type == "car" ? 78 + ride->speed * 2.5 : 432,
        0.122,
        ride->type == "car" ? 0.02 : 0.006,
        0,
        "triangle"
      );
  } else {
    if (moved > 0.00001) hero.yaw = angle(hero.yaw, atan2(dx, dz), ease(17, dt));
    double prev = hero.step;
    hero.step += moved * 3.234;
    if (floor(prev / PI) != floor(hero.step / PI)) {
      const double freq = 132 + rand() * 42;
      tone(freq, 0.081, 0.023);
    }
  }
}
static bool byLair = false;
void camera(double dt) {
  if (battle) {
    battleCamera();
    return;
  }
  // Reveal the cave once on approach. After that the player can orbit freely.
  const double distanceToLair = dist(hero, special.cave);
  if (distanceToLair < 4.77 && !indoor && !byLair) {
    orbit = 0;
    byLair = true;
  } else if (distanceToLair > 7.5) byLair = false;
  bool narrow = innerWidth / innerHeight < 0.86;
  double a = orbit,
    b = tilt,
    d = zoomSet,
    x = hero.x,
    z = hero.z,
    y = 1.699;
  if (ride) {
    b = max(0.544, tilt);
    d += 2.426;
  }
  if (route.size() && !indoor && stage == 1 && goal() && dist(hero, *goal()) < 4.38) orbit = -2.74;
  if (route.size() && !indoor && includes({2, 4, 6, 8}, stage) && goal() && dist(hero, *goal()) < 7.5) orbit = 0.32;
  // On a map walk, turn towards the shop before reaching the door, even
  // across the river where the grocer faces the other side of the road.
  if (!indoor && !route.empty() && !keys.KeyQ && !keys.KeyR && dist(hero,route.back()) < 4.5) {
    for (const Place &shop : places) {
      if (!shop.sign.empty() && hypot(route.back().x-shop.x, route.back().z-shop.door) < .8) {
        if (cos(orbit)*shop.dir < .5) orbit = shop.dir < 0 ? PI : 0;
        break;
      }
    }
  }
  if (route.size() || (hasMoved && !indoor && tilt == 0.31)) b = max(0.487, b);
  if (playtime.active()) {
    Point p = playtime.centre();
    x = p.x;
    z = p.z;
    a = playtime.spinning() ? .34 : playtime.seat == 0 ? .49 : -.49;
    b = playtime.spinning() ? .48 : .24;
    d = playtime.spinning() ? 11.8 : 12.7;
    y = playtime.spinning() ? 1.6 : 2.28;
  } else if (!dialog && !indoor) {
    // Let the upstream view open gradually on foot.
    // Respect manual camera adjustments, rides and automatic routes.
    if (!ride && route.empty() && orbit == porchYaw && tilt == .31) {
      double bridge = smooth(0, 1, clamp((8-abs(x-1))/5)*clamp((4-abs(z+10))/2));
      a = mix(a, 0, bridge);
      b = mix(b, .033, bridge);
      y += 1.08*bridge;
    }
    double climb = smooth(0,1,clamp((-z-11)/8)*clamp((10-abs(x+5))/5));
    double plaza = smooth(0,1,clamp((-x-30)/5)*clamp((z-4)/4));
    if (orbit==porchYaw || (route.size() && climb>0))
      a = angle(a,0,max(climb,plaza));
    b=mix(b,.115+.118*clamp((-z-41)/12),climb);
    y+=.64*climb + 3.55*plaza;
    b=mix(b,.15,plaza);
    d+=2*climb+6.8*plaza;
    // Reveal the fascia above the awning as the player approaches the row.
    double street = clamp((park.x+9-x)/3)*clamp((z+1)/4)*clamp((13-z)/3);
    if (orbit == porchYaw) a = mix(a, .09, street);
    double green = clamp((10-dist(hero,park))/4);
    d += 6.1*street + 4.1*green;
    y += 1.34*street + .72*green;
    b = max(b, .57*green);
    z -= 1.36*street;
    // Leave room below the quest panel for a single shop's sign.
    double front = 0;
    for (const Place &shop : places) if (!shop.sign.empty()) {
      double along = (hero.z-shop.z)*shop.dir;
      front = max(front, clamp((7-abs(hero.x-shop.x))/3) * clamp(along/3) *
                         clamp((11-along)/3) * clamp(cos(a)*shop.dir));
    }
    y += 1.18*front*(1-street);
    d += 2.6*front*(1-street);
  }
  if (dialog) {
    const Critter *o = dialog->who;
    if (indoor) a = 0;
    else if (o != &hero) {
      // Frame the two performers on either side of a shared mark.
      a = o->homeZ > 12 ? PI + 0.12 : 0.18;
      x = mix(hero.x, o->x, 0.48);
      z = mix(hero.z, o->z, 0.48);
      dialog->side = (o->x - hero.x) * cos(a) - (o->z - hero.z) * sin(a) > 0 ? 1 : -1;
    } else if (stage >= 1 && stage <= 4) a = 0.36;
    b = 0.215;
    y = wish ? 1.26 : 2.027;
    d = 7.632;
  }
  if (!indoor) y += elevation(hero.z);
  d *= min(1.49, max(1, (1.041 * innerHeight) / innerWidth));
  if (narrow && dialog) d = max(8.327, (6.907 * innerHeight) / innerWidth);
  double k = opening ? 1 : ease(6.1, dt),
    f = opening ? 1 : ease(dialog ? 7 : 13, dt);
  yaw = angle(yaw, a, k);
  pitch = mix(pitch, b, k);
  zoom = mix(zoom, d, k);
  focus = {mix(focus[0], x, f), mix(focus[1], y, k), mix(focus[2], z, f)};
  eye = {
    focus[0] + sin(yaw) * zoom * cos(pitch),
    focus[1] + zoom * sin(pitch),
    focus[2] + cos(yaw) * zoom * cos(pitch),
  };
  MatD proj;
  mat4::perspectiveZO(proj, 0.648, innerWidth / innerHeight, 0.1, 105);
  if (wish && innerHeight <= 570 && innerWidth > innerHeight) {
    // Frame Pip and the speaker below the question on short landscape screens.
    proj[8] = 0.47;
    proj[9] = 0.41;
  }
  MatD view;
  mat4::lookAt(view, eye, focus, {0, 1, 0});
  mat4::multiply(vp, proj, view);
  opening = false;
}
std::vector<Group> cutaways() {
  std::vector<Group> hide;
  // A set: each group once, in the order they were added.
  const auto add = [&](const Group &id) { if (!includes(hide, id)) hide.push_back(id); };
  if (battle) return hide;
  if (dialog && stage >= 2) add("arch");
  for (const GroupBox &o : world->groups) {
    double dx = o.x - focus[0],
      dz = o.z - focus[2],
      side = abs(dx * cos(yaw) - dz * sin(yaw)),
      depth = dx * sin(yaw) + dz * cos(yaw);
    double w = abs(cos(yaw)) * o.w * 0.5 + abs(sin(yaw)) * o.d * 0.5;
    double d = abs(sin(yaw)) * o.w * 0.5 + abs(cos(yaw)) * o.d * 0.5;
    if (depth < 0.2 || depth > zoom + d + 1) continue;
    if (
      side < w + (dialog ? 1.85 : 1.16) + depth * 0.066 &&
      o.h > max(0.25, (depth - d) * tan(pitch) + 0.245)
    )
      add(o.id);
  }
  return hide;
}
Critter pose(const Critter &o) {
  if (!dialog || dialog->who == &hero || (&o != &hero && &o != dialog->who)) return o;
  double dir = (&o == &hero ? -1 : 1) * dialog->side;
  Critter posed = o;
  posed.x = focus[0] + dir * 1.182 * cos(yaw);
  posed.z = focus[2] - dir * 1.182 * sin(yaw);
  posed.yaw = yaw - dir * 0.281;
  return posed;
}
void parked(Ride &v, double t) {
  const auto old = vehicles.find(&v);
  if (old == vehicles.end() || old->second.x != v.x || old->second.z != v.z || old->second.yaw != v.yaw || old->second.spin != v.spin) {
    const size_t at = batch.size();
    vehicle(v, false, t);
    vehicles[&v] = Parked{v.x, v.z, v.yaw, v.spin, std::vector<float>(parts.begin() + 24 * at, parts.begin() + 24 * batch.size())};
  } else {
    const std::vector<float> &packed = old->second.packed;
    std::copy(packed.begin(), packed.end(), parts.begin() + batch.size() * 24);
    batch.resize(batch.size() + packed.size() / 24);
  }
}
void populate(double dt) {
  framePose = true;
  batch.clear();
  if (battle) {
    drawEncounter();
    return;
  }
  details(t);
  if (!indoor) {
    hillDetails();
    parkActors();
    for (Ride &v : rides) {
      if (&v == ride) vehicle(v, true, t);
      else parked(v, t);
    }
    const bool hideResidents = hasArg("--no-residents");
    for (Critter &r : residents) {
      bool talk = dialog && dialog->who == &r;
      double d = dist(r, hero);
      bool waving = d < 4.39 && !dialog;
      if (includes({2, 4, 6, 8}, *r.i) && d > 3.9 && !dialog) {
        double old = r.x;
        r.x = mix(r.x, r.homeX + sin(t * 0.631 + *r.i) * 0.911, ease(3, dt));
        r.speed = abs(r.x - old) / dt;
        r.step += abs(r.x - old) * 3.2;
      } else r.speed = 0;
      double dir = talk
        ? yaw + (r.x > hero.x ? -0.27 : 0.27)
        : waving
          ? angle(atan2(hero.x - r.x, hero.z - r.z), yaw, 0.58)
          : r.homeZ > 12
            ? PI
            : sin(t * 0.73 + *r.i) * 0.483;
      r.yaw = angle(r.yaw, dir, ease(6, dt));
      if (d > 19 || (dialog && !talk && d < 4.5)) continue;
      double toward = (r.x - hero.x) * sin(yaw) + (r.z - hero.z) * cos(yaw);
      if (!talk && toward > 1.2 && abs((r.x - hero.x) * cos(yaw) - (r.z - hero.z) * sin(yaw)) < 1.32) continue;
      Critter actor = pose(r);
      if (!talk && d < 1.635) {
        double dx = r.x - hero.x,
          dz = r.z - hero.z;
        double side = dx * cos(yaw) - dz * sin(yaw) > 0 ? 1 : -1;
        double shift = side * (1.635 - d);
        actor = r;
        actor.x = r.x + shift * cos(yaw);
        actor.z = r.z - shift * sin(yaw);
      }
      if (hideResidents) continue; // cost isolation, lab runs only
      critter(
        actor,
        t,
        talk
          ? currentSpeech && currentSpeech->actor == "Pip"
            ? ""
            : "talk"
          : waving
            ? "wave"
            : stage == 9 && d < 5
              ? "happy"
              : ""
      );
    }
  }
  if (playtime.active()) return;
  if (dialog) hero.yaw = angle(hero.yaw, yaw + (dialog->who->x > hero.x ? 0.36 : -0.36), ease(8, dt));
  critter(
    pose(hero),
    t,
    (dialog && dialog->who == &hero) || (wish && currentSpeech && currentSpeech->actor == "Pip")
      ? "talk"
      : (stage == 9 && panel == "end") || (!indoor && t < lunchUntil)
        ? "happy"
        : "",
    ride ? ride->type : Text(),
    1
  );
}

// What stop() puts back (keep.h).
static const Kept kept_play{
  vehicles, hero, rewardTime, t, hour, stage, yaw, pitch, zoom, orbit, tilt, zoomSet, indoor, ride, dialog, panel, route, near, met,
  cards, frozen, hasMoved, muted, keys, stick, opening, saveOff, savedState, play_metShared, resumeIndoor, byLair};
static const Zeroed zeroed_play{saveBytes};
} }  // namespace bb
