// A distant landmark beyond the upstream bridge. These are real silhouettes
// in the town's depth and fog passes, without local shadows (effect 6).
#pragma once
#include "model.h"

namespace bb { namespace {
void ridgeMeshes() {
  // The two meshes meet on a scalloped snow line. Pinch and lean the crags
  // near the summit, leaving a broad skirt below the existing green hills.
  for (bool snow : {false, true}) {
    mesh(snow ? "snowcap" : "crag", [=](const Grid &grid) {
      grid(16, snow ? 2 : 3, [=](double u, double v) {
        double a = u * TAU, seam = .75 + .08*sin(5*a) + .045*cos(8*a);
        double h = snow ? mix(seam, 1, v) : seam*v;
        double r = .42 * pow(1-h, 1.22) * (1 + .14*sin(5*a) + .08*cos(8*a));
        double n = a - .43*cos(5*a);
        return Vertex{r*sin(a) + .09*h*h, h-.5, r*cos(a), .85*sin(n), .527, .85*cos(n)};
      });
    });
  }
}
void upstreamRidge() {
  auto peak = [](double x, double z, double w, double h, double turn, const char *rock) {
    for (bool cap : {false, true})
      part(cap ? "snowcap" : "crag", cap ? "ddd9f3" : rock, x, h*.5-2, z,
           w, h, w*.8, 0, 0, turn, 0, 6);
  };
  peak(-10, -74, 35, 20.1, 2.7, "635988");
  peak(  9, -75, 35, 20.4,  .2, "615884");
  peak( -4, -78, 45, 22.9,  .3, "392f58");
  peak(  6, -73, 33, 19.5, 2.5, "493e64");

}
} }
