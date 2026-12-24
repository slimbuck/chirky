// Draw the original ground contact function only inside projected bounds,
// multiplied into the lit image.
struct ContactPass {
  GLuint program = 0, vbo = 0;
  void init() {
    linkName="contact";
    program = link(R"(
attribute vec2 a0;
attribute vec4 a1;
varying highp vec4 foot;
void main(){foot=a1;gl_Position=vec4(a0,0.,1.);}
)",
                   common + R"(
uniform sampler2D depthTex;
uniform vec3 slope;
varying highp vec4 foot;
void main(){
 vec2 st=(floor(gl_FragCoord.xy)+.5)/viewport.xy;
 float depth=texture2D(depthTex,vec2(st.x,1.-st.y)).r;
 vec4 h=invVP*vec4((st-.5)*vec2(2.,-2.),depth,1.);
 vec3 p=h.xyz/h.w;
 vec2 off=(p.xz-foot.xy)*foot.zw;
 float b=max(0.,1.-dot(off,off));
 float ground=clamp((-p.z-slope.x)*slope.y,0.,slope.z);
 float contact=p.y<ground+.22?1.-.61*b*b:1.;
 // The HDR target stores sqrt(colour/8). Scale it by sqrt(contact).
 gl_FragColor=vec4(vec3(sqrt(contact)),1.);
}
)");
    glGenBuffers(1, &vbo);
  }
  void draw() {
    struct Corner {
      float x, y, a, b, c, d;
    };
    Corner data[6 * 15];
    int n = 0;
    // Cull before projection. A box straddling the eye plane otherwise
    // needs a fullscreen fallback, even if it is far outside the view.
    float local[60];
    const int count = localFeet(local);
    const float *feet = count == 15 ? u + 320 : local;
    for (int i = 0; i < count; i++) {
      const float *v = feet + 4 * i;
      // Enclose the ellipse from below the town floor to above the shader
      // cutoff. Depth reconstruction still decides which pixels receive it.
      bool uphill=!volumeNow && v[1]<-24;
      float ground=uphill ? trailHeight(v[1]) : 0;
      float l = 1, r = -1, t = 1, b = -1;
      bool whole = !(v[2] > 0 && v[3] > 0);
      bool behind = true, cross = false;
      for (int k = 0; k < 8 && !whole; k++) {
        V p = {v[0] + ((k & 1) ? 1.f : -1.f) / v[2], ground+((k & 2) ? (uphill?.8f:.25f) : -2.5f),
               v[1] + ((k & 4) ? 1.f : -1.f) / v[3]};
        auto q = [&](int j) { return u[j] * p.x + u[j + 4] * p.y + u[j + 8] * p.z + u[j + 12]; };
        float w = q(3);
        if (w <= 0) {
          cross = true;
          continue;
        }
        behind = false;
        float x = q(0) / w, y = -q(1) / w;
        l = min(l, x);
        r = max(r, x);
        t = min(t, y);
        b = max(b, y);
      }
      if (whole || (cross && !behind)) {
        l = t = -1;
        r = b = 1;
      } else if (behind || l >= 1 || r <= -1 || t >= 1 || b <= -1)
        continue;
      l = max(-1.f, l - .01f);
      r = min(1.f, r + .01f);
      t = max(-1.f, t - .01f);
      b = min(1.f, b + .01f);
      for (int k : {0, 1, 2, 2, 1, 3})
        data[n++] = {(k & 1) ? r : l, (k & 2) ? b : t, v[0], v[1], v[2], v[3]};
    }
    if (!n)
      return;
    scene(program);
    glUniform3f(glGetUniformLocation(program,"slope"),ascentStart,ascentRise/ascentLength,
                !volumeNow ? ascentRise : 0);
    depth.use(program, 4, "depthTex");
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, n * sizeof(Corner), data, GL_STREAM_DRAW);
    attrs(2);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Corner), 0);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Corner), (void *)8);
    glEnable(GL_BLEND);
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    glDrawArrays(GL_TRIANGLES, 0, n);
    glDisable(GL_BLEND);
  }
};
static ContactPass contactsPass;
static const Kept keptContact{contactsPass};
