// Everything the game layer asks of what runs it: the renderer, the buttons,
// the sound, the place progress is kept, files, the clock and the run's
// arguments. Nothing else in play/ touches the platform. The module's entry
// (game.cpp) provides it on the console and in a browser.
#pragma once
#include "js.h"
// The renderer and the console services: bb_start, bb_paint, bb_present, ...
#include "seam.h"

namespace bb { namespace {
// The command line after the program's name: "tv" or a frame count, width,
// height, then options (README.md lists them).
inline std::vector<Text> args;
inline bool hasArg(std::string_view name) { for (const Text &a : args) if (a == name) return true; return false; }
// The text after a prefix such as "--hour=", or null if no argument starts with it.
inline const Text *argStarting(std::string_view prefix) { for (const Text &a : args) if (startsWith(a, prefix)) return &a; return nullptr; }
inline Text argValue(std::string_view prefix) { const Text *a = argStarting(prefix); return a ? a->substr(prefix.size()) : Text(); }

// Lab: a prefix for the names of the pictures a scripted run keeps, when one
// process plays several runs (main.cpp).
inline Text keptAs;

// Milliseconds on the wall clock.
double wallClock();
// A whole file from the game's folder; the game stops if it is missing
// (fail(), js.h) and this returns nothing.
std::vector<uint8_t> readFile(const Text &name);
void writeFile(const Text &name, const void *data, size_t bytes);
// What the script's Math.random was: 0 up to 1, different every run on the
// console and the same every time in a scripted run.
double random();
// Start that sequence from a known place, for a scripted run.
void seedRandom(uint32_t seed);

// How wide the console draws the cap of the game's main button (primary: act,
// talk, choose) or its other one (back, and the camera), in pixels. The cap,
// what is printed on it and its colour are the console's: they differ from
// one controller to the next and change when the buttons are mapped again.
// It is 11 pixels high and at least as wide.
int capWidth(bool primary);

// What stop() puts back (keep.h).
static const Kept kept_host{args, keptAs};
} }  // namespace bb
