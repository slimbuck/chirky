/* GPU Check: the smallest game that draws with the GPU itself, and the test
   of the host's half of include/chirky_gpu.h. One frame shows, in order:

     host    a dark ground and a red bar across the middle (under the picture)
     game    a turning triangle drawn into the game's own 96 x 96 target with
             a viewport of its own, that target drawn one texel a pixel in
             the centre of the picture, and a yellow line round the picture's
             edge, placed from chirky_gpu_frame
     host    a white square in each corner and a caption (over the picture)

   Before it hands the context back the game leaves GL state as unlike the
   host's as it can, and on its first frame an unread GL error. If the squares
   and the caption are still drawn, the host restores what it depends on.

   Up and Down add and remove GPU work that is never seen: passes of a costly
   shader over a second target of the game's own, which the frame waits for. With enough of it a frame
   takes longer than a refresh, which is how the host's presentation and its
   refresh-counted updates are measured on a console ("Frame timing" in the
   host's log). load= in game.conf sets the starting amount. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chirky_gpu.h"
#include "chirky_ui.h"

enum { TARGET = 96 };

static const struct chirky_host_api *host;
enum { MAX_LOAD = 512 };

static GLuint colour_program, image_program, load_program, buffer, target, target_image, load_target, load_image;
static GLint colour_view, image_view, load_view;
static unsigned frames;
static int load, load_width, load_height;
static bool erred;

static GLuint compile(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    GLint ok = 0;
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) return shader;
    char log[256] = {0};
    glGetShaderInfoLog(shader, sizeof(log), NULL, log);
    fprintf(stderr, "GPU Check shader: %s\n", log);
    glDeleteShader(shader);
    return 0;
}

/* Attribute 0 is the position in pixels of the bound target; view maps it to
   clip space. Attribute 1 is the colour or the texture coordinate. */
static GLuint build_program(const char *vertex, const char *fragment, const char *second)
{
    GLuint v = compile(GL_VERTEX_SHADER, vertex), f = compile(GL_FRAGMENT_SHADER, fragment), program = 0;
    GLint ok = 0;
    if (v && f) {
        program = glCreateProgram();
        glAttachShader(program, v);
        glAttachShader(program, f);
        glBindAttribLocation(program, 0, "position");
        glBindAttribLocation(program, 1, second);
        glLinkProgram(program);
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) { glDeleteProgram(program); program = 0; }
    }
    if (v) glDeleteShader(v);
    if (f) glDeleteShader(f);
    return program;
}

static void game_shutdown(void)
{
    if (colour_program) glDeleteProgram(colour_program);
    if (image_program) glDeleteProgram(image_program);
    if (load_program) glDeleteProgram(load_program);
    if (buffer) glDeleteBuffers(1, &buffer);
    if (target) glDeleteFramebuffers(1, &target);
    if (target_image) glDeleteTextures(1, &target_image);
    if (load_target) glDeleteFramebuffers(1, &load_target);
    if (load_image) glDeleteTextures(1, &load_image);
    colour_program = image_program = load_program = buffer = target = target_image = load_target = load_image = 0;
    frames = 0;
    load = 0;
    erred = false;
    host = NULL;
}

/* A colour target of the game's own. */
static bool make_target(GLuint *framebuffer, GLuint *image, int width, int height)
{
    glGenTextures(1, image);
    glBindTexture(GL_TEXTURE_2D, *image);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, *framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *image, 0);
    bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    return complete;
}

static int configured_load(const char *config_path)
{
    char line[128];
    int value = 0;
    FILE *file = config_path ? fopen(config_path, "r") : NULL;
    while (file && fgets(line, sizeof(line), file))
        if (!strncmp(line, "load=", 5)) value = atoi(line + 5);
    if (file) fclose(file);
    return value < 0 ? 0 : value > MAX_LOAD ? MAX_LOAD : value;
}

static bool game_init(const struct chirky_host_api *api, const char *config_path)
{
    if (!api || api->abi_version != CHIRKY_ABI_VERSION || !chirky_gpu_available(api) ||
        !chirky_ui_available(api) || !api->fill_rect) return false;
    host = api;
    colour_program = build_program(
        "attribute vec2 position; attribute vec4 colour; uniform vec4 view; varying lowp vec4 tint;"
        "void main(){gl_Position=vec4(position*view.xy+view.zw,0.0,1.0);tint=colour;}",
        "precision mediump float; varying lowp vec4 tint; void main(){gl_FragColor=tint;}", "colour");
    image_program = build_program(
        "attribute vec2 position; attribute vec4 coord; uniform vec4 view; varying mediump vec2 uv;"
        "void main(){gl_Position=vec4(position*view.xy+view.zw,0.0,1.0);uv=coord.xy;}",
        "precision mediump float; uniform sampler2D image; varying mediump vec2 uv;"
        "void main(){gl_FragColor=texture2D(image,uv);}", "coord");
    /* Work for the GPU and nothing else: eight turns of a small map a pixel. */
    load_program = build_program(
        "attribute vec2 position; attribute vec4 coord; uniform vec4 view; varying mediump vec2 uv;"
        "void main(){gl_Position=vec4(position*view.xy+view.zw,0.0,1.0);uv=coord.xy;}",
        "precision mediump float; varying mediump vec2 uv;"
        "void main(){vec2 p=uv;for(int i=0;i<8;i++)p=fract(p*p.yx*3.7+vec2(0.31,0.17));"
        "gl_FragColor=vec4(p,p.x*p.y,1.0);}", "coord");
    if (!colour_program || !image_program || !load_program) { game_shutdown(); return false; }
    colour_view = glGetUniformLocation(colour_program, "view");
    image_view = glGetUniformLocation(image_program, "view");
    load_view = glGetUniformLocation(load_program, "view");
    glGenBuffers(1, &buffer);
    load_width = api->screen_width;
    load_height = api->screen_height;
    if (!make_target(&target, &target_image, TARGET, TARGET) ||
        !make_target(&load_target, &load_image, load_width, load_height)) { game_shutdown(); return false; }
    load = configured_load(config_path);
    return true;
}

static void game_update(const struct chirky_input *input)
{
    if (input->button_pressed[CHIRKY_BUTTON_UP] && load < MAX_LOAD) load++;
    if (input->button_pressed[CHIRKY_BUTTON_DOWN] && load > 0) load--;
    frames++;
}

/* Six floats a vertex: x, y, then four more. */
static void draw(GLuint program, GLint view, int width, int height, const float *vertices, int count)
{
    glUseProgram(program);
    glUniform4f(view, 2.0f / (float)width, 2.0f / (float)height, -1.0f, -1.0f);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(float) * 6 * (size_t)count), vertices, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 6, (const void *)0);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(float) * 6, (const void *)(sizeof(float) * 2));
    glDrawArrays(GL_TRIANGLES, 0, count);
}

static float *rectangle(float *v, float x, float y, float w, float h, const float a[4], const float b[4])
{
    /* a is the fourth-to-sixth value at the bottom-left corner, b at the top-right. */
    const float corners[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
    for (int i = 0; i < 6; i++) {
        float s = corners[i][0], t = corners[i][1];
        *v++ = x + w * s;
        *v++ = y + h * t;
        *v++ = a[0] + (b[0] - a[0]) * s;
        *v++ = a[1] + (b[1] - a[1]) * t;
        *v++ = a[2];
        *v++ = a[3];
    }
    return v;
}

static void game_render(void)
{
    int w = host->screen_width, h = host->screen_height;
    host->fill_rect(host->context, 0, 0, w, h, 16, 24, 40);
    host->fill_rect(host->context, 0, h / 2 - 3, w, 6, 200, 60, 60);

    struct chirky_gpu_frame frame;
    if (!host->gpu_begin(host->context, &frame)) return;

    /* The game's own target, with a viewport of its own. */
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(0, 0, TARGET, TARGET);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.05f, 0.10f, 0.20f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    float turn = (float)(frames % 240) * (6.2831853f / 240.0f);
    static const float tint[3][4] = {{1, 0.3f, 0.2f, 1}, {0.2f, 1, 0.4f, 1}, {0.3f, 0.5f, 1, 1}};
    float triangle[18];
    for (int i = 0; i < 3; i++) {
        float angle = turn + (float)i * 2.0943951f;
        triangle[i * 6] = TARGET / 2 + 40.0f * cosf(angle);
        triangle[i * 6 + 1] = TARGET / 2 + 40.0f * sinf(angle);
        for (int c = 0; c < 4; c++) triangle[i * 6 + 2 + c] = tint[i][c];
    }
    draw(colour_program, colour_view, TARGET, TARGET, triangle, 3);

    /* Unseen work, when asked for. */
    if (load > 0) {
        float work[6 * 6];
        const float low[4] = {0, 0, 0, 0}, high[4] = {1, 1, 0, 0};
        rectangle(work, 0, 0, (float)load_width, (float)load_height, low, high);
        glBindFramebuffer(GL_FRAMEBUFFER, load_target);
        glViewport(0, 0, load_width, load_height);
        for (int pass = 0; pass < load; pass++) draw(load_program, load_view, load_width, load_height, work, 6);
    }

    /* The screen: the host's viewport, the picture placed by position. */
    glBindFramebuffer(GL_FRAMEBUFFER, frame.framebuffer);
    glViewport(0, 0, frame.width, frame.height);
    float quads[6 * 6 * 5], *end = quads;
    const float from[4] = {0, 0, 0, 0}, to[4] = {1, 1, 0, 0};
    float left = (float)(frame.x + (frame.picture_width - TARGET) / 2);
    float bottom = (float)(frame.y + (frame.picture_height - TARGET) / 2);
    end = rectangle(end, left, bottom, TARGET, TARGET, from, to);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, target_image);
    glUseProgram(image_program);
    glUniform1i(glGetUniformLocation(image_program, "image"), 0);
    draw(image_program, image_view, frame.width, frame.height, quads, 6);
    if (load > 0) {
        /* One texel of the work goes on screen, where a corner square will
           cover it, so that the frame cannot be shown before the work is
           done: the case of a game whose picture takes the GPU a while. */
        const float texel[4] = {0.5f, 0.5f, 0, 0};
        rectangle(quads, (float)frame.x + 3, (float)frame.y + 3, 1, 1, texel, texel);
        glBindTexture(GL_TEXTURE_2D, load_image);
        draw(image_program, image_view, frame.width, frame.height, quads, 6);
    }

    const float yellow[4] = {1, 0.86f, 0, 1};
    float x = (float)frame.x, y = (float)frame.y, pw = (float)frame.picture_width, ph = (float)frame.picture_height;
    end = quads;
    end = rectangle(end, x, y, pw, 1, yellow, yellow);
    end = rectangle(end, x, y + ph - 1, pw, 1, yellow, yellow);
    end = rectangle(end, x, y, 1, ph, yellow, yellow);
    end = rectangle(end, x + pw - 1, y, 1, ph, yellow, yellow);
    draw(colour_program, colour_view, frame.width, frame.height, quads, 24);

    /* Leave the context as unlike the host's as possible. The game's own
       target is bound, so none of this draws anything. */
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(3, 5, 7, 11);
    glEnable(GL_SCISSOR_TEST);
    glScissor(1, 1, 2, 2);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_NEVER);
    glDepthMask(GL_FALSE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT_AND_BACK);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_ZERO);
    glColorMask(GL_FALSE, GL_TRUE, GL_FALSE, GL_FALSE);
    glActiveTexture(GL_TEXTURE0 + 3);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glEnableVertexAttribArray(5);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    /* And, once, an error nobody has asked about. */
    if (!erred) { erred = true; glEnable(GL_TEXTURE_2D + 0x7000); }
    host->gpu_end(host->context);

    for (int corner = 0; corner < 4; corner++)
        host->fill_rect(host->context, corner & 1 ? w - 6 : 2, corner & 2 ? h - 6 : 2, 4, 4, 255, 255, 255);
    struct chirky_ui_colour white = {255, 255, 255, 255};
    chirky_ui_text_centred(host, CHIRKY_UI_FONT_BOLD, w / 2, h - 24, "GPU service", white);
    if (load > 0) {
        char text[24];
        snprintf(text, sizeof(text), "Load %d", load);
        chirky_ui_text_centred(host, CHIRKY_UI_FONT_TEXT, w / 2, 14, text, white);
    }
}

const struct chirky_game_api *chirky_game_entry(void)
{
    static const struct chirky_game_api game = {CHIRKY_ABI_VERSION, game_init, game_shutdown, game_update, game_render};
    return &game;
}
