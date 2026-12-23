// Buttonbrook's game layer as a program of its own, for checking: linked
// with trace.cpp, a renderer that draws nothing and records what it is asked
// (check.sh). The game itself is games/bb-town/game.cpp, which includes the
// same headers in the same order.
//
//   bb-town-trace 22 298 222 --route    a scripted run of 22 frames
//
// The headers are in the order the game is set up in: each may use what is
// above it, and setup() runs their setup functions in the same order.
#include <chrono>
#include <random>

#include "../../games/bb-town/play/js.h"
#include "../../games/bb-town/play/keep.h"
#include "../../games/bb-town/play/matrix.h"
#include "../../games/bb-town/play/meshes.h"
#include "../../games/bb-town/play/parts.h"
#include "../../games/bb-town/play/data.h"
#include "../../games/bb-town/play/host.h"
#include "../../games/bb-town/play/model.h"
#include "../../games/bb-town/play/json.h"
#include "../../games/bb-town/play/story.h"
#include "../../games/bb-town/play/armour.h"
#include "../../games/bb-town/play/faces.h"
#include "../../games/bb-town/play/speech.h"
#include "../../games/bb-town/play/figures.h"
#include "../../games/bb-town/play/scenery.h"
#include "../../games/bb-town/play/quest.h"
#include "../../games/bb-town/play/battle.h"
#include "../../games/bb-town/play/play.h"
#include "../../games/bb-town/play/interface.h"
#include "../../games/bb-town/play/frame.h"
#include "outing.h"

namespace bb { namespace {
// Counted from the first time a run asks.
static std::optional<std::chrono::steady_clock::time_point> clockStart;
double wallClock() {
  using namespace std::chrono;
  if (!clockStart) clockStart = steady_clock::now();
  return duration<double, std::milli>(steady_clock::now() - *clockStart).count();
}
std::vector<uint8_t> readFile(const Text &name) {
  std::vector<uint8_t> data;
  FILE *f = fopen(name.c_str(), "rb");
  if (!f) { fail("Cannot read " + name); return data; }
  uint8_t block[65536];
  for (size_t n; (n = fread(block, 1, sizeof block, f)) > 0;) data.insert(data.end(), block, block + n);
  fclose(f);
  return data;
}
void writeFile(const Text &name, const void *data, size_t bytes) {
  FILE *f = fopen(name.c_str(), "wb");
  if (!f || fwrite(data, 1, bytes, f) != bytes) fail("Cannot write " + name);
  if (f) fclose(f);
}
// As the approved records have them.
int capWidth(bool) { return 11; }
static uint32_t randomSeed = 0;
static bool randomSeeded = false;
void seedRandom(uint32_t seed) { randomSeed = seed; randomSeeded = true; }
double random() {
  if (!randomSeeded) seedRandom(std::random_device{}() & 0x7fffffff);
  // The script's generator multiplied as a double, losing low bits past 2^53. Keep that.
  randomSeed = (uint32_t)toI32((double)randomSeed * 1103515245.0 + 12345.0) & 0x7fffffff;
  return randomSeed / 2147483648.0;
}

// What stop() puts back (keep.h).
static const Kept kept_main{clockStart, randomSeed, randomSeeded};
// The last thing loaded: everything above is as a start must find it.
static const struct Loaded { Loaded() { remember(); } } loaded;
} }  // namespace bb

// Start the game with these arguments (main's, without the program's name).
// False if it is over already: `ending` says how.
static bool startGame(const std::vector<bb::Text> &arguments) {
  bb::args = arguments;
  bb::setup();
  return !bb::ending.over;
}
// The game is over without having played its frames out: say why if it failed.
static int leaveNow() {
  const bb::Ending how = bb::ending;
  if (!how.why.empty()) fprintf(stderr, "Buttonbrook stopped: %s\n", how.why.c_str());
  return how.code;
}
int main(int argc, char **argv) {
  std::vector<bb::Text> own(argv + 1, argv + argc);
  // Lab, to show that the game can be stopped and started in one process:
  // BB_AGAIN=<n> plays this run n more times, and BB_BEFORE="<arguments>"
  // plays that other run first. Each is stopped before the next begins. The
  // last keeps its pictures under the usual names and the earlier ones under
  // run<k>-, and the recording renderer's record is the last run's.
  std::vector<std::vector<bb::Text>> runs;
  if (const char *before = getenv("BB_BEFORE")) {
    runs.emplace_back();
    for (const bb::Text &word : bb::split(before, ' ')) if (!word.empty()) runs.back().push_back(word);
  }
  const char *again = getenv("BB_AGAIN");
  for (int i = again ? atoi(again) : 0; i >= 0; i--) runs.push_back(own);
  for (size_t run = 0; run < runs.size(); run++) {
    const bool last = run + 1 == runs.size();
    bb::keptAs = last ? "" : "run" + std::to_string(run) + "-";
    if (startGame(runs[run])) {
      if (bb::hasArg("--outing")) bb::checkOuting();
      else while (bb::step()) {}
      if (bb::hasArg("--full-album")) assert(bb::cards.size() == bb::places.size());
    }
    if (bb::ending.over) return leaveNow();
    bb::endPlay();
    bb::stop();
    if (runs.size() > 1) fprintf(stderr, "Run %zu of %zu stopped%s\n", run + 1, runs.size(), last ? "" : "; starting the next");
  }
  return 0;
}
