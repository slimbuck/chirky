#ifndef CHIRKY_GPU_H
#define CHIRKY_GPU_H

/* GPU service (ABI 19): for a game that draws with the GPU itself, with its
   own shaders, textures and framebuffers, in the host's graphics context.
   Games that draw through fill_rect, draw_sprite and the rest do not need it.
   docs/platform-api.md, "GPU service", has an example.

   The context is OpenGL ES 2 with the extensions of the Pi's driver on the
   Pi, and WebGL 2 in a browser, which accepts the same calls and the same
   GLSL ES 1.00 shaders. This header declares them for both. Where the two
   differ (a WebGL 2 depth texture names its size; ES 3 shading language is
   there in a browser only) the game chooses with __EMSCRIPTEN__.

       void render(void) {
           struct chirky_gpu_frame frame;
           if (!host->gpu_begin(host->context, &frame)) return;
           ... draw into the game's own framebuffers, any viewport ...
           glBindFramebuffer(GL_FRAMEBUFFER, frame.framebuffer);
           glViewport(0, 0, frame.width, frame.height);
           ... draw the picture into frame.x, frame.y, picture_width, picture_height ...
           host->gpu_end(host->context);
           host->ui_text(...);   // over the picture
       }

   Rules. A host test and the gpu-check game hold the host to its half.

   1. State. After gpu_begin every piece of GL state is undefined: set what
      a draw depends on. Leave anything behind at gpu_end; the host resets
      what it uses. The GL error flag is shared too: read it before the first
      call whose error matters, as the host does.
   2. One viewport on the screen target. While frame.framebuffer is bound the
      viewport is 0, 0, frame.width, frame.height. Place the picture with
      vertex positions (or a scissor on draws), never with glViewport, and
      never clear with a scissor. On the Pi's GPU two viewports in one job
      break clipped geometry in every later program until a reboot. The
      game's own framebuffers may use any viewport.
   3. Stay inside the picture. The host has cleared the target and may have
      drawn under the picture. Pixels outside frame.x, frame.y,
      picture_width, picture_height are the console's border.
   4. No presenting. Never swap, flip, finish for timing, or create or make
      current a context. The host presents the frame.
   5. Objects. Create GL objects in init or lazily in render (init has no
      current target, but the context is current); delete every one in
      shutdown. The browser host keeps one context for the life of the page,
      so a leaked object is leaked until the page closes.
   6. One thread. GL is called on the thread that calls render(). A game may
      run threads of its own for anything else.
   7. Unavailable. A host without a GPU (scripted play) has no gpu_begin.
      Put gpu=1 in game.conf so such a host leaves the game out. */

#include "chirky.h"

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#else
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#endif

static inline bool chirky_gpu_available(const struct chirky_host_api *host)
{
    return host && host->gpu_begin && host->gpu_end;
}

#endif
