// The interface: textured quads from one atlas, blended over the finished
// picture at the end of the output job. Layout, text and state all live in
// the scene script; this only draws what it is handed each frame.
//
// A quad is ten int16: x, y, w, h on screen (pixels, origin top left),
// u, v, uw, vh in the atlas (texels; negative sizes mirror), then the tint
// as two little-endian byte pairs, red|green and blue|alpha.
struct Overlay {
  enum { Limit = 2048, Words = 10 };
  struct Vertex { int16_t x, y, u, v; unsigned char rgba[4]; };
  GLuint program = 0, texture = 0, vbo = 0, ibo = 0;
  Storage storage;
  int width = 0, height = 0;
  vector<unsigned char> atlas;
  // The script fills "next" before paint(). paint() hands it to the frame
  // being queued, so each of two frames in flight keeps its own list.
  vector<int16_t> next, frame;
  // The button caps travel with the quads (three int16 each, seam.h); the
  // console draws them. "capsShown" belongs to the picture drawn last.
  vector<int16_t> capsNext, capsFrame, capsShown;
  vector<Vertex> vertices;
  void init() {
    if (atlas.empty()) return;
    // Later setup code continues with whatever was bound before.
    GLint oldTexture = 0, oldUnit = 0, oldArray = 0, oldElements = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oldUnit);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldArray);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &oldElements);
    linkName = "ui";
    // string(): two bare literals would select POSIX link(2).
    program = link(string(R"(
attribute vec4 a0;
attribute vec4 a1;
uniform vec4 scale;
uniform vec2 shift;
varying vec2 uv;
varying vec4 colour;
void main(){
 uv=a0.zw*scale.zw;
 colour=a1;
 // Pixels from the picture's top left corner, to the output's clip space.
 gl_Position=vec4(a0.xy*scale.xy+shift,0.,1.);
}
)"), R"(
precision mediump float;
uniform sampler2D atlas;
varying vec2 uv;
varying vec4 colour;
void main(){gl_FragColor=texture2D(atlas,uv)*colour;}
)");
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "atlas"), 0);
    glGenTextures(1, &texture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    for (GLenum name : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, name, GL_NEAREST);
    for (GLenum name : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, name, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.data());
    vector<uint16_t> order;
    for (int i = 0; i < Limit; i++)
      for (int k : {0, 1, 2, 2, 1, 3}) order.push_back(i * 4 + k);
    ibo = buffer(GL_ELEMENT_ARRAY_BUFFER, order.data(), order.size() * 2);
    glGenBuffers(1, &vbo);
    glBindTexture(GL_TEXTURE_2D, oldTexture);
    glActiveTexture(oldUnit);
    glBindBuffer(GL_ARRAY_BUFFER, oldArray);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, oldElements);
    fprintf(stderr, "Interface atlas %dx%d\n", width, height);
  }
  // The caller has bound the output and drawn the picture into it. left,
  // top: the picture's top left corner in the output, whose rows count
  // upwards and which is across by down pixels. Without "fresh" the quads
  // are the ones drawn last time.
  void draw(int left, int top, int across, int down, bool fresh) {
    if (fresh) capsShown = capsFrame;
    if (!program) return;
    if (fresh) {
      const size_t quads = frame.size() / Words;
      vertices.resize(quads * 4);
      for (size_t i = 0; i < quads; i++) {
        const int16_t *q = &frame[i * Words];
        for (int k = 0; k < 4; k++) {
          Vertex &v = vertices[i * 4 + k];
          v.x = q[0] + (k & 1 ? q[2] : 0);
          v.y = q[1] + (k & 2 ? q[3] : 0);
          v.u = q[4] + (k & 1 ? q[6] : 0);
          v.v = q[5] + (k & 2 ? q[7] : 0);
          memcpy(v.rgba, q + 8, 4);
        }
      }
    }
    const size_t count = vertices.size() / 4;
    if (!count) return;
    glUseProgram(program);
    glUniform4f(glGetUniformLocation(program, "scale"), 2.f / across, -2.f / down, 1.f / width, 1.f / height);
    glUniform2f(glGetUniformLocation(program, "shift"), 2.f * left / across - 1, 2.f * top / down - 1);
    glUniform1i(glGetUniformLocation(program, "atlas"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    storage.write(GL_ARRAY_BUFFER, vbo, vertices.size() * sizeof(Vertex), vertices.data());
    attrs(2);
    glVertexAttribPointer(0, 4, GL_SHORT, GL_FALSE, sizeof(Vertex), 0);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void *)8);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawElements(GL_TRIANGLES, count * 6, GL_UNSIGNED_SHORT, 0);
    glDisable(GL_BLEND);
  }
};
static Overlay overlay;
// Before start(): the atlas as RGBA, top row first.
static void uiAtlas(const unsigned char *rgba, int width, int height) {
  overlay.atlas.assign(rgba, rgba + size_t(width) * height * 4);
  overlay.width = width;
  overlay.height = height;
}
// Before each paint(): this frame's quads. The data is copied.
static void uiQuads(const int16_t *quads, unsigned count) {
  if (count > Overlay::Limit) count = Overlay::Limit;
  overlay.next.assign(quads, quads + size_t(count) * Overlay::Words);
}
// Before each paint(), with the quads: this frame's button caps.
static void uiCaps(const int16_t *caps, unsigned count) { overlay.capsNext.assign(caps, caps + size_t(count) * 3); }
static const Kept keptUi{overlay};
