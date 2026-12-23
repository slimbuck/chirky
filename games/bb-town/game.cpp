// Buttonbrook as a Chirky game: the module's entry, and the one translation
// unit of the game layer (play/), which it includes in order below. The
// renderer is the other translation unit (engine/video.cpp). README.md has
// the layout.
//
// What this file does is stand between the console and the two:
//
//   init      asks the console for the town's files and the progress record
//   update    passes on the buttons and one sixtieth of a second, starts the
//             game once the files have arrived, writes progress when asked
//   render    lends the renderer the console's GL context (chirky_gpu.h) to
//             draw the frame the game layer has prepared
//   shutdown  stops everything, so that init can follow in the same process
//
// On the console the game layer runs on a thread of its own, made here, and
// prepares one frame while the console's thread draws the one before
// (engine/pipeline.h). A browser has one thread, and so has a scripted lab
// run: there render() calls the game layer itself.
//
// Lab: a line "run=<arguments>" in game.conf plays that run in place of
// "tv <width> <height>" at the console's picture size, for example
// "run=22 298 222 --route --stages --capture"
// (play/frame.h has the arguments; tools/bb-town/ the scripts that use it).
#include "chirky_gpu.h"
#include "splash_art.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <random>
#include <sys/stat.h>
#ifndef __EMSCRIPTEN__
#include <thread>
#endif

#include "play/js.h"
#include "play/keep.h"
#include "play/matrix.h"
#include "play/meshes.h"
#include "play/parts.h"
#include "play/data.h"
#include "play/host.h"
#include "play/model.h"
#include "play/json.h"
#include "play/story.h"
#include "play/armour.h"
#include "play/faces.h"
#include "play/speech.h"
#include "play/figures.h"
#include "play/scenery.h"
#include "play/quest.h"
#include "play/battle.h"
#include "play/play.h"
#include "play/interface.h"
#include "play/frame.h"

// ---- What the game layer asks of its host (play/host.h) -----------------------
namespace bb { namespace {
// The game's clock is the console's: one sixtieth of a second for each
// update, added up before each step. It stops while the console's menu is
// open, and a missed refresh does not slow the game.
static double consoleClock = 0;
double wallClock() { return consoleClock; }
// The town's files, by name, as the console delivered them.
static std::map<Text, std::vector<uint8_t>> files;
std::vector<uint8_t> readFile(const Text &name) {
  auto found = files.find(name);
  if (found == files.end()) { fail("Cannot read " + name); return {}; }
  return found->second;
}
// Lab only: the pictures a scripted run keeps.
void writeFile(const Text &name, const void *data, size_t bytes) {
  // Its folder (play/frame.h) may not be there yet: a browser's never is.
  const size_t slash = name.rfind('/');
  if (slash != Text::npos && slash > 0) mkdir(name.substr(0, slash).c_str(), 0755);
  FILE *f = fopen(name.c_str(), "wb");
  if (!f || fwrite(data, 1, bytes, f) != bytes) fail("Cannot write " + name);
  if (f) fclose(f);
}
// How wide the console's caps for the two buttons are, as update() last heard.
static std::atomic<int> capWidths[2] = {11, 11};
int capWidth(bool primary) { return capWidths[primary ? 0 : 1]; }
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
static const Kept kept_main{consoleClock, files, randomSeed, randomSeeded};
// The last thing loaded: everything above is as a start must find it.
static const struct Loaded { Loaded() { remember(); } } loaded;
} }  // namespace bb

namespace {
const struct chirky_host_api *api;
const char *const fileNames[] = {"story.json", "town.json", "town.poses", "town.vox"};
enum { FileCount = 4, RecordLimit = 65536 };
// Loading: the files are on their way. Playing: the game layer is running.
// Over: it has stopped, and `said` is why.
enum class Phase { Loading, Playing, Over };

// Everything here is as it is below when the module is loaded, and
// shutdown() puts it back: init may follow in the same process.
struct Module {
  Phase phase = Phase::Loading;
  std::string said;
  chirky_asset asked[FileCount] = {};
  std::vector<bb::Text> run;
  // The game layer has its own thread.
  bool threaded = false;
  // A scripted run has played all its frames.
  bool finished = false;
  // A scripted run reads back its pictures (see render).
  bool lab = false;
  // The recorded voices, one file of mono 16-bit samples, and the console's
  // voice that is speaking one of them now.
  chirky_asset voices = 0;
  unsigned speaking = 0;
  // The load picture (assets/artwork/splash.ppm), shown until the town's
  // first frame is drawn.
  struct splash_art title = {};
};
Module module;

// What the console's thread and the game layer's share.
std::mutex door;
std::condition_variable knock;
// One byte of buttons for each update not yet read.
std::vector<unsigned char> buttons;
// Updates the game layer has not yet stepped through, and updates since
// the last render.
long owed = 0, since = 0;
bool stopping = false;
// The game layer's thread has ended.
bool ended = false;
// Progress: the record read before the game starts, and one to write.
std::vector<unsigned char> stored, storing;
bool storeAsked = false;
#ifndef __EMSCRIPTEN__
std::thread playing;
#endif

// ---- Sound ---------------------------------------------------------------
// The game layer asks for tones (an oscillator: a frequency, a length, a
// level, a delay) and for recorded voices, which are slices of voices.pak.
// The console's mixer plays both. The tones asked for in one step are a
// chord or a jingle: they are made into one run of samples, here, and that
// is one of the mixer's voices.
enum { SoundRate = 48000, ToneLimit = 64, ToneSeconds = 10 };
struct Tone {
  float freq, length, volume, delay;
  int wave;  // 0 sine, 1 triangle
};
struct Heard {
  enum { Samples, Clip, Stop } what;
  std::vector<int16_t> samples;
  unsigned first, frames, rate;
  float gain;
};
// The step being made has asked for these: the game layer's thread only.
std::vector<Tone> tones;
// For the console's thread to play, at its next update: under `door`.
std::vector<Heard> heard;

// Each tone rises to its level in 14 ms, then dies away to nothing by the
// end of its length, as the browser's oscillators were asked to.
std::vector<int16_t> toneSamples(const std::vector<Tone> &asked) {
  double end = 0;
  for (const Tone &t : asked) end = std::max(end, (double)std::max(0.f, t.delay) + t.length);
  const size_t count = (size_t)(std::min(end, (double)ToneSeconds) * SoundRate) + 1;
  std::vector<float> sum(count, 0.f);
  for (const Tone &t : asked) {
    if (t.length <= .014f || t.volume <= 0 || t.freq <= 0 || t.freq >= SoundRate / 2) continue;
    const long attack = lround(.014 * SoundRate), decay = lround((t.length - .014) * SoundRate);
    const float rise = float(pow(t.volume / 1e-5, 1. / attack)), fall = float(pow(1e-5 / t.volume, 1. / decay));
    float gain = 1e-5f;
    // A sine by its recurrence, sin(a+w) = 2cos(w)sin(a) - sin(a-w): no
    // call to sin for each sample.
    const double w = 2 * M_PI * t.freq / SoundRate, twice = 2 * cos(w), step = (double)t.freq / SoundRate;
    double now = 0, last = -sin(w), phase = 0;
    size_t at = (size_t)lround(std::max(0.f, t.delay) * SoundRate);
    for (long i = 0; i < attack + decay && at < count; i++, at++) {
      float wave;
      if (t.wave) {
        wave = float(phase < .25 ? 4 * phase : phase < .75 ? 2 - 4 * phase : 4 * phase - 4);
        phase += step;
        phase -= floor(phase);
      } else {
        wave = (float)now;
        const double next = twice * now - last;
        last = now;
        now = next;
      }
      sum[at] += wave * gain;
      gain *= i < attack ? rise : fall;
    }
  }
  std::vector<int16_t> samples(count);
  for (size_t i = 0; i < count; i++) samples[i] = (int16_t)lrintf(std::max(-1.f, std::min(1.f, sum[i])) * 32767);
  return samples;
}

// After a step, on the thread that made it: its tones become samples.
void tonesDone() {
  if (tones.empty()) return;
  Heard one = {Heard::Samples, toneSamples(tones), 0, 0, 0, 0};
  tones.clear();
  std::lock_guard<std::mutex> hold(door);
  if (heard.size() < 64) heard.push_back(std::move(one));
}

// On the console's thread: play what the game layer asked for.
void hear(const Heard &one) {
  if (one.what == Heard::Samples) {
    api->sound_play_samples(api->context, one.samples.data(), one.samples.size(), SoundRate, 100);
    return;
  }
  // One recorded voice at a time: a new one replaces the one speaking.
  if (module.speaking) api->sound_stop(api->context, module.speaking);
  module.speaking = 0;
  if (one.what != Heard::Clip || !module.voices || api->asset_status(api->context, module.voices) != CHIRKY_ASSET_READY) return;
  const struct chirky_asset_view pak = api->asset_data(api->context, module.voices);
  if ((size_t)one.first + one.frames > pak.size / 2 || !one.frames) return;
  const long level = lround(one.gain * 100);
  if (level < 1) return;
  module.speaking =
      api->sound_play_samples(api->context, (const int16_t *)pak.data + one.first, one.frames, one.rate, (unsigned)std::min(level, 100L));
}

#ifndef __EMSCRIPTEN__
// The game layer's thread: its whole life.
void play() {
  bb::setup();
  while (!bb::ending.over) {
    long steps;
    {
      std::unique_lock<std::mutex> hold(door);
      knock.wait(hold, [] { return owed > 0 || stopping; });
      if (stopping) break;
      steps = owed;
      owed = 0;
    }
    bb::consoleClock += steps * (1000.0 / 60);
    const bool more = bb::step();
    tonesDone();
    if (!more) break;
  }
  {
    std::lock_guard<std::mutex> hold(door);
    ended = true;
  }
  // Whoever is waiting for a frame from here stops waiting.
  bb_halt();
}
#endif

// The game has stopped: by itself, because something failed, or because a
// scripted run is done. On the console's thread.
void over() {
  if (module.phase == Phase::Over) return;
#ifndef __EMSCRIPTEN__
  if (playing.joinable()) {
    {
      std::lock_guard<std::mutex> hold(door);
      stopping = true;
    }
    knock.notify_all();
    bb_halt();
    playing.join();
  }
#endif
  const char *renderer = bb_error();
  module.said = !bb::ending.why.empty() ? bb::ending.why : renderer && *renderer ? renderer : "Finished";
  if (module.said != "Finished") fprintf(stderr, "Buttonbrook stopped: %s\n", module.said.c_str());
  else fprintf(stderr, "Buttonbrook finished\n");
  module.phase = Phase::Over;
}

// The arguments of this run: the console's play at the size of the console's
// picture, or the lab's line in game.conf.
std::vector<bb::Text> arguments(const char *config) {
  std::string line = "tv " + std::to_string(api->screen_width) + " " + std::to_string(api->screen_height);
  if (FILE *f = config ? fopen(config, "r") : nullptr) {
    char text[512];
    while (fgets(text, sizeof text, f))
      if (!strncmp(text, "run=", 4)) line = std::string(text + 4, strcspn(text + 4, "\r\n"));
    fclose(f);
  }
  std::vector<bb::Text> words;
  for (const bb::Text &word : bb::split(line, ' ')) if (!word.empty()) words.push_back(word);
  return words;
}

bool init(const struct chirky_host_api *host, const char *config) {
  api = host;
  if (!chirky_gpu_available(api)) return false;
  module = Module();
  module.run = arguments(config);
  for (int i = 0; i < FileCount; i++) {
    module.asked[i] = api->asset_request(api->context, (std::string("games/bb-town/assets/") + fileNames[i]).c_str(), CHIRKY_ASSET_BLOB);
    if (!module.asked[i]) return false;
  }
  // Nor is the load picture: until it arrives the console's text stands in.
  splash_load_api(&module.title, api, config);
  // The voices are not waited for: a line spoken before they arrive is silent.
  if (api->sound_play_samples && api->sound_stop)
    module.voices = api->asset_request(api->context, "games/bb-town/assets/voices.pak", CHIRKY_ASSET_BLOB);
  // Progress. Before this game had its own name on the console it was kept
  // under another: read that if there is nothing under this one.
  stored.clear();
  if (api->save_read && api->save_write) {
    stored.resize(RecordLimit);
    size_t n = api->save_read(api->context, "bb-town", "progress", stored.data(), stored.size());
    if (!n) n = api->save_read(api->context, "bb-fast", "progress", stored.data(), stored.size());
    stored.resize(n);
  }
  return true;
}

// The files have arrived: start the game.
void begin() {
  for (int i = 0; i < FileCount; i++) {
    const struct chirky_asset_view view = api->asset_data(api->context, module.asked[i]);
    const unsigned char *bytes = (const unsigned char *)view.data;
    bb::files[fileNames[i]].assign(bytes, bytes + view.size);
    api->asset_release(api->context, module.asked[i]);
    module.asked[i] = 0;
  }
  bb::args = module.run;
  module.lab = bb::hasArg("--stages");
  module.phase = Phase::Playing;
#ifndef __EMSCRIPTEN__
  module.threaded = bb::ownThread();
  if (module.threaded) {
    playing = std::thread(play);
    return;
  }
#endif
  bb::setup();
  if (bb::ending.over) over();
}

void update(const struct chirky_input *input) {
  if (module.phase == Phase::Loading) {
    bool ready = true;
    for (chirky_asset one : module.asked) {
      const enum chirky_asset_state state = api->asset_status(api->context, one);
      if (state == CHIRKY_ASSET_FAILED) {
        module.said = "A file of the town is missing";
        module.phase = Phase::Over;
        return;
      }
      ready &= state == CHIRKY_ASSET_READY;
    }
    if (!ready) return;
    begin();
  }
  if (module.phase != Phase::Playing) return;
  static const enum chirky_button order[] = {CHIRKY_BUTTON_LEFT,    CHIRKY_BUTTON_RIGHT,     CHIRKY_BUTTON_UP,   CHIRKY_BUTTON_DOWN,
                                             CHIRKY_BUTTON_PRIMARY, CHIRKY_BUTTON_SECONDARY, CHIRKY_BUTTON_START};
  // How wide the console's caps for the two buttons are on the controller in
  // use: the game layer leaves room for them.
  for (int which = 0; which < 2; which++) {
    const int wide = api->ui_button_cap ? api->ui_button_cap(api->context, which ? CHIRKY_BUTTON_SECONDARY : CHIRKY_BUTTON_PRIMARY, 0, 0, {0, 0, 0, 0}) : 0;
    bb::capWidths[which] = wide > 0 ? wide : 11;
  }
  unsigned char now = 0;
  for (int bit = 0; bit < 7; bit++)
    if (input->buttons[order[bit]]) now |= 1u << bit;
  std::vector<unsigned char> record;
  std::vector<Heard> sounds;
  {
    std::lock_guard<std::mutex> hold(door);
    if (buttons.size() < 255) buttons.push_back(now);
    owed++;
    since++;
    if (storeAsked) record.swap(storing), storeAsked = false;
    sounds.swap(heard);
  }
  knock.notify_all();
  for (const Heard &one : sounds) hear(one);
  // At most one record an update: the console syncs each to the card.
  if (!record.empty() && api->save_write) api->save_write(api->context, "bb-town", "progress", record.data(), record.size());
}

// The console's own text, while there is no picture of the game's.
void notice(const char *text) {
  const int w = api->screen_width, h = api->screen_height;
  if (api->ui_text) {
    const struct chirky_ui_colour gold = {255, 207, 96, 255}, pale = {250, 247, 229, 255}, none = {0, 0, 0, 0};
    const int title = api->ui_text(api->context, CHIRKY_UI_FONT_BOLD, 0, 0, "Buttonbrook", none);
    api->ui_text(api->context, CHIRKY_UI_FONT_BOLD, (w - title) / 2, h / 2 + 6, "Buttonbrook", gold);
    const int width = api->ui_text(api->context, CHIRKY_UI_FONT_TEXT, 0, 0, text, none);
    api->ui_text(api->context, CHIRKY_UI_FONT_TEXT, (w - width) / 2, h / 2 - 14, text, pale);
  } else {
    api->draw_text(api->context, w / 2 - 66, h / 2 + 19, "BUTTONBROOK", 2, 255, 207, 96);
    api->draw_text(api->context, 8, h / 2 - 7, text, 1, 250, 247, 229);
  }
}

void render() {
  // The console's border, and the ground when its picture area is larger
  // than the game's picture.
  api->fill_rect(api->context, 0, 0, api->screen_width, api->screen_height, 3, 5, 8);
  bool picture = false;
  if (module.phase == Phase::Playing) {
    long fresh;
    {
      std::lock_guard<std::mutex> hold(door);
      fresh = since;
      since = 0;
    }
    struct chirky_gpu_frame frame;
    if (api->gpu_begin(api->context, &frame)) {
      const struct bb_place place = {frame.framebuffer, frame.width, frame.height, frame.x, frame.y, frame.picture_width, frame.picture_height};
      bb_output(&place);
      int drew;
      if (module.threaded) drew = bb_draw(fresh > 0);
      else if (fresh > 0 && !module.finished) {
        // One thread: the game layer prepares the frame and the renderer
        // draws it, here.
        long steps;
        {
          std::lock_guard<std::mutex> hold(door);
          steps = owed;
          owed = 0;
        }
        bb::consoleClock += steps * (1000.0 / 60);
        const bool more = bb::step();
        tonesDone();
        if (more) drew = 1;
        else if (bb::ending.over) drew = -1;
        else {
          // A scripted run has played its frames: its last picture stays.
          module.finished = true;
          bb::endPlay();
          fprintf(stderr, "Buttonbrook run finished\n");
          drew = bb_draw(0);
        }
      } else drew = bb_draw(0);
      api->gpu_end(api->context);
      picture = drew > 0;
      if (picture && api->ui_button_cap) {
        // The picture's button caps are the console's to draw, over it. The
        // colour is for a controller the console does not know.
        const struct chirky_ui_colour plain = {95, 107, 122, 255};
        const int left = (api->screen_width - (int)bb::innerWidth) / 2, top = (api->screen_height + (int)bb::innerHeight) / 2;
        const int16_t *caps;
        const unsigned count = bb_caps(&caps);
        for (unsigned i = 0; i < count; i++)
          api->ui_button_cap(api->context, caps[i * 3] ? CHIRKY_BUTTON_SECONDARY : CHIRKY_BUTTON_PRIMARY, left + caps[i * 3 + 1],
                             top - caps[i * 3 + 2] - 11, plain);
      }
      if (drew < 0) over();
    }
  }
  if (picture) splash_free(&module.title);
  else if (module.phase == Phase::Over) notice(module.said.c_str());
  else if (!splash_draw(&module.title, api)) {
    // The console's text only when there is no picture to wait for.
    const bool coming = module.title.image && api->asset_status(api->context, module.title.image) == CHIRKY_ASSET_LOADING;
    if (!coming) notice("Starting");
  }
}

void shutdown() {
#ifndef __EMSCRIPTEN__
  if (playing.joinable()) {
    {
      std::lock_guard<std::mutex> hold(door);
      stopping = true;
    }
    knock.notify_all();
    bb_halt();
    playing.join();
  }
#endif
  // The renderer, everything it made on the GPU, and every variable of the
  // game's (play/frame.h).
  bb::stop();
  for (chirky_asset &one : module.asked) {
    if (one) api->asset_release(api->context, one);
    one = 0;
  }
  splash_free(&module.title);
  // The console ends this game's voices when it unloads it.
  if (module.voices) api->asset_release(api->context, module.voices);
  tones.clear();
  heard.clear();
  module = Module();
  buttons.clear();
  owed = since = 0;
  stopping = ended = storeAsked = false;
  std::vector<unsigned char>().swap(stored);
  std::vector<unsigned char>().swap(storing);
}
}  // namespace

// ---- What the game layer calls here (play/seam.h) -----------------------------
extern "C" {
int bb_pollControls(unsigned char *data, unsigned capacity) {
  std::lock_guard<std::mutex> hold(door);
  if (stopping) return -1;
  const unsigned n = std::min<size_t>(capacity, buttons.size());
  memcpy(data, buttons.data(), n);
  buttons.erase(buttons.begin(), buttons.begin() + n);
  return (int)n;
}
int bb_saveLoad(unsigned char *data, unsigned capacity) {
  if (!api->save_read || !api->save_write) return -1;
  std::lock_guard<std::mutex> hold(door);
  if (stored.size() > capacity) return 0;
  memcpy(data, stored.data(), stored.size());
  return (int)stored.size();
}
// The console's thread writes it, at its next update.
int bb_saveStore(const unsigned char *data, unsigned n) {
  if (!api->save_write || !n || n > RecordLimit) return 0;
  std::lock_guard<std::mutex> hold(door);
  storing.assign(data, data + n);
  storeAsked = true;
  return 1;
}
// Sound (see "Sound" above). The file's name and a scripted run's tape are
// the old program's: the voices are the console's asset here, and a scripted
// run that asks for sound (--sound=) is heard on the console like a play.
int bb_soundStart(const char *, const char *) { return api->sound_play_samples && api->sound_stop; }
void bb_soundTone(float freq, float length, float volume, float delay, int wave) {
  if (tones.size() < ToneLimit) tones.push_back({freq, length, volume, delay, wave});
}
void bb_soundClip(unsigned first, unsigned frames, unsigned rate, float gain) {
  std::lock_guard<std::mutex> hold(door);
  if (heard.size() < 64) heard.push_back({Heard::Clip, {}, first, frames, rate, gain});
}
void bb_soundStop(void) {
  std::lock_guard<std::mutex> hold(door);
  if (heard.size() < 64) heard.push_back({Heard::Stop, {}, 0, 0, 0, 0});
}
void bb_soundAdvance(double) {}
int bb_soundState(unsigned *gaps) {
  if (gaps) *gaps = 0;
  return api->sound_play_samples && api->sound_stop ? 2 : 0;
}

__attribute__((visibility("default"))) const struct chirky_game_api *chirky_game_entry(void) {
  static const struct chirky_game_api game = {CHIRKY_ABI_VERSION, init, shutdown, update, render};
  return &game;
}
}
