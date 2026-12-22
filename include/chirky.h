#ifndef CHIRKY_H
#define CHIRKY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CHIRKY_ABI_VERSION 20

/* Unindexed triangle list in logical pixels; z is [-1,1], larger is nearer.
   Normals are in screen axes (+x right, +y up, +z toward viewer).
   Emissive is 0 or 255. Opaque triangles are depth-tested within one call. */
struct chirky_mesh_vertex {
    float x,y,z,nx,ny,nz;
    uint8_t r,g,b,emissive;
};

/* Interface service (ABI 18): docs/ui-service.md. Two faces of one proportional,
   anti-aliased font, drawn one texel per pixel. Line heights are 12 and 13. */
enum chirky_ui_font { CHIRKY_UI_FONT_TEXT, CHIRKY_UI_FONT_BOLD };
/* Straight alpha: 255 is opaque, 0 draws nothing. */
struct chirky_ui_colour { unsigned char r,g,b,a; };
/* A rounded panel. x,y is its bottom-left corner in logical pixels. Corners
   have a fixed four-pixel radius, so width and height are at least 8.
   edge.a==0 leaves out the one-pixel ring. shadow is the opacity of a black
   drop shadow two pixels below the panel; 0 leaves it out. */
struct chirky_ui_panel {
    int x,y,width,height;
    struct chirky_ui_colour fill,edge;
    unsigned char shadow;
};

/* GPU service (ABI 19): include chirky_gpu.h. Where a game that draws with the
   GPU itself puts its picture. All values are in pixels of the screen target
   with OpenGL's bottom-left origin. */
struct chirky_gpu_frame {
    /* GL name of the screen target. Bind it to draw the final picture. */
    unsigned int framebuffer;
    /* Size of the whole target, and the viewport while it is bound. */
    int width,height;
    /* The game's picture inside it: its bottom-left corner and its size,
       which is screen_width by screen_height. */
    int x,y,picture_width,picture_height;
};

typedef uint32_t chirky_asset;
enum chirky_asset_type { CHIRKY_ASSET_BLOB, CHIRKY_ASSET_IMAGE, CHIRKY_ASSET_SOUND };
/* The longest sound_play_samples plays: 40 seconds at 48 kHz. */
#define CHIRKY_SOUND_SAMPLES_MAX 1920000u
enum chirky_asset_state { CHIRKY_ASSET_FAILED, CHIRKY_ASSET_LOADING, CHIRKY_ASSET_READY };
/* Immutable until the owning handle is released. Images are top-down RGBA8;
   sounds are interleaved signed PCM16; blobs include an extra NUL terminator. */
struct chirky_asset_view {
    const void *data;
    size_t size;
    unsigned width,height,rate,channels;
};

enum chirky_button {
    CHIRKY_BUTTON_LEFT,
    CHIRKY_BUTTON_RIGHT,
    CHIRKY_BUTTON_UP,
    CHIRKY_BUTTON_DOWN,
    CHIRKY_BUTTON_PRIMARY,
    CHIRKY_BUTTON_SECONDARY,
    CHIRKY_BUTTON_START,
    CHIRKY_BUTTON_MENU,
    CHIRKY_BUTTON_COUNT
};

#define CHIRKY_INPUT_DEVICES 8
#define CHIRKY_INPUT_LABEL_SIZE 24
enum chirky_device_kind { CHIRKY_DEVICE_KEYBOARD, CHIRKY_DEVICE_CONTROLLER, CHIRKY_DEVICE_TOUCH };
/* Connection-scoped opaque IDs, never player numbers. Missing IDs are disconnected.
   Keyboard interfaces feed two layouts; each gamepad is a separate source. */
struct chirky_device_input {
    uint32_t id;
    enum chirky_device_kind kind;
    bool buttons[CHIRKY_BUTTON_COUNT];
    bool button_pressed[CHIRKY_BUTTON_COUNT];
    char labels[CHIRKY_BUTTON_COUNT][CHIRKY_INPUT_LABEL_SIZE];
};

struct chirky_input {
    bool buttons[CHIRKY_BUTTON_COUNT];
    bool button_pressed[CHIRKY_BUTTON_COUNT];
    /* Combined controls above remain unchanged for single-player games. */
    unsigned device_count;
    struct chirky_device_input devices[CHIRKY_INPUT_DEVICES];
};

struct chirky_host_api {
    unsigned int abi_version;
    /* Logical playable viewport, excluding the CRT-safe border. Drawing is
       clipped to these bounds and translated to physical output by the host.
       Games must not add the physical border or calibrated display offset. */
    int screen_width;
    int screen_height;
    void *context;
    /* Drawing uses integer logical pixels with a bottom-left origin. Rectangle
       coverage is [x,x+width) by [y,y+height). The host clips it to the logical
       viewport before applying the physical CRT offset. */
    void (*fill_rect)(void *context, int x, int y, int width, int height,
                      unsigned char red, unsigned char green,
                      unsigned char blue);
    void (*play_sound)(void *context, const char *device, const char *path);
    /* Draws the built-in 5x7 font. It supports A-Z, a-z, 0-9, space, dash,
       slash, dot, colon and UTF-8 arrows U+2190 through U+2193; unsupported
       characters use the question glyph.
       x is the left edge and y is the bottom-left coordinate of the glyphs'
       top pixel row; subsequent rows descend by scale pixels. Characters
       advance by 6*scale. */
    void (*draw_text)(void *context, int x, int y, const char *text, int scale,
                      unsigned char red, unsigned char green,
                      unsigned char blue);
    /* Writes the mapped physical control for the most recently used input
       device (e.g. B, SELECT, X), NUL-terminated when capacity is nonzero.
       Query while drawing: remapping/device changes update the label live.
       Unknown controls use button/axis identifiers; unavailable is UNBOUND.
       This is presentation only; games still use logical button enums. */
    void (*button_label)(void *context, enum chirky_button action,
                         char *text, size_t capacity);
    /* Optional nested CPU scopes. NULL outside a bounded diagnostic capture. */
    void (*profile_scope)(void *context, const char *name, bool begin);
    chirky_asset (*asset_request)(void *context,const char *path,enum chirky_asset_type type);
    enum chirky_asset_state (*asset_status)(void *context,chirky_asset asset);
    struct chirky_asset_view (*asset_data)(void *context,chirky_asset asset);
    void (*asset_release)(void *context,chirky_asset asset);
    /* IMAGE source rectangles use top-left RGBA8 coordinates. Destination
       coordinates use the bottom-left logical viewport above. Source and
       destination sizes may differ and are nearest sampled, but pixel art
       should normally use width==sw and height==sh to preserve 1:1 texels. */
    void (*draw_sprite)(void *context,chirky_asset image,int x,int y,int width,int height,
                        int sx,int sy,int sw,int sh,unsigned char r,unsigned char g,
                        unsigned char b,unsigned char a,bool flip_x);
    void (*sound_play)(void *context,chirky_asset sound);
    /* Optional eventually-consistent world-director transport. The host owns
       networking and credentials; games emit bounded JSON events and consume
       opaque, revisioned UTF-8 state without blocking a frame. */
    bool (*director_connect)(void *context,const char *url,const char *game,const char *world);
    bool (*director_event)(void *context,const char *json,size_t size);
    size_t (*director_state)(void *context,uint32_t after_revision,char *text,
                             size_t capacity,uint32_t *revision);
    /* Optional local persistent records, isolated by game and key. Names use
       letters, digits, '-' or '_', at most 95 bytes. Records are 1..65536 bytes.
       Read returns 0 if missing, invalid, unavailable or larger than capacity.
       Write replaces one record atomically and reports whether it was saved. */
    size_t (*save_read)(void *context,const char *game,const char *key,void *data,size_t capacity);
    bool (*save_write)(void *context,const char *game,const char *key,const void *data,size_t size);
    /* Optional GPU mesh service. count is a multiple of 3, at most 12288.
       Consumes vertices synchronously; does not retain the pointer. Calls are
       composited in submission order with sprites/rectangles. ambient: [0,1].
       Returns false when unsupported/invalid; no software rasterizer fallback. */
    bool (*draw_mesh)(void *context,const struct chirky_mesh_vertex *vertices,size_t count,float ambient);
    /* Copy a tightly packed top-down RGBA8 image into a READY, immutable asset.
       Intended for load-time atlases, not per-frame uploads. Returns 0 on invalid
       input or exhaustion. Release through asset_release; normal IMAGE lifetime. */
    chirky_asset (*image_create)(void *context,unsigned width,unsigned height,const void *rgba,size_t size);
    /* Same 5x7 font/advance as draw_text, with a black one-logical-pixel outline
       independent of scale. Optional; callers may compose the outline otherwise. */
    void (*draw_text_outlined)(void *context,int x,int y,const char *text,int scale,
                              unsigned char r,unsigned char g,unsigned char b);
    /* Camera-scaled sprite: each texel edge is rounded after x/y + edge*scale.
       Finite logical coordinates, uniform scale [0.25,16]; source/tint/flip as
       draw_sprite. Host applies its viewport offset, never the game. */
    void (*draw_sprite_projected)(void *context,chirky_asset image,float x,float y,float scale,
                                 int sx,int sy,int sw,int sh,unsigned char r,unsigned char g,
                                 unsigned char b,unsigned char a,bool flip_x);
    /* Optional linear gain: 0 silent, 100 unity; values above 100 clamp.
       Same lifetime and voice limits as sound_play. */
    void (*sound_play_volume)(void *context,chirky_asset sound,unsigned volume_percent);
    /* Interface service (ABI 18). Optional as a group: include chirky_ui.h and
       test chirky_ui_available() once. Coordinates are logical pixels with a
       bottom-left origin, clipped and offset by the host like every other draw.
       Draw the interface after the scene; consecutive calls share one batch.

       ui_text draws NUL-terminated UTF-8 with the pen starting at x. baseline
       is the row the letters stand on: a capital's lowest row of pixels is
       row baseline, and a descender reaches below it. Returns the pen's x
       after the last character. colour.a==0 draws nothing and returns the
       same value: that is how text is measured. Supports ASCII 32-126, the
       typographic quotes, ellipsis, middle dot, multiplication sign, e-acute,
       en and em dash, and arrows U+2190-2193; anything else draws '?'. */
    int (*ui_text)(void *context,enum chirky_ui_font font,int x,int baseline,
                   const char *text,struct chirky_ui_colour colour);
    /* Draws one panel: shadow, fill, then ring. The pointer is not retained.
       A panel smaller than 8x8 is not drawn. */
    void (*ui_panel)(void *context,const struct chirky_ui_panel *panel);
    /* Draws a round cap, 11 pixels tall, printed in white with button_label's
       text for action on the most recently used device. x,y is its bottom-left
       corner. One letter gives an 11-pixel circle; a longer label widens it.
       Returns the width. colour.a==0 draws nothing and returns the same width. */
    int (*ui_button_cap)(void *context,enum chirky_button action,int x,int y,
                         struct chirky_ui_colour colour);
    /* GPU service (ABI 19). Optional as a pair: include chirky_gpu.h, which
       has the rules in full, and test chirky_gpu_available() once.

       gpu_begin, inside render() only, draws everything the game has asked
       the host to draw so far, fills in frame and hands the graphics context
       to the game: until gpu_end the game issues its own GL calls and the
       host's drawing calls must not be used. Returns false, with nothing
       handed over, outside render() or when frame is NULL.

       gpu_end hands the context back. The host restores the state its own
       drawing needs, so drawing calls made after it appear over the game's
       picture. A render() that returns without it is ended by the host. */
    bool (*gpu_begin)(void *context,struct chirky_gpu_frame *frame);
    void (*gpu_end)(void *context);
    /* Sound a game makes itself (ABI 20), for what is not a file: a tone it
       synthesises, a slice of a larger recording. Optional as a pair; test
       both for NULL.

       sound_play_samples plays mono signed 16-bit samples at `rate` frames a
       second (8000 to 48000), at sound_play_volume's gain, mixed with every
       other sound. The host copies them before it returns: the memory is the
       caller's again at once. At most CHIRKY_SOUND_SAMPLES_MAX frames. Every
       call is a voice of its own, so two calls with the same samples sound
       twice; the host's voice limit is shared with sound_play. Returns the
       voice, for sound_stop, or 0 when nothing will sound (no output, muted,
       an argument out of range, too many requests at once).

       sound_stop ends that voice within a few milliseconds, faded so that it
       does not click. A voice that has ended, an unknown one and 0 are
       ignored. Voice numbers are not reused while a game is loaded, and
       every voice ends when it is unloaded. Call both from update() or
       render(). */
    unsigned (*sound_play_samples)(void *context,const int16_t *samples,size_t frames,
                                   unsigned rate,unsigned volume_percent);
    void (*sound_stop)(void *context,unsigned voice);
};

static inline void chirky_scope(const struct chirky_host_api *api,const char *name,bool begin)
{
    if(api->profile_scope)api->profile_scope(api->context,name,begin);
}

struct chirky_game_api {
    unsigned int abi_version;
    bool (*init)(const struct chirky_host_api *host, const char *config_path);
    void (*shutdown)(void);
    void (*update)(const struct chirky_input *input);
    void (*render)(void);
};

typedef const struct chirky_game_api *(*chirky_game_entry_fn)(void);

#endif
