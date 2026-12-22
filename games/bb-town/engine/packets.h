// Cache conservative face lists for a ball around the eye or the light
// direction. Each segment has two LODs. Vertices stay in their original
// chunk VBO. Only the ordered ranges for visible segments are concatenated.
struct FacePacket {
  V center{};
  float radius=0;
  unsigned start=~0u;
  struct Test {unsigned prefix,offset;};
  vector<Test> edges;
  vector<uint16_t> indices;
  bool contains(unsigned first,V v)const{
    V d=v-center;
    return start==first && d.dot(d)<=radius*radius;
  }
};
