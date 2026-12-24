// Shared by fixed room volumes, the original outdoor volume and the
// rolling cache. Trace in world coordinates, independent of atlas packing.
// A ray may enter the authored occupancy from an empty adjacent block.
static int traceProbe(const unsigned char *vox,int x,int y,int z,const float *light,
                      vector<HitGroup> &hits,F4 &ambient,bool valley=false) {
    static const auto dirs=[] {
      array<V,12> d;
      for(int i=0;i<12;i++) {
        float a=i*2.39996f,y=(i+.5f)/12.f,r=sqrtf(1-y*y);
        d[i]={cosf(a)*r,y,sinf(a)*r};
      }
      return d;
    }();
    V p={x+.5f,y+.5f,z+.5f},sky={};
    float open=0,lamp=0;
    int n=0;
    for(auto d:dirs) {
      float visible=1;
      for(int j=1;j<=9;j++) {
        V q=p+d*j;
        if(q.y>=16)break;
        int offset=townVoxel(int(floorf(q.x)),int(floorf(q.y)),int(floorf(q.z)),valley);
        if(offset<0)continue;
        auto tex=vox+offset;
        if(tex[3]<=25)continue;
        float alpha=tex[3]/255.f;
        V weight=V{float(tex[0]),float(tex[1]),float(tex[2])}*(alpha*visible/255.f);
        sky=sky+weight*.33f;
        V v=q-d*.75f;
        if(n%6==0)hits.emplace_back();
        int rgb=int(weight.x*255+.5f)*65536+int(weight.y*255+.5f)*256+int(weight.z*255+.5f);
        hits.back().ray[n%6]={v.x,v.y,v.z,float(rgb)};
        ++n;
        visible*=1-alpha;
        if(visible<.08f)break;
      }
      open+=visible;
    }
    for(int i=0;i<int(light[59]);++i) {
      auto l=light+64+4*i;
      V r=p-read3(l);
      lamp+=l[3]/light[57]*max(0.f,1.f/(1.f+r.dot(r)*.662f)-.045f);
    }
    sky=(sky+V{open,open,open})*(1.f/12);
    ambient={sky.x,sky.y,sky.z,lamp};
    return n;
}

// A bounded cache of world-space probe recipes. An 8x8 block holds sixteen
// heights. The radius of a ray is independent of the block and grid edges.
// The two spare rows/columns keep nearby results through a reversal.
struct ProbePages {
  static constexpr int Side=10, Rows=64;
  struct Cell {
    F4 ambient;
    uint16_t first;
    int16_t count=-1;
  };
  struct Block {
    int x=0,z=0;
    vector<Cell> cells;
    vector<HitGroup> hits;
    size_t bytes() const { return cells.size()*sizeof(Cell)+hits.size()*sizeof(HitGroup); }
  };
  array<Block,Side*Side> blocks;
  vector<unsigned char> voxels;
  vector<Probe> probes;
  vector<HitGroup> hits;
  unsigned generated=0;
  void init(const unsigned char *vox) {
    voxels.assign(vox,vox+3*townTileBytes);
  }
  static int block(int v) { return v>=0?v/8:-1-((-1-v)/8); }
  static unsigned bucket(int v) { return (v%Side+Side)%Side; }
  Block &get(int x,int z) {
    int bx=block(x),bz=block(z);
    Block &b=blocks[bucket(bz)*Side+bucket(bx)];
    if(b.cells.empty() || b.x!=bx || b.z!=bz) {
      if(!b.cells.empty()) streaming.lighting.drop(b.bytes());
      b.x=bx; b.z=bz;
      b.cells.assign(1024,Cell{});
      b.hits.clear();
      streaming.lighting.load(b.bytes());
    }
    return b;
  }
  void generate(Block &b,Cell &cell,int x,int y,int z,const float *light) {
    ++generated;
    cell.first=b.hits.size();
    traceProbe(voxels.data(),x,y,z,light,b.hits,cell.ambient,true);
    cell.count=b.hits.size()-cell.first;
    CHECK(cell.count<=8);
    auto &stats=streaming.lighting;
    stats.size+=cell.count*sizeof(HitGroup);
    stats.peak=max(stats.peak,stats.size);
  }
  // Gather only the dirty cells for this pass. A probe's hit groups must
  // fit on a single atlas row. Stop before the 16k-point VC4 draw limit.
  size_t gather(const vector<uint16_t> &points,size_t from,GridCentre centre,const float *light) {
    probes.clear(); hits.clear();
    int cursor=0;
    for(;from<points.size() && probes.size()<16000; ++from) {
      unsigned slot=points[from];
      int x=int(slot&63)-32+centre.x,z=int((slot>>6)&63)-32+centre.z,y=slot>>12;
      auto &b=get(x,z);
      Cell &c=b.cells[64*y+8*(z-8*b.z)+(x-8*b.x)];
      if(c.count<0)generate(b,c,x,y,z,light);
      if(cursor%256+c.count>256)cursor=(cursor+255)&~255;
      if(cursor+c.count>16000)break;
      probes.push_back({{float(slot&63),float(slot>>6),float(cursor%256),float((cursor/256)*16+c.count)},c.ambient});
      for(int j=0;j<c.count;j++,cursor++) {
        hits.push_back(b.hits[c.first+j]);
        hits.back().pos={(cursor%256+.5f)/128-1,(cursor/256+.5f)*2/Rows-1,0,0};
      }
    }
    return from;
  }
};
static ProbePages probePages;
static const Kept keptProbePages{probePages};
