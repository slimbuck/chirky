// The story: the counting puzzles and who asks them, Ember's lines, the
// neighbourhood's buildings, Pip and the residents, the quests and what is
// said at each, the bikes and cars, the adventure's places and each room's
// postcard. All of it is read from assets/story.json when the game starts
// (loadStory); this file holds what it is read into and the reading.
//
// What the story is, is the file's. What happens in it is the code's: the
// ten stages and what each one does, the three deposits, the three pieces of
// armour, the buildings "home" and "aunt" having gardens. loadStory refuses a
// file the code could not play, and says which entry is wrong.
//
// Every line of speech is the key its recording is looked up by: change one
// and its voice is lost (it is then spoken by rule, speech.h).
#pragma once
#include "json.h"
#include "model.h"

namespace bb { namespace {

// Story beats are keyed by the line that cues them. The same data drives
// the voiced request, the picture, the counting helper and the solution.
std::vector<Puzzle> wishes;
std::vector<Text> emberLines;
Text verseLine;
// What is said when the moonstone is won, and which resident says it.
std::vector<Text> encore;
int encoreBy = 0;
std::map<Text, Text> hints;
std::vector<Text> numberWords;
std::optional<Wish> wish;
int solution(const Puzzle &w) {
  return w.kind == "join" ? w.a + w.b : w.kind == "fade" ? w.a - w.b : w.b - w.a;
}

// Coordinates are [east, south].
std::vector<Place> places;
Site park;
struct Coin { Text id; double x, z; };
std::vector<Coin> coins;
// The park plan is shared by scenery, the map, collision and ride animation.
Point swingSeat(int i) { return {park.x - 3.85 + 2.35 * i, park.z}; }
Point spinner() { return {park.x + 2.9, park.z}; }
Point blanket() { return {park.x + 4.6, park.z + 3.15}; }
Critter playerStyle;
// A resident's i is its place in the list.
std::vector<Critter> residents;
std::vector<Quest> quests;
std::vector<std::vector<Text>> speeches;
// What the screen says as each stage is reached.
std::vector<Text> questNews;
// A ride's i is its place in the list.
std::vector<Ride> rides;
// One keepsake per room, by the place's id.
std::map<Text, Text> postcards;
// The adventure's places: a deposit's ore is its place in the list.
std::vector<Deposit> deposits;
Special special;
std::vector<Text> pieces;

// How much of the story the code plays: quests[stage] for each of its
// stages, a bit of `mined` for each deposit, `armour` counting the pieces.
enum { StoryStages = 10, StoryDeposits = 3, StoryPieces = 3 };

// ---- Reading assets/story.json ----------------------------------------------
// The first thing wrong ends the game with where it is in the file, and the
// rest is read as nothing: fail() (js.h) keeps the first reason.
struct StoryFile {
  static bool wrong(const Text &at, const Text &what) { fail("story.json: " + at + " " + what); return false; }
  static Text text(const Json &j, const char *field, const Text &at, bool mayBeEmpty = false) {
    const Json &v = j[field];
    if (!v.isText() || (!mayBeEmpty && v.str().empty())) { wrong(at + "." + field, mayBeEmpty ? "must be text" : "must be text, and not empty"); return {}; }
    return v.str();
  }
  static double number(const Json &j, const char *field, const Text &at) {
    const Json &v = j[field];
    if (!v.isNumber() || !std::isfinite(v.n)) { wrong(at + "." + field, "must be a number"); return 0; }
    return v.n;
  }
  static int whole(const Json &j, const char *field, const Text &at, int least, int most) {
    const double v = number(j, field, at);
    if (v != std::floor(v) || v < least || v > most) { wrong(at + "." + field, "must be a whole number from " + std::to_string(least) + " to " + std::to_string(most)); return least; }
    return (int)v;
  }
  // Six hex digits, as every colour in the game is written.
  static Text colour(const Json &j, const char *field, const Text &at) {
    const Text v = text(j, field, at);
    bool hex = v.size() == 6;
    for (char c : v) hex = hex && ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'));
    if (!hex) { wrong(at + "." + field, "must be a colour of six hex digits, such as ffdf9c"); return "000000"; }
    return v;
  }
  static Text oneOf(const Json &j, const char *field, const Text &at, std::initializer_list<const char *> allowed) {
    const Text v = text(j, field, at);
    Text list;
    for (const char *a : allowed) { if (v == a) return v; list += Text(list.empty() ? "" : ", ") + a; }
    wrong(at + "." + field, "must be one of: " + list);
    return *allowed.begin();
  }
  // A list with from `least` to `most` entries (most < 0: any number).
  static const Json &list(const Json &j, const char *field, const Text &at, int least, int most = -1) {
    static const Json none = Json::list();
    const Json &v = j[field];
    if (!v.isList()) { wrong(at + "." + field, "must be a list"); return none; }
    if ((int)v.size() < least || (most >= 0 && (int)v.size() > most)) {
      wrong(at + "." + field, least == most ? "must have " + std::to_string(least) + " entries: the game's code plays that many"
                              : "must have at least " + std::to_string(least) + (most >= 0 ? " and at most " + std::to_string(most) : Text()) + " entries");
      return none;
    }
    return v;
  }
  static std::vector<Text> texts(const Json &j, const char *field, const Text &at, int least, int most = -1) {
    std::vector<Text> out;
    const Json &items = list(j, field, at, least, most);
    for (size_t i = 0; i < items.size(); i++) {
      if (!items[i].isText()) { wrong(at + "." + field + "[" + std::to_string(i) + "]", "must be text"); return out; }
      out.push_back(items[i].str());
    }
    return out;
  }
  static Text entry(const char *list, size_t i) { return Text(list) + "[" + std::to_string(i) + "]"; }
  static Critter look(const Json &j, const Text &at) {
    Critter o;
    o.name = text(j, "name", at);
    o.kind = oneOf(j, "kind", at, {"bun", "cat", "bear", "fox"});
    o.fur = colour(j, "fur", at);
    o.coat = colour(j, "coat", at);
    o.accent = colour(j, "accent", at);
    o.scale = number(j, "scale", at);
    if (o.scale <= 0) wrong(at + ".scale", "must be more than 0");
    return o;
  }
  static Site site(const Json &j, const Text &at) { return {number(j, "x", at), number(j, "z", at), text(j, "name", at)}; }
};

// Read the story. False, with the game over, if the file is not one the
// code can play.
bool loadStory() {
  using F = StoryFile;
  const std::vector<uint8_t> bytes = readFile("story.json");
  if (ending.over) return false;
  const Json s = Json::parse(std::string_view((const char *)bytes.data(), bytes.size()));
  if (!s.isRecord()) return F::wrong("the file", "is not JSON");
  if (s["version"].number() != 1) return F::wrong("version", "must be 1");

  playerStyle = F::look(s["player"], "player");

  residents.clear();
  // Cast numbers 0 to 11 are the residents'; 12 is Ember's and 13 Pip's (faces.h).
  const Json &cast = F::list(s, "residents", "story", 1, 12);
  for (size_t i = 0; i < cast.size(); i++) {
    const Text at = F::entry("residents", i);
    Critter o = F::look(cast[i], at);
    o.role = F::text(cast[i], "role", at);
    o.x = o.homeX = F::number(cast[i], "x", at);
    o.z = o.homeZ = F::number(cast[i], "z", at);
    o.hint = F::text(cast[i], "hint", at);
    o.chat = F::text(cast[i], "chat", at);
    o.i = (int)i;
    o.yaw = o.step = o.speed = 0;
    for (const Critter &r : residents) if (r.name == o.name) F::wrong(at + ".name", "is another resident's name too: " + o.name);
    residents.push_back(o);
  }
  auto resident = [&](const Text &name) { for (size_t i = 0; i < residents.size(); i++) if (residents[i].name == name) return (int)i; return -1; };

  places.clear();
  postcards.clear();
  const Json &built = F::list(s, "places", "story", 1);
  for (size_t i = 0; i < built.size(); i++) {
    const Text at = F::entry("places", i);
    Place b;
    b.id = F::text(built[i], "id", at);
    b.name = F::text(built[i], "name", at);
    b.x = F::number(built[i], "x", at);
    b.z = F::number(built[i], "z", at);
    b.wall = F::colour(built[i], "wall", at);
    b.roof = F::colour(built[i], "roof", at);
    b.trim = F::colour(built[i], "trim", at);
    b.theme = F::oneOf(built[i], "theme", at, {"home", "cafe", "post", "books", "bike", "art", "greens", "music"});
    if (built[i].has("sign")) {
      b.sign = F::text(built[i], "sign", at);
      if (b.sign.size() > 8 || b.sign.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ") != Text::npos)
        F::wrong(at + ".sign", "must be 1 to 8 capitals A-Z");
    }
    if (built[i].has("item") || built[i].has("price") || built[i].has("tool")) {
      b.item = F::text(built[i], "item", at);
      b.price = F::whole(built[i], "price", at, 1, 99);
      if (built[i].has("tool")) {
        b.tool = F::text(built[i], "tool", at);
        for (const Place &other : places)
          if (b.tool == other.tool) F::wrong(at + ".tool", "is already sold at " + other.name);
      }
    }
    // A building south of the green faces north; its door is on that side.
    b.dir = b.z > 12 ? -1 : 1;
    b.door = b.z + (b.z > 12 ? -1 : 1) * 3.55;
    if (postcards.count(b.id)) F::wrong(at + ".id", "is another place's id too: " + b.id);
    postcards[b.id] = F::text(built[i], "postcard", at);
    places.push_back(b);
  }

  park = F::site(s["park"], "park");
  coins.clear();
  const Json &trail = F::list(s, "coins", "story", 0, 64);
  for (size_t i = 0; i < trail.size(); i++) {
    const Text at = F::entry("coins", i);
    const Json &c = trail[i];
    Coin coin{F::text(c, "id", at), F::number(c, "x", at), F::number(c, "z", at)};
    for (const Coin &other : coins) if (other.id == coin.id) F::wrong(at + ".id", "must be unique");
    coins.push_back(coin);
  }

  rides.clear();
  const Json &parked = F::list(s, "rides", "story", 0);
  for (size_t i = 0; i < parked.size(); i++) {
    const Text at = F::entry("rides", i);
    Ride v;
    v.type = F::oneOf(parked[i], "type", at, {"bike", "car"});
    v.x = F::number(parked[i], "x", at);
    v.z = F::number(parked[i], "z", at);
    v.yaw = F::number(parked[i], "yaw", at);
    v.i = (int)i;
    rides.push_back(v);
  }

  deposits.clear();
  const Json &rocks = F::list(s, "deposits", "story", StoryDeposits, StoryDeposits);
  for (size_t i = 0; i < rocks.size(); i++) {
    const Site p = F::site(rocks[i], F::entry("deposits", i));
    deposits.push_back({p.x, p.z, p.name, (int)i});
  }
  special.forge = F::site(s["sites"]["forge"], "sites.forge");
  special.cave = F::site(s["sites"]["cave"], "sites.cave");
  pieces = F::texts(s, "armour", "story", StoryPieces, StoryPieces);

  wishes.clear();
  // The lair asks three from the fourth on, and three from the seventh on a
  // second visit (battle.h).
  const Json &asked = F::list(s, "puzzles", "story", 9);
  for (size_t i = 0; i < asked.size(); i++) {
    const Text at = F::entry("puzzles", i);
    Puzzle w;
    w.kind = F::oneOf(asked[i], "kind", at, {"fill", "pair", "fade", "join"});
    w.who = F::text(asked[i], "who", at);
    w.title = F::text(asked[i], "title", at);
    w.a = F::whole(asked[i], "a", at, 0, 10);
    w.b = F::whole(asked[i], "b", at, 0, 10);
    w.line = F::text(asked[i], "line", at);
    if (solution(w) < 1 || solution(w) > 10) F::wrong(at, "must have an answer from 1 to 10; this one's is " + std::to_string(solution(w)));
    wishes.push_back(w);
  }

  quests.clear();
  speeches.clear();
  questNews.clear();
  const Json &stages = F::list(s, "quests", "story", StoryStages, StoryStages);
  for (size_t i = 0; i < stages.size(); i++) {
    const Text at = F::entry("quests", i);
    Quest q;
    q.title = F::text(stages[i], "title", at);
    q.task = F::text(stages[i], "task", at);
    q.goal = F::text(stages[i], "goal", at, true);
    if (!q.goal.empty() && q.goal != "ore" && q.goal != "forge" && q.goal != "cave" && resident(q.goal) < 0)
      F::wrong(at + ".goal", "must be a resident's name, \"ore\", \"forge\", \"cave\" or \"\"; it is \"" + q.goal + "\"");
    quests.push_back(q);
    questNews.push_back(F::text(stages[i], "news", at, true));
    // A line of speech, or {"puzzle": n} where that puzzle is asked.
    std::vector<Text> speech;
    const Json &lines = F::list(stages[i], "speech", at, 0);
    for (size_t k = 0; k < lines.size(); k++) {
      const Text line = at + ".speech[" + std::to_string(k) + "]";
      if (lines[k].isText() && !lines[k].str().empty()) speech.push_back(lines[k].str());
      else if (lines[k].isRecord()) {
        const int n = F::whole(lines[k], "puzzle", line, 0, (int)wishes.size() - 1);
        if (n < (int)wishes.size()) speech.push_back(wishes[(size_t)n].line);
      } else F::wrong(line, "must be a line of speech or {\"puzzle\": n}");
    }
    speeches.push_back(speech);
  }

  hints.clear();
  for (const char *kind : {"fill", "pair", "fade", "join"}) hints[kind] = F::text(s["hints"], kind, "hints");
  numberWords = F::texts(s, "numbers", "story", 10, 10);
  emberLines = F::texts(s["ember"], "lines", "ember", 2, 2);
  verseLine = F::text(s["ember"], "verse", "ember");
  encore = F::texts(s["encore"], "lines", "encore", 1);
  encoreBy = resident(F::text(s["encore"], "who", "encore"));
  if (encoreBy < 0) { F::wrong("encore.who", "must be a resident's name"); encoreBy = 0; }
  return !ending.over;
}

// What the town's files were made from: the town is made on the developer's
// machine (compileTown, frame.h) and loaded here, and it is only this
// story's town while these agree. It is everything of the story the town is
// built from: where each building is and its colours, and where the
// deposits, the anvil and the lair are. tools/bb-town/town.cjs works out the
// same text to know when the files must be made again.
Text townStamp() {
  Json made = Json::list();
  for (const Place &b : places) made.push(Json::list().push(b.id).push(b.x).push(b.z).push(b.wall).push(b.roof).push(b.trim).push(b.theme).push(b.sign));
  made.push(Json::list().push(park.x).push(park.z));
  for (const Deposit &d : deposits) made.push(Json::list().push(d.x).push(d.z));
  for (const Site *p : {&special.forge, &special.cave}) made.push(Json::list().push(p->x).push(p->z));
  // FNV-1a, 64 bits.
  uint64_t h = 0xcbf29ce484222325ull;
  for (unsigned char c : made.text()) { h ^= c; h *= 0x100000001b3ull; }
  char hex[17];
  snprintf(hex, sizeof hex, "%016llx", (unsigned long long)h);
  return hex;
}

// What stop() puts back (keep.h).
static const Kept kept_story{park, coins, wish, residents, rides, wishes, emberLines, verseLine, encore, encoreBy, hints, numberWords, places, playerStyle,
                             quests, speeches, questNews, postcards, deposits, special, pieces};
} }  // namespace bb
