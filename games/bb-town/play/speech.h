// Speech: the line being spoken and the clock its mouth follows, which mouth
// shape goes with which sound, the pronunciation worked out from the text
// when a line has no recording, and the game's sound: tones, chimes and the
// voice of whoever is talking.
#pragma once
#include "model.h"

namespace bb { namespace {

// The recorded lines and songs are in voices.mjs, their samples in voices.pak.

// Bind original audio and mouth animation to the same clock. No network calls.
std::optional<Speech> currentSpeech;
// The sounds, a space between each, and the mouth shapes they make in turn.
static const std::vector<std::pair<Text, Text>> soundShapes = {
  {"p b m", "MBP"},
  {"f v", "FV"},
  {"θ ð", "TH"},
  {"d t n ɾ", "DTN"},
  {"k ɡ g ŋ", "KG"},
  {"ʃ ʒ ʧ ʤ", "SH"},
  {"s z", "SZ"},
  {"l", "L"},
  {"ɹ r", "R"},
  {"w", "W"},
  {"i j", "EE"},
  {"ɪ ᵻ", "IH"},
  {"e ɛ", "EH"},
  {"æ a", "AE"},
  {"ɑ ɐ ʌ", "AH"},
  {"ʊ ə", "UH"},
  {"ɜ ɚ", "ER"},
  {"ɒ ɔ", "AW"},
  {"o", "OH"},
  {"u", "OO"},
  {"h", "H"},
  {"I", "AH EE"},
  {"A", "EH EE"},
  {"Y", "AW EE"},
  {"W", "AH OO"},
  {"Q", "OH OO"},
};
static const std::unordered_map<Text, std::vector<Text>> mouthMap = [] {
  std::unordered_map<Text, std::vector<Text>> map;
  for (const auto &[sounds, pose] : soundShapes)
    for (const Text &s : split(sounds, ' ')) map[s] = split(pose, ' ');
  return map;
}();
static const std::unordered_map<Text, Text> cmu = {
  {"AA", "ɑ"},
  {"AE", "æ"},
  {"AH", "ʌ"},
  {"AO", "ɔ"},
  {"AW", "W"},
  {"AY", "I"},
  {"CH", "ʧ"},
  {"DH", "ð"},
  {"EH", "ɛ"},
  {"ER", "ɜ"},
  {"EY", "A"},
  {"HH", "h"},
  {"IH", "ɪ"},
  {"IY", "i"},
  {"JH", "ʤ"},
  {"NG", "ŋ"},
  {"OW", "Q"},
  {"OY", "Y"},
  {"SH", "ʃ"},
  {"TH", "θ"},
  {"UH", "ʊ"},
  {"UW", "u"},
  {"Y", "j"},
  {"ZH", "ʒ"},
};
// The script's toLowerCase, for the letters A to Z. Other capitals are left
// as they are: none of them is a sound or a pause in either case.
static Text speech_lower(std::string_view s) {
  Text out(s);
  for (char &c : out) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return out;
}
// The script's replace(/a|b/g, with): every place one of `finds` is, from the
// left, becomes `with`.
static Text speech_replace(std::string_view s, std::initializer_list<std::string_view> finds, std::string_view with) {
  Text out;
  for (size_t i = 0; i < s.size();) {
    size_t found = 0;
    for (std::string_view find : finds)
      if (s.substr(i, find.size()) == find) { found = find.size(); break; }
    if (found) { out += with; i += found; }
    else out += s[i++];
  }
  return out;
}
// Whether a character is one of a set's (the script's /[...]/.test(p)).
static bool speech_among(std::string_view set, std::string_view p) {
  if (p.empty()) return false;
  for (size_t i = 0; i < set.size();) {
    int bytes;
    codePoint(set, i, &bytes);
    if (set.substr(i, bytes) == p) return true;
    i += bytes;
  }
  return false;
}
Text pronounce(const Text &word) {
  const auto entry = pronunciation.find(word);
  if (entry != pronunciation.end()) {
    Text out;
    for (const Text &ph : split(entry->second, ' ')) {
      const auto known = cmu.find(ph);
      out += known != cmu.end() ? known->second : speech_lower(ph);
    }
    return out;
  }
  Text s = word;
  s = speech_replace(s, {"ch"}, "ʧ");
  s = speech_replace(s, {"sh"}, "ʃ");
  s = speech_replace(s, {"th"}, "θ");
  s = speech_replace(s, {"ph"}, "f");
  s = speech_replace(s, {"ee", "ea"}, "i");
  s = speech_replace(s, {"oo"}, "u");
  s = speech_replace(s, {"ou", "ow"}, "W");
  s = speech_replace(s, {"ay", "ai"}, "A");
  s = speech_replace(s, {"ng"}, "ŋ");
  if (!s.empty() && s.back() == 'e') s.pop_back();
  s = speech_replace(s, {"c", "q"}, "k");
  s = speech_replace(s, {"x"}, "ks");
  s = speech_replace(s, {"y"}, "i");
  return s;
}
TextTrack textTrack(const Text &line) {
  Text phones = " ";
  std::vector<double> frames = {3};
  // The script also kept where each word began, for a speech synthesiser.
  const Text text = speech_replace(speech_lower(line), {"’"}, "'");
  for (size_t at = 0; at < text.size();) {
    // A word (letters and apostrophes), or one mark of punctuation.
    size_t length = 0;
    while (at + length < text.size() && ((text[at + length] >= 'a' && text[at + length] <= 'z') || text[at + length] == '\'')) length++;
    if (!length) {
      int bytes;
      codePoint(text, at, &bytes);
      if (!speech_among(".!?,…:;", std::string_view(text).substr(at, bytes))) { at += bytes; continue; }
      length = bytes;
    }
    const Text m = text.substr(at, length);
    at += length;
    const Text seq = pronounce(m) + " ";
    phones += seq;
    for (size_t i = 0; i < seq.size();) {
      int bytes;
      codePoint(seq, i, &bytes);
      const std::string_view p = std::string_view(seq).substr(i, bytes);
      frames.push_back(p == " " ? 1 : speech_among(".!?,…:;", p) ? 9 : speech_among("aɛeiɑɪɔʌouWIAQYɜʊ", p) ? 5 : 3);
      i += bytes;
    }
  }
  return {phones, frames};
}
Speech speechKeys(std::string_view phones, const std::vector<double> &frames) {
  std::vector<SpeechKey> keys = {{0, "rest"}};
  double pos = 0;
  std::vector<double> starts;
  size_t next = 0;  // where character i of phones begins
  for (size_t i = 0; i < frames.size(); i++) {
    // Nothing once the sounds have run out.
    std::string_view ph;
    if (next < phones.size()) {
      int bytes;
      codePoint(phones, next, &bytes);
      ph = phones.substr(next, bytes);
      next += bytes;
    }
    const double f = frames[i];
    const auto poses = mouthMap.find(Text(ph));
    starts.push_back(pos);
    if (poses != mouthMap.end()) {
      const std::vector<Text> &list = poses->second;
      const bool hold = list[0] == "MBP";
      for (size_t j = 0; j < list.size(); j++) {
        const double from = pos + (f * (double)j) / (double)list.size(),
          len = f / (double)list.size();
        const Text &name = list[j];
        keys.push_back({from + len * (hold ? 0.09 : 0.36), name});
        keys.push_back({from + len * (hold ? 0.94 : 0.68), name});
      }
    } else if (ph == "ː") {
      const Text name = keys.back().name;
      keys.push_back({pos + f * 0.78, name});
    } else if (speech_among(".,?!…;:", ph) || (ph == " " && f > 3)) {
      keys.push_back({pos + f * 0.3, "rest"});
      keys.push_back({pos + f * 0.86, "rest"});
    }
    pos += f;
  }
  keys.push_back({pos, "rest"});
  Speech track;
  track.keys = std::move(keys);
  track.starts = std::move(starts);
  track.frames = pos;
  return track;
}
std::optional<MouthSample> sampleSpeech(Speech &s) {
  if (s.waiting) return MouthSample{"rest", "rest", 0};
  const double elapsed = speechClock() * 0.001 - s.start;
  const double frame = ((elapsed + 0.033) * s.frames) / s.duration;
  int i = s.cursor;
  while (i > 0 && frame < s.keys[i].at) i--;
  while (i + 1 < (int)s.keys.size() - 1 && s.keys[i + 1].at <= frame) i++;
  s.cursor = i;
  if (frame > s.frames) {
    stopSpeech();
    return std::nullopt;
  }
  const SpeechKey &a = s.keys[i],
    &b = s.keys[i + 1];
  return MouthSample{a.name, b.name, smooth(a.at, b.at, frame)};
}
void stopSpeech() {
  // The script's `old`: only whether the renderer was playing it is needed.
  const bool node = currentSpeech && currentSpeech->node;
  currentSpeech = std::nullopt;
  if (node) sound.stop();
}
void silentTrack(Speech &s) {
  if (!currentSpeech || &s != &*currentSpeech) return;
  s.waiting = false;
  s.start = speechClock() * 0.001;
}
bool english = false;
void performLine(const Text &line, bool inEnglish, const VoiceClip *performanceClip) {
  stopSpeech();
  const VoiceClip *clip = performanceClip;
  if (!clip) {
    const std::unordered_map<Text, VoiceClip> &bank = inEnglish ? englishBank : voiceBank;
    const auto found = bank.find(line);
    if (found != bank.end()) clip = &found->second;
  }
  if (clip) currentSpeech = speechKeys(clip->phones, clip->timing);
  else {
    const TextTrack fallback = textTrack(line);
    currentSpeech = speechKeys(fallback.phones, fallback.frames);
  }
  Speech &s = *currentSpeech;
  s.actor = clip ? clip->who : "";
  s.cursor = 0;
  s.waiting = true;
  s.duration = s.frames * (!clip ? 0.025 : std::string_view(clip->who) == "Pip" ? 0.01 : 0.001);
  if (muted) return silentTrack(s);
  if (clip) {
    // A recorded line: the renderer plays it from voices.pak, and the mouth
    // follows the same clock.
    if (!sound.on) return silentTrack(s);
    sound.clip(clip->first, clip->count, voicePakRate, performanceClip ? 0.62 : 0.92);
    s.node = true;
    s.start = speechClock() * 0.001 + 0.05;
    s.duration = (double)clip->count / (double)voicePakRate;
    s.waiting = false;
    return;
  }
  // There is no voice to read a line that has no recording.
  return silentTrack(s);
}

// The renderer makes the sound (sound.h). Without it, as in a measured run,
// everything here is silent.
Sound sound;
void tone(double freq, double length, double volume, double delay, std::string_view wave) {
  if (!muted) sound.tone(freq, length, volume, delay, wave == "triangle" ? 1 : 0);
}
void chime(bool big) {
  static const std::vector<double> bigChime = {523, 659, 784, 1046, 1318}, smallChime = {660, 880};
  const std::vector<double> &list = big ? bigChime : smallChime;
  for (size_t i = 0; i < list.size(); i++) tone(list[i], 0.65, 0.077, 0.104 * (double)i);
}
void voice() {
  const Text line = dialog->lines[dialog->i];
  const Puzzle *puzzle = nullptr;
  for (const Puzzle &w : wishes)
    if (w.line == line) { puzzle = &w; break; }
  if (puzzle) openWish(*puzzle);
  else performLine(line);
}

// What stop() puts back (keep.h).
static const Kept kept_speech{currentSpeech, english, sound};
} }  // namespace bb
