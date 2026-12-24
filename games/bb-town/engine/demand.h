// Probe validity is independent of the residency of the source buffers.
// Each [y,z] row of the 64 x 16 x 64 volume has a 64-bit validity mask.
// Only cells near a visible surface are lit, and a periodic refresh is
// staged for fixed grids or spread over world-space stripes outdoors.
struct ProbeCache {
  bool pinned=false, ready=false;
  Target saved;
  // Only the GL worker touches these snapshots. A refresh keeps its
  // complete sunDepth and uniforms until every newly exposed cell is lit.
  bool pending=false;
  Target staging;
  GridCentre centre;
  GLuint scroll=0;
  ProbeRefresh stripes;
  float light[384]{};
  unsigned offset[65537]{};
  uint64_t valid[1024]{},visible[1024]{},guarded[1024]{};
  vector<uint16_t> lo,hi,points;
  GLuint indices[3]{};
  void init(const vector<HitGroup>& hits){
    // Hit groups are drawn through two banks of 16-bit indices.
    CHECK(hits.size()<131072);
    if(!indices[0]){
      saved.create(shadowSize,shadowSize,true);
      glGenBuffers(3,indices);
    }
    memset(offset,0,sizeof offset);
    for(auto &h:hits) ++offset[1+int(h.pos[0])+256*int(h.pos[1])];
    for(int i=1;i<=65536;i++)offset[i]+=offset[i-1];
  }
  // Another scene's volume: nothing lit so far is of any use.
  void forget(){
    ready=pending=false;
    memset(valid,0,sizeof valid);
  }
  void beforeSun(){
    // A refresh draws a complete shadow map into the current target. Keep
    // it untouched when visibility-only shadows resume on the next frame.
    if(pinned){swap(saved,sunDepth);pinned=false;}
  }
  // Intersect the current camera pyramid with every probe row. Expand the
  // planes by the support of a one-cell box (trilinear taps) plus the
  // 0.74 normal displacement and reconstruction error. Boundary cells
  // extend outwards because the volume is clamped on all three axes.
  bool select(float margin,bool collect,bool shell=true,bool firstHalf=false) {
    float plane[6][4];
    for(int k=0;k<6;k++){
      auto a=plane[k];
      for(int j=0;j<4;j++)
        a[j]=(k==5?0.f:u[4*j+3])+(k%2?1:-1)*u[4*j+k/2];
      V n=read3(a);
      a[3]+=a[0]*centre.x+a[2]*centre.z;
      a[3]+=1.04f*(fabsf(n.x)+fabsf(n.y)+fabsf(n.z))+
              (.82f+margin)*sqrtf(n.dot(n));
    }
    for(int row=0;row<1024;row++){
      if(firstHalf && (row & 1))continue;
      uint64_t candidates=collect && shell?guarded[row]:visible[row];
      if(!(candidates&~valid[row]))continue;
      int y=row>>6,z=row&63;
      float l=-160,r=160;
      for(const auto &a:plane){
        // Maximise over the unbounded part of a clamped cell.
        if((y==0 && a[1]<0)||(y==15 && a[1]>0)||
           (z==0 && a[2]<0)||(z==63 && a[2]>0))continue;
        float d=a[3]+a[1]*(y+.5f)+a[2]*(z-31.5f);
        if(a[0]>0)l=max(l,-d/a[0]);
        else if(a[0]<0)r=min(r,-d/a[0]);
        else if(d<0){l=1;r=0;}
        if(l>r)break;
      }
      if(l>r)continue;
      int left=clamp(int(ceilf(l+31.5f)),0,63);
      int right=clamp(int(floorf(r+31.5f)),0,63);
      uint64_t mask=(~0ULL<<left)&(~0ULL>>(63-right))&~valid[row];
      mask&=candidates;
      if(!mask)continue;
      if(!collect)return true;
      valid[row]|=mask;
      while(mask){
        int i=row*64+__builtin_ctzll(mask);mask&=mask-1;
        points.push_back(i);
        if (!volumeNow) continue;
        for(unsigned j=offset[i];j<offset[i+1];j++)
          (j<65536?lo:hi).push_back(uint16_t(j));
      }
    }
    return collect && !points.empty();
  }
  enum Batch { Extend, Immediate, Begin, Finish, Roll };
  void move(GridCentre to) {
    int dx=to.x-centre.x,dz=to.z-centre.z;
    shiftValidity(valid,dx,dz);
    centre=to;
    if(abs(dx)>=64 || abs(dz)>=64)return;
    glDisable(GL_DEPTH_TEST);
    staging.target();
    glUseProgram(scroll);
    rad.use(scroll,0,"source");
    glUniform2f(glGetUniformLocation(scroll,"delta"),dx,dz);
    full();
    swap(rad,staging);
  }
  void rolling(bool refresh, bool busy) {
    if(refresh) {
      // Capture the full shadow once. Only old radiance is allowed to
      // lag. Empty cells in this view must be filled before publication.
      pinned=true;
      memcpy(light,u,sizeof light);
      stripes.begin();
    }
    if(centre!=drawGrid.visible)move(drawGrid.visible);
    if(!refresh)stripes.advance(valid,centre.z,busy);
  }
  bool schedule(Batch batch){
    if (batch==Roll) {
      if(!select(0,false))return false;
      points.clear();
      return select(.85f,true,false);
    }
    bool refresh=batch!=Extend;
    if(refresh){
      if(batch!=Finish){
        centre=drawGrid.visible;
        stripes={};
        memset(valid,0,sizeof valid);
        memcpy(light,u,sizeof light);
      }
      pinned=batch!=Finish;
      ready=true;
    } else CHECK(ready, false);
    // Allocate a guard band on demand. Every changed view is checked
    // against the actual mask, including cuts and teleports.
    if(!refresh && !select(0,false))return false;
    points.clear();lo.clear();hi.clear();
    if(refresh){
      // Alternate rows in each height layer to balance work. Finish
      // checks the actual new footprint, even cells in the first parity.
      select(0,true,false,batch==Begin);
    }else{
      // Prefetch a one-cell shell for wind, moving actors and camera
      // travel. New cutaway surfaces are checked even at a fixed eye.
      for(int y=0;y<16;y++)for(int z=0;z<64;z++){
        uint64_t m=0;
        for(int j=max(0,y-1);j<=min(15,y+1);j++)
          for(int k=max(0,z-1);k<=min(63,z+1);k++)m|=visible[64*j+k];
        guarded[y*64+z]=m|(m<<1)|(m>>1);
      }
      select(1.15f,true);
    }
    return true;
  }
  void draw(int slot,const vector<uint16_t>& list){
    if(list.empty())return;
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,indices[slot]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,list.size()*2,list.data(),GL_STREAM_DRAW);
    for(unsigned j=0;j<list.size();j+=16000)
      glDrawElements(GL_POINTS,min(16000u,unsigned(list.size())-j),GL_UNSIGNED_SHORT,
                     (void*)(uintptr_t)(2*j));
  }
};
static ProbeCache demand;
static const Kept keptDemand{demand};
