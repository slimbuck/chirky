// Exercise the renderer's world cache, texel relocation, clipping, and
// cross-block lighting without a GL context.
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace std;
struct Kept { template<class... T> explicit Kept(T &...) {} };
using F4 = array<float,4>;
struct V {
  float x,y,z;
  V operator+(V a)const{return {x+a.x,y+a.y,z+a.z};}
  V operator-(V a)const{return {x-a.x,y-a.y,z-a.z};}
  V operator*(float k)const{return {x*k,y*k,z*k};}
  float dot(V a)const{return x*a.x+y*a.y+z*a.z;}
};
V read3(const float *p){return {p[0],p[1],p[2]};}
struct Probe { F4 pos, base; };
struct HitGroup { F4 pos, ray[6]; };
#define CHECK(ok) assert(ok)
#include "../../games/bb-town/engine/stream.h"
#include "../../games/bb-town/engine/footprint.h"
#include "../../games/bb-town/engine/probe-pages.h"

int main() {
  for (int dx : {-128,-63,-4,0,4,63,64})
    for (int dz : {-64,-63,-4,0,4,63,180}) {
      uint64_t bits[1024], before[1024];
      for(int i=0;i<1024;i++)bits[i]=before[i]=(i+1)*0x9e3779b97f4a7c15ULL;
      shiftValidity(bits,dx,dz);
      for(int row=0;row<1024;row++)for(int x=0;x<64;x++){
        bool valid=unsigned(x+dx)<64 && unsigned(row%64+dz)<64 &&
                   (before[row+dz]>>(x+dx)&1);
        assert((bits[row]>>x&1)==valid);
      }
    }
  // A move back and forth while the sun changes must still retint
  // each overlapping world row exactly once, even on a sustained turn.
  for(bool busy : {false,true}) {
    ProbeRefresh stripes;
    stripes.begin();
    int touched[16][32]{};
    for(int i=0;i<24;i++) {
      int centreZ=(i%5-2)*4;
      uint64_t valid[1024];
      fill_n(valid,1024,~0ULL);
      stripes.advance(valid,centreZ,busy);
      for(int y=0;y<16;++y)for(int z=0;z<32;++z)
        if(!valid[64*y+16+z-centreZ])++touched[y][z];
    }
    for(auto &layer:touched)for(int count:layer)assert(count==1);
  }
  // The original tile has its old layout. Adjacent west and north
  // tiles never alias it or one another, including on negative edges.
  assert(townVoxel(-32,0,-32,true)==0);
  assert(townVoxel(31,15,31,true)==townTileBytes-4);
  assert(townVoxel(-32,0,-96,true)==townTileBytes);
  assert(townVoxel(-96,0,-32,true)==2*townTileBytes);
  assert(townVoxel(-33,0,-33,true)==-1 && townVoxel(0,0,-33,false)==-1);
  assert(trailHeight(-26)==0 && trailHeight(-38)==ascentRise/2 && trailHeight(-50)==ascentRise);
  float view[384]{};
  view[380]=-25;view[382]=9;
  selectionGrid.select(view,true,false,true);
  assert(selectionGrid.plan.visible.x==-24 && selectionGrid.plan.visible.z==8);
  view[380]=90;
  selectionGrid.select(view,false,false,true);
  assert(selectionGrid.plan.visible.x==92);
  selectionGrid.select(view,true,true,false);
  assert(selectionGrid.plan.visible.x==0 && !selectionGrid.plan.stage);
  Footprint f;
  f.set({-36,.5f,64},{0,0,0});
  uint64_t rows[1024]{};
  f.mark(rows,{});
  assert(rows[63]==1);
  f.mark(rows,{-36,64});
  assert(rows[31] & (1ULL<<31));

  vector<unsigned char> vox(3*townTileBytes);
  // Wall on the edge of the authored volume. Even probes on its far
  // side see it when their rays enter the adjacent block.
  for(int z=0;z<64;z++)for(int y=0;y<16;y++) {
    int i=4*(64*y+1024*z);
    vox[i]=vox[i+3]=255;
  }
  probePages.init(vox.data());
  vector<uint16_t> cell{32*64+31};
  probePages.gather(cell,0,{-32,0},view);
  assert(!probePages.hits.empty());
  auto first=probePages.probes[0].base;
  assert(first[0]>first[1]);
  cell[0]-=4;
  probePages.gather(cell,0,{-28,0},view);
  assert(probePages.generated==1 && probePages.probes[0].base==first);
  probePages.gather(cell,0,{52,0},view);
  assert(probePages.generated==2 && probePages.hits.empty());
  probePages.gather(cell,0,{-28,0},view);
  assert(probePages.generated==3 && probePages.probes[0].base==first);

  // With no walls in range, the sky coefficient is exactly one.
  // Lamp attenuation is measured from the world cell centre. Shifting
  // the atlas in both axes must not move the lamp or retrace this cell.
  view[57]=.5f;view[59]=1;
  view[64]=.5f;view[65]=.5f;view[66]=.5f;view[67]=1;
  cell[0]=32*64+32;
  probePages.gather(cell,0,{},view);
  F4 sky=probePages.probes[0].base;
  assert(sky[0]==1 && sky[1]==1 && sky[2]==1 && fabsf(sky[3]-1.91f)<1.e-5f);
  auto traced=probePages.generated;
  cell[0]=24*64+36;
  probePages.gather(cell,0,{-4,8},view);
  assert(probePages.probes[0].base==sky && probePages.generated==traced);

  // From the old tile a ray crosses into each extension. The same
  // volume in a room or the original town has open sky in that direction.
  vector<unsigned char> enlarged(3*townTileBytes);
  for(int y=0;y<16;y++)for(int i=-32;i<32;i++) {
    int a=townVoxel(-33,y,i,true),b=townVoxel(i,y,-33,true);
    enlarged[a]=enlarged[a+3]=enlarged[b+2]=enlarged[b+3]=255;
  }
  vector<HitGroup> bounce;
  F4 coeff;
  assert(!traceProbe(enlarged.data(),-32,0,0,view,bounce,coeff));
  assert(traceProbe(enlarged.data(),-32,0,0,view,bounce,coeff,true)>0);
  assert(coeff[0]>coeff[2]);
  assert(traceProbe(enlarged.data(),0,0,-32,view,bounce,coeff,true)>0);
  assert(coeff[2]>coeff[0]);

  vector<uint16_t> all;
  for(unsigned i=0;i<65536;i++)all.push_back(i);
  size_t next=0;
  while(next<all.size()) {
    size_t start=next;
    next=probePages.gather(all,start,{},view);
    assert(next>start && next-start<=16000 && probePages.hits.size()<=16000);
    for(auto &p:probePages.probes) {
      assert(p.pos[0]+64*p.pos[1]==start++);
      assert(p.pos[2]+int(p.pos[3])%16<=256);
      assert(p.pos[3]<16*ProbePages::Rows);
    }
    assert(start==next);
  }
  Page page;
  for(int i=0;i<119;i++)assert(!page.expire(false,50));
  assert(!page.expire(true,50));
  for(int i=0;i<119;i++)assert(!page.expire(false,50));
  assert(page.expire(false,50));
}
