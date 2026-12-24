// Store unclipped world bounds. Clip only when marking a specific view,
// including surfaces outside the grid which sample its clamped edge.
static float edgeGuard = 1.19f;
struct Footprint {
  int x0,x1,y0,y1,z0,z1;
  void set(V p,V e){
    x0=int(floorf(p.x+31.5f-e.x-edgeGuard));
    x1=int(ceilf(p.x+31.5f+e.x+edgeGuard));
    z0=int(floorf(p.z+31.5f-e.z-edgeGuard));
    z1=int(ceilf(p.z+31.5f+e.z+edgeGuard));
    y0=clamp(int(floorf(p.y-.5f-e.y-edgeGuard)),0,15);
    y1=clamp(int(ceilf(p.y-.5f+e.y+edgeGuard)),0,15);
  }
  void mark(uint64_t *mask,GridCentre c)const {
    int l=clamp(x0-c.x,0,63), r=clamp(x1-c.x,0,63);
    int top=clamp(z0-c.z,0,63), bottom=clamp(z1-c.z,0,63);
    uint64_t columns=(~0ULL<<l)&(~0ULL>>(63-r));
    for(int y=y0;y<=y1;y++)
      for(int z=top;z<=bottom;z++)mask[64*y+z]|=columns;
  }
};
