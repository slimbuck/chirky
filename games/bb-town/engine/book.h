// R,G are an octahedral normal. B,A index this palette (col,row).
// Row bands select the normal table for each gloss and foliage response.
struct Swatch {
  F4 color;
  int fx;
};
struct Book {
  Target colors, directions, raw;
  vector<Swatch> fixed, live;
  vector<F4> enamels;
  vector<byte4> palette;
  float last = -1.f;
  // With two frames in flight an in-place row update would wait for the
  // previous frame's lighting job. Alternate between two palette textures;
  // every dynamic row is rewritten on each use.
  Target spare;
  float lastSpare = -1.f;
  bool alternate = false;
  // Match measured VC4 pack thresholds for the palette, including
  // quarter-level steps across the four ranges of the output byte.
  static unsigned char byte(float v) {
    int k = clamp(int(256.f * v), 0, 255);
    return clamp(int(256.f * v + .5f - .25f * (k >> 6)), 0, 255);
  }
  static byte4 pigment(const F4 &c, float em) {
    return {byte(sqrtf(max(c[0], 0.f) * .5f)), byte(sqrtf(max(c[1], 0.f) * .5f)),
            byte(sqrtf(max(c[2], 0.f) * .5f)), byte((32 + 32 * em) / 255.f)};
  }
  void setup() {
    palette.resize(256 * 256);
    vector<byte4> norm(256 * 5 * 256);
    for (int layer = 0; layer < 5; layer++)
      for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) {
          V v = {(x - 128) / 127.f, (y - 128) / 127.f, 0};
          v.z = 1 - fabsf(v.x) - fabsf(v.y);
          float fold = max(0.f, -v.z);
          v.x -= copysignf(fold, v.x);
          v.y -= copysignf(fold, v.y);
          v = v.norm() * (layer == 1 ? .5f : .4f);
          norm[layer * 65536 + y * 256 + x] = {byte(.5f + v.x), byte(.5f + v.y), byte(.5f + v.z),
                                               (unsigned char)(layer == 4   ? 2
                                                               : layer == 2 ? 92
                                                               : layer == 3 ? 209
                                                                            : 12)};
        }
    norm[0] = {};
    // The mouth uses a dedicated 6:5:4 sqrt-encoded palette.
    for (int x = 0; x < 32768; x++) {
      auto v = [](int n, int max, int range) { return (unsigned char)((n * range + max / 2) / max); };
      palette[32768 + x] = {v(x & 63, 63, 181), v((x >> 6) & 31, 31, 176), v(x >> 11, 15, 157), 23};
    }
    directions.create(256, 1312, false, false, false);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1280, GL_RGBA, GL_UNSIGNED_BYTE, norm.data());
    colors.create(256, 288, false, false, false);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 256, GL_RGBA, GL_UNSIGNED_BYTE, palette.data());
    spare.create(256, 288, false, false, false);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 256, GL_RGBA, GL_UNSIGNED_BYTE, palette.data());
    raw.create(W, H);
    raw.target();
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth.texture, 0);
    CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    error("one setup");
  }
  // A lookup row also specifies the normal table.
  // 1..2 solids, 3..6 terrain, 14..29 then 7..13 lids, 32..33 foliage, 64..65 metal,
  // 96..125 water, 126..127 pupils, 128..255 lips. Row zero is background.
  static int row(const Object &o, bool stable) {
    int r = o.wind ? 32 : o.fx == 7 ? 126 : o.fx == 4 ? 64 : 1;
    return r + !stable;
  }
  F4 encode(const Object &o, bool stable) {
    int fx = int(o.fx);
    // The two spare diffuse rows have room for sixteen 32-shade
    // gradients from the shop colour to warm ivory.
    if (fx == -2) {
      F4 base=o.color;base[3]=0;
      auto it=find(enamels.begin(),enamels.end(),base);
      int i=it-enamels.begin();
      CHECK(i<16,{});
      int row=30+i/8, col=32*(i%8);
      if(it==enamels.end()){
        enamels.push_back(base);
        for(int k=0;k<32;++k){
          float t=k/31.f;
          F4 c=base;
          for(int j=0;j<3;++j)c[j]+=t*(F4{1,.95f,.79f}[j]-c[j]);
          palette[row*256+col+k]=pigment(c,.35f*t);
        }
      }
      return {col/255.f,row/255.f,0,0};
    }
    if (fx == -1)
      return o.color;
    auto &list = stable ? fixed : live;
    int r = row(o, stable), n = 0;
    int group = fx == 2 || fx == 3 ? 3 : fx == 1 ? 96 : fx == 8 || fx == 9 ? 14 : r;
    const bool ramp = group == 3 || group == 96 || group == 14;
    bool first = true;
    for (auto &s : list) {
      if (s.fx == fx && s.color == o.color) {
        first = false;
        break;
      }
      ++n;
    }
    if (n == int(list.size()))
      list.push_back({o.color, fx});
    CHECK(n < 256, {});
    // Terrain and water are fixed. Eyelids are live.
    if (ramp) {
      int which = 0;
      for (int i = 0; i < n; i++) {
        int k = list[i].fx;
        which += group == 3 ? (k == 2 || k == 3) : group == 96 ? k == 1 : (k == 8 || k == 9);
      }
      r = group + which;
      if (group == 14) {
        // A wide shadow frustum can contain nine or more characters.
        // Keep the original first 16 rows, then use spare diffuse rows.
        liveLids = max(liveLids, which + 1);
        if (which >= 16) r = 7 + which - 16;
      }
      CHECK((group == 3 && stable && r < 7) || (group == 96 && stable && r < 126) ||
            (group == 14 && !stable && which < 23), {});
    }
    if (!ramp) {
      palette[r * 256 + n] = pigment(o.color, o.color[3]);
    }
    if (first && ramp) {
      for (int x = 0; x < 256; x++) {
        float a = x / 255.f;
        F4 c = o.color;
        auto smooth = [](float a) {
          a = clamp(a, 0.f, 1.f);
          return a * a * (3 - 2 * a);
        };
        for (int j = 0; j < 3; j++) {
          if (group == 3) {
            c[j] *= .75f + a * .7f;
            if (fx == 2)
              c[j] += (F4{.74f, .76f, .1f}[j] - c[j]) * smooth((a - .42f) / .28f) * .34f;
          } else if (group == 96) {
            c[j] += F4{.018f, .119f, .16f}[j] * (2 * a) +
                    F4{.66f, .93f, .93f}[j] * smooth((2 * a - 1.42f) / .14f);
          } else {
            float edge = (fx == 8 ? F4{.045f, .018f, .024f} : F4{.215f, .087f, .052f})[j];
            c[j] = edge + (c[j] - edge) * a;
          }
        }
        palette[r * 256 + x] = pigment(c, c[3]);
      }
    }
    return {n / 255.f, r / 255.f, 0, 0};
  }
  void update() {
    if (alternate) {
      swap(colors, spare);
      swap(last, lastSpare);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, colors.texture);
    bool change = last != u[57];
    if (change) {
      for (int i = 0; i < (int)fixed.size(); i++)
        if (fixed[i].fx == 5) {
          F4 c = fixed[i].color;
          if (c[3] < 3)
            for (int j = 0; j < 3; j++) {
              float cold = F4{.063f, .208f, .269f}[j];
              c[j] = cold + (c[j] - cold) * u[57];
            }
          palette[256 + i] = pigment(c, c[3] * u[57]);
        }
    }
    auto upload = [&](int y, int rows) {
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, y, 256, rows, GL_RGBA, GL_UNSIGNED_BYTE, &palette[256 * y]);
    };
    if (last < 0)
      upload(0, 128);
    else {
      upload(1, 2);
      if (liveLids)
        upload(14, min(liveLids,16));
      if (liveLids>16) upload(7,liveLids-16);
      upload(33, 1);
      upload(65, 1);
      upload(127, 1);
    }
    last = u[57];
  }
  int liveLids = 0;
} book;
static const Kept keptBook{book};
