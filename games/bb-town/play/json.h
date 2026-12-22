// JSON, as much as the town file and the progress record need: a value that
// is null, true/false, a number, text, a list or a record whose fields keep
// their order; reading text into one and writing one out as the script's
// JSON.stringify did (no spaces, shortest numbers).
//
//   Json j = Json::parse(text);            // j.bad() if the text was not JSON
//   double stage = j["stage"].number(0);   // a missing field reads as null
//   Json out = Json::record(); out.set("stage", 3); out.text();
#pragma once
#include <charconv>
#include "js.h"

namespace bb { namespace {
struct Json {
  enum Kind { Null, Bool, Number, String, List, Record, Bad } kind = Null;
  double n = 0;
  Text s;
  std::vector<Json> items;                       // a list's values, or a record's, in order
  std::vector<Text> names;                       // a record's field names, beside items

  Json() {}
  Json(double v) : kind(Number), n(v) {}
  Json(int v) : kind(Number), n(v) {}
  Json(bool v) : kind(Bool), n(v) {}
  Json(const Text &v) : kind(String), s(v) {}
  Json(const char *v) : kind(String), s(v) {}
  static Json list() { Json j; j.kind = List; return j; }
  static Json record() { Json j; j.kind = Record; return j; }

  bool bad() const { return kind == Bad; }
  bool isNull() const { return kind == Null; }
  bool isNumber() const { return kind == Number; }
  bool isText() const { return kind == String; }
  bool isList() const { return kind == List; }
  bool isRecord() const { return kind == Record; }
  double number(double otherwise = 0) const { return kind == Number ? n : otherwise; }
  bool truth() const { return kind == Bool ? n != 0 : kind == Number ? n != 0 : kind == String ? !s.empty() : kind == List || kind == Record; }
  const Text &str() const { return s; }
  size_t size() const { return items.size(); }
  const Json &operator[](size_t i) const { static const Json none; return i < items.size() ? items[i] : none; }
  const Json &operator[](std::string_view name) const {
    static const Json none;
    for (size_t i = 0; i < names.size(); i++) if (names[i] == name) return items[i];
    return none;
  }
  bool has(std::string_view name) const { for (const Text &k : names) if (k == name) return true; return false; }
  Json &push(Json v) { items.push_back(std::move(v)); return *this; }
  Json &set(const Text &name, Json v) {
    for (size_t i = 0; i < names.size(); i++) if (names[i] == name) { items[i] = std::move(v); return *this; }
    names.push_back(name); items.push_back(std::move(v));
    return *this;
  }

  // A number as the script's runtime wrote it: the fewest digits that read
  // back the same, plain up to 21 digits and down to 0.000001.
  static Text numberText(double v) {
    if (!std::isfinite(v)) return "null";
    if (v == 0) return "0";
    char b[40];
    auto r = std::to_chars(b, b + sizeof b - 1, std::fabs(v), std::chars_format::scientific);
    *r.ptr = 0;
    Text digits; int e = 0;
    for (char *c = b; c < r.ptr; c++) {
      if (*c == 'e') { e = atoi(c + 1); break; }
      if (*c != '.') digits += *c;
    }
    int k = (int)digits.size(), n = e + 1;
    Text out = v < 0 ? "-" : "";
    if (k <= n && n <= 21) out += digits + Text(n - k, '0');
    else if (0 < n && n <= 21) out += digits.substr(0, n) + "." + digits.substr(n);
    else if (-6 < n && n <= 0) out += "0." + Text(-n, '0') + digits;
    else { out += digits.substr(0, 1); if (k > 1) out += "." + digits.substr(1); out += n - 1 < 0 ? "e-" : "e+"; out += std::to_string(std::abs(n - 1)); }
    return out;
  }
  static void quote(Text &out, const Text &v) {
    out += '"';
    for (unsigned char c : v) {
      if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
      else if (c == '\n') out += "\\n";
      else if (c == '\t') out += "\\t";
      else if (c == '\r') out += "\\r";
      else if (c < 0x20) { char u[8]; snprintf(u, sizeof u, "\\u%04x", c); out += u; }
      else out += (char)c;
    }
    out += '"';
  }
  void write(Text &out) const {
    switch (kind) {
      case Bool: out += n ? "true" : "false"; break;
      case Number: out += numberText(n); break;
      case String: quote(out, s); break;
      case List:
        out += '[';
        for (size_t i = 0; i < items.size(); i++) { if (i) out += ','; items[i].write(out); }
        out += ']';
        break;
      case Record:
        out += '{';
        for (size_t i = 0; i < items.size(); i++) { if (i) out += ','; quote(out, names[i]); out += ':'; items[i].write(out); }
        out += '}';
        break;
      default: out += "null";
    }
  }
  Text text() const { Text out; write(out); return out; }

  static Json parse(std::string_view t) {
    size_t i = 0;
    Json v = read(t, i);
    space(t, i);
    if (i != t.size()) v.kind = Bad;
    return v;
  }

 private:
  static void space(std::string_view t, size_t &i) { while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\t' || t[i] == '\r')) i++; }
  static Json wrong() { Json j; j.kind = Bad; return j; }
  static void utf8(Text &out, uint32_t c) {
    if (c < 0x80) out += (char)c;
    else if (c < 0x800) { out += (char)(0xc0 | c >> 6); out += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { out += (char)(0xe0 | c >> 12); out += (char)(0x80 | (c >> 6 & 63)); out += (char)(0x80 | (c & 63)); }
    else { out += (char)(0xf0 | c >> 18); out += (char)(0x80 | (c >> 12 & 63)); out += (char)(0x80 | (c >> 6 & 63)); out += (char)(0x80 | (c & 63)); }
  }
  static bool readText(std::string_view t, size_t &i, Text &out) {
    if (i >= t.size() || t[i] != '"') return false;
    for (i++; i < t.size() && t[i] != '"'; i++) {
      if (t[i] != '\\') { out += t[i]; continue; }
      if (++i >= t.size()) return false;
      switch (t[i]) {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'u': {
          auto hex4 = [&](size_t at, uint32_t &c) { if (at + 4 > t.size()) return false; c = 0; for (int k = 0; k < 4; k++) { char h = t[at + k]; int d = h >= '0' && h <= '9' ? h - '0' : (h | 32) >= 'a' && (h | 32) <= 'f' ? (h | 32) - 'a' + 10 : -1; if (d < 0) return false; c = c * 16 + d; } return true; };
          uint32_t c, low;
          if (!hex4(i + 1, c)) return false;
          i += 4;
          if (c >= 0xd800 && c < 0xdc00 && i + 6 < t.size() && t[i + 1] == '\\' && t[i + 2] == 'u' && hex4(i + 3, low) && low >= 0xdc00 && low < 0xe000) { c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00); i += 6; }
          utf8(out, c);
          break;
        }
        default: out += t[i];
      }
    }
    if (i >= t.size()) return false;
    i++;
    return true;
  }
  static Json read(std::string_view t, size_t &i, int depth = 0) {
    space(t, i);
    if (i >= t.size() || depth > 64) return wrong();
    char c = t[i];
    if (c == '{') {
      Json j = record();
      i++; space(t, i);
      if (i < t.size() && t[i] == '}') { i++; return j; }
      for (;;) {
        space(t, i);
        Text name;
        if (!readText(t, i, name)) return wrong();
        space(t, i);
        if (i >= t.size() || t[i++] != ':') return wrong();
        Json v = read(t, i, depth + 1);
        if (v.bad()) return wrong();
        j.names.push_back(name); j.items.push_back(std::move(v));
        space(t, i);
        if (i < t.size() && t[i] == ',') { i++; continue; }
        if (i < t.size() && t[i] == '}') { i++; return j; }
        return wrong();
      }
    }
    if (c == '[') {
      Json j = list();
      i++; space(t, i);
      if (i < t.size() && t[i] == ']') { i++; return j; }
      for (;;) {
        Json v = read(t, i, depth + 1);
        if (v.bad()) return wrong();
        j.items.push_back(std::move(v));
        space(t, i);
        if (i < t.size() && t[i] == ',') { i++; continue; }
        if (i < t.size() && t[i] == ']') { i++; return j; }
        return wrong();
      }
    }
    if (c == '"') { Json j; j.kind = String; return readText(t, i, j.s) ? j : wrong(); }
    if (t.substr(i, 4) == "true") { i += 4; return Json(true); }
    if (t.substr(i, 5) == "false") { i += 5; return Json(false); }
    if (t.substr(i, 4) == "null") { i += 4; return Json(); }
    // A number: the text of one, then strtod, which every C library here
    // rounds correctly (the browser's C++ library has no from_chars for it).
    size_t e = i;
    auto digits = [&] { const size_t from = e; while (e < t.size() && t[e] >= '0' && t[e] <= '9') e++; return e > from; };
    if (e < t.size() && t[e] == '-') e++;
    bool some = digits();
    if (e < t.size() && t[e] == '.') { e++; some |= digits(); }
    if (!some) return wrong();
    if (e < t.size() && (t[e] == 'e' || t[e] == 'E')) {
      const size_t mark = e++;
      if (e < t.size() && (t[e] == '+' || t[e] == '-')) e++;
      if (!digits()) e = mark;
    }
    const double v = strtod(std::string(t.substr(i, e - i)).c_str(), nullptr);
    i = e;
    return Json(v);
  }
};
} }  // namespace bb
