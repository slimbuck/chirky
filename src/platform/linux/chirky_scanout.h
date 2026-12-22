#ifndef CHIRKY_SCANOUT_H
#define CHIRKY_SCANOUT_H

/* Direct frame presentation: an optional Linux host extension, version 1.

   For a native module that already produces complete frames itself (its own
   renderer, usually in another process). Instead of drawing that frame through
   the host renderer every refresh, the module asks the host to put the frame's
   buffer on the display plane with a page flip. Modules that draw through
   chirky_host_api do not need this and gain nothing from it.

   This is not part of include/chirky.h or CHIRKY_ABI_VERSION. The host finds
   the export by name; a module without it behaves exactly as before, and the
   browser host never offers it. A module must therefore keep a working
   render(): it is the only path on a host without the extension, and the
   Linux host still calls it whenever it composes the frame itself.
   docs/platform-api.md, "Direct frame presentation", has the full contract.

   The header has no dependencies beyond <stdint.h>, in C or C++. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The host owns this many display buffers, numbered from 0. */
#define CHIRKY_SCANOUT_SLOTS 4

/* Value of `request` when the module asks for no direct frame. */
#define CHIRKY_SCANOUT_NONE (-1)

/* Colour of every pixel outside the logical viewport, as an XRGB8888 value.
   It matches the border the host draws when it composes a frame. */
#define CHIRKY_SCANOUT_BORDER_XRGB 0x00030508u

struct chirky_scanout {
    /* Pass back unchanged as the first argument of export_fd. */
    void *context;

    /* Creates buffer `slot` on first use and returns a new DMA-BUF file
       descriptor for it, or -1. The caller owns the descriptor and closes it
       after importing the buffer; the host keeps the buffer itself. Every
       buffer is `width` by `height`, DRM_FORMAT_XRGB8888, one plane at offset
       0, with the row pitch in bytes and the DRM format modifier written to
       `pitch` and `modifier`. Call on the host thread, from the connect
       function or any game callback, while the module is loaded. */
    int (*export_fd)(void *context, unsigned slot, uint32_t *pitch, uint64_t *modifier);

    /* Size of the whole display buffer in pixels, not of the logical viewport. */
    int width, height;

    /* Top-left corner of the logical viewport inside the buffer, with rows
       counted down from the top scanline. The viewport is
       chirky_host_api.screen_width by screen_height pixels. */
    int left, top;

    /* The host sets this to CHIRKY_SCANOUT_NONE before every update(). To
       present a buffer for the coming refresh, update() stores its slot here.
       The buffer must then hold a complete frame whose GPU work has finished. */
    int request;
};

typedef void (*chirky_scanout_fn)(struct chirky_scanout *scanout);

#if defined(__GNUC__) || defined(__clang__)
#define CHIRKY_SCANOUT_EXPORT __attribute__((visibility("default")))
#else
#define CHIRKY_SCANOUT_EXPORT
#endif

/* Define this function in the module to receive the offer. The host calls it
   once per launch, after loading the module and before init(), and only when
   it can present directly. `scanout` stays valid until shutdown() returns. */
CHIRKY_SCANOUT_EXPORT void chirky_scanout_v1(struct chirky_scanout *scanout);

#ifdef __cplusplus
}
#endif

#endif
