// The console's interface (script lines 4942-5732): the quads handed to the
// renderer each frame, text and cards, the toast, the menu's three pages and
// the two story panels, the counting puzzle, speech bubbles, the quest card
// and clock, and Ember's lair.
#pragma once
#include "model.h"
#include "json.h"

namespace bb { namespace {

// ---- The console's interface -------------------------------------------
// The browser game builds its interface from HTML. The console has a D-pad,
// two buttons and 298 x 222 pixels, so the same information is drawn here as
// pixel art: quads from ui-atlas.mjs, handed to the renderer every frame.
int16_t uiData[2048 * 10];
int uiCount = 0;
Rgb hex3(std::string_view h) {
  // parseInt(two characters, 16).
  auto pair = [&](size_t i) {
    int v = 0;
    for (size_t k = i; k < i + 2 && k < h.size(); k++) {
      const char c = h[k];
      const int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
      if (d < 0) break;
      v = v * 16 + d;
    }
    return v;
  };
  return {pair(0), pair(2), pair(4)};
}
const Rgb INK = hex3("503523"), CREAM = hex3("fff8e4"), SOFT = hex3("87624a"), TEAL = hex3("28786a"),
  GOLD = hex3("ffe5a1"), GOLDEDGE = hex3("f0c060"), AMBER = hex3("b96629"), WHITE = {255, 255, 255},
  NIGHT = hex3("1b1c42"), DUSK = hex3("9aa6ff"), BLACK = {0, 0, 0}, ROSE = hex3("b93a55");
const UiFont &uiText = uiFont_text, &uiBold = uiFont_bold;
// The atlas is kept as a palette entry for each pixel (data.h, where the
// palette is already red, green, blue, alpha).
std::vector<uint8_t> uiPixels() {
  const uint8_t *idx = uiAtlasPixels;
  const size_t length = sizeof uiAtlasPixels;
  std::vector<uint8_t> out(length * 4);
  for (size_t i = 0; i < length; i++)
    for (int k = 0; k < 4; k++) out[i * 4 + k] = uiAtlasPalette[idx[i]][k];
  return out;
}
void uiQuad(double x, double y, double w, double h, double u, double v, double uw, double vh, const Rgb &c, int a) {
  if (uiCount >= 2048) return;
  // Written out one by one: this runs a few hundred times a frame.
  int16_t *d = uiData;
  const int i = uiCount++ * 10;
  d[i] = toI16(x);
  d[i + 1] = toI16(y);
  d[i + 2] = toI16(w);
  d[i + 3] = toI16(h);
  d[i + 4] = toI16(u);
  d[i + 5] = toI16(v);
  d[i + 6] = toI16(uw);
  d[i + 7] = toI16(vh);
  d[i + 8] = (int16_t)(c[0] | (c[1] << 8));
  d[i + 9] = (int16_t)(c[2] | (a << 8));
}
// flip: 1 mirrors left to right, 2 top to bottom.
void sprite(std::string_view name, double x, double y, const Rgb &c, int a, int flip) {
  const UiSprite &s = uiSprite(name);
  const int u = s.u, v = s.v, w = s.w, h = s.h;
  uiQuad(x, y, w, h, flip & 1 ? u + w : u, flip & 2 ? v + h : v, flip & 1 ? -w : w, flip & 2 ? -h : h, c, a);
}
void fill(double x, double y, double w, double h, const Rgb &c, int a) {
  static const UiSprite &px = uiSprite("px");
  const int u = px.u, v = px.v;
  uiQuad(x, y, w, h, u, v, 1, 1, c, a);
}
// A rounded box stretched from a 9 x 9 mask: four-texel corners, one-texel middle.
// Every blended pixel costs GPU time, so "from" skips rows that would be
// hidden and "hollow" skips a middle that is empty.
void slice9(std::string_view name, double x, double y, double w, double h, const Rgb &c, int a, int from, bool hollow) {
  const UiSprite &s = uiSprite(name);
  const double sx = s.u, sy = s.v;
  const double cols[3][4] = {{x, 4, sx, 4}, {x + 4, w - 8, sx + 4, 1}, {x + w - 4, 4, sx + 5, 4}},
    rows[3][4] = {{y, 4, sy, 4}, {y + 4, h - 8, sy + 4, 1}, {y + h - 4, 4, sy + 5, 4}};
  for (int j = 0; j < 3; j++) {
    const double dy = rows[j][0], dh = rows[j][1], v = rows[j][2], vh = rows[j][3];
    if (j < from) continue;
    for (int i = 0; i < 3; i++) {
      const double dx = cols[i][0], dw = cols[i][1], u = cols[i][2], uw = cols[i][3];
      if (dw > 0 && dh > 0 && !(hollow && i == 1 && j == 1)) uiQuad(dx, dy, dw, dh, u, v, uw, vh, c, a);
    }
  }
}
void card(double x, double y, double w, double h, const Rgb &c, const std::optional<Rgb> &edge, int a) {
  // The shadow shows only below the card.
  slice9("box", x, y + 2, w, h, BLACK, 56, 2);
  slice9("box", x, y, w, h, c, a);
  if (edge) slice9("ring", x, y, w, h, *edge, a, 0, true);
}
const UiGlyph &glyph(const UiFont &font, uint32_t ch) {
  const UiGlyph *g = font.glyph(ch);
  return g ? *g : *font.glyph('?');
}
static std::unordered_map<Text, double> widths;
double textWidth(const UiFont &font, std::string_view s) {
  Text key = font.name;
  key += s;
  const auto found = widths.find(key);
  if (found != widths.end()) return found->second;
  double w = 0;
  for (size_t i = 0; i < s.size();) {
    int bytes;
    const uint32_t ch = codePoint(s, i, &bytes);
    w += glyph(font, ch).advance;
    i += bytes;
  }
  if (widths.size() > 400) widths.clear();
  widths.emplace(std::move(key), w);
  return w;
}
// y is the baseline. Returns the pen position after the last character.
double drawText(const UiFont &font, std::string_view s, double x, double y, const Rgb &c, int a) {
  for (size_t i = 0; i < s.size();) {
    int bytes;
    const uint32_t ch = codePoint(s, i, &bytes);
    i += bytes;
    const UiGlyph &g = glyph(font, ch);
    if (g.w) uiQuad(x + g.left, y - g.rise, g.w, g.h, g.x, g.y, g.w, g.h, c, a);
    x += g.advance;
  }
  return x;
}
double centred(const UiFont &font, std::string_view s, double x, double y, const Rgb &c, int a) {
  return drawText(font, s, round(x - textWidth(font, s) / 2), y, c, a);
}
std::vector<Text> wrapText(const UiFont &font, const Text &s, double width) {
  std::vector<Text> lines;
  Text line = "";
  for (const Text &word : split(s, ' ')) {
    const Text next = !line.empty() ? line + ' ' + word : word;
    if (!line.empty() && textWidth(font, next) > width) {
      lines.push_back(line);
      line = word;
    } else line = next;
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}
// The cap of one of the game's two buttons: "A" is the one that acts, "B"
// the one that goes back. The console draws it over the picture, as it does
// for every game: what is printed on it, its shape and its colour are the
// controller's (a yellow B on one, a key on a keyboard). Here is only where
// it goes. The layouts were made for a round cap, 11 pixels wide; capExtra
// is how much wider this controller's is.
int16_t capData[3 * 32];
int capCount = 0;
double capExtra(const Text &button) { return capWidth(button == "A") - 11; }
void buttonCap(const Text &button, double x, double y) {
  if (capCount >= 32) return;
  int16_t *d = capData + capCount++ * 3;
  d[0] = button == "A" ? 0 : 1;
  d[1] = toI16(x);
  d[2] = toI16(y);
}

Text toastText = "";
double toastUntil = 0;
int nearTick = 0;
void toast(const Text &msg) {
  toastText = msg;
  toastUntil = t + 2.55;
}
double lineShown = 0;
bool lineSkipped = false;
void showLine() {
  lineShown = t;
  lineSkipped = false;
}
// START opens the menu: three pages, changed with left and right, each a
// list worked with up, down and A. Two story beats open a panel of their
// own: Rowan's lullaby and the ending. The world waits while one is open.
static const std::array<Text, 3> pages = {"map", "book", "gear"};
static const std::map<Text, Text> pageNames = {{"map", "Map"}, {"book", "Journal"}, {"gear", "Settings"}};
const std::array<int, 4> melody = {0, 2, 1, 2};
const std::array<Text, 3> notes = {"River", "Leaf", "Star"};
const std::array<double, 3> sounds = {392, 494, 587};
std::optional<Menu> menu;
Text lastPage = "map";
void openPanel(const Text &id) {
  if (dialog || battle || mining || wish) return;
  toastUntil = 0;
  route = {};
  keys = Keys();
  hero.speed = 0;
  tone(612);
  panel = id;
  // sung: the notes played so far. rung: the chime lit and when. heard:
  // when Rowan began to sing it through.
  menu = Menu();
  if (includes(pages, id)) lastPage = id;
  if (id == "song") performLine(verseLine, true);
}
void closePanel() {
  panel = "";
  menu = std::nullopt;
}
static const std::array<std::pair<const char *, double>, 4> hours = {{{"Morning", 8.75}, {"Noon", 12}, {"Sunset", 17.33}, {"Night", 21}}};
int dayPart() { return hour < 5.5 || hour >= 19.5 ? 3 : hour < 10.5 ? 0 : hour < 15.5 ? 1 : 2; }
// The value a table of text has for a name, or nothing.
static Text interface_entry(const std::map<Text, Text> &table, const Text &name) {
  const auto found = table.find(name);
  return found == table.end() ? Text() : found->second;
}
// What a page lists. "spot" is where a row is on the map, "walk" where A
// sends Pip, "act" anything else A does.
std::vector<MenuRow> menuRows() {
  if (panel == "map") {
    std::vector<MenuRow> rows;
    if (goal()) {
      const std::optional<Spot> g = goal();
      MenuRow row;
      row.label = !g->name.empty() ? g->name : Text("Star iron");
      row.icon = questIcon();
      row.spot = g;
      row.walk = g;
      rows.push_back(row);
    }
    for (const auto &stop : std::vector<Spot>{
           Spot(park.x, 8.5, "High Street"), Spot(park.x, park.z-2, park.name),
           Spot(swingSeat(0).x, park.z-1.3, "Swings"), Spot(spinner().x, park.z-2.35, "Roundabout"),
           Spot(blanket().x, blanket().z, "Picnic blanket")}) {
      MenuRow row;
      row.label = stop.name;
      row.colour = TEAL;
      row.spot = row.walk = stop;
      rows.push_back(row);
    }
    for (const Place &b : places) {
      MenuRow row;
      row.label = b.name;
      row.colour = hex3(b.roof);
      row.spot = Spot(b.x, b.z);
      row.walk = Spot(b.x, b.door, b.name);
      rows.push_back(row);
    }
    for (const Spot &stop : {Spot(churchX,9,"Clock church"),Spot(-4.6,-20,"Brook trail")}) {
      MenuRow r;
      r.label=stop.name;
      r.colour=AMBER;
      r.spot=r.walk=stop;
      rows.push_back(r);
    }
    {
      MenuRow row;
      row.label = "Lair";
      row.colour = hex3("664894");
      row.spot = Spot(special.cave);
      row.walk = Spot(special.cave);
      rows.push_back(row);
    }
    {
      MenuRow row;
      row.label = "Iron";
      row.colour = hex3("5193a2");
      row.spot = Spot(deposits[1]);
      row.walk = Spot(deposits[1]);
      rows.push_back(row);
    }
    for (const Critter &r : residents) {
      MenuRow row;
      row.label = r.name;
      row.colour = hex3(r.coat);
      row.friend_ = true;
      row.spot = Spot(r);
      row.walk = Spot(r);
      rows.push_back(row);
    }
    return rows;
  }
  if (panel == "book") {
    std::vector<MenuRow> rows;
    {
      MenuRow row;
      row.label = "Satchel";
      row.icon = questIcon();
      row.title = "In your satchel";
      row.text = coinsText(purse.money) + ". " + gearList();
      for (const Place &b : places) {
        if (ownsTool(b)) row.text += " · " + b.item;
        auto snack = purse.food.find(b.id);
        if (snack != purse.food.end()) row.text += " · " + b.item + " × " + std::to_string(snack->second);
      }
      rows.push_back(row);
    }
    for (const Critter &r : residents) {
      MenuRow row;
      row.label = r.name;
      row.colour = hex3(r.coat);
      row.mark = includes(met, r.name) ? "heart" : "";
      row.walk = Spot(r);
      row.title = r.name;
      row.text = r.role + ". " + (includes(met, r.name) ? "You have had a chat." : "You have not chatted yet.");
      rows.push_back(row);
    }
    for (const Place &b : places)
      if (includes(cards, b.id)) {
        MenuRow row;
        row.label = "Card: " + b.name;
        row.colour = hex3(b.roof);
        row.title = b.name;
        row.text = interface_entry(postcards, b.id);
        rows.push_back(row);
      }
    return rows;
  }
  std::vector<MenuRow> rows(5);
  rows[0].label = "Time of day";
  rows[0].value = hours[dayPart()].first;
  rows[0].act = [] { hour = hours[(dayPart() + 1) % 4].second; };
  rows[1].label = "Clock";
  rows[1].value = frozen ? "Stopped" : "Running";
  rows[1].act = [] { frozen = !frozen; };
  rows[2].label = "Sound";
  rows[2].value = muted ? "Off" : "On";
  rows[2].act = [] {
    muted = !muted;
    if (muted) stopSpeech();
    else chime();
  };
  rows[3].label = "Voices";
  rows[3].value = english ? "English" : "Buttonbrook";
  rows[3].act = [] {
    english = !english;
    performLine("Mum! The moonstone is singing. Can you hear it too?");
  };
  rows[4].label = "Start over";
  rows[4].value = menu->sure ? "A again to clear it all" : "";
  rows[4].act = [] {
    if (!menu->sure) {
      menu->sure = true;
      return;
    }
    startOver();
  };
  return rows;
}
int menuShown() { return panel == "gear" ? 5 : 10; }
void menuInput(int p) {
  if (panel == "end") {
    if (p & 112) closePanel();
    return;
  }
  Menu &m = *menu;
  if (panel == "song") {
    if (m.done >= 0) return;
    if (p & 96) return closePanel();
    if (p & 1) m.row = (m.row + 3) % 4;
    if (p & 2) m.row = (m.row + 1) % 4;
    if (!(p & 16)) return;
    if (m.row == 3) {
      // Rowan sings it through: the chimes light in turn.
      m.heard = t;
      m.sung = {};
      const auto rowan = singing.find("Rowan");
      performLine("", false, rowan == singing.end() ? nullptr : &rowan->second);
      for (int i = 0; i < 4; i++) tone(sounds[melody[i]], 0.69, 0.114, 0.065 + 0.54 * i);
      return;
    }
    m.heard = -9;
    m.rung = m.row;
    m.rungAt = t;
    tone(sounds[m.row], 0.69, 0.114);
    if (m.sung.size() >= melody.size() || m.row != melody[m.sung.size()]) {
      m.sung = {};
      m.cue = "Almost! Start again with River.";
    } else {
      m.sung.push_back(m.row);
      m.cue = m.sung.size() == 4 ? "The moonstone is singing!" : "That’s it. Keep going…";
      if (m.sung.size() == 4) m.done = t;
    }
    return;
  }
  if (p & 96) return closePanel();
  if (p & 3) {
    int index = -1;
    for (int i = 0; i < 3; i++)
      if (pages[i] == panel) {
        index = i;
        break;
      }
    return openPanel(pages[(index + (p & 2 ? 1 : 2)) % 3]);
  }
  const std::vector<MenuRow> rows = menuRows();
  const int length = (int)rows.size();
  if (p & 12) {
    m.row = (m.row + (p & 8 ? 1 : length - 1)) % length;
    m.top = (int)clamp(m.top, m.row - menuShown() + 1, m.row);
    m.sure = false;
  }
  if (!(p & 16)) return;
  const MenuRow &row = rows[m.row];
  if (row.act) row.act();
  else if (row.walk && !indoor && !ride) {
    closePanel();
    navigate(*row.walk);
  } else tone(196, 0.1);
}
// What a menu does by the clock rather than by a button.
void updateMenu() {
  if (panel == "song" && menu->done >= 0 && t - menu->done > 0.55) {
    closePanel();
    say(residents[encoreBy], encore, true);
  }
}
void startOver() {
  if (indoor) enter(nullptr);
  load(fresh);
  resumeIndoor = nullptr;
  hasMoved = false;
  closePanel();
  toast("A new adventure");
  savedState = "";
  save();
}
const Rgb MEADOW = hex3("bfe3a0"), HEDGE = hex3("87aa69"), WATER = hex3("71c9d2"), SAND = hex3("efd3a3");
// The row of buttons under every panel: [button or 'dpad', what it does].
void buttonRow(const std::vector<std::pair<Text, Text>> &list, double y, const Rgb &c) {
  double width = 0;
  auto extra = [](const Text &button) { return button == "dpad" ? 0 : capExtra(button); };
  for (const auto &item : list) width += 14 + extra(item.first) + textWidth(uiText, item.second) + 8;
  double x = round((innerWidth - width + 8) / 2);
  for (const auto &item : list) {
    const Text &button = item.first, &text = item.second;
    if (button == "dpad") sprite("dpad", x + 1, y + 1, c);
    else buttonCap(button, x, y);
    x = drawText(uiText, text, x + 14 + extra(button), y + 9, c) + 8;
  }
}
// A name that fits its column.
Text fitText(const UiFont &font, Text s, double width) {
  if (textWidth(font, s) <= width) return s;
  while (chars(s) > 1 && textWidth(font, s + "…") > width) s = slice(s, 0, chars(s) - 1);
  return s + "…";
}
void drawList(const std::vector<MenuRow> &rows, double x, double y, double w) {
  const Menu &m = *menu;
  const int shown = menuShown();
  for (int i = m.top; i < min((double)rows.size(), m.top + shown); i++) {
    const MenuRow &r = rows[i];
    const double ry = y + (i - m.top) * 14;
    const bool on = i == m.row;
    if (on) {
      slice9("box", x, ry, w, 14, GOLD);
      slice9("ring", x, ry, w, 14, TEAL, 255, 0, true);
    }
    double tx = x + 5;
    if (!r.icon.empty()) {
      const UiSprite &s = uiSprite(r.icon);
      const int iw = s.w, ih = s.h;
      sprite(r.icon, tx, ry + round((14 - ih) / 2.0));
      tx += iw + 3;
    } else if (r.colour) {
      fill(tx, ry + 4, 6, 6, INK);
      fill(tx + 1, ry + 5, 4, 4, *r.colour);
      tx += 9;
    }
    const double room = x + w - tx - (!r.mark.empty() ? 15 : 4);
    drawText(on ? uiBold : uiText, fitText(on ? uiBold : uiText, r.label, room), tx, ry + 11);
    if (!r.mark.empty()) sprite(r.mark, x + w - 15, ry + 2);
    if (!r.value.empty()) drawText(uiText, r.value, x + w - 6 - textWidth(uiText, r.value), ry + 11, on ? TEAL : SOFT);
  }
  // More above or below.
  if (m.top > 0) sprite("arrowS", x + w - 9, y - 6, SOFT, 255, 2);
  if (m.top + shown < (int)rows.size()) sprite("arrowS", x + w - 9, y + shown * 14 + 1, SOFT);
}
void drawMenu() {
  const double W = innerWidth, H = innerHeight;
  if (panel == "end") {
    card(24, 40, W - 48, 132);
    const double tw = textWidth(uiBold, "Keeper of the song") + 20;
    card(round((W - tw) / 2), 33, tw, 17, GOLD, GOLDEDGE);
    centred(uiBold, "Keeper of the song", W / 2, 45, INK);
    sprite("heart", round(W / 2) - 6, 58);
    const std::vector<Text> lines = wrapText(uiText, "Ember is free. Rowan can hear her every night from the bell garden. Keep your armour and Songblade, collect postcards or return to the lair to sing again.", W - 76);
    for (int i = 0; i < (int)lines.size(); i++) centred(uiText, lines[i], W / 2, 86 + i * 12, INK);
    buttonRow({{"A", "Keep exploring"}}, 152);
    return;
  }
  const Menu &m = *menu;
  if (panel == "song") {
    card(14, 10, W - 28, 200, NIGHT, DUSK, 240);
    const double tw = textWidth(uiBold, "The fox’s lullaby") + 20;
    card(round((W - tw) / 2), 3, tw, 17, GOLD, GOLDEDGE);
    centred(uiBold, "The fox’s lullaby", W / 2, 15, INK);
    const std::vector<Text> lines = wrapText(uiText, "“" + verseLine + "”", W - 60);
    for (int i = 0; i < (int)lines.size(); i++) centred(uiText, lines[i], W / 2, 40 + i * 12, WHITE);
    // The verse so far: four places, filled as they are sung.
    for (int i = 0; i < 4; i++) {
      const double x = round(W / 2) - 104 + i * 53;
      const bool sung = i < (int)m.sung.size();
      card(x, 72, 49, 20, sung ? GOLD : hex3("2b2f6b"), sung ? GOLDEDGE : DUSK);
      centred(sung ? uiBold : uiText, sung ? notes[melody[i]] : Text("·"), x + 24.5, 86, sung ? INK : DUSK);
    }
    centred(uiText, m.cue, W / 2, 116, hex3("ffe9a0"));
    // While Rowan sings, his notes light instead of the one last rung.
    const double step = floor((t - m.heard - 0.065) / 0.54);
    const int lit = t - m.heard < 2.3 ? (step >= 0 && step < 4 && mod(t - m.heard - 0.065, 0.54) < 0.3 ? melody[(int)step] : -1) : t - m.rungAt < 0.27 ? m.rung : -1;
    const std::array<Rgb, 3> colours = {hex3("8fd0ff"), hex3("a8e08a"), hex3("ffd24a")};
    for (int i = 0; i < 4; i++) {
      const double x = round(W / 2) - 123 + i * 54 + (i == 3 ? 8 : 0), wide = i == 3 ? 76 : 50;
      const bool on = m.row == i && m.done < 0;
      const double y = on || lit == i ? 136 : 138;
      card(x, y, wide, 26, i == lit ? WHITE : i < 3 ? colours[i] : CREAM, on ? TEAL : WHITE);
      if (on) slice9("ring", x + 1, y + 1, wide - 2, 24, TEAL, 255, 0, true);
      centred(uiBold, i < 3 ? notes[i] : Text("Hear Rowan"), x + wide / 2, y + 17, INK);
    }
    if (m.done < 0) buttonRow({{"dpad", "Choose"}, {"A", "Ring"}, {"B", "Leave"}}, 186, DUSK);
    return;
  }
  card(4, 14, W - 8, H - 18);
  // The pages, as tabs along the top edge.
  double x = 12;
  for (const Text &id : pages) {
    const bool on = id == panel;
    const Text &pageName = pageNames.find(id)->second;
    const double w = textWidth(uiBold, pageName) + 18;
    card(x, on ? 4 : 6, w, 19, on ? GOLD : CREAM, on ? GOLDEDGE : WHITE);
    drawText(on ? uiBold : uiText, pageName, x + 9, on ? 17 : 19, on ? INK : SOFT);
    x += w + 3;
  }
  sprite("arrowE", W - 34, 11, SOFT, 255, 1);
  sprite("arrowE", W - 20, 11, SOFT);
  const std::vector<MenuRow> rows = menuRows();
  const MenuRow &row = rows[m.row];
  if (panel == "map") {
    // The town from above: the brook, four lanes, and everyone in it.
    const double mx = 11, my = 31, mw = 146, mh = 118;
    // It hides the drawing kit's at.
    const auto at = [&](const auto &o) -> std::array<double, 2> {
      return {mx+round((o.x+43)*2.05),my+round((o.z+64)*1.32)};
    };
    fill(mx - 1, my - 1, mw + 2, mh + 2, HEDGE);
    fill(mx, my, mw, mh, MEADOW);
    fill(mx,my,mw,54,HEDGE);
    fill(mx+65,my,33,55,MEADOW);
    for(int j=0;j<20;j++)fill(mx+79-j,my+j,2*j+1,1,j<6?WHITE:DUSK);
    for(int s:{-1,1}) {
      fill(at(Point{15.*s,0})[0]-5,my+54,10,64,SAND);
      fill(mx,at(Point{0,10.*s})[1]-3,mw,7,SAND);
    }
    fill(mx+84,my+11,12,107,WATER);
    fill(mx+76,my+11,5,60,SAND);
    for(int s:{-1,1}) fill(mx+82,at(Point{0,10.*s})[1]-3,16,7,AMBER);
    const auto [gx,gz] = at(park);
    fill(gx-13,gz-5,27,12,HEDGE);
    for (const MenuRow &r : rows) {
      if (!r.colour) continue;
      const auto [px, py] = at(*r.spot);
      const double k = r.friend_ ? 2 : 3;
      fill(px - k, py - k, 2 * k + 1, 2 * k + 1, INK);
      fill(px - k + 1, py - k + 1, 2 * k - 1, 2 * k - 1, *r.colour);
    }
    if (!indoor) {
      const auto [px, py] = at(hero);
      fill(px - 3, py - 3, 7, 7, WHITE);
      fill(px - 2, py - 2, 5, 5, mod(t, 0.8) < 0.5 ? ROSE : WHITE);
    }
    const auto [px, py] = at(*row.spot);
    const UiSprite &pin = uiSprite("pin");
    const int pw = pin.w, ph = pin.h;
    sprite("pin", px - (pw >> 1), py - ph - 3 - (mod(t, 0.8) < 0.4 ? 1 : 0));
    drawList(rows, 163, 31, W - 173);
    centred(uiText, indoor ? "Go outside to take a walk." : ride ? "Park your ride to walk to a pin." : "Choose where to walk.", W / 2, 188, SOFT);
    buttonRow({{"dpad", "Choose"}, {"A", "Walk there"}, {"B", "Close"}}, 197);
  } else if (panel == "book") {
    drawList(rows, 11, 31, 118);
    drawText(uiBold, row.title, 137, 42);
    const std::vector<Text> lines = wrapText(uiText, row.text, W - 150);
    for (int i = 0; i < (int)lines.size(); i++) drawText(uiText, lines[i], 137, 56 + i * 12);
    centred(uiText, "Friends " + std::to_string(met.size()) + " of " + std::to_string(residents.size()) + "  ·  Postcards " + std::to_string(cards.size()) + " of " + std::to_string(places.size()), W / 2, 188, SOFT);
    buttonRow(row.walk ? std::vector<std::pair<Text, Text>>{{"dpad", "Choose"}, {"A", "Walk there"}, {"B", "Close"}} : std::vector<std::pair<Text, Text>>{{"dpad", "Choose"}, {"B", "Close"}}, 197);
  } else {
    drawList(rows, 11, 34, W - 22);
    fill(11, 108, W - 22, 1, GOLDEDGE);
    drawText(uiBold, "How to play", 13, 122);
    const std::array<std::pair<Text, Text>, 4> how = {{
      {"dpad", "Walk, or steer a ride"},
      {"A", "Talk, enter, ride, pick"},
      {"B", "Stop walking"},
      {"B", "Held with D-pad: look"},
    }};
    for (int i = 0; i < 4; i++) {
      const Text &button = how[i].first, &text = how[i].second;
      if (button == "dpad") sprite("dpad", 14 + (i >> 1) * 140, 128 + (i & 1) * 15, SOFT);
      else buttonCap(button, 13 + (i >> 1) * 140, 127 + (i & 1) * 15);
      drawText(uiText, text, 29 + (button == "dpad" ? 0 : capExtra(button)) + (i >> 1) * 140, 136 + (i & 1) * 15);
    }
    drawText(uiText, "START opens and closes this menu.", 13, 172, SOFT);
    buttonRow({{"dpad", "Choose"}, {"A", "Change"}, {"B", "Close"}}, 197);
  }
}
Text questIcon() {
  return stage < 2 ? "pick" : stage < 4 ? "shield" : stage < 7 ? "gem" : stage == 7 ? "sword" : "heart";
}
Text objective() {
  if (stage == 6 && swordReady) return "Set the gem at the anvil";
  return stage == 1
    ? "Mine star iron · " + std::to_string(countIron()) + " / 3"
    : stage == 3
      ? "Fit pieces at the anvil · " + std::to_string(armour) + " / 3"
      : quests[stage].task;
}

// Counting puzzles. The stars, the three answers and the counting helper
// follow the browser game; left and right choose, the action button picks.
std::vector<Star> wishStars(const Puzzle &w) {
  std::vector<Star> stars;
  const auto row = [&](int n, const char *state, bool count, int line) {
    for (int i = 0; i < n; i++) {
      Star star;
      star.state = state;
      star.count = count;
      star.line = line;
      stars.push_back(star);
    }
  };
  if (w.kind == "pair") {
    row(w.b, "gold", false, 0);
    row(w.a, "gold", false, 1);
    row(solution(w), "empty", true, 1);
    return stars;
  }
  if (w.kind == "join") {
    row(w.a, "gold", true, 0);
    row(w.b, "blue", true, 0);
    return stars;
  }
  if (w.kind == "fade") {
    row(solution(w), "gold", true, 0);
    row(w.b, "asleep", false, 0);
    return stars;
  }
  row(w.a, "gold", false, 0);
  row(solution(w), "empty", true, 0);
  return stars;
}
void openWish(const Puzzle &w) {
  keys = Keys();
  stick = {0, 0};
  const int answer = solution(w);
  // It hides the function options().
  std::array<int, 3> options = {answer - 1, answer, answer + 1};
  for (int i = 2; i > 0; i--) {
    const int j = (int)floor(random() * (i + 1));
    std::swap(options[i], options[j]);
  }
  Wish made;
  made.w = &w;
  made.answer = answer;
  made.options = options;
  made.stars = wishStars(w);
  made.wrong = {};
  made.pick = 1;
  made.cue = "";
  made.counting = -1;
  made.done = -1;
  wish = made;
  performLine(w.line, true);
}
void closeWish() {
  wish = std::nullopt;
  stopSpeech();
}
int wishCounted() {
  if (wish->done >= 0) return wish->answer;
  return wish->counting < 0 ? 0 : (int)min(wish->answer, 1 + floor((t - wish->counting) / 1.05));
}
void wishInput(int pressed) {
  if (wish->done >= 0) return;
  const int move = (pressed & 2 ? 1 : 0) - (pressed & 1 ? 1 : 0);
  // Three answers, then the counting helper.
  for (int i = 0; move && i < 4; i++) {
    wish->pick = (wish->pick + move + 4) % 4;
    if (!includes(wish->wrong, wish->pick)) break;
  }
  if (!(pressed & 16)) return;
  const Puzzle &w = *wish->w;
  if (wish->pick == 3) {
    wish->cue = interface_entry(hints, w.kind);
    wish->counting = t;
    return;
  }
  wish->counting = -1;
  if (wish->options[wish->pick] != wish->answer) {
    wish->wrong.push_back(wish->pick);
    wish->cue = interface_entry(hints, w.kind);
    const Text cue = wish->cue;
    performLine(cue, true);
    wish->pick = 3;
    return;
  }
  wish->done = t;
  wish->cue =
    w.kind == "fade"
      ? std::to_string(w.a) + " - " + std::to_string(w.b) + " = " + std::to_string(wish->answer)
      : w.kind == "join"
        ? std::to_string(w.a) + " + " + std::to_string(w.b) + " = " + std::to_string(wish->answer)
        : std::to_string(w.a) + " + " + std::to_string(wish->answer) + " = " + std::to_string(w.b);
  chime(true);
  performLine(numberWords[wish->answer - 1] + "!", true);
}
void updateWish() {
  if (!wish || wish->done < 0 || t - wish->done < 1.41) return;
  closeWish();
  if (battle) deliverNotes();
  else {
    dialog->start = t - 1;
    act();
  }
}
void drawWish() {
  const Puzzle &w = *wish->w;
  const double W = innerWidth;
  card(14, 10, W - 28, 200, NIGHT, DUSK, 240);
  const double tw = textWidth(uiBold, w.title) + 20;
  card(round((W - tw) / 2), 3, tw, 17, GOLD, GOLDEDGE);
  centred(uiBold, w.title, W / 2, 15, INK);
  double y = 38;
  for (const Text &line : wrapText(uiText, w.line, W - 60)) {
    centred(uiText, line, W / 2, y, WHITE);
    y += 12;
  }
  const int lines = w.kind == "pair" ? 2 : 1, counted = wishCounted();
  int seen = 0;
  for (int l = 0; l < lines; l++) {
    std::vector<const Star *> stars;
    for (const Star &s : wish->stars)
      if (s.line == l) stars.push_back(&s);
    const double width = (double)stars.size() * 17 + (lines > 1 ? 20 : 0);
    double x = round((W - width) / 2);
    const double sy = (lines > 1 ? 64 : 80) + l * 32;
    if (lines > 1) {
      sprite("boot", x, sy + 2);
      x += 20;
    }
    for (const Star *star : stars) {
      const Star &s = *star;
      const int n = s.count ? ++seen : 0;
      const bool lit = s.state == "empty" && wish->done >= 0;
      const Text state = lit ? Text("gold") : s.state;
      const Rgb body = state == "gold" ? hex3("ffd24a") : state == "blue" ? hex3("8fd0ff") : state == "empty" ? hex3("2b2f6b") : hex3("5c5890"),
        edge = state == "gold" ? hex3("8a5a14") : state == "blue" ? hex3("2f6fb0") : state == "empty" ? DUSK : hex3("3a3866");
      // A counted star lifts and glows, with its number underneath.
      const bool on = n && n <= counted && wish->done < 0;
      sprite("star", x, sy - (on ? 2 : 0), on && state == "empty" ? hex3("7f89e8") : body);
      sprite("starLine", x, sy - (on ? 2 : 0), on ? WHITE : edge);
      if (on) centred(uiBold, std::to_string(n), x + 8, sy + 25, WHITE);
      x += 17;
    }
  }
  if (!wish->cue.empty()) centred(uiText, wish->cue, W / 2, 146, hex3("ffe9a0"));
  const double bx = round(W / 2) - 98;
  for (int i = 0; i < 4; i++) {
    const double x = bx + i * 44 + (i == 3 ? 8 : 0), wide = i == 3 ? 56 : 36;
    const bool on = wish->pick == i && wish->done < 0,
      off = includes(wish->wrong, i),
      right = wish->done >= 0 && i < 3 && wish->options[i] == wish->answer;
    card(x, on ? 160 : 162, wide, 24, right ? GOLD : CREAM, on ? TEAL : right ? GOLDEDGE : WHITE, off ? 90 : 255);
    if (on) slice9("ring", x + 1, 161, wide - 2, 22, TEAL, 255, 0, true);
    centred(uiBold, i == 3 ? Text("Count") : std::to_string(wish->options[i]), x + wide / 2, (on ? 160 : 162) + 16, INK, off ? 110 : 255);
  }
  if (wish->done < 0) {
    const Text hint = "Choose        Pick";
    const double hx = round((W - textWidth(uiText, hint) - 26 - capExtra("A")) / 2);
    sprite("dpad", hx, 193, DUSK);
    const double mid = drawText(uiText, " Choose  ", hx + 10, 201, DUSK);
    buttonCap("A", mid, 192);
    drawText(uiText, " Pick", mid + 12 + capExtra("A"), 201, DUSK);
  }
}

std::pair<Text, int> speechText() {
  const Text &line = dialog->lines[dialog->i];
  const double shown = lineSkipped ? chars(line) : floor((t - lineShown) * 42);
  return {line, (int)min(chars(line), shown)};
}
bool speechDone() { return speechText().second >= chars(dialog->lines[dialog->i]); }
void drawSpeech() {
  const double W = innerWidth;
  const std::pair<Text, int> text = speechText();
  const Text &line = text.first;
  const int shown = text.second;
  const std::vector<Text> lines = wrapText(uiText, line, W - 50);
  const double h = 14 + (double)lines.size() * 12;
  card(8, 16, W - 16, h);
  sprite("tail", round(W / 2) - 4, 16 + h - 1, CREAM);
  const Text &name = dialog->who->name;
  const double nw = textWidth(uiBold, name) + 16;
  slice9("box", 16, 7, nw, 15, TEAL);
  drawText(uiBold, name, 24, 18, WHITE);
  int left = shown;
  double y = 35;
  for (const Text &l : lines) {
    drawText(uiText, slice(l, 0, (int)max(0, left)), 20, y);
    left -= chars(l) + 1;
    y += 12;
  }
  if (shown >= chars(line)) sprite("next", W - 22, 16 + h - 10 + (mod(t, 0.8) < 0.4 ? 0 : 1), AMBER);
}
Text clockText() {
  const double m = floor(hour * 60), h = floor(m / 60);
  const double twelve = mod(h, 12);
  // String(m % 60).padStart(2, '0')
  Text minutes = str(mod(m, 60));
  while (chars(minutes) < 2) minutes = "0" + minutes;
  return str(twelve ? twelve : 12) + ":" + minutes + " " + (h < 12 ? "AM" : "PM");
}
// Whether r is where the story sends Pip next: the script's `r === goal()`.
static bool interface_isGoal(const Critter *r) {
  const std::optional<Spot> g = goal();
  return g && g->is(r);
}
void drawHud() {
  const double W = innerWidth, H = innerHeight;
  // Quest card.
  const Text &title = quests[stage].title;
  const Text task = objective();
  const double cw = 31 + max(textWidth(uiBold, title), textWidth(uiText, task)) + 9;
  card(4, 4, cw, 29);
  sprite("disc", 8, 9, GOLD);
  {
    const Text icon = questIcon();
    const int iw = uiSprite(icon).w, ih = uiSprite(icon).h;
    sprite(icon, 8 + round((19 - iw) / 2.0), 9 + round((19 - ih) / 2.0));
  }
  drawText(uiBold, title, 31, 16);
  drawText(uiText, task, 31, 28, SOFT);
  // Clock.
  const Text time = clockText();
  const double tw = textWidth(uiText, time) + 23;
  card(W - 4 - tw, 4, tw, 16);
  sprite(hour < 6 || hour >= 18 ? "moon" : "sun", W - tw, 8);
  drawText(uiText, time, W - tw + 12, 16);
  const Text wallet = coinsText(purse.money);
  double width = textWidth(uiBold, wallet) + 12;
  card(W-4-width, 23, width, 16, GOLD);
  drawText(uiBold, wallet, W-width+2, 35);
  // What the action button does here, or how to play.
  const Text label = near ? fitText(uiBold, near->label, W - 39 - capExtra("A")) : Text();
  if (!label.empty()) {
    const double lw = textWidth(uiBold, label) + 30 + capExtra("A"), x = round((W - lw) / 2);
    card(x, H - 25, lw, 19);
    buttonCap("A", x + 5, H - 21);
    drawText(uiBold, label, x + 20 + capExtra("A"), H - 11);
  } else if (!route.empty()) {
    const Text s = "Stop walking";
    const double lw = textWidth(uiText, s) + 28 + capExtra("B"), x = round((W - lw) / 2);
    slice9("box", x, H - 22, lw, 16, BLACK, 120);
    buttonCap("B", x + 3, H - 20);
    drawText(uiText, s, x + 18 + capExtra("B"), H - 10, WHITE);
  } else if (!ride && (goal() || !hasMoved)) {
    // With nothing in reach the action button walks Pip to the objective.
    const Text go = goal() ? " Walk there  " : "";
    const double lw = (hasMoved ? textWidth(uiText, go) + 14 : textWidth(uiText, " Move  " + go + " Look") + (!go.empty() ? 46 : 34))
                      + (!go.empty() ? capExtra("A") : 0) + (!hasMoved ? capExtra("B") : 0),
      x = round((W - lw) / 2);
    slice9("box", x, H - 22, lw, 16, BLACK, 120);
    double pen = x + 4;
    if (!hasMoved) {
      sprite("dpad", pen + 2, H - 19);
      pen = drawText(uiText, " Move  ", pen + 12, H - 10, WHITE);
    }
    if (!go.empty()) {
      buttonCap("A", pen, H - 20);
      pen = drawText(uiText, go, pen + 12 + capExtra("A"), H - 10, WHITE);
    }
    if (!hasMoved) {
      buttonCap("B", pen, H - 20);
      drawText(uiText, " Look", pen + 12 + capExtra("B"), H - 10, WHITE);
    }
  }
  // The nearest neighbour's name.
  const Critter *tagged = nullptr;
  if (!ride && !indoor) {
    double nearestTag = 4.55;
    // It hides the drawing kit's at.
    std::array<double, 2> at{};
    for (const Critter &r : residents) {
      const double d = dist(r, hero);
      if (d > nearestTag) continue;
      const Vec3 p = project(r.x, r.scale * (r.kind == "bun" ? 3.086 : 2.681), r.z);
      const double x = p[0], y = p[1], w = p[2];
      if (w <= 0 || x < 30 || x > W - 30 || y < 60 || y > H - 34) continue;
      if (abs(x - W / 2) < H * 0.117 && !interface_isGoal(&r)) continue;
      nearestTag = d;
      tagged = &r;
      at = {round(x), round(y)};
    }
    if (tagged) {
      const Text mark = interface_isGoal(tagged) ? questIcon() : Text("heart");
      const int iw = uiSprite(mark).w, ih = uiSprite(mark).h;
      const double nw = textWidth(uiBold, tagged->name) + iw + 13, x = at[0] - round(nw / 2), y = at[1] - 22;
      card(x, y, nw, 17);
      sprite(mark, x + 5, y + round((17 - ih) / 2.0));
      drawText(uiBold, tagged->name, x + iw + 8, y + 12);
    }
  }
  // Where the objective is.
  const std::optional<Spot> dest = goal();
  if (dest && !indoor && dist(*dest, hero) >= 3.15 && route.empty() && !dest->is(tagged)) {
    const double dx = dest->x - hero.x, dz = dest->z - hero.z;
    const double a = atan2(dx * sin(yaw) + dz * cos(yaw), dx * cos(yaw) - dz * sin(yaw));
    const Vec3 p = project(dest->x, 3.6+elevation(dest->z), dest->z);
    const double px = p[0], py = p[1], pw = p[2];
    const bool visible = pw > 0 && px > 26 && px < W - 26 && py > 50 && py < H - 44 && dist(*dest, hero) < 13.6;
    const double x = round(visible ? px : clamp(W / 2 + cos(a) * W * 0.72, 22, W - 22));
    double y = round(visible ? py : clamp(H / 2 + sin(a) * H * 0.421, 48, H - 44));
    if (!visible && abs(x - W / 2) < 44 && y > H / 2) y = H - 50;
    const Text metres = str(round(dist(hero, *dest))) + " m";
    const double mw = textWidth(uiText, metres) + 19;
    card(x - round(mw / 2), y - 8, mw, 16);
    if (visible) sprite("pin", x - round(mw / 2) + 4, y - 6);
    else {
      // Eight directions from three drawings.
      const int k = (int)mod(mod(round(a / (PI / 4)), 8) + 8, 8);
      static const struct { const char *name; int flip; } arrows[8] = {{"arrowE", 0}, {"arrowSE", 0}, {"arrowS", 0}, {"arrowSE", 1}, {"arrowE", 1}, {"arrowSE", 3}, {"arrowS", 2}, {"arrowSE", 2}};
      sprite(arrows[k].name, x - round(mw / 2) + 5, y - 4, AMBER, 255, arrows[k].flip);
    }
    drawText(uiText, metres, x - round(mw / 2) + 14, y + 4);
  }
}
// Ember's lair: what has been dodged, how much of the storm is left, what
// is happening now and the one thing each button does.
void drawBattle() {
  const double W = innerWidth, H = innerHeight;
  const Battle &b = *battle;
  // wind hides the drawing kit's.
  const bool fight = b.mode == "fight", won = b.mode == "won", wind = fight && b.phase == "wind";
  const Text dodges = "Safe dodges · " + std::to_string(b.dodges);
  const double dw = textWidth(uiText, dodges) + 27;
  card(4, 4, dw, 19);
  sprite("shield", 9, 7);
  drawText(uiText, dodges, 23, 17);
  // Three crystals circle Ember; every pair of notes clears one.
  const double cleared = floor(b.hits / 2.0), sw = textWidth(uiText, "Storm") + 59;
  card(W - 4 - sw, 4, sw, 19);
  drawText(uiText, "Storm", W - sw + 3, 17);
  for (int i = 0; i < 3; i++) sprite("gem", W - 50 + i * 14, 9, i < 3 - cleared ? WHITE : INK, i < 3 - cleared ? 255 : 70);
  const Text cue = won
    ? "Ember sings back!"
    : !fight
      ? "Ember’s lair"
      : b.phase == "song"
        ? "The stars are singing!"
        : b.shield
          ? "Shield up!"
          : wind
            ? "Dodge or raise the shield!"
            : "Achoo!";
  const double cw = textWidth(uiBold, cue) + 18;
  card(round((W - cw) / 2), 28, cw, 19, b.hurt > 0 ? ROSE : INK, std::nullopt);
  drawText(uiBold, cue, round((W - cw) / 2) + 9, 41, WHITE);
  if (!fight) {
    const Text tip = won ? (b.thanked ? emberLines[1] : Text("“River, star, leaf, star.”")) : emberLines[0];
    const std::vector<Text> lines = wrapText(uiText, tip, W - 50);
    const double th = (double)lines.size() * 12 + 10;
    card(16, H - 40 - th, W - 32, th);
    for (int i = 0; i < (int)lines.size(); i++) centred(uiText, lines[i], W / 2, H - 40 - th + 15 + i * 12, INK);
  }
  // A, unless there is nothing for it to do yet.
  const bool hidden = (fight && (!wind || !!b.shield)) || (won && !b.thanked);
  const Text label = won ? "Return to town" : fight ? "Raise shield" : "Help Ember";
  const bool retreat = !won;
  const double aw = hidden ? 0 : textWidth(uiBold, label) + 27 + capExtra("A"),
    bw = retreat ? textWidth(uiText, "Retreat") + 25 + capExtra("B") : 0,
    total = aw + bw + (aw && bw ? 6 : 0);
  double x = round((W - total) / 2);
  if (aw) {
    card(x, H - 32, aw, 21);
    buttonCap("A", x + 5, H - 28);
    drawText(uiBold, label, x + 21 + capExtra("A"), H - 17);
    x += aw + 6;
  }
  if (bw) {
    card(x, H - 30, bw, 17, INK, std::nullopt, 200);
    buttonCap("B", x + 3, H - 28);
    drawText(uiText, "Retreat", x + 19 + capExtra("B"), H - 18, WHITE);
  }
}
void drawPlayground() {
  const Playground &p = playtime;
  const double x = innerWidth/2, y = innerHeight-42;
  card(x-104, 5, 208, 19);
  drawText(uiBold, p.spinning() ? "Roundabout" : "Swings", x-97, 18);
  const Text progress = p.spinning() ? std::to_string((int)floor(p.phase/TAU)) + "/2 turns"
                                     : std::to_string(p.kicks%4) + "/4 kicks";
  centred(uiText, progress, x, 18, TEAL);
  const Text wallet = coinsText(purse.money);
  drawText(uiBold, wallet, x+97-textWidth(uiBold, wallet), 18, AMBER);
  if (p.flash > 0) {
    card(x-49, 29, 98, 18, GOLD);
    centred(uiBold, p.message, x, 42);
  }
  card(x-108,y,216,37);
  fill(x-81,y+7,162,8,INK);
  if (p.spinning()) {
    fill(x-80,y+8,round(160*p.speed/5.4),6,TEAL);
    buttonRow({{"A","Tap to spin"},{"B","Hop off"}}, y+20);
  } else {
    fill(x-38,y+7,77,8,p.ready() ? hex3("53ce64") : TEAL);
    fill(x-2+round(80*cos(p.phase)),y+4,5,14,AMBER);
    fill(x-1+round(80*cos(p.phase)),y+5,3,12,GOLD);
    buttonRow({{"A","Kick in green"},{"B","Hop off"}}, y+20);
  }
}
void drawInterface() {
  uiCount = 0;
  capCount = 0;
  if (!interfaceOn) return;
  if (!panel.empty()) drawMenu();
  else if (wish) drawWish();
  else if (dialog) drawSpeech();
  else if (battle) drawBattle();
  else if (playtime.active()) drawPlayground();
  else drawHud();
  if (!dialog && t < toastUntil) {
    const Text message = fitText(uiBold, toastText, innerWidth - 26);
    const double tw = textWidth(uiBold, message) + 18, x = round((innerWidth - tw) / 2);
    card(x, 40, tw, 19, INK, std::nullopt);
    drawText(uiBold, message, x + 9, 53, WHITE);
  }
}

// What stop() puts back (keep.h).
static const Kept kept_interface{uiCount, capCount, widths, toastText, toastUntil, nearTick, lineShown, lineSkipped, menu, lastPage};
static const Zeroed zeroed_interface{uiData, capData};
} }  // namespace bb
