// An outing fits alongside the main quest. Pip stays on the approach mark
// while playing, so B and a restored save both put Pip back on clear ground.
#pragma once
#include "model.h"

namespace bb { namespace {
struct Purse {
  int money = 0;
  std::vector<Text> found, tools;
  std::map<Text,int> food;
};
Purse purse;
struct Playground {
  int seat = -1; // 0 and 1 are swings, 2 is the roundabout
  double phase = 0, height = .29, speed = 0, cooldown = 0, lift = 0;
  int kicks = 0, lastBeat = -1;
  double flash = 0;
  Text message;
  bool active() const { return seat >= 0; }
  bool spinning() const { return seat == 2; }
  Point centre() const { return spinning() ? spinner() : swingSeat(seat); }
  int beat() const { return (int)floor(phase / PI); }
  bool ready() const { return lastBeat != beat() && abs(cos(phase)) <= .47; }
  double angle() const { return height * cos(phase); }
};
Playground playtime;
double lunchUntil = 0;
Text coinsText(int n) { return std::to_string(n) + (n == 1 ? " coin" : " coins"); }
void collectCoin() {
  if (purse.money >= 999) return;
  for (const Coin &c : coins) {
    if (dist(hero, c) > .88 || includes(purse.found, c.id)) continue;
    purse.found.push_back(c.id);
    purse.money++;
    chime();
    save();
    break;
  }
}
bool ownsTool(const Place &b) { return !b.tool.empty() && includes(purse.tools, b.tool); }
void buy(const Place &b) {
  if (ownsTool(b)) { toast(b.item + " is already in your satchel"); return; }
  if (purse.money < b.price) {
    toast("Earn coins on the swings or roundabout");
    tone(262);
    return;
  }
  if (b.tool.empty()) {
    if (purse.food[b.id] >= 99) { toast("Your basket is full"); return; }
    purse.food[b.id]++;
    toast(b.item + " packed for a picnic!");
  } else {
    purse.tools.push_back(b.tool);
    toast(b.item + " added to your satchel!");
  }
  purse.money -= b.price;
  chime();
  save();
}
void picnic() {
  if (purse.food.empty()) { toast("Pick up a snack on High Street"); return; }
  auto item = purse.food.begin();
  for (const Place &b : places) if (b.id == item->first) {
    toast("Yum! " + b.item + " at the park.");
    break;
  }
  if (!--item->second) purse.food.erase(item);
  lunchUntil = t + 2.2;
  chime(true);
  save();
}
void board(int seat) {
  hero.speed = 0;
  playtime = Playground{};
  playtime.seat = seat;
  toastUntil = 0;
  near.reset();
  chime();
}
void playgroundInput(int pressed) {
  Playground &p = playtime;
  if (pressed & 32) {
    p = Playground{};
    near = nearest();
    chime();
    return;
  }
  if (!(pressed & 16)) return;
  if (p.spinning()) {
    p.speed = min(5.4, p.speed + .83);
    tone(320 + p.speed*78, .11);
    return;
  }
  if (p.cooldown > 0 || p.beat() == p.lastBeat) return;
  p.cooldown = .37;
  p.flash = .36;
  if (!p.ready()) {
    p.message = "At the bottom!";
    tone(220,.1,.03);
    return;
  }
  p.lastBeat = p.beat();
  // Apply the impulse over several frames so an early kick never snaps the seat.
  p.lift = .24;
  p.message = p.height > .86 ? "Wheeee!" : "Nice kick!";
  tone(523 + p.height*380);
  if (++p.kicks % 4 == 0 && purse.money < 999) {
    purse.money++;
    p.message = "+1 coin!";
    p.flash = .8;
    chime(true);
    save();
  }
}
void playgroundStep(double dt) {
  Playground &p = playtime;
  p.cooldown = max(0, p.cooldown - dt);
  p.flash = max(0, p.flash - dt);
  if (p.spinning()) {
    p.speed *= exp(-.78*dt);
    if (p.speed < .01) p.speed = 0;
    p.phase += p.speed*dt;
    if (p.phase >= 2*TAU) {
      p.phase -= 2*TAU;
      if (purse.money < 999) {
        purse.money++;
        p.message = "+1 coin!";
        p.flash = .8;
        chime(true);
        save();
      }
    }
  } else {
    p.phase += dt*2.62;
    double boost = p.lift * ease(12,dt);
    p.height = min(.97, p.height * exp(-.19*dt) + boost);
    p.lift -= boost;
  }
}
void parkActors() {
  for (const Coin &c : coins) {
    if (dist(hero,c) > 16 || includes(purse.found,c.id)) continue;
    at(c.x, .84+.12*sin(t*3+c.x), c.z, t*2+c.x, [&] {
      tube("ffa310", 0, 0, 0, .61, .15, .61, 0, PI/2, 0, .41);
      for (int side : {-1,1}) {
        tube("ffe04a", 0, 0, side*.08, .46, .042, .46, 0, PI/2, 0, .55);
        box("fff6aa", 0, 0, side*.105, .092, .31, .036, 0,0,0,.7);
      }
    });
  }
  if (dist(hero, park) > 24) return;
  const Playground &p = playtime;
  for (int i=0; i<2; i++) {
    const Point seat = swingSeat(i);
    const bool on = p.seat == i;
    at(seat.x, 4.42, seat.z, 0, [&] {
      for (int s : {-1,1}) {
        double x = s*.85;
        rod(cream, {x,0,0}, {x,-3.56,0}, .078);
        tube(iron, x, -.15, 0, .148, .34, .148);
        tube(iron, x, -3.5, 0, .15, .28, .15);
      }
      soft(brass, 0,-3.6,0, 1.92,.16,.78);
      if (on) {
        Critter rider = hero;
        rider.x = rider.z = rider.yaw = 0;
        rider.step = p.phase;
        rider.lean = p.angle();
        at(0,-3.74,0,0,[&] { critter(rider,t,p.height>.45 ? "happy" : "","swing",1); });
      }
    }, on ? -p.angle() : 0);
  }
  const Point wheel = spinner();
  at(wheel.x,0,wheel.z,p.spinning() ? p.phase : 0,[&] {
    tube(iron,0,.17,0, .65,.34,.65);
    tube("da4032",0,.35,0, 3.71,.24,3.71);
    tube("ffbe27",0,.48,0, 3.33,.06,3.33);
    tube("ea5b36",0,.525,0, 2.54,.045,2.54);
    tube("087d99",0,1.08,0, .3,1.25,.3);
    ball(brass,0,1.75,0, .5,.45,.5);
    for (int k=0;k<4;k++) at(0,0,0,k*PI/2,[&] {
      rod("107c9b",{0,1.54,0},{0,1.54,1.46},.133,"tube");
      rod("107c9b",{0,1.54,1.46},{0,.5,1.46},.133,"tube");
      ball("52bbcd",0,1.54,1.46,.2,.2,.2);
      tube(cream,0,.6,1.46,.24,.17,.24);
    });
    if (p.spinning()) {
      Critter rider = hero;
      rider.x = rider.z = .78;
      rider.yaw = PI*.25;
      at(0,.53,0,0,[&]{ critter(rider,t,p.speed>2 ? "happy" : "","roundabout",1); });
    }
  });
}
static const Kept kept_park{purse,playtime,lunchUntil};
} }  // namespace bb
