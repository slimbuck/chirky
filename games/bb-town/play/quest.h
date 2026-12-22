// The Songblade adventure: what Pip has mined, forged and fitted, the three
// deposits, the anvil and the lair's mouth and what the action button does at
// each, the kit Pip wears and carries (pick, sword, helmet, body), Rowan's
// ears and tail, and the adventure's scenery and sparkle.
#pragma once
#include "model.h"

namespace bb { namespace {

// Progress is stored separately from the original Garden Key adventure.
bool swordReady = false;
int mined = 0;
int armour = 0;
std::optional<Mining> mining;
const std::vector<Deposit> deposits = {
  {-11.12, -5.91, "Star iron", 0},
  {-8.87, -5.91, "Star iron", 1},
  {-6.63, -5.91, "Star iron", 2},
};
const Special special = {
  {-7.22, -12.56, "Anvil"},
  {22.95, 10, "Ember’s lair"},
};
static const std::vector<Text> pieces = {"Starsteel boots", "Silver breastplate", "Plumed helmet"};
int countIron() {
  int n = 0;
  for (const Deposit &p : deposits) if (mined & (1 << p.ore)) n++;
  return n;
}
const Colour steel = "6791b2",
             silver = "bedbea",
             trimGold = "ffbf49",
             navy = "31425f",
             moon = "4ae7ea";
void advanceQuest() {
  stage++;
  rewardTime = t;
  chime(true);
  static const std::vector<Text> quest_news = {
    "",
    "Pickaxe collected",
    "Three pieces of star iron!",
    "The forge is ready",
    "Armour complete!",
    "Rowan remembers…",
    "Moonstone collected!",
    "Songblade equipped!",
    "Ember is free!",
    "Adventure complete!",
  };
  // Past the last one the script's toast had nothing to say.
  toast(stage >= 0 && stage < (int)quest_news.size() ? quest_news[stage] : Text());
  save();
}
Text gearList() {
  std::vector<Text> have;
  if (stage >= 1) have.push_back("Pickaxe");
  if (stage == 1 || stage == 2) have.push_back("Star iron × " + str(countIron()));
  for (int i = 0; i < armour && i < (int)pieces.size(); i++) have.push_back(pieces[i]);
  if (stage == 6) have.push_back("Rowan’s moonstone");
  if (stage >= 7) have.push_back("Songblade with moonstone");
  if (stage >= 8) have.push_back("Ember’s golden scale");
  if (have.empty()) return "A folded map and two biscuits.";
  Text joined;
  for (size_t i = 0; i < have.size(); i++) joined += (i ? " · " : "") + have[i];
  return joined;
}
// The piece's name in small letters (they are plain letters).
static Text quest_lower(Text s) {
  for (char &c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return s;
}
// The piece about to be fitted. The script stopped here too if there was none.
static const Text &quest_piece(int i) {
  if (i < 0 || i >= (int)pieces.size()) { fail("No armour piece " + str(i)); return pieces[0]; }
  return pieces[i];
}
std::vector<Option> adventureOptions() {
  std::vector<Option> result;
  for (const Deposit &p : deposits) {
    if (mined & (1 << p.ore)) continue;
    Option o;
    o.x = p.x;
    o.z = p.z;
    o.label = stage == 0 ? "Inspect iron" : "Mine star iron";
    o.range = 1.78;
    o.action = [p = &p] {
      if (!stage) {
        say(hero, {"That blue stone is full of iron. Mum might have a pickaxe."});
        return;
      }
      if (mining) return;
      hero.yaw = atan2(p->x - hero.x, p->z + 1.27 - hero.z);
      route.clear();
      hero.speed = 0;
      mining = Mining{p, t};
      tone(220, 0.14);
      tone(880, 0.4, 0.065, 0.36);
      tone(1319, 0.45, 0.042, 0.42);
    };
    result.push_back(o);
  }
  {
    Option o;
    o.x = special.forge.x;
    o.z = special.forge.z;
    o.label =
      stage == 6 && swordReady
        ? Text("Set the moonstone")
        : stage == 3
          ? "Fit " + quest_lower(quest_piece(armour))
          : Text("Inspect anvil");
    o.range = 2.08;
    o.action = [] {
      if (stage == 6 && swordReady) {
        hero.yaw = yaw;
        advanceQuest();
        for (int i = 0; i < 4; i++) tone(sounds[melody[i]], 0.8, 0.055, 0.18 * i);
        return;
      }
      if (stage != 3) {
        say(hero, {
          stage < 3
            ? "Kit needs three pieces of star iron."
            : "My helmet has two little holes. Just right for my ears.",
        });
        return;
      }
      armour++;
      tone(326, 0.3, 0.05);
      tone(977, 0.64, 0.055, 0.12);
      if (armour == 3) {
        advanceQuest();
        say(hero, {
          "Perfect fit! But my sword is still silent.",
          "Kit says the old fox in the bell garden knows a song that can break any spell.",
        });
      } else {
        toast(quest_piece(armour - 1) + " equipped");
        save();
      }
    };
    result.push_back(o);
  }
  {
    Option o;
    o.x = special.cave.x;
    o.z = special.cave.z;
    o.label = stage < 7 ? "Read warning" : stage == 7 ? "Enter the lair" : "Rematch Ember";
    o.range = 2.45;
    o.action = [] {
      if (stage < 7)
        say(hero, {
          "The rocks are hot enough to toast a bun. I need all my armour and the singing sword to go in.",
        });
      else enterBattle();
    };
    result.push_back(o);
  }
  return result;
}
void finishMining() {
  if (t - mining->start < 0.72) return;
  mined |= 1 << mining->p->ore;
  mining = std::nullopt;
  if (countIron() == 3) advanceQuest();
  else {
    toast("Star iron  ·  " + str(countIron()) + " / 3");
    save();
  }
}
void jewel(double x, double y, double z, double r, const Colour &c, double glow) {
  for (double s : {-1.0, 1.0}) part("cone", c, x, y + s * 0.331 * r, z, r, r * 0.68, r, 0, s > 0 ? 0 : PI, 0, glow);
}
void drawPick() {
  pole("a8663c", 0, 0.245, 0, 0.107, 1.28, 0.107);
  tube("693d36", 0, -0.187, 0, 0.127, 0.47, 0.127);
  if (crafted && reflective) return silverPick();
  soft(plate, 0, 0.83, 0, 0.69, 0.172, 0.176);
  for (double s : {-1.0, 1.0}) part("cone", polished, 0.432 * s, 0.738, 0, 0.211, 0.362, 0.188, -s * 2.15);
  soft(trimGold, 0, 0.838, 0, 0.211, 0.261, 0.216);
}
void drawSword(bool inlaid) {
  tube(navy, 0, -0.032, 0, 0.109, 0.52, 0.111);
  ball(trimGold, 0, -0.288, 0, 0.175, 0.193, 0.175);
  soft(trimGold, 0, 0.228, 0, 0.587, 0.117, 0.14);
  for (double s : {-1.0, 1.0}) {
    soft(trimGold, 0.285 * s, 0.276, 0, 0.199, 0.111, 0.12, 0.61 * s);
    soft(polished, 0.082 * s, 0.856, 0, 0.079, 1.094, 0.1);
    if (inlaid) jewel(0, 0.239, 0.079 * s, 0.214, moon, 1.35);
  }
  soft("69edff", 0, 0.856, 0, 0.129, 1.168, 0.124, 0, 0, 0, 0.72);
  part("cone", "a3faff", 0, 1.5, 0, 0.257, 0.275, 0.135, 0, 0, 0, 0.65);
}
void drawHelm() {
  if (crafted && reflective) return silverHelmet();
  puff(plate, 0, 0.581, -0.04, 1.624, 0.438, 1.31);
  puff(navy, 0, 0.463, -0.023, 1.663, 0.115, 1.354);
  puff(trimGold, 0, 0.508, -0.023, 1.67, 0.082, 1.365);
  puff(polished, 0, 0.699, 0.015, 0.173, 0.281, 1.337);
  for (double s : {-1.0, 1.0}) {
    puff(plate, 0.737 * s, 0.152, -0.142, 0.229, 0.729, 1.026);
    ball(trimGold, 0.845 * s, 0.13, 0.127, 0.103, 0.182, 0.18);
    for (int i = 0; i < 3; i++)
      ball(
        milk,
        (0.857 + 0.038 * i) * s,
        0.41 + i * 0.092,
        -0.102,
        0.123,
        0.475,
        0.168,
        -s * (0.99 - i * 0.193));
  }
  ball(trimGold, 0, 0.578, 0.648, 0.271, 0.287, 0.107);
  jewel(0, 0.578, 0.724, 0.148);
  tube(trimGold, 0, 0.888, -0.256, 0.184, 0.216, 0.179);
  puff("d33842", 0, 1.022, -0.576, 0.244, 0.335, 0.879, 0, -0.323);
  puff("f76546", 0, 1.13, -0.53, 0.237, 0.182, 0.85, 0, -0.239);
}
void kitBody() {
  if (crafted && reflective) return silverBody();
  puff(navy, 0, 0, 0, 1, 0.902, 0.894);
  puff(plate, 0, 0.032, 0, 1.026, 0.712, 0.952);
  puff(trimGold, 0, -0.266, 0, 1.014, 0.086, 0.952);
  for (double s : {-1.0, 1.0}) {
    puff(polished, 0.467 * s, 0.172, 0, 0.395, 0.32, 0.716, -0.11 * s);
    puff(trimGold, 0.471 * s, 0.075, 0, 0.424, 0.081, 0.717, -0.11 * s);
    for (double d : {-1.0, 1.0}) soft(polished, 0.132 * s, 0.039, 0.489 * d, 0.314, 0.066, 0.054, s * 0.4);
  }
  for (double d : {-1.0, 1.0}) jewel(0, 0.031, d * 0.528, 0.194, stage >= 7 ? moon : trimGold);
}
void foxEars(double s) {
  part("cone", "743637", 0.562 * s, 0.726, 0, 0.672, 0.958, 0.644, -s * 0.33);
  part("cone", "e47b3d", 0.543 * s, 0.65, 0.039, 0.685, 0.8, 0.668, -s * 0.33);
  part("cone", "fff1cb", 0.548 * s, 0.721, 0.163, 0.412, 0.504, 0.399, -s * 0.33);
  for (int i = 0; i < 3; i++)
    puff(
      "fff0cc",
      s * (0.644 - i * 0.067),
      -0.172 - i * 0.113,
      0.277,
      0.493,
      0.293,
      0.416,
      s * (0.44 - i * 0.31));
  ball(milk, 0.165 * s, -0.173, 0.599, 0.383, 0.198, 0.13);
  ball(milk, 0.354 * s, 0.402, 0.525, 0.298, 0.155, 0.147, -s * 0.314);
}
void foxTail(double t) {
  at(-0.177, -0.21, -0.399, 0.18 * sin(t * 2), [&] {
    puff("d95e2a", -0.427, 0.105, -0.273, 1.205, 0.544, 0.625, -0.32);
    puff("f79246", -0.936, 0.407, -0.298, 0.592, 0.781, 0.601, -0.355);
    puff("fff1cc", -1.041, 0.76, -0.298, 0.485, 0.431, 0.557, 0.354);
    part("cone", "fff1cc", -0.958, 1.037, -0.298, 0.434, 0.464, 0.511, -0.41);
  });
}
void buildAdventureSites() {
  for (const Deposit &p : deposits) {
    double x = p.x,
           z = p.z + 1.42;
    block(x, z, 1.67, 1.445);
    static const char *const quest_stone[] = {"4b5068", "657190", "45435b", "706982", "4e5568"};
    for (int i = -2; i <= 2; i++)
      bud(
        quest_stone[i + 2],
        x + i * 0.299,
        0.376,
        z + 0.18 * sin((double)(i * 2)),
        1.077,
        1.89 - abs(i) * 0.45,
        1.2,
        i * 0.1);
  }
  double x = special.forge.x, z = special.forge.z;
  block(x, z, 1.23, 0.892);
  tube(wood, x, 0.347, z, 1.174, 0.68, 1.055);
  tube(navy, x, 0.562, z, 1.205, 0.091, 1.078);
  puff(navy, x, 0.879, z, 0.717, 0.434, 0.667);
  soft(steel, x, 1.151, z, 1.397, 0.258, 0.743);
  part("cone", silver, x + 0.902, 1.136, z, 0.465, 0.726, 0.431, -PI / 2);
  for (double k : {-1.0, 1.0}) {
    double a = x + k * 1.345;
    part("pot", navy, a, 0.531, z - 1.374, 0.868, 1.096, 0.88);
    tube(brass, a, 1.109, z - 1.374, 0.905, 0.147, 0.901);
    for (int j = -1; j <= 1; j++)
      bud(
        "ff7832",
        a + j * 0.17,
        1.334,
        z - 1.374,
        0.336,
        0.571 + cos((double)(j * 3)) * 0.217,
        0.384,
        j * 0.3,
        0,
        0,
        2.43);
    world->lights.push_back({a, 1.751, z - 1.374, 3.3});
  }
  // Cave at the end of the eastern road.
  groupObject(26, 10, 4, 8, 6, [&] {
    at(25.7, 0, 10, -PI / 2, [&] {
      puff("43395d", 0, 2.043, -1.483, 8.66, 6.127, 4.34);
      puff("211834", 0, 1.381, 0.714, 4.441, 5.053, 0.37);
      for (int i = 0; i <= 10; i++) {
        double a = (i * PI) / 10;
        bud(i % 2 ? "686183" : "554665", cos(a) * 2.42, 1.67 + sin(a) * 2.377, 0.828, 1.495, 1.391, 1.388, a);
        if (i % 2 == 1) jewel(cos(a) * 2.202, 1.63 + sin(a) * 2.187, 1.526, 0.364, "bd86ff", 1.46);
      }
      for (double s : {-1.0, 1.0}) {
        bud("53435e", 2.428 * s, 0.421, 0.786, 1.697, 2.057, 1.619);
        for (int i = 0; i < 4; i++)
          jewel(s * (1.78 + i * 0.407), 0.645, 1.482, 0.63 + i * 0.13, i % 2 ? "c477ff" : "6affff");
      }
      for (int i = 0; i < 3; i++)
        tube(i % 2 ? "7a6487" : "5c577d", 0, 0.165 - i * 0.078, 1.387 + i * 0.625, 3.54, 0.158, 1.621);
    });
  });
  block(25.61, 10, 2.98, 6.73);
  world->lights.push_back({23, 2, 10, 3.7});
}
void adventureDetails(double t) {
  for (const Deposit &p : deposits) {
    if (mined & (1 << p.ore)) continue;
    double x = p.x, z = p.z;
    for (int i = -1; i <= 1; i++)
      jewel(x + 0.338 * i, 1.13 + 0.242 * cos((double)(i * 2)), z + 1.06, 0.578, "8adbe6", 0.343);
    for (int i = 0; i < 6; i++) {
      double u = mod(t * 0.712 + i * 0.157, 1);
      tiny(
        "fff7b2",
        x + sin((double)(i * 25)) * 0.547,
        0.973 + u * 1.235,
        z + 0.757,
        0.087 * sin(PI * u),
        0.152,
        0.076,
        0,
        0,
        0,
        1.71);
    }
  }
  if (stage == 3 || (stage == 6 && swordReady)) {
    const Site &p = special.forge;
    if (stage == 6) at(p.x - 0.45, 1.412, p.z, 0, [&] { drawSword(false); }, 0, -PI / 2, 0.8);
    jewel(
      p.x - (stage == 6 ? 0.252 : 0),
      1.91 + 0.137 * sin(t * 3),
      p.z,
      0.461,
      stage == 3 ? trimGold : moon,
      1.36);
  }
  for (int i = 0; i < 15; i++) {
    double a = i * 2.4 + t * 0.33;
    tiny("e8adff", 24.516, 1.861 + 1.164 * cos(a), 10 + 1.364 * sin(a), 0.101, 0.09, 0.089, 0, 0, 0, 1.63);
  }
}

// What stop() puts back (keep.h).
static const Kept kept_quest{swordReady, mined, armour, mining};
} }  // namespace bb
