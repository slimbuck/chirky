// A cell holds the union of the original object clip boxes, including
// displacement from wind. A cell miss skips all its per-part plane tests.
// Membership is indirect so ties at the same depth keep authored order.
struct Cell {
  V low={1e9f,1e9f,1e9f},high={-1e9f,-1e9f,-1e9f};
  bool camera,shadow;
  void add(const Object &o){
    float scale=(o.fx>=7||o.fx<0)?.75f:.501f;
    auto axis=[&](int k, float &lo,float &hi,float wind){
      float e=scale*(fabsf(o.m[k])+fabsf(o.m[k+4])+fabsf(o.m[k+8]))+
              wind*fabsf(o.wind)+.05f;
      lo=min(lo,o.m[k+12]-e);
      hi=max(hi,o.m[k+12]+e);
    };
    axis(0,low.x,high.x,1.7f);
    axis(1,low.y,high.y,0.f);
    axis(2,low.z,high.z,.51f);
  }
  bool intersects(const Clip &clip) const {
    for(auto &p:clip.planes){
      float upper=p[0]*(p[0]>0?high.x:low.x)+p[1]*(p[1]>0?high.y:low.y)+
                  p[2]*(p[2]>0?high.z:low.z)+p[3];
      if(upper<-.001f)return false;
    }
    return true;
  }
};
