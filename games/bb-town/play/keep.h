// Starting again in the same process.
//
// The game's state is ordinary variables: some set as the program loads,
// the rest by setup() and by play. A program that is only the game never
// needs them put back, because the next play is a new process. A console
// that loads the game as a module does: there the game is stopped and
// started many times in one process, and each start must begin where the
// first did.
//
// So every variable that can change is named in a list beside it:
//
//   static const Kept kept_play{hero, stage, hour};
//
// What each held when the program finished loading is remembered, and
// stop() (frame.h) puts it all back. A variable that only ever starts
// empty and cannot be copied goes in an Emptied list instead, and a large
// one that starts as zeros in a Zeroed list.
//
// A variable left out of every list would carry one play into the next.
// Lab/state.sh finds them: it lists every variable here that can change
// and is in no list. Run it after adding one.
#pragma once
#include <new>

#include "js.h"

namespace bb { namespace {
namespace keeping {
// One entry a variable: called with false to remember it, true to put it back.
inline std::vector<std::function<void(bool)>> everything;

// A container that was empty gives its memory back; anything else is
// assigned in place, so that what points at it or into it still does
// (residents, rides and places are pointed at: see model.h).
template <class T> auto restore(T &live, const T &first, int) -> decltype(first.empty(), live.swap(live), void()) {
  if (first.empty()) { T none; live.swap(none); }
  else live = first;
}
template <class T> void restore(T &live, const T &first, long) { live = first; }

template <class T> void add(T &live) {
  auto first = std::make_shared<std::optional<T>>();
  everything.push_back([&live, first](bool back) {
    if (back) restore(live, **first, 0);
    else first->emplace(live);
  });
}
template <class T, size_t N> void add(T (&live)[N]) {
  auto first = std::make_shared<std::vector<T>>();
  everything.push_back([&live, first](bool back) {
    if (back) std::copy(first->begin(), first->end(), live);
    else first->assign(live, live + N);
  });
}
}  // namespace keeping

struct Kept {
  template <class... T> Kept(T &...live) { (keeping::add(live), ...); }
};
struct Emptied {
  template <class... T> Emptied(T &...live) { (one(live), ...); }
  template <class T> static void one(T &live) {
    keeping::everything.push_back([&live](bool back) { if (back) { live.~T(); new (&live) T(); } });
  }
};
struct Zeroed {
  template <class... T> Zeroed(T &...live) { (one(live), ...); }
  template <class T> static void one(T &live) {
    keeping::everything.push_back([&live](bool back) { if (back) std::fill(std::begin(live), std::end(live), std::decay_t<decltype(*std::begin(live))>()); });
  }
};

// js.h's own: why the game is over is part of what a start begins without.
static const Kept kept_js{ending};

// Once, when everything has been loaded (the end of main.cpp).
inline void remember() { for (auto &entry : keeping::everything) entry(false); }
// What stop() does to the game's own state.
inline void putBack() { for (auto &entry : keeping::everything) entry(true); }
} }  // namespace bb
