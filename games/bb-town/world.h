// The base tile stays first for the fixed-volume renderer and town.vox.
// The next two tiles cover the north valley and west end of High Street. Lookup
// uses the same world cell coordinates for occupancy writes and GI rays.
#pragma once
constexpr int townTileBytes = 64*16*64*4;
inline int townVoxel(int x,int y,int z,bool extended) {
  if(unsigned(y)>=16)return -1;
  int tile=0;
  if(extended && z < -32){tile=1;z+=64;}
  else if(extended && x < -32){tile=2;x+=64;}
  if(unsigned(x+32)>=64 || unsigned(z+32)>=64)return -1;
  return tile*townTileBytes+4*(x+32+y*64+(z+32)*1024);
}
constexpr double ascentStart=26, ascentLength=24, ascentRise=5.4;
inline double trailHeight(double z) {
  double t=(-z-ascentStart)/ascentLength;
  return t<=0 ? 0 : t>=1 ? ascentRise : t*ascentRise;
}
