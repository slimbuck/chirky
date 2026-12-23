// Painted shop signs and window displays are built once with the town.
// Letters use joined vertical strokes so they cast shadows and turn with the shop.
#pragma once
#include "model.h"

namespace bb { namespace {
void lettering(const Text &word, double width) {
  static const unsigned char capitals[][5] = {
    {126,9,9,9,126}, {127,73,73,73,54}, {62,65,65,65,34}, {127,65,65,34,28},
    {127,73,73,73,65}, {127,9,9,9,1}, {62,65,73,73,122}, {127,8,8,8,127},
    {65,65,127,65,65}, {32,64,65,63,1}, {127,8,20,34,65}, {127,64,64,64,64},
    {127,2,12,2,127}, {127,4,8,16,127}, {62,65,65,65,62}, {127,9,9,9,6},
    {62,65,81,33,94}, {127,9,25,41,70}, {38,73,73,73,50}, {1,1,127,1,1},
    {63,64,64,64,63}, {31,32,64,32,31}, {127,32,24,32,127}, {99,20,8,20,99},
    {3,4,120,4,3}, {97,81,73,69,67}
  };
  double unit = min(.118, width / (word.size() * 6 - 1));
  double x = (1. - word.size() * 3) * unit;
  for (char letter : word) {
    for (int bits : capitals[letter - 'A']) {
      for (int row = 0; row < 7;) {
        if (!(bits & (1 << row))) { row++; continue; }
        int first = row++;
        while (bits & (1 << row)) row++;
        box(milk, x, (7 - first - row) * .054, 0, unit * 1.05, (row - first) * .109, .055, 0, 0, 0, .55);
      }
      x += unit;
    }
    x += unit;
  }
}
// Painted canvas shared by the shop windows and the studio easel.
void landscape() {
  soft("ac623b", 0, 0, 0, 1.18, .99, .09);
  box(cream, 0, 0, .05, 1.11, .92, .05);
  box("56b9df", 0, 0, .08, 1, .82, .02);
  tube("ffe351", .22, .18, .095, .27, .025, .27, 0, PI/2);
  puff(milk, -.23, .17, .097, .37, .105, .031);
  puff("309574", -.15, -.20, .105, .7, .405, .04, -.18);
  puff("a4cd43", .15, -.24, .131, .7, .31, .035, .21);
  box("a4cd43", 0, -.365, .15, 1, .09, .025);
}
void easel() {
  block(2.87, .137, 2.186, 2.186);
  at(2.87, 0, .137, -.27, [&] {
    for (int s : {-1,1}) rod(wood, {s*.8,.04,.12}, {s*.12,2.8,-.11}, .14);
    rod(wood, {0,.04,-.89}, {0,2.75,-.11}, .13);
    soft(wood, 0, 1, .19, 2.23, .15, .48);
    soft(wood, 0, 2.78, -.05, .175, .89, .15);
    at(0, 1.91, .12, 0, landscape, -.08, 0, 1.72);
    soft(wood, 0, 2.79, .1, .45, .13, .25);
  });
}
void quaver(const Colour &c) {
  puff(c, -.08, -.2, 0, .33, .23, .08, .39);
  box(c, .031, .06, 0, .085, .53, .065);
  puff(c, .116, .214, 0, .292, .12, .06, -.73);
}
// Four strings, two pairs of pegs. The same instrument sits on the counter.
void ukulele(const Colour &finish) {
  for (int i : {0,1}) {
    const double w = i ? .7 : .93, y = i ? .86 : .42;
    puff("783931", 0, y, 0, w, w*.91, .34);
    puff(cream, 0, y, .077, w*.98, w*.89, .235);
    puff(finish, 0, y, .118, w*.91, w*.82, .206);
  }
  soft(wood, 0, 1.46, 0, .201, 1.15, .156);
  box("4c2926", 0, 1.405, .133, .19, .907, .094);
  for (int i=0;i<5;i++) box(brass, 0, 1.16+i*.141, .182, .185, .027, .016);
  soft(wood, 0, 1.978, .04, .275, .407, .168);
  for (int k : {-1,1}) for (double h : {1.9,2.055})
    ball(brass, k*.151, h, .044, .132, .092, .094);
  tube(cream, 0, .725, .208, .38, .052, .38, 0, PI/2);
  tube("3a2025", 0, .725, .239, .297, .028, .297, 0, PI/2);
  soft("602f26", 0, .335, .22, .432, .109, .078);
  for (int i : {-3,-1,1,3}) rod(cream, {i*.025,.34,.266}, {i*.021,1.86,.187}, .012);
}
void drum(const Colour &shell) {
  tube(shell, 0, .31, 0, .84, .57, .84);
  for (double y : {.055,.56}) tube(brass, 0, y, 0, .93, .093, .93);
  tube(cream, 0, .608, 0, .88, .032, .88);
  for (int s : {-1,1}) {
    rod(milk, {s*.193,.11,.388}, {0,.52,.422}, .042);
    rod(milk, {s*.193,.11,.388}, {s*.373,.52,.211}, .042);
    rod(wood, {s*.36,.635,.17}, {-s*.29,.69,-.23}, .047);
    bud(wood, -s*.29, .69, -.23, .081, .084, .081);
  }
}
void uprightPiano() {
  block(2.87, .137, 2.4, 1.96);
  at(2.87, 0, .137, -.29, [&] {
    const Colour walnut = "6c3433", cherry = "984438";
    soft(walnut, 0, 1.17, -.31, 2.44, 2.34, .77);
    soft(cherry, 0, .57, .045, 2.18, .91, .107);
    soft(cherry, 0, 1.91, .065, 2.25, .72, .096);
    soft(walnut, 0, 2.36, -.31, 2.56, .14, .895);
    soft(cherry, 0, 1.1, .367, 2.46, .214, .89);
    for (int s : {-1,1}) {
      soft(walnut, s*1.128, .604, .641, .145, 1.21, .163);
      soft(walnut, s*1.135, 1.294, .446, .171, .277, .81);
      soft(brass, s*.15, .117, .255, .14, .089, .4);
    }
    for (int j=0;j<14;j++) {
      soft(milk, (j-6.5)*.146, 1.231, .46, .138, .144, .727);
      if (j%7 != 2 && j%7 != 6) box(ink, (j-6)*.146, 1.348, .31, .092, .116, .434);
    }
    soft(wood, 0, 1.57, .172, 1.39, .08, .244);
    for (int s : {-1,1}) {
      box(cream, s*.302, 1.94, .18, .595, .65, .052);
      at(s*.302, 1.94, .214, 0, [&] { quaver(ink); }, 0, 0, .73);
    }
  });
}
void produce(const Text &theme, int i) {
  if (theme == "greens") {
    if (i % 2) {
      for (int k = -1; k <= 1; k++) {
        part("cone", "fc781f", k*.15, .24, 0, .21, .55, .22, PI + k*.2);
        bud(leaf, k*.19, .54, 0, .15, .24, .13, -k*.25);
      }
    } else {
      ball("9ece3e", 0, .25, 0, .52, .51, .5);
      for (int s : {-1,1}) bud("5eab37", s*.16, .2, .13, .25, .42, .28, -s*.37);
    }
  } else if (theme == "art") {
    const Colour paints[] = {"ed4263", "286be7", "ffb91f", "14bd94"};
    const Colour tint = paints[i%4];
    tube(tint, 0, .255, 0, .51, .46, .51);
    for (double h : {.045,.48}) tube(cream, 0, h, 0, .55, .072, .55);
    tube(tint, 0, .517, 0, .45, .022, .45);
    bud(tint, -.09, .415, .253, .12, .23, .068);
    if (i%2) for (int k=-1;k<=1;k++) {
      rod(wood, {k*.065,.5,0}, {k*.24,.955,0}, .058, "tube");
      bud(paints[k+1], k*.256, 1.01, 0, .116, .23, .12, -k*.35);
    }
  } else if (theme == "books") {
    for (int j = -1; j <= 1; j++)
      soft(j == 0 ? brass : j > 0 ? rose : iron, j*.17, .28, 0, .155, .55 + j*.09, .35);
  } else {
    puff("ce7026", 0, .205, 0, .66, .41, .48);
    for (int j = -1; j <= 1; j++) bud("ffcc74", j*.145, .355, .1, .077, .092, .28, -.27, .39);
  }
}
void shopfront(const Place &b) {
  const Colour trim = b.trim, fascia = b.roof;
  groupObject(b.x, b.z, 4.7, 6.2, 7.35, [&] {
    block(b.x, b.z, 4.7, 5.88, 0, 7, b.wall);
    at(b.x, 0, b.z, b.dir < 0 ? PI : 0, [&] {
      box(b.wall, 0, 3.42, 0, 4.7, 6.84, 5.86);
      soft(cream, 0, 6.86, 0, 4.69, .21, 6.1);
      box(b.wall, 0, 7.06, 2.77, 2.45, .42, .39);
      soft(cream, 0, 7.29, 2.77, 2.62, .16, .53);
      for (int s : {-1,1}) {
        box(cream, s*2.23, 3.44, 2.96, .22, 6.87, .22);
        at(s*1.08, 0, 2.95, 0, [&] {
          windowPane(0, 5.69, trim, .77);
          soft(fascia, 0, 4.94, .31, 1.47, .26, .39);
          for (int k = -2; k <= 2; k++) {
            bud(leaf, k*.26, 5.12, .36, .39, .34, .35);
            bud(k%2 ? rose : brass, k*.26, 5.22, .5, .16, .17, .15);
          }
        });
      }
      at(0, 0, 2.94, 0, [&] {
        box(fascia, 0, 2.28, .06, 4.42, 4.56, .17);
        for (double y : {3.51,4.58}) soft(cream, 0, y, .19, 4.65, .11, .32);
        at(0, 4.05, .2, 0, [&] { lettering(b.sign, b.theme == "music" ? 2.96 : 4.03); });
        if (b.theme == "music") for (int s : {-1,1})
          at(s*1.85, 4.05, .21, 0, [&] { quaver("ffdf55"); }, 0, -.13, .93);
        // A central glazed door keeps the entrance aligned with the map pin.
        soft(cream, 0, 1.56, .18, 1.48, 3.12, .14);
        soft(trim, 0, 1.5, .27, 1.28, 2.94, .11);
        box("29495c", 0, 1.97, .34, 1.03, 1.69, .04);
        for (int s : {-1,1}) {
          box(fascia, s*.28, .57, .34, .45, .68, .05);
          box("254755", s*1.46, 1.82, .18, 1.31, 2.35, .08);
          box("ffb54f", s*1.46, 1.82, .23, 1.29, 2.32, .025, 0, 0, 0, 2.6, 5);
          soft(cream, s*1.46, .63, .42, 1.44, .15, .81);
          if (b.theme == "music") {
            at(s*1.46, .72, .46, 0, [&] { ukulele(s < 0 ? "ffac2f" : "e94e44"); }, 0, s*.135, .964);
          } else if (b.theme == "bike") {
            ring(ink, s*1.46, 1.69, .49, 1.16);
            for (int k=0;k<4;k++) box(cream, s*1.46, 1.69, .49, .048, 1.08, .05, k*PI/4);
          } else {
            for (int j = 0; j < 2; j++) {
              double y = .73 + .88*j;
              if (j) box(wood, s*1.46, y-.05, .42, 1.33, .09, .54);
              if (j && b.theme == "art") {
                at(s*1.46, y+.51, .47, 0, landscape, 0, s*.06);
              } else for (int k : {-1,1}) {
                const int sample = b.theme == "art" ? s + 1 + (k > 0) : j + s + 1;
                at(s*1.46 + k*.32, y, .49, 0, [&] { produce(b.theme, sample); }, 0, 0, .92);
              }
            }
          }
        }
        box(trim, 0, 1.97, .38, .07, 1.74, .05);
        box(trim, 0, 1.97, .38, 1.08, .07, .05);
        ball(brass, .49, 1, .41, .16, .17, .17);
        soft("f3d1a2", 0, .09, .37, 1.6, .18, .73);
        for (int j = -5; j <= 5; j++) {
          const Colour stripe = j%2 ? trim : cream;
          soft(stripe, .416*j, 3.26, .65, .42, .125, 1.15, 0, .36);
          puff(stripe, .416*j, 2.99, 1.16, .425, .34, .116);
        }
        if (b.theme == "greens") for (int s : {-1,1}) {
          soft(wood, s*1.58, .27, 1.04, 1.24, .53, .75);
          for (int j=0;j<3;j++) box("e29c50", s*1.58, .11+j*.17, 1.43, 1.25, .13, .04);
          for (int j=-1;j<=1;j++) at(s*1.58+j*.37, .48, 1.06, 0, [&] { produce(b.theme, s>0); }, 0, 0, .85);
          block(b.x + s*1.58, b.z + b.dir*4, 1.24, .77);
        }
      });
    });
    world->lights.push_back({b.x, 3.12, b.z + b.dir*4.14, 4.5});
  }, b.id);
  for (int i=0;i<4;i++) for (int k=-2;k<=2;k++)
    box((i+k)%2 ? "efc495" : "f7d3a7", b.x+k*.94, .03, b.z+b.dir*(3.42+i*.94), .925, .082, .925);
}

// A till, sample tray and bagging counter on the left of the entrance mat.
void shopCounter(const Place &b) {
  block(-2.64, .45, 3.08, 1.19);
  at(-2.64, 0, .45, 0, [&] {
    soft(b.roof, 0, .55, 0, 3.04, 1.1, 1.14);
    soft(wood, 0, .11, 0, 3.18, .22, 1.23);
    for (int i=-4; i<=4; i++) box(i%2 ? Colour(b.trim) : cream, i*.316, .62, .59, .31, .75, .06);
    soft("e3a263", 0, 1.13, 0, 3.26, .18, 1.34);
    soft(cream, -.54, 1.27, 0, 1.82, .12, .89);
    if (b.theme == "music") {
      at(-.96, 1.33, 0, 0, [&] { ukulele("ffac2f"); }, 0, -.24, .73);
      at(-.03, 1.33, 0, 0, [&] { drum("eb5841"); }, 0, 0, .78);
    } else for (int i=0; i<3; i++) at(-1.09+i*.56, 1.33, 0, 0, [&] { produce(b.theme,i); }, 0, 0, .78);
    soft(iron, .93, 1.37, 0, .94, .31, .82);
    soft("32938a", .93, 1.69, -.15, .82, .5, .46);
    box(ink, .93, 1.76, .09, .65, .24, .05);
    for (int j=-1; j<=1; j++) for (int k=0; k<2; k++)
      soft(k ? cream : brass, .93+j*.205, 1.55, .165+k*.144, .16, .11, .122);
    ball(brass,.93,1.38,.425,.11,.11,.09);
  });
}
void parkGrounds() {
  const double x = park.x, z = park.z;
  // Leave a gap in the fence opposite the zebra crossing.
  for (int s : {-1,1}) {
    fence(x + s*3.93, z-4, 12);
    fence(x + s*6.39, z, 18, PI/2);
    fence(x + s*3.18, z+4.1, 15);
    floral(x+s*2, 0, z-4.36, 15);
    for (int j = -1; j<=1; j++) floral(x+s*5.85, 0, z+j*2.72, 9);
  }
  lamp(x-1.42, z-4.13);
  lamp(x+5.84, z+1.83);
  for (int j=-4;j<=4;j++) box(cream, x, .06, 10+j*.505, 2.14, .025, .276);
  for (int j=0;j<6;j++) soft("f2cf98", x, .013, z-4+j*.63, 1.71, .045, .62);
  const Point p = blanket();
  for (int i=-3;i<=3;i++) for (int j=-2;j<=2;j++)
    box((i+j)%2 ? "f15c50" : cream, p.x+i*.4, .033, p.z+j*.38, .4, .04, .38);
  soft("bf773b", p.x+.84, .28, p.z+.42, .73, .45, .54);
  ring(wood, p.x+.84, .49, p.z+.42, .56, .64);
  const Point wheel = spinner();
  tube("e8b875", wheel.x, .012, z, 4.94, .047, 4.94);
  block(wheel.x, z, 3.56, 3.56);
  const double centre = (swingSeat(0).x + swingSeat(1).x)/2;
  soft("e8b875", centre, .013, z, 5.4, .051, 4.39);
  block(centre, z, 4.95, 1.44);
  for (int s : {-1,1}) {
    const double u = centre+s*2.34;
    for (int k : {-1,1}) {
      rod("1b9285", {u,.08,z+k*1.47}, {u,4.45,z}, .22, "tube");
      tube(brass, u, .14, z+k*1.47, .33, .27, .33);
      block(u, z+k*1.37, .31, .56);
    }
    rod(iron, {u,1.48,z-.99}, {u,1.48,z+.99}, .12);
    ball(brass, u, 4.42, z, .42, .42, .42);
  }
  rod("20887f", {centre-2.66,4.42,z}, {centre+2.66,4.42,z}, .27, "tube");
}
} }  // namespace bb
