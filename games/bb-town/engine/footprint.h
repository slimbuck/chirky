// Bit address = x + 64*z + 4096*y in the radiance texture. The camera
// stores a single depth, so the reconstructed point may be displaced
// from an edge sample by up to a pixel: 105 * 2*tan(.324)/H, which is under
// .32 for a picture 222 rows high or more. edgeGuard is the normal offset
// plus that, and grows by the excess for a shorter picture (frame.h).
static float edgeGuard = 1.19f;
struct Footprint {
  uint64_t columns;
  int y0,y1,z0,z1;
  void set(V p,V e){
    auto bounds=[](float x,float r,int end,int &a,int &b){
      a=clamp(int(floorf(x-r-edgeGuard)),0,end);
      b=clamp(int(ceilf(x+r+edgeGuard)),0,end);
    };
    int x0,x1;
    bounds(p.x+31.5f,e.x,63,x0,x1);
    bounds(p.y-.5f,e.y,15,y0,y1);
    bounds(p.z+31.5f,e.z,63,z0,z1);
    columns=(~0ULL<<x0)&(~0ULL>>(63-x1));
  }
  void mark(uint64_t *mask)const {
    for(int y=y0;y<=y1;y++)
      for(int z=z0;z<=z1;z++)mask[64*y+z]|=columns;
  }
};
