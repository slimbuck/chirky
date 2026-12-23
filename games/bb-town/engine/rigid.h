// Cache unlit IDs, encoded normals and depth only. Palette changes (lamps),
// shadows, GI, animated objects and all post effects still run every frame.
struct RigidView {
  Target codes, z;
  GLuint restore = 0;
  float view[16]{}, focus[4]{};
  enum State { Moving, Build, Reuse };
  State state = Moving;
  bool seen = false;
  bool dirty = false;
  void init() {
    z.create(W, H, true);
    codes.create(W, H);
    codes.target();
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, z.texture, 0);
    CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    linkName="rigid-restore";
    restore = linkDepthWriter(sized(R"(
uniform highp sampler2D savedZ,savedCodes;
void main(){
 vec2 st=(floor(gl_FragCoord.xy)+.5)/vec2({W},{H});
 gl_FragDepthEXT=texture2D(savedZ,st).r;
 gl_FragColor=texture2D(savedCodes,st);
}
)"));
    fprintf(stderr, "Stationary camera surface reuse\n");
  }
  // Snapshot cutaway changes before releasing the selector. The worker
  // owns all other state here. Camera motion invalidates before drawing.
  State prepare() {
    if (!seen || dirty || memcmp(view, u, sizeof view) || memcmp(focus, u + 380, sizeof focus)) {
      memcpy(view, u, sizeof view);
      memcpy(focus, u + 380, sizeof focus);
      seen = true;
      state = Moving;
    } else
      state = state == Moving ? Build : Reuse;
    return state;
  }
  void draw() {
    glUseProgram(restore);
    codes.use(restore, 0, "savedCodes");
    z.use(restore, 1, "savedZ");
    // Live body pixels are already in the target. GL_LESS preserves the
    // original draw order even when an actor and a wall tie in depth.
    attrs(1);
    glBindBuffer(GL_ARRAY_BUFFER, quad);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
};
static RigidView rigid;
static const Kept keptRigid{rigid};
