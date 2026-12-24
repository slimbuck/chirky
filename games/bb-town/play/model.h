// The model: every record type, every piece of state more than one file
// touches and every function's signature. It is what lets the files below be
// written apart and still fit.
//
// Which file holds which part of the script this was ported from. The line
// numbers, here and in the other files, are that script's; README.md says
// where to find it.
//
//   js.h, matrix.h   35-42      the arithmetic helpers and the matrix library (line 32)
//   meshes.h         51-147     mesh(), the seventeen plain shapes
//                    672, 708-714  shapes, ids, the mesh flags (in finishMeshes)
//                    4794-4910  compact, detail, level, the coarse levels, face winding
//   parts.h          148-246, 263-270  rgb, at, part, box..pole, rod, ring, sculpt
//                    674-696    groups, groupIndex, parts, pack
//   model.h          43-50      seed, rand, pick;  4129 dist  (defined below)
//   story.h          867-1210   puzzles, places, residents, quests, speeches, rides, postcards
//   armour.h         275-282    the silver flags and the two plain metals
//                    2942-3271  shell, the sculpted meshes, silverHelmet, silverBody, silverPick
//   faces.h          251-261    the eye meshes (registered by setup_faces)
//                    1213-1486  smooth, beat, expression, drawEyes
//                    1814-1875  the mouth mesh, shapesOfSpeech, drawMouth
//   speech.h         1489-1716  the speech clock, mouth shapes for sounds, the text fallback
//                    4237-4240, 4244-4255  sound, tone, chime, voice
//   figures.h        1878-2184  the named colours, petal, critter, vehicle
//   scenery.h        2187-2939  world, begin..windowPane, town, inside, reward, details
//   quest.h          3274-3601  progress flags, deposits, sites, advanceQuest..adventureDetails
//   battle.h         3604-4124  Ember's lair
//   play.h           159 (vehicles), 4127-4155, 4163-4236, 4256-4738
//                               state, progress/save/load, goal, options, interactions,
//                               dialogue, act, collision, path finding, motion, camera,
//                               cutaways, pose, parked, populate
//   interface.h      4942-5732  quads, text, cards, toast, menus, puzzle, speech, HUD
//   frame.h          1-31 (innerWidth, innerHeight, tv), 657-668, 671, 697-705, 706-864,
//                    4241-4243 (soundInfo), 4913-4941, 5733-6041
//
// main.cpp includes them: js, matrix, meshes, parts, data, host, model, json,
// story, armour, faces, speech, figures, scenery, quest, battle, play,
// interface, frame. No file needs splitting: armour.h's flags (275-282) are
// plain values and everything shared is declared here, so a file may use
// what a later file defines. Only the order of the setup calls matters.
//
// Left out, because nothing on the console reaches it: 4-19, 24-29 (fatal,
// browser, the fake document), 287-654, 1717-1811, 4739-4791, fail (4157),
// resetRequested, frameRate, skyTime, quality, U, canvas, storageKey,
// audioOn (an empty function: drop the call at 4383), speechStatus, heldPose,
// speaker, listen, and every `$('#...')` statement (3620, 4365, 4404-4405,
// 4502). params is "?play", so facePreview (1493) and silverPreview (551)
// are both false: drop every branch on them (1261, 1641-1644, 1670,
// 1853-1859 "locked", 4595-4599, 4602-4605, 4675-4679). There is no speech
// synthesiser: performLine ends at `return silentTrack(s)` where the script
// reached 1683, and a Speech has no "utterance".
//
// What the script did while loading, in order. setup() calls these so; the
// order of the mesh() calls is the meshes' numbers, which town.poses holds:
//
//   1. frame.h         21-23    tv, innerWidth, innerHeight from the command line
//   2. plainMeshes()   69-147   box soft puff puffSmall ball round pearl seed speck
//                               bud tiny tube pole cone pot ring tyre
//   3. setup_faces()   251-261  dome lid iris brow;  1816  mouth
//   4. setup_armour()  2981-3050  helm browLip hatLine lining;  3052  crest;
//                      3067-3153  cuirass tasset beltLip pauldron shoulderLip;
//                      3159-3182  plume;  3242  pickHead
//   5. setup_battle()  3844     sail
//   6. finishMeshes()  4814-4910, 708-714
//   7. frame.h         4913-4919, then 5751-5824: sound, --compile-town, loadTown,
//                      --silver, --hour, --start, saveOff, fresh, the stored record
//
// The story's tables (places, residents, rides, deposits, wishes and the
// rest of story.h) are read from assets/story.json by loadStory(), the first
// thing setup() does; what the script worked out as it declared them (a
// place's door, a resident's home) is worked out there. mouthMap is finished
// in its initialiser.
//
// For whoever writes one of the files:
//   - Define every global declared `extern` here, plainly (not inline, not
//     static), with the script's initial value, where the script declared it.
//     Define every function prototyped here in the file it is listed under,
//     plainly. Default arguments are given here and nowhere else.
//   - A helper or table that is not declared here is yours: give it the
//     script's name if it has one (they are listed as "its own" below), or a
//     name starting with your file's name (speech_lower). There is one
//     namespace and one translation unit, so two files must not invent the
//     same name.
//   - Lists that hold records others point at (places, residents, rides,
//     deposits, wishes) are filled once, when the story is read, and never
//     resized after: a pointer to an element is that record's identity, as
//     the object was in the script.
#pragma once
#include "parts.h"
#include "../world.h"
#include "data.h"
#include "host.h"

namespace bb { namespace {

struct Json;         // json.h: the town file and the progress record
struct FrameResult;  // frame.h: what renderFrame reports

// ===========================================================================
// Records
// ===========================================================================

// An interface colour: red, green, blue, 0 to 255 (hex3).
using Rgb = std::array<int, 3>;
// A step of the walking route (route), a path-finding cell's centre.
struct Point { double x = 0, z = 0; };
// Half width, half opening, corner lift, upper teeth, tongue height, lower
// teeth, and amount of Pip's front tooth.
using MouthShape = std::array<double, 7>;

// ---- story.h ---------------------------------------------------------------
// One of `wishes`: a counting puzzle. kind is "fill", "pair", "fade" or "join".
struct Puzzle { Text kind, who, title; int a = 0, b = 0; Text line; };
// A building. dir is 1 (door to the south) or -1; door is the door's z.
struct Place { Text id, name; double x = 0, z = 0; Text wall, roof, trim, theme, sign, item, tool; int price = 0; double dir = 1, door = 0; };
// A character with a body: each of `residents`, `hero` (playerStyle plus a
// position) and `dragonStyle`. The script had three shapes of object here and
// one set of functions that took any of them (critter, expression, drawEyes,
// pose, say), so they are one struct; a field a shape lacked keeps its
// default and is never read for it. `i` is the cast number: 0-11 for
// residents, 12 for Ember, absent for Pip, where the script wrote `o.i ?? 13`
// (i.value_or(13)), `o.i === undefined` (!i) and `o.i || 0` (i.value_or(0)).
// pose() and populate() make altered copies ({...o, x, z, yaw}); a copy is
// still the same performer because faces are kept by cast number, and
// critter() knows Pip by name, not by address.
struct Critter {
  Text name, role, kind;      // kind: "bun", "cat", "bear", "fox", "dragon"
  Text fur, coat, accent;     // six hex digits each
  double x = 0, z = 0, scale = 0;
  Text hint, chat;
  std::optional<int> i;
  double homeX = 0, homeZ = 0, yaw = 0, step = 0, speed = 0, lean = 0;
};
// quests[stage] was [title, task, goal]: goal is a resident's name, "ore",
// "forge", "cave" or "" (see goal()).
struct Quest { Text title, task, goal; };
// A bike or a car. lean was absent until first ridden and read as `lean || 0`.
// inside() draws a shop's display bike from a Ride made on the spot.
struct Ride { Text type; double x = 0, z = 0, yaw = 0; int i = 0; double spin = 0, speed = 0, lean = 0; };

// ---- quest.h ---------------------------------------------------------------
struct Deposit { double x = 0, z = 0; Text name; int ore = 0; };
struct Site { double x = 0, z = 0; Text name; };
// special.forge and special.cave. `special[id]` (4260) is forge for "forge",
// cave for "cave" and nothing for anything else.
struct Special { Site forge, cave; };
// A swing of the pick in progress.
struct Mining { const Deposit *p = nullptr; double start = 0; };

// ---- faces.h ---------------------------------------------------------------
// One performer's attention and expression (performances). Fields the script
// added after making the record: mode and start (absent until the first call,
// so the first comparison always differs), duration (read as `duration ||
// 0.2`), second, squeeze, and the lips drawMouth keeps (absent until first
// drawn: `f.lipTime ?? t`, `!f.lips`). follow('x', ...) named a field by text:
// pass the field by reference.
struct Face {
  bool far = false;
  uint32_t seed = 0;
  double clock = 0, since = 0, x = 0, y = 0, head = 0, tilt = 0;
  double blinkAt = 0, blinkStart = 0, glanceAt = 0, glanceX = 0, glanceY = 0, lookAway = 0;
  double smile = 0, worry = 0, wow = 0, raise = 0, query = 0, focus = 0;
  std::optional<Text> mode;
  std::optional<double> start;
  double duration = 0, squeeze = 0;
  bool second = false;
  std::optional<double> lipTime;
  std::optional<MouthShape> lips;
};

// ---- speech.h --------------------------------------------------------------
// A mouth shape's name (a key of shapesOfSpeech) and the frame it is due.
struct SpeechKey { double at = 0; Text name; };
// The line being spoken (currentSpeech). speechKeys() fills keys, starts and
// frames; performLine adds the rest (the script's {...track, actor, ...}).
// actor is "" where the script had undefined; node is true once the renderer
// plays a clip; start is in seconds on speechClock.
struct Speech {
  std::vector<SpeechKey> keys;
  std::vector<double> starts;
  double frames = 0;
  Text actor;
  int cursor = 0;
  bool waiting = true, node = false;
  double duration = 0, start = 0;
};
// What sampleSpeech returns: from shape a to shape b, k of the way.
struct MouthSample { Text a, b; double k = 0; };
// What textTrack returns. The script's third element, the words' positions,
// was only for the browser's synthesiser and is left out.
struct TextTrack { Text phones; std::vector<double> frames; };
// The script's `sound` object. Its tone, clip and stop were empty functions
// until graphics() (760-765) replaced them with the renderer's, which it did
// on the console and for --sound= whether or not the sound then started.
// frame.h sets wired, on and taped there.
struct Sound {
  bool on = false;     // the renderer's sound started
  bool wired = false;  // tone, clip and stop reach the renderer
  bool taped = false;  // --sound=: frame.h advances the tape each frame
  void tone(double freq, double length, double volume, double delay, int wave) const {
    if (wired) bb_soundTone((float)freq, (float)length, (float)volume, (float)delay, wave);
  }
  void clip(uint32_t first, uint32_t frames, int rate, double gain) const {
    if (wired) bb_soundClip(first, frames, (unsigned)rate, (float)gain);
  }
  void stop() const { if (wired) bb_soundStop(); }
};

// ---- scenery.h -------------------------------------------------------------
// Something to walk round: centre and half sizes. g is the group that was
// being built (kept because town.json holds it).
struct Obstacle { double x = 0, z = 0, w = 0, d = 0; Group g; };
// A thing that can be hidden when it is between the camera and Pip.
struct GroupBox { double x = 0, z = 0, w = 0, d = 0, h = 0; Group id; };
// A scene: the town, a room or the cave. Scenes are made once and kept
// (exterior, worlds, caveWorld) and compared by address, so begin() makes
// one with `new` and everything holds a World *.
//   byType   the script's object keyed by mesh name. Its values were read in
//            the order the names were first added, so this is a list in that
//            order: {mesh number, its parts}. Empty for the town, which comes
//            from town.poses.
//   lights   x, y, z, power.
//   vox      64 x 16 x 64 RGBA; block() stores with toU8.
//   fixed    the town only: how many parts town.poses holds.
//   live     what liveScenery made (packed says it has), for a room or the cave.
struct World {
  std::vector<std::pair<int, std::vector<Item *>>> byType;
  std::vector<Obstacle> obstacles;
  std::vector<GroupBox> groups;
  std::vector<Vec4> lights;
  std::vector<uint8_t> vox;
  bool room = false;
  int size = 0, fixed = 0;
  std::vector<float> live;
  bool packed = false;
};
// Every world made, where it stays until the game is stopped.
inline std::deque<World> worldsMade;

// ---- armour.h --------------------------------------------------------------
// A cross-section of a shell: height, radius and how open the seam is to the
// light (the script's `rows[i][2] ?? 1`).
struct ShellRow { double y = 0, r = 0, shade = 1; };
// Bends a shell's point; null for none.
using Deform = Vec3 (*)(double x, double y, double z, double a, double r);

// ---- play.h ----------------------------------------------------------------
// The conversation in progress. who is &hero or a resident; side is set by
// camera() before anything reads it (the script left it absent till then).
struct Dialog {
  Critter *who = nullptr;
  std::vector<Text> lines;
  int i = 0;
  double start = 0;
  bool advance = false;
  Critter *base = nullptr;
  double side = 0;
};
// Something the action button can do here: an entry of options() and
// adventureOptions(), and `near`. The script spread a resident, a ride, a
// deposit, a site or Pip into a new object and added label, range and
// action; of the spread fields only these were ever read from it: x and z
// (copied when the list was made, so `near` keeps where the thing was then),
// who (the resident, for "Talk to" only) and type (a ride's, else "").
// action is kept and called later: capture by value.
struct Option {
  double x = 0, z = 0;
  Text label;
  double range = 0;
  std::function<void()> action;
  Critter *who = nullptr;
  Text type;
};
constexpr double churchX=-37, churchZ=1;
inline double elevation(double z) { return trailHeight(z); }
void hillScenery();
void hillDetails();
extern Special special;  // 3280: story.h reads it
// Somewhere to walk to or point at: what goal() returns, what navigate()
// takes and a menu row's spot and walk. The script passed a resident, a
// deposit, a site, {x, z} or {name, x, z}; all were read at once, so this is
// a copy of x, z and name plus the two identities the script tested:
//   `goal() === r`, `residents.includes(dest)`   is(&r), resident
//   `dest === special.forge`                     forge
// navigate() also read dest.who and dest.type (4444-4448); nothing it is
// given has either, so those two branches go. Make one from a Critter only
// for a resident.
struct Spot {
  double x = 0, z = 0;
  Text name;
  const Critter *resident = nullptr;
  bool forge = false;
  Spot() {}
  Spot(double x, double z, const Text &name = Text()) : x(x), z(z), name(name) {}
  Spot(const Critter &r) : x(r.x), z(r.z), name(r.name), resident(&r) {}
  Spot(const Deposit &p) : x(p.x), z(p.z), name(p.name) {}
  Spot(const Site &s) : x(s.x), z(s.z), name(s.name), forge(&s == &special.forge) {}
  // The script's `r === goal()`. A null r is never the goal: write
  // `tagged !== dest` (5635) as !dest->is(tagged).
  bool is(const Critter *r) const { return r && resident == r; }
};
// A parked ride's parts as last drawn (the script's `vehicles` map).
struct Parked { double x = 0, z = 0, yaw = 0, spin = 0; std::vector<float> packed; };
// The script's `keys` object, which the frame loop replaced whole each frame.
// Only these six were ever set; motion() also read KeyW/A/S/D and
// ShiftLeft/Right, which nothing sets: leave those terms out. `keys = {}` is
// `keys = Keys()`.
struct Keys { bool ArrowLeft = false, ArrowRight = false, ArrowUp = false, ArrowDown = false, KeyQ = false, KeyR = false; };

// ---- interface.h -----------------------------------------------------------
// A line of a menu page (menuRows). icon and mark are sprite names, "" for
// none; colour, spot, walk and act are absent on rows that had none; value
// "" is no value. friend is a keyword here.
struct MenuRow {
  Text label, icon;
  std::optional<Rgb> colour;
  std::optional<Spot> spot, walk;
  bool friend_ = false;
  Text mark, title, text, value;
  std::function<void()> act;
};
// The open panel's state (menu). sung: the notes played so far. rung: the
// chime lit and when. heard: when Rowan began to sing it through.
struct Menu {
  int row = 0, top = 0;
  bool sure = false;
  std::vector<int> sung;
  int rung = -1;
  double rungAt = -9, heard = -9, done = -1;
  Text cue = "Play the four notes in order.";
};
// A star of a puzzle's picture: "gold", "blue", "empty" or "asleep".
struct Star { Text state; bool count = false; int line = 0; };
// The puzzle on screen (wish). options is a local of that name in openWish,
// where it hides the function options().
struct Wish {
  const Puzzle *w = nullptr;
  int answer = 0;
  std::array<int, 3> options{};
  std::vector<Star> stars;
  std::vector<int> wrong;
  int pick = 1;
  Text cue;
  double counting = -1, done = -1;
};

// ---- battle.h --------------------------------------------------------------
struct Shot { double x = 0, z = 0, born = 0; bool charged = false; };
struct Zone { double x = 0, z = 0, r = 0; };
// The encounter (battle). mode: "ready", "fight", "listen", "won". phase:
// "wind", "fire", "open", "song". Added by the script after resetBattle and
// read only once set: thanked, sent, progress, victory; closeUp was read as
// `closeUp || 0`. shield is 0 or 1.
struct Battle {
  Text mode = "ready";
  double clock = 0;
  int dodges = 0, verse = 3, hits = 0;
  Text phase = "wind";
  double phaseTime = 0;
  int round = 0;
  std::vector<Shot> shots;
  std::vector<Zone> zones;
  int shield = 0;
  double swing = 0, hurt = 0, flash = 0, spark = 0;
  bool thanked = false;
  int sent = 0;
  double progress = 0, victory = 0, closeUp = 0;
};

// ===========================================================================
// Defined here: lines 43-50 and 4129, which every file uses
// ===========================================================================

// The world generator. Scenery is built from it (begin() restarts it), and
// motion() draws Pip's footstep pitch from it too.
inline uint32_t seed = 242;
inline double rand() {
  seed = 1664525u * seed + 1013904223u;
  return seed / 4294967296.0;
}
// pick({"ff654b", "fff5ca"}), pick(palette). With colours of mixed types say
// which: pick<Colour>({cream, "dd6542"}). It calls rand(): see rule 3.
template <class T> T pick(std::initializer_list<T> a) { return a.begin()[(size_t)floor(rand() * a.size())]; }
template <class C> auto pick(const C &a) -> decltype(a[0]) { return a[(size_t)floor(rand() * a.size())]; }
// Between any two things with an x and a z.
template <class A, class B> double dist(const A &a, const B &b) { return hypot(a.x - b.x, a.z - b.z); }
// The script's list.includes(value): includes(cards, indoor->id), includes({2, 4, 6, 8}, stage).
template <class C, class V> bool includes(const C &list, const V &value) {
  for (const auto &item : list) if (item == value) return true;
  return false;
}
template <class T, class V> bool includes(std::initializer_list<T> list, const V &value) {
  for (const T &item : list) if (item == value) return true;
  return false;
}

// ===========================================================================
// State and functions, by file
// ===========================================================================

// ---- story.h (867-1210) ----------------------------------------------------
// All but `wish` are read from assets/story.json by loadStory() and are then
// as fixed as when they were written here.
extern std::vector<Puzzle> wishes;                       // 869
extern std::vector<Text> emberLines;                     // 943
extern Text verseLine;                                   // 947
extern std::vector<Text> encore;                         // 948
extern int encoreBy;                                     // which resident says it
extern std::map<Text, Text> hints;                       // 949: by a puzzle's kind
extern std::vector<Text> numberWords;                    // 956
extern std::optional<Wish> wish;                         // 957
extern std::vector<Place> places;                        // 965: dir and door worked out from z
extern Critter playerStyle;                              // 989
extern std::vector<Critter> residents;                   // 990: i, homeX, homeZ, yaw, step, speed added
extern std::vector<Quest> quests;                        // 1140
extern std::vector<std::vector<Text>> speeches;          // 1152: by stage
extern std::vector<Text> questNews;                      // 3292: by stage
extern std::vector<Ride> rides;                          // 1189: i, spin, speed added
extern std::map<Text, Text> postcards;                   // 1197: by a place's id
extern std::vector<Text> pieces;                         // 3284: the armour, in the order it is fitted
bool loadStory();
Text townStamp();

int solution(const Puzzle &w);                           // 958

// ---- armour.h (275-282, 2942-3271) -----------------------------------------
// Its own: satinDefault (275).
extern double roughness;                                 // 276
extern int pipStart;                                     // 277: critter sets it; nothing here reads it
extern bool reflective, crafted, silverFinish;           // 278
// The metals are not const: --silver=mask repaints all four (5767).
extern Metal polished, plate;                            // 281
extern Metal brightRim, silverShell;                     // 2969
extern const Colour undercut, antique;                   // 2971

// Registers, in this order: helm, browLip, hatLine, lining (shell), crest
// (mesh), cuirass, tasset, beltLip, pauldron, shoulderLip (shell), plume,
// pickHead (mesh).
void setup_armour();
void shell(const char *name, double width, double depth, double power, const std::vector<ShellRow> &rows, Deform deform, int segments = 48);  // 2945
void piece(const char *name, const Colour &metal, double x = 0, double y = 0, double z = 0, double rz = 0, double rx = 0, double ry = 0);    // 2973
Vec3 browCurve(double x, double y, double z, double a, double r);   // 2976
Vec3 chestCurve(double x, double y, double z, double a, double r);  // 3062
void stud(double x, double y, double z, double r);       // 3154
void silverHelmet();                                     // 3183
void silverBody();                                       // 3219
void silverPick();                                       // 3262

// ---- faces.h (251-261, 1213-1486, 1814-1875) -------------------------------
// By cast number. A reference to an entry stays good while others are added.
extern std::unordered_map<int, Face> performances;       // 1215
extern const std::unordered_map<Text, MouthShape> shapesOfSpeech;  // 1824: battle.h reads it too

// Registers, in this order: dome, lid, iris, brow (251-261), mouth (1816).
void setup_faces(bool small = false);
double smooth(double a, double b, double x);             // 1216
double beat(double age, double attack, double hold, double release);  // 1220
// mode is "", "talk", "wave" or "happy". Its `random` (1251) is a local that
// steps f.seed, not host.h's random().
Face &expression(const Critter &o, double t, const Text &mode, double moving);  // 1223
void drawEyes(const Critter &o, Face &f, double t, double breath);              // 1392
// mood is 0 or 1 (`mood || f.smile > 0.33`).
void drawMouth(const Critter &o, Face &f, const Text &mode, double mood, double t);  // 1852

// ---- speech.h (1489-1716, 4237-4240, 4244-4255) ----------------------------
// Its own: soundShapes, mouthMap, cmu.
extern std::optional<Speech> currentSpeech;              // 1497
extern bool english;                                     // 1657
extern Sound sound;                                      // 4239

// What performance.now() was: milliseconds, so the script's
// `performance.now() * 0.001` is written the same (1622, 1654, 1678). The
// wall clock on the console, stepped by the frame in a scripted run.
// frame.h defines it.
double speechClock();
Text pronounce(const Text &word);                        // 1555
TextTrack textTrack(const Text &line);                   // 1577
// phones is read a character at a time beside frames: character i (not byte
// i) goes with frames[i], and a frame past the last character has no sound.
// Returns a Speech with keys, starts and frames set.
Speech speechKeys(std::string_view phones, const std::vector<double> &frames);  // 1593
// Nothing if the line is over, in which case it has called stopSpeech() and
// s (currentSpeech's value) is gone: do not touch s after that.
std::optional<MouthSample> sampleSpeech(Speech &s);      // 1620
void stopSpeech();                                       // 1636
void silentTrack(Speech &s);                             // 1650
// The script's was async but never waited before 1683, where the port stops.
// A clip was [who, phones, timing, first, count]: a VoiceClip. inEnglish
// defaults to the setting when the call is made.
void performLine(const Text &line, bool inEnglish = english, const VoiceClip *performanceClip = nullptr);  // 1658
// wave: "sine" or "triangle".
void tone(double freq, double length = 0.152, double volume = 0.055, double delay = 0, std::string_view wave = "sine");  // 4244
void chime(bool big = false);                            // 4247
void voice();                                            // 4250

// ---- figures.h (1878-2184) -------------------------------------------------
extern const Colour ink, milk, rose, brass, leather;     // 1878

void petal(double x, double y, double z, const Colour &color, double size);  // 1883
// riding is "", "car" or "bike" (the script passed `ride?.type`, absent when
// walking). mood is 0 or 1.
void critter(const Critter &o, double t, const Text &mode = "", const Text &riding = "", double mood = 0);  // 1899
// inside() calls it with one argument (2784); the script's t is not used.
void vehicle(const Ride &v, bool active = false, double t = 0);  // 2090

// ---- scenery.h (2187-2939) -------------------------------------------------
extern const Colour wood, darkWood, cream, iron, leaf;   // 2187
extern World *world, *exterior;                          // 2192: null until loadTown
extern std::unordered_map<Text, World *> worlds;         // 2194: rooms, by place id
extern int serial;                                       // 2195

void begin(bool room = false);                           // 2196
// Sorts the batch into world->byType, a mesh's entry made when its first part
// is met (see World).
World *finish();                                         // 2202
void block(double x, double z, double w, double d, double y = 0, double h = 0, const Colour &c = wood, double opacity = 1, bool collide = true);  // 2208
// fn runs once, before groupObject returns. A group the script numbered
// (`id = ++serial`) is groupNumber(n); the default is worked out at each call.
void groupObject(double x, double z, double w, double d, double h, const std::function<void()> &fn, const Group &id = groupNumber(++serial));  // 2219
void floral(double x, double y, double z, int n, double scale = 1);  // 2225
void shrub(double x, double z, double s = 1);            // 2251
void tree(double x, double z, double s = 1, bool fruit = false);  // 2268
void lamp(double x, double z);                           // 2307
// n is a count, but 2324 halves it: a double, so (n - 1) / 2 keeps its half.
void fence(double x, double z, double n, double axis = 0);  // 2320
void house(const Place &b);                              // 2331
void windowPane(double x, double y, const Colour &c, double s = 1);  // 2468
void upstreamRidge();
World *town();                                           // 2494
World *inside(const Place &b);                           // 2716
void reward(double t);                                   // 2804
void details(double t);                                  // 2844

// ---- quest.h (3274-3601) ---------------------------------------------------
// Its own: pieces (3284).
extern bool swordReady;                                  // 3275
extern int mined;                                        // 3276: a bit for each deposit
extern int armour;                                       // 3277: pieces fitted, 0 to 3
extern std::optional<Mining> mining;                     // 3278
extern std::vector<Deposit> deposits;                    // 3279: story.h reads them
extern const Colour steel, silver, trimGold, navy, moon; // 3286

int countIron();                                         // 3285
void advanceQuest();                                     // 3291
Text gearList();                                         // 3311
std::vector<Option> adventureOptions();                  // 3321
void finishMining();                                     // 3398
void jewel(double x, double y, double z, double r, const Colour &c = moon, double glow = 0.67);  // 3408
void drawPick();                                         // 3411
// critter() hands this to at() as the thing to draw (1984): there it is
// called with no argument.
void drawSword(bool inlaid = true);                      // 3419
void drawHelm();                                         // 3431
void kitBody();                                          // 3458
void foxEars(double s);                                  // 3470
void foxTail(double t);                                  // 3488
void buildAdventureSites();                              // 3496
void adventureDetails(double t);                         // 3562

// ---- battle.h (3604-4124) --------------------------------------------------
// Its own: caveWorld (3607), answerSong (3608), dragonStyle (3609, a Critter).
// ember() and updateEncounter() have a local called wind, which hides the
// drawing kit's wind without changing it.
extern std::optional<Battle> battle;                     // 3606

// Registers: sail (3844).
void setup_battle();
double battleWidth();                                    // 3610
void enterBattle();                                      // 3613
void resetBattle();                                      // 3625
void leaveBattle();                                      // 3647
void battleAction();                                     // 3662
void deliverNotes();                                     // 3676
void newVolley();                                        // 3683
void updateEncounter(double dt);                         // 3699
void battleCamera();                                     // 3763
World *buildCave();                                      // 3781
void ember(double t);                                    // 3851
void drawEncounter();                                    // 3985

// ---- play.h (159, 4127-4155, 4163-4236, 4256-4738) -------------------------
// Its own: saveBytes (4167), byLair (4555). The script's saveStore and
// saveLoad are bb_saveStore and bb_saveLoad.
extern std::unordered_map<const Ride *, Parked> vehicles;  // 159
extern Critter hero;                                     // 4127
void styleHero();                                        // the story's look for Pip, once it is read
extern double rewardTime, t, hour;                       // 4130
extern int stage;                                        // 4133
extern double yaw, pitch, zoom, orbit, tilt, zoomSet;    // 4134
extern const Place *indoor;                              // 4140: null outdoors
extern Ride *ride;                                       // 4141: null on foot
extern std::optional<Dialog> dialog;                     // 4142
extern Text panel;                                       // 4143: "", "map", "book", "gear", "song", "end"
extern std::vector<Point> route;                         // 4144
extern std::optional<Option> near;                       // 4145
// load() took met from the record unchecked; anything in it that is not text
// cannot be kept here and is dropped.
extern std::vector<Text> met, cards;                     // 4146: residents' names, places' ids
extern bool frozen, hasMoved, muted;                     // 4148
extern Keys keys;                                        // 4151
extern std::array<double, 2> stick;                      // 4152: always {0, 0} on the console
extern bool opening;                                     // 4155
extern bool saveOff;                                     // 4166: frame.h sets it (5799, 5803)
extern Text savedState;                                  // 4166
extern const Place *resumeIndoor;                        // 4236

// The record, with its fields in the script's order. `indoor` and `ride` are
// left out when there is none, as JSON.stringify left out undefined; both
// keep their place between hero and vehicles when present (4234 too).
Json progress();                                         // 4168
void save();                                             // 4193
// False where the script threw "not a Buttonbrook record"; nothing is
// changed then.
bool load(const Json &d);                                // 4203
std::optional<Spot> goal();                              // 4256
std::vector<Option> options();                           // 4262
std::optional<Option> nearest();                         // 4306
void enter(const Place *b);                              // 4321: null goes outside
void mount(Ride &v);                                     // 4339
void dismount();                                         // 4347
// who is hero or a resident itself, never a copy from pose().
void say(Critter &who, const std::vector<Text> &lines, bool advance = false);  // 4364
void speak(Critter &r);                                  // 4372
void story(Critter &who);                                // 4378
void act();                                              // 4381
bool clear(double x, double z, double r);                // 4413
void navigate(const Spot &dest);                         // 4424
void guide();                                            // 4475
void motion(double dt);                                  // 4486
void camera(double dt);                                  // 4556
// The groups to hide, each once, in the order the script's Set gave them:
// renderFrame numbers a group the first time it meets it.
std::vector<Group> cutaways();                           // 4626
// o is hero or a resident itself: it is compared by address.
Critter pose(const Critter &o);                          // 4646
// A ride that has not moved is not posed again: its records are copied into
// `parts` and `batch` grows by that many empty places (`batch.length += n`
// is batch.resize, the new entries null), as renderFrame does for a room's
// scenery. Only batch.size() is read afterwards.
void parked(Ride &v, double t);                          // 4656
void populate(double dt);                                // 4667

// ---- interface.h (4942-5732) -----------------------------------------------
// Its own: widths (5006, a cache that changes nothing), pages, pageNames
// (5063), hours (5088).
extern int16_t uiData[2048 * 10];                        // 4946
extern int uiCount;                                      // 4947
extern const Rgb INK, CREAM, SOFT, TEAL, GOLD, GOLDEDGE, AMBER, WHITE, NIGHT, DUSK, BLACK, ROSE;  // 4949
extern const UiFont &uiText, &uiBold;                    // 4952: uiFont_text, uiFont_bold
// A toast is these two: what it says and when it goes.
extern Text toastText;                                   // 5047
extern double toastUntil;                                // 5048
extern int nearTick;                                     // 5049
extern double lineShown;                                 // 5054
extern bool lineSkipped;                                 // 5055
extern const std::array<int, 4> melody;                  // 5065
extern const std::array<Text, 3> notes;                  // 5066
extern const std::array<double, 3> sounds;               // 5067
extern std::optional<Menu> menu;                         // 5068
extern Text lastPage;                                    // 5069
extern const Rgb MEADOW, HEDGE, WATER, SAND;             // 5214

// Positions and sizes are numbers, not ints: halves are rounded where the
// script rounded them, and uiQuad stores each with toI16.
Rgb hex3(std::string_view h);                            // 4948
std::vector<uint8_t> uiPixels();                         // 4953: uiAtlasPixels through uiAtlasPalette
void uiQuad(double x, double y, double w, double h, double u, double v, double uw, double vh, const Rgb &c, int a = 255);  // 4960
void sprite(std::string_view name, double x, double y, const Rgb &c = WHITE, int a = 255, int flip = 0);                 // 4977
void fill(double x, double y, double w, double h, const Rgb &c, int a = 255);                                            // 4981
void slice9(std::string_view name, double x, double y, double w, double h, const Rgb &c, int a = 255, int from = 0, bool hollow = false);  // 4988
// edge: nothing (std::nullopt) where the script passed null.
void card(double x, double y, double w, double h, const Rgb &c = CREAM, const std::optional<Rgb> &edge = WHITE, int a = 255);  // 4999
// The character's glyph, or '?''s. A glyph was [x, y, w, h, left, rise,
// advance]: g[4] is left, g[5] rise, g[6] advance.
const UiGlyph &glyph(const UiFont &font, uint32_t ch);   // 5005
double textWidth(const UiFont &font, std::string_view s);  // 5007
double drawText(const UiFont &font, std::string_view s, double x, double y, const Rgb &c = INK, int a = 255);  // 5019
// The script gave no defaults, and a colour left out became drawText's.
double centred(const UiFont &font, std::string_view s, double x, double y, const Rgb &c = INK, int a = 255);  // 5027
std::vector<Text> wrapText(const UiFont &font, const Text &s, double width);  // 5028
void buttonCap(const Text &button, double x, double y);  // 5042
void toast(const Text &msg);                             // 5050
void showLine();                                         // 5056
void openPanel(const Text &id);                          // 5070
void closePanel();                                       // 5084
int dayPart();                                           // 5089
std::vector<MenuRow> menuRows();                         // 5092
int menuShown();                                         // 5146
void menuInput(int p);                                   // 5147
void updateMenu();                                       // 5198
void startOver();                                        // 5204
// list: {button or "dpad", what it does}.
void buttonRow(const std::vector<std::pair<Text, Text>> &list, double y, const Rgb &c = SOFT);  // 5216
Text fitText(const UiFont &font, Text s, double width);  // 5227
void drawList(const std::vector<MenuRow> &rows, double x, double y, double w);  // 5232
void drawMenu();                                         // 5262
Text questIcon();                                        // 5373
Text objective();                                        // 5376
std::vector<Star> wishStars(const Puzzle &w);            // 5387
// It shuffles with host.h's random(), the script's Math.random.
void openWish(const Puzzle &w);                          // 5395
void closeWish();                                        // 5407
int wishCounted();                                       // 5411
void wishInput(int pressed);                             // 5415
void updateWish();                                       // 5448
void drawWish();                                         // 5457
// The line and how many of its characters are shown.
std::pair<Text, int> speechText();                       // 5521
bool speechDone();                                       // 5526
void drawSpeech();                                       // 5527
Text clockText();                                        // 5547
void drawHud();                                          // 5552
void drawBattle();                                       // 5659
void drawInterface();                                    // 5718

// ---- frame.h (1-31, 657-668, 671, 697-864, 4241-4243, 4913-4941, 5733-6041) -
// Its own: tv, W, H, pixels, lastScene and the rest of renderFrame's state,
// travel, lap, realDrive, driveTime, pipelined, silverArg, hourArg,
// inputScript, startAt, enterAt, held, pressed, controlBytes, soundGaps,
// soundInfo and the loop's counters. graphics() (707) is setup() and
// renderFrame; its `actors` was `batch` itself.
// Numbers, not ints: the interface halves them (`W / 2`, 5270) and the
// camera divides one by the other.
extern double innerWidth, innerHeight;                   // 22
extern Mat vp;                                           // 660: kept as floats, as the script's Float32Array
extern Vec3 eye, focus;                                  // 661
extern bool interfaceOn;                                 // 5780
extern Json fresh;                                       // 5800: progress() as the game started

Vec3 project(double x, double y, double z);              // 665: x, y in pixels, then depth
const std::vector<float> &liveScenery(World &w);         // 699
FrameResult renderFrame(World &world, double hour, double t, const std::vector<Group> &hidden, double poseStep);  // 771
void compileTown();                                      // 4922
World *loadTown();                                       // 4931
void uiAct();                                            // 5735
void simulate(double dt);                                // 5744
void consumeControls(int n);                             // 5828
// Everything the script did while loading, in order (see the list at the
// top). Check `ending.over` after it: the game may be over already.
void setup();
// The loop, a frame a call, for whatever paces the frames (main.cpp): step()
// plays one frame and is false once a scripted run has played them all, or
// once the game is over (`ending`, js.h, says how). endPlay() finishes a run
// that ended; stop() undoes everything, after which setup() may be called
// again.
bool step();
void endPlay();
void stop();

// What stop() puts back (keep.h).
static const Kept kept_model{seed};
static const Emptied emptied_model{worldsMade};
} }  // namespace bb
