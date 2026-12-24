#include "chirky.h"
#include "input_bindings.h"
#include "controller_profiles.h"
#include "rect_renderer.h"
#include "frame_timing.h"
#include "gpu_timing.h"
#include "profile.h"
#include "trace.h"
#include "asset_store.h"
#include "audio_mixer.h"
#include "director_client.h"
#include "save_store.h"
#include "image_cache.h"
#include "ui_gpu.h"
#include "runtime.h"
#include "viewport.h"
#include "asset_file.h"
#include "input_gate.h"
#include "console_ui.h"
#include "drawing.h"
#include "console.h"
#include "launcher_config.h"
#include "launcher_wordmark.h"
#include "splash_art.h"
#include "build_id.h"
#include "link.h"
#include "link_socket.h"

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Minimal ABI declarations keep the Raspberry Pi OS Lite build offline. */
#define DRM_DISPLAY_MODE_LEN 32
#define DRM_MODE_CONNECTED 1
#define DRM_MODE_PAGE_FLIP_EVENT 0x01
#define DRM_EVENT_CONTEXT_VERSION 2
#define DRM_FORMAT_XRGB8888 0x34325258u

typedef struct drm_mode_modeinfo {
    uint32_t clock;
    uint16_t hdisplay, hsync_start, hsync_end, htotal, hskew;
    uint16_t vdisplay, vsync_start, vsync_end, vtotal, vscan;
    uint32_t vrefresh, flags, type;
    char name[DRM_DISPLAY_MODE_LEN];
} drmModeModeInfo;

typedef struct drm_mode_res {
    int count_fbs;
    uint32_t *fbs;
    int count_crtcs;
    uint32_t *crtcs;
    int count_connectors;
    uint32_t *connectors;
    int count_encoders;
    uint32_t *encoders;
    uint32_t min_width, max_width, min_height, max_height;
} drmModeRes;

typedef struct drm_mode_connector {
    uint32_t connector_id, encoder_id, connector_type, connector_type_id;
    int connection;
    uint32_t mmWidth, mmHeight;
    int subpixel, count_modes;
    drmModeModeInfo *modes;
    int count_props;
    uint32_t *props;
    uint64_t *prop_values;
    int count_encoders;
    uint32_t *encoders;
} drmModeConnector;

typedef struct drm_mode_encoder {
    uint32_t encoder_id, encoder_type, crtc_id, possible_crtcs, possible_clones;
} drmModeEncoder;

typedef struct drm_mode_crtc {
    uint32_t crtc_id, buffer_id, x, y, width, height;
    int mode_valid;
    drmModeModeInfo mode;
    int gamma_size;
} drmModeCrtc;

typedef struct drm_event_context {
    int version;
    void (*vblank_handler)(int, unsigned int, unsigned int, unsigned int, void *);
    void (*page_flip_handler)(int, unsigned int, unsigned int, unsigned int, void *);
} drmEventContext;

extern drmModeRes *drmModeGetResources(int fd);
extern void drmModeFreeResources(drmModeRes *ptr);
extern drmModeConnector *drmModeGetConnector(int fd, uint32_t connector_id);
extern void drmModeFreeConnector(drmModeConnector *ptr);
extern drmModeEncoder *drmModeGetEncoder(int fd, uint32_t encoder_id);
extern void drmModeFreeEncoder(drmModeEncoder *ptr);
extern drmModeCrtc *drmModeGetCrtc(int fd, uint32_t crtc_id);
extern void drmModeFreeCrtc(drmModeCrtc *ptr);
extern int drmModeAddFB2(int fd, uint32_t width, uint32_t height,
                         uint32_t pixel_format, const uint32_t bo_handles[4],
                         const uint32_t pitches[4], const uint32_t offsets[4],
                         uint32_t *buf_id, uint32_t flags);
extern int drmModeRmFB(int fd, uint32_t buffer_id);
extern int drmModeSetCrtc(int fd, uint32_t crtc_id, uint32_t buffer_id,
                          uint32_t x, uint32_t y, uint32_t *connectors,
                          int count, drmModeModeInfo *mode);
extern int drmModePageFlip(int fd, uint32_t crtc_id, uint32_t fb_id,
                           uint32_t flags, void *user_data);
extern int drmHandleEvent(int fd, drmEventContext *evctx);
extern int drmSetMaster(int fd);
extern int drmDropMaster(int fd);

#define GBM_BO_USE_SCANOUT (1u << 0)
#define GBM_BO_USE_RENDERING (1u << 2)
struct gbm_device;
struct gbm_surface;
struct gbm_bo;
union gbm_bo_handle { void *ptr; int32_t s32; uint32_t u32; uint64_t u64; };
extern struct gbm_device *gbm_create_device(int fd);
extern void gbm_device_destroy(struct gbm_device *gbm);
extern struct gbm_surface *gbm_surface_create(struct gbm_device *gbm,
                                               uint32_t width, uint32_t height,
                                               uint32_t format, uint32_t flags);
extern void gbm_surface_destroy(struct gbm_surface *surface);
extern struct gbm_bo *gbm_surface_lock_front_buffer(struct gbm_surface *surface);
extern void gbm_surface_release_buffer(struct gbm_surface *surface, struct gbm_bo *bo);
extern uint32_t gbm_bo_get_width(struct gbm_bo *bo);
extern uint32_t gbm_bo_get_height(struct gbm_bo *bo);
extern uint32_t gbm_bo_get_stride(struct gbm_bo *bo);
extern union gbm_bo_handle gbm_bo_get_handle(struct gbm_bo *bo);
extern void *gbm_bo_get_user_data(struct gbm_bo *bo);
extern void gbm_bo_set_user_data(struct gbm_bo *bo, void *data,
                                  void (*destroy_user_data)(struct gbm_bo *, void *));

typedef void *EGLDisplay;
typedef void *EGLConfig;
typedef void *EGLContext;
typedef void *EGLSurface;
typedef void *EGLNativeDisplayType;
typedef void *EGLNativeWindowType;
typedef int32_t EGLint;
typedef uint32_t EGLBoolean;
typedef uint32_t EGLenum;
#define EGL_NONE 0x3038
#define EGL_RED_SIZE 0x3024
#define EGL_GREEN_SIZE 0x3023
#define EGL_BLUE_SIZE 0x3022
#define EGL_ALPHA_SIZE 0x3021
#define EGL_SURFACE_TYPE 0x3033
#define EGL_WINDOW_BIT 0x0004
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_OPENGL_ES2_BIT 0x0004
#define EGL_CONTEXT_CLIENT_VERSION 0x3098
#define EGL_OPENGL_ES_API 0x30A0
#define EGL_PLATFORM_GBM_KHR 0x31D7
#define EGL_NO_DISPLAY ((EGLDisplay)0)
#define EGL_NO_CONTEXT ((EGLContext)0)
#define EGL_NO_SURFACE ((EGLSurface)0)
extern EGLDisplay eglGetDisplay(EGLNativeDisplayType display_id);
extern EGLDisplay eglGetPlatformDisplay(EGLenum platform, void *native_display,
                                         const EGLint *attrib_list);
extern EGLBoolean eglInitialize(EGLDisplay display, EGLint *major, EGLint *minor);
extern EGLBoolean eglTerminate(EGLDisplay display);
extern EGLBoolean eglBindAPI(EGLenum api);
extern EGLBoolean eglChooseConfig(EGLDisplay display, const EGLint *attrib_list,
                                   EGLConfig *configs, EGLint config_size,
                                   EGLint *num_config);
extern EGLContext eglCreateContext(EGLDisplay display, EGLConfig config,
                                    EGLContext share_context, const EGLint *attrib_list);
extern EGLBoolean eglDestroyContext(EGLDisplay display, EGLContext context);
extern EGLSurface eglCreateWindowSurface(EGLDisplay display, EGLConfig config,
                                          EGLNativeWindowType win,
                                          const EGLint *attrib_list);
extern EGLBoolean eglDestroySurface(EGLDisplay display, EGLSurface surface);
extern EGLBoolean eglMakeCurrent(EGLDisplay display, EGLSurface draw,
                                  EGLSurface read, EGLContext context);
extern EGLBoolean eglSwapInterval(EGLDisplay display, EGLint interval);
extern EGLBoolean eglSwapBuffers(EGLDisplay display, EGLSurface surface);
extern EGLint eglGetError(void);
extern gpu_proc eglGetProcAddress(const char *name);
extern const unsigned char *glGetString(unsigned int name);

typedef int32_t GLsizei;
typedef int32_t GLint;
typedef uint32_t GLenum;
typedef uint32_t GLbitfield;
typedef float GLfloat;
typedef unsigned char GLubyte;
#define GL_COLOR_BUFFER_BIT 0x00004000u
#define GL_SCISSOR_TEST 0x0C11u
#define GL_RGB 0x1907u
#define GL_RGBA 0x1908u
#define GL_RENDERER 0x1F01u
#define GL_VERSION 0x1F02u
#define GL_UNSIGNED_BYTE 0x1401u
extern void glViewport(GLint x, GLint y, GLsizei width, GLsizei height);
extern void glClearColor(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
extern void glClear(GLbitfield mask);
extern void glEnable(GLenum cap);
extern void glDisable(GLenum cap);
extern void glScissor(GLint x, GLint y, GLsizei width, GLsizei height);
extern void glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                         GLenum format, GLenum type, void *pixels);

#include "local_input.h"
#define MAX_INPUTS 32
#define MAX_GAMES 32
#define HOST_CONFIG_PATH "config/host.conf"

struct input_device {
    int fd;
    int event_index;
    uint32_t connection_id;
    char model[40];
    bool snes_adapter;
    unsigned pending;
    bool controller;
    char name[128];
    bool keys[KEY_MAX + 1];
    int abs_values[ABS_MAX + 1];
    int abs_minimums[ABS_MAX + 1];
    int abs_maximums[ABS_MAX + 1];
    int abs_flats[ABS_MAX + 1];
    bool abs_centred[ABS_MAX + 1];
};

struct framebuffer { int drm_fd; uint32_t fb_id; };

struct input_set {
    struct input_device devices[MAX_INPUTS];
    int count;
    bool previous_buttons[CHIRKY_BUTTON_COUNT];
    bool pending_buttons[CHIRKY_BUTTON_COUNT];
    bool keys[KEY_MAX + 1];
    bool pressed[KEY_MAX + 1];
    struct chirky_input state;
    struct local_input_bank local;
    uint32_t next_connection_id;
    uint64_t next_scan;
    bool hotplug;
    unsigned keyboard_pending[2];
};

struct game_record {
    char id[64];
    char name[128];
    char description[256];
    char module_path[512];
    char config_path[512];
    bool diagnostic;
    bool gpu; /* gpu=1: draws through the GPU service */
    int launcher_order;
};

struct host {
    struct splash_art launcher_art;
    int drm_fd;
    uint32_t connector_id, crtc_id;
    drmModeModeInfo mode;
    drmModeCrtc *saved_crtc;
    struct gbm_device *gbm;
    struct gbm_surface *gbm_surface;
    struct gbm_bo *front_bo;
    EGLDisplay egl_display;
    EGLContext egl_context;
    EGLSurface egl_surface;
    struct input_set inputs;
    struct game_record games[MAX_GAMES];
    int game_count;
    struct chirky_console console;
    void *game_library;
    struct chirky_runtime runtime;
    /* GPU service: inside the game's render(), and the game has the context. */
    bool game_rendering,gpu_lent;
    const struct game_record *active_game;
    struct chirky_host_api api;
    int control_fd;
    /* The developer's link (src/link.h); reach it through host_link().
       link_asker: one more than the client whose command is being carried
       out, 0 for the control pipe's. link_snapshot: a client is owed the
       next frame. */
    struct chirky_link link;
    struct link_socket link_socket;
    int link_asker,link_snapshot_client;
    bool link_snapshot;
    unsigned link_snapshot_id;
    char status_line[640];
    bool flip_pending;
    /* A game drawing with the GPU service is presented two frames ahead: a
       frame is drawn while the frame before it is kept and the one before
       that waits for its refresh. ahead_bo is the waiting frame's buffer
       and kept_bo the kept one's. */
    struct gbm_bo *ahead_bo,*kept_bo;
    /* Refreshes shown since the last update: one update is one refresh, so a
       missed refresh is made up instead of slowing the game down. */
    unsigned owed_updates;
    unsigned long updates_total;
    bool running;
    pid_t sound_pid;
    unsigned int snapshot_sequence;
    unsigned long frame_number;
    struct rect_renderer renderer;
    unsigned int submitted_rectangles;
    struct frame_timing timing;
    struct gpu_timing gpu_timing;
    struct profile profile;
    struct trace_capture trace;
    struct asset_store *assets;
    struct director_client *director;
    struct audio_mixer *audio;
    char audio_device[128];
    enum audio_mixer_state audio_state;
    bool audio_reported;
    chirky_asset sound_pins[ASSET_STORE_SLOTS];
    size_t sound_pin_count;
    /* The last voice sound_play_samples gave out. */
    unsigned sound_voice;
    struct image_cache images;
    struct ui_gpu ui;
    const struct game_record *pending_game;
    uint64_t loading_started;
    bool frame_timing_enabled;
    char boot_game_id[64];
    struct controller_binding bindings[CHIRKY_BUTTON_COUNT];
    struct controller_binding keyboard_bindings[CHIRKY_BUTTON_COUNT];
    struct controller_binding keyboard2_bindings[CHIRKY_BUTTON_COUNT];
    struct controller_profiles controller_profiles;
    uint32_t last_controller_id;
    bool last_keyboard;
    enum controller_profile controller_labels;
    int safe_x,safe_y,safe_offset_x,safe_offset_y;
    /* Settings a console may offer (docs/console-guide.md): the television's
       picture timing and where sound comes out. tv is the saved choice and
       tv_active the one the display is running. */
    bool tv_supported,sound_output_supported;
    int tv,tv_active,sound_output;
    drmModeModeInfo tv_base;
    char device_name[80];
    /* The id in the installed build.json; empty when there is none. */
    char build[32];
};

/* Picture timings a television may need, as the horizontal front porch and
   sync pulse in pixel clocks. The first is the mode the board starts in.
   A Sony Trinitron shows a green cast and buzzes on the standard pulse; one
   clock more on its leading edge clears both (H 10 of the sweep recorded in
   docs/console-guide.md). */
static const struct tv_timing { const char *id,*name; int front,pulse; } tv_timings[]={
    {"standard","Standard",16,32},{"sony","Sony Trinitron",15,33}};
enum { TV_TIMINGS=sizeof(tv_timings)/sizeof(tv_timings[0]) };
/* Sound leaves on the PWM pins the board routes to the television's SCART
   lead (GPIO 18 and 19) or on the Pi's own 3.5 mm socket (GPIO 40 and 41). */
static const struct sound_output { const char *id,*name; } sound_outputs[]={
    {"tv","TV"},{"jack","Speaker socket"}};
enum { SOUND_OUTPUTS=sizeof(sound_outputs)/sizeof(sound_outputs[0]) };

static struct input_device *controller_by_id(struct host *host,uint32_t id)
{
    for(int i=0;i<host->inputs.count;i++) {
        struct input_device *d=&host->inputs.devices[i];
        if(d->fd>=0 && d->controller && d->connection_id==id)return d;
    }
    return NULL;
}
static const struct saved_controller *device_saved_profile(const struct host *host,const struct input_device *d)
{
    for(unsigned i=0;i<host->controller_profiles.count;i++)
        if(!strcmp(host->controller_profiles.items[i].model,d->model))return &host->controller_profiles.items[i];
    return NULL;
}
static const struct controller_binding *device_bindings(const struct host *host,const struct input_device *d)
{
    const struct saved_controller *saved=device_saved_profile(host,d);
    if(saved)return saved->bindings;
    /* Preserve the installed Pico's old config, without applying it to unrelated models. */
    return d->snes_adapter?host->bindings:snes_bindings;
}
static enum controller_profile device_label_profile(const struct host *host,const struct input_device *d)
{
    const struct saved_controller *saved=device_saved_profile(host,d);
    return saved?saved->profile:(d->snes_adapter?host->controller_labels:CONTROLLER_SNES);
}
static int controller_info_service(void *context,uint32_t id,char *name,size_t size)
{
    struct host *host=context;struct input_device *d=controller_by_id(host,id);
    if(!d)return -1;
    snprintf(name,size,"%s",d->name);
    return device_label_profile(host,d);
}
static enum mapping_save_result save_controller_service(void *context,uint32_t id,
    enum controller_profile profile,const struct controller_binding *bindings)
{
    struct host *host=context;struct input_device *d=controller_by_id(host,id);
    if(!d)return MAPPING_FAILED;
    struct controller_binding preset[CHIRKY_BUTTON_COUNT];
    if(!bindings){default_bindings(preset);bindings=preset;}
    return controller_profiles_save(&host->controller_profiles,d->model,profile,bindings)?MAPPING_SAVED:MAPPING_FAILED;
}

static volatile sig_atomic_t stop_requested;
static volatile sig_atomic_t snapshot_requested;
static uint64_t monotonic_us(void);
static unsigned int frame_budget_us(const struct host *host);

static chirky_asset request_asset(void *context,const char *path,enum chirky_asset_type type)
{ return asset_store_request(((struct host *)context)->assets,path,type); }
static enum chirky_asset_state status_asset(void *context,chirky_asset asset)
{ return asset_store_state(((struct host *)context)->assets,asset); }
static struct chirky_asset_view data_asset(void *context,chirky_asset asset)
{ return asset_store_view(((struct host *)context)->assets,asset); }
static void release_asset(void *context,chirky_asset asset)
{ asset_store_release(((struct host *)context)->assets,asset); }
static chirky_asset create_image(void *context,unsigned w,unsigned h,const void *rgba,size_t size)
{ return asset_store_image_create(((struct host *)context)->assets,w,h,rgba,size); }
static void draw_sprite(void *context,chirky_asset image,int x,int y,int w,int h,
    int sx,int sy,int sw,int sh,unsigned char r,unsigned char g,unsigned char b,unsigned char a,bool flip)
{
    struct host *host=context;
    image_cache_draw(&host->images,&host->renderer,&host->api,image,x,y,w,h,sx,sy,sw,sh,r,g,b,a,flip,
        host->safe_x+host->safe_offset_x,host->safe_y+host->safe_offset_y);
}
static void sound_play_volume(void *context,chirky_asset sound,unsigned volume_percent)
{
    struct host *host=context;
    chirky_scope(&host->api,"audio.enqueue",true);
    if(volume_percent && host->audio && asset_store_state(host->assets,sound)==CHIRKY_ASSET_READY) {
        struct chirky_asset_view view=asset_store_view(host->assets,sound);
        size_t i=0;
        while(i<host->sound_pin_count && host->sound_pins[i]!=sound)i++;
        if(i==host->sound_pin_count && i<ASSET_STORE_SLOTS && view.rate && view.channels &&
            asset_store_retain(host->assets,sound))host->sound_pins[host->sound_pin_count++]=sound;
        if(i<host->sound_pin_count)audio_mixer_play_volume(host->audio,view.data,view.size,view.rate,view.channels,volume_percent);
    }
    chirky_scope(&host->api,"audio.enqueue",false);
}

static void sound_play(void *context,chirky_asset sound)
{ sound_play_volume(context,sound,100); }

static unsigned sound_play_samples(void *context,const int16_t *samples,size_t frames,
                                   unsigned rate,unsigned volume_percent)
{
    struct host *host=context;
    if(!host->audio || !samples || !frames || frames>CHIRKY_SOUND_SAMPLES_MAX ||
        rate<8000 || rate>48000 || !volume_percent)return 0;
    chirky_scope(&host->api,"audio.enqueue",true);
    /* The mixer's worker reads the samples long after this returns, so it
       gets a copy of its own, which it frees. */
    int16_t *copy=malloc(frames*sizeof(*copy));
    unsigned voice=0;
    if(copy) {
        memcpy(copy,samples,frames*sizeof(*copy));
        voice=++host->sound_voice;
        if(!voice)voice=++host->sound_voice;
        if(!audio_mixer_play_owned(host->audio,copy,frames,rate,volume_percent,voice))voice=0;
    }
    chirky_scope(&host->api,"audio.enqueue",false);
    return voice;
}

static void sound_stop(void *context,unsigned voice)
{
    struct host *host=context;
    if(voice)audio_mixer_cancel(host->audio,voice);
}

static bool director_connect_api(void *context, const char *url,
                                 const char *game, const char *world)
{
    struct host *host = context;
    return host->director && director_client_connect(host->director, url, game, world);
}

static bool director_event_api(void *context, const char *json, size_t size)
{
    struct host *host = context;
    return host->director && director_client_emit(host->director, json, size);
}

static size_t director_state_api(void *context, uint32_t after_revision,
                                 char *text, size_t capacity, uint32_t *revision)
{
    struct host *host = context;
    return host->director ? director_client_state(host->director, after_revision,
                                                   text, capacity, revision) : 0;
}

static void capture_scope(void *context,const char *name,bool begin)
{
    struct host *host=context;
    trace_scope(&host->trace,name,begin,host->submitted_rectangles);
}

static void block_transition_input(struct host *host)
{
    chirky_console_block(&host->console);
    memset(host->inputs.pending_buttons,0,sizeof(host->inputs.pending_buttons));
    memset(host->inputs.state.button_pressed,0,sizeof(host->inputs.state.button_pressed));
    memset(host->inputs.pressed,0,sizeof(host->inputs.pressed));
}

static enum console_screen current_screen(const struct host *host)
{ return chirky_console_screen(&host->console); }

static void on_stop(int signal_number) { (void)signal_number; stop_requested = 1; }
static void on_snapshot(int signal_number) { (void)signal_number; snapshot_requested = 1; }

static char *trim(char *text)
{
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') ++text;
    char *end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t' ||
                          end[-1] == '\r' || end[-1] == '\n')) --end;
    *end = '\0';
    return text;
}

static void copy_text(char *destination, size_t capacity, const char *source)
{
    if (capacity > 0) snprintf(destination, capacity, "%s", source);
}

static const char *const button_config_keys[CHIRKY_BUTTON_COUNT] = {
    "bind_left", "bind_right", "bind_up", "bind_down",
    "bind_primary", "bind_secondary", "bind_start", "bind_menu"
};


static const char *const keyboard_config_keys[CHIRKY_BUTTON_COUNT] = {
    "key_left", "key_right", "key_up", "key_down",
    "key_primary", "key_secondary", "key_start", "key_menu"
};

static int binding_button_for_key(const char *key)
{
    for (int i=0;i<CHIRKY_BUTTON_COUNT;i++) {
        if (!strcmp(key,button_config_keys[i])) return i;
        if (!strcmp(key,keyboard_config_keys[i])) return i+CHIRKY_BUTTON_COUNT;
    }
    return -1;
}

static int player_binding_for_key(const char *key)
{
    if (strncmp(key,"p1_",3) && strncmp(key,"p2_",3)) return -1;
    for (int b=0;b<CHIRKY_BUTTON_COUNT;b++)
        if (!strcmp(key+3,keyboard_config_keys[b])) return (key[1]-'1')*CHIRKY_BUTTON_COUNT+b;
    return -1;
}

/* Read old action mappings once, then save only Chirky input names. */
static int legacy_binding_for_key(const char *key)
{
    const char *names[]={"bind_jump","bind_dash","bind_confirm","bind_menu",
                         "key_jump","key_dash","key_confirm","key_menu"};
    for (int i=0;i<8;i++) if (!strcmp(key,names[i])) return i;
    return -1;
}

/* -2 identifies retired SNES bindings, removed on the next save. */
static int snes_binding_for_key(const char *key)
{
    int offset;
    if (!strncmp(key,"bind_",5)) { offset=0; key+=5; }
    else if (!strncmp(key,"key_",4)) { offset=CHIRKY_BUTTON_COUNT; key+=4; }
    else return -1;
    if (!strcmp(key,"b")) return offset+CHIRKY_BUTTON_PRIMARY;
    if (!strcmp(key,"y")) return offset+CHIRKY_BUTTON_SECONDARY;
    if (!strcmp(key,"select")) return offset+CHIRKY_BUTTON_MENU;
    if (!strcmp(key,"a") || !strcmp(key,"x") || !strcmp(key,"l") || !strcmp(key,"r")) return -2;
    return -1;
}

static void write_binding(FILE *file, const char *key, const struct controller_binding *binding)
{
    if (binding->kind==BINDING_KEY) fprintf(file,"%s=key:%u\n",key,binding->code);
    else if (binding->kind==BINDING_ABS) fprintf(file,"%s=abs:%u:%d\n",key,binding->code,binding->direction);
    else fprintf(file,"%s=none\n",key);
}

static bool save_bindings(const struct host *host)
{
    FILE *source=fopen(HOST_CONFIG_PATH,"r"), *target=fopen(HOST_CONFIG_PATH ".tmp","w");
    if (!target) { if (source) fclose(source); return false; }
    char line[512];
    while (source && fgets(line,sizeof(line),source)) {
        char parsed[512]; copy_text(parsed,sizeof(parsed),line);
        char *key=trim(parsed), *separator=strchr(key,'=');
        if (separator) *separator=0;
        key=trim(key);
        if (player_binding_for_key(key)<0 && binding_button_for_key(key)<0 && legacy_binding_for_key(key)<0 && snes_binding_for_key(key)==-1 && strcmp(key,"safe_x") && strcmp(key,"safe_y") && strcmp(key,"safe_offset_x") && strcmp(key,"safe_offset_y") && strcmp(key,"input_version") && strcmp(key,"tv") && strcmp(key,"sound_output"))
            fputs(line,target);
    }
    bool failed=source && ferror(source);
    if (source) fclose(source);
    fputs("\ninput_version=5\n",target);
    fprintf(target,"safe_x=%d\nsafe_y=%d\n",host->safe_x,host->safe_y);
    fprintf(target,"safe_offset_x=%d\nsafe_offset_y=%d\n",host->safe_offset_x,host->safe_offset_y);
    fprintf(target,"tv=%s\n",tv_timings[host->tv].id);
    if(host->sound_output>=0)fprintf(target,"sound_output=%s\n",sound_outputs[host->sound_output].id);
    for (int i=0;i<CHIRKY_BUTTON_COUNT;i++) {
        write_binding(target,button_config_keys[i],&host->bindings[i]);
        write_binding(target,keyboard_config_keys[i],&host->keyboard_bindings[i]);
        char key[64];snprintf(key,sizeof(key),"p2_%s",keyboard_config_keys[i]);
        write_binding(target,key,&host->keyboard2_bindings[i]);
    }
    if (fflush(target)!=0 || fsync(fileno(target))!=0) failed=true;
    if (fclose(target)!=0) failed=true;
    if (!failed && rename(HOST_CONFIG_PATH ".tmp",HOST_CONFIG_PATH)!=0) failed=true;
    if (failed) remove(HOST_CONFIG_PATH ".tmp");
    return !failed;
}

static void clamp_safe_position(struct host *host)
{
    if(host->safe_offset_x < -host->safe_x)host->safe_offset_x=-host->safe_x;
    if(host->safe_offset_x > host->safe_x)host->safe_offset_x=host->safe_x;
    if(host->safe_offset_y < -host->safe_y)host->safe_offset_y=-host->safe_y;
    if(host->safe_offset_y > host->safe_y)host->safe_offset_y=host->safe_y;
}

static void update_safe_area(struct host *host)
{
    clamp_safe_position(host);
    host->console.display=(struct console_display){host->safe_x,host->safe_y,host->safe_offset_x,host->safe_offset_y};
    host->api.screen_width=host->mode.hdisplay-host->safe_x*2;
    host->api.screen_height=host->mode.vdisplay-host->safe_y*2;
}

static void keyboard_name(const struct controller_binding *binding, char *name, size_t capacity)
{
    if (binding->kind==BINDING_NONE) { copy_text(name,capacity,"UNBOUND"); return; }
    const char *label=NULL;
    switch (binding->code) {
        case KEY_UP: label=CHIRKY_ARROW_UP; break; case KEY_DOWN: label=CHIRKY_ARROW_DOWN; break;
        case KEY_LEFT: label=CHIRKY_ARROW_LEFT; break; case KEY_RIGHT: label=CHIRKY_ARROW_RIGHT; break;
        case KEY_ENTER: label="ENTER"; break; case KEY_ESC: label="ESC"; break;
        case KEY_SPACE: label="SPACE"; break; case KEY_TAB: label="TAB"; break;
        case KEY_BACKSPACE: label="BACKSPACE"; break; case KEY_DELETE: label="DELETE"; break;
        case KEY_LEFTALT: label="LEFT ALT"; break; case KEY_RIGHTALT: label="RIGHT ALT"; break;
        case KEY_F1: label="F1"; break; case KEY_F12: label="F12"; break;
        case KEY_LEFTSHIFT: label="LEFT SHIFT"; break; case KEY_RIGHTSHIFT: label="RIGHT SHIFT"; break;
        case KEY_LEFTCTRL: label="LEFT CTRL"; break; case KEY_RIGHTCTRL: label="RIGHT CTRL"; break;
    }
    static const unsigned int letters[]={KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F,KEY_G,KEY_H,KEY_I,KEY_J,KEY_K,KEY_L,KEY_M,KEY_N,KEY_O,KEY_P,KEY_Q,KEY_R,KEY_S,KEY_T,KEY_U,KEY_V,KEY_W,KEY_X,KEY_Y,KEY_Z};
    if (label) { copy_text(name,capacity,label); return; }
    for (int i=0;i<26;i++) if (binding->code==letters[i]) { snprintf(name,capacity,"%c",'A'+i); return; }
    if(binding->code>=KEY_1 && binding->code<=KEY_0){snprintf(name,capacity,"%u",(binding->code-KEY_1+1)%10);return;}
    if(binding->code>=KEY_F1 && binding->code<=KEY_F10){snprintf(name,capacity,"F%u",binding->code-KEY_F1+1);return;}
    if(binding->code==KEY_F11){copy_text(name,capacity,"F11");return;}
    snprintf(name,capacity,"KEY %u",binding->code);
}

/* The legend of a button on the device last used, and what that device is. */
static enum ui_cap_device button_source(struct host *host, enum chirky_button button,
                                        char *text, size_t capacity)
{
    if(button<0 || button>=CHIRKY_BUTTON_COUNT){copy_text(text,capacity,"UNBOUND");return UI_CAP_GENERIC;}
    struct input_device *device=controller_by_id(host,host->last_controller_id);
    if(!device && !host->last_keyboard)
        for(int i=0;i<host->inputs.count;i++)if(host->inputs.devices[i].controller && host->inputs.devices[i].fd>=0){device=&host->inputs.devices[i];break;}
    if(!host->last_keyboard && device && device_bindings(host,device)[button].kind!=BINDING_NONE) {
        enum controller_profile profile=device_label_profile(host,device);
        controller_binding_label(&device_bindings(host,device)[button],profile,text,capacity);
        return profile==CONTROLLER_SNES?UI_CAP_SNES:UI_CAP_GENERIC;
    }
    keyboard_name(&host->keyboard_bindings[button],text,capacity);
    return UI_CAP_KEYBOARD;
}
static void button_label(void *context, enum chirky_button button,
                         char *text, size_t capacity)
{ button_source(context,button,text,capacity); }

static bool draw_mesh(void *context,const struct chirky_mesh_vertex *v,size_t count,float ambient)
{
    struct host *h=context;
    return rect_renderer_mesh(&h->renderer,v,count,ambient,h->safe_x+h->safe_offset_x,
        h->safe_y+h->safe_offset_y,h->api.screen_width,h->api.screen_height);
}

static void fill_rect(void *context, int x, int y, int width, int height,
                      unsigned char red, unsigned char green, unsigned char blue)
{
    struct host *host = context;
    if(!chirky_clip_rect(&host->api,&x,&y,&width,&height))return;
    host->submitted_rectangles++;
    if (host->renderer.program) {
        rect_renderer_rect(&host->renderer,x+host->safe_x+host->safe_offset_x,y+host->safe_y+host->safe_offset_y,width,height,red,green,blue);
        return;
    }
    glEnable(GL_SCISSOR_TEST);
    glScissor(x+host->safe_x+host->safe_offset_x, y+host->safe_y+host->safe_offset_y, width, height);
    glClearColor(red / 255.0f, green / 255.0f, blue / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

static void play_sound(void *context, const char *device, const char *path)
{
    struct host *host = context;
    if(host->assets) {
        chirky_asset asset=asset_store_request(host->assets,path,CHIRKY_ASSET_SOUND);
        sound_play(context,asset);asset_store_release(host->assets,asset);
        return;
    }
    if (host->sound_pid > 0) {
        if (waitpid(host->sound_pid, NULL, WNOHANG) == 0) return;
        host->sound_pid = 0;
    }
    pid_t child = fork();
    if (child == 0) {
        execlp("aplay", "aplay", "-q", "-D", device, path, (char *)NULL);
        _exit(127);
    }
    if (child > 0) host->sound_pid = child;
}

static void power_down_pi(void)
{
    pid_t child = fork();
    if (child == 0) {
        execlp("sudo", "sudo", "-n", "systemctl", "poweroff", (char *)NULL);
        _exit(127);
    }
}

/* Which build is installed here. Whatever installs a build writes build.json
   last, so this names files that are all in place. Read at start and again
   whenever a game or the launcher is loaded on request, which is what an
   install that does not restart the console asks for. */
static void read_build(struct host *host)
{
    char manifest[4096];
    host->build[0]='\0';
    FILE *installed=fopen("build.json","r");
    if(!installed)return;
    build_id_read(manifest,fread(manifest,1,sizeof(manifest),installed),host->build,sizeof(host->build));
    fclose(installed);
}

/* What the console is doing: the link's status line, kept in run/status.json
   for whatever reads it there and sent to every link client. */
static void link_status_service(void *context,struct link_text *out)
{
    const struct host *host=context;
    link_text_format(out,",\"pid\":%ld,\"width\":%u,\"height\":%u,\"refresh\":%u,"
        "\"viewport_width\":%d,\"viewport_height\":%d,\"profiling\":%s,\"tv\":\"%s\",\"sound_output\":\"%s\"",
        (long)getpid(),host->mode.hdisplay,host->mode.vdisplay,host->mode.vrefresh,
        host->api.screen_width,host->api.screen_height,
        host->frame_timing_enabled || host->trace.spans?"true":"false",
        host->tv_supported?tv_timings[host->tv_active].id:"",
        host->sound_output_supported?sound_outputs[host->sound_output<0?0:host->sound_output].id:"");
}
static struct chirky_link *host_link(struct host *host);
static void write_status(struct host *host)
{
    struct link_text status={0};
    chirky_link_status(host_link(host),&status);
    /* Said already: nothing to write and nobody to tell. */
    if(status.failed || !strcmp(status.data,host->status_line)){link_text_free(&status);return;}
    snprintf(host->status_line,sizeof(host->status_line),"%s",status.data);
    mkdir("run", 0755);
    FILE *file = fopen("run/status.json.tmp", "w");
    if (file != NULL) {
        fwrite(status.data,1,status.size,file);
        fclose(file);
        rename("run/status.json.tmp", "run/status.json");
    }
    link_socket_send(&host->link_socket,-1,status.data,status.size);
    link_text_free(&status);
}

static bool load_manifest(const char *directory, struct game_record *game)
{
    game->launcher_order=1000;
    bool valid=true;
    snprintf(game->config_path, sizeof(game->config_path), "games/%s/game.conf", directory);
    FILE *file = fopen(game->config_path, "r");
    if (file == NULL) return false;
    char line[1024];
    while (fgets(line, sizeof(line), file) != NULL) {
        char *entry = trim(line);
        if (*entry == '\0' || *entry == '#' || *entry == ';') continue;
        char *separator = strchr(entry, '=');
        if (separator == NULL) continue;
        *separator = '\0';
        char *key = trim(entry);
        char *value = trim(separator + 1);
        if (strcmp(key, "id") == 0) copy_text(game->id, sizeof(game->id), value);
        else if (strcmp(key, "name") == 0) copy_text(game->name, sizeof(game->name), value);
        else if (strcmp(key, "description") == 0)
            copy_text(game->description, sizeof(game->description), value);
        else if (strcmp(key, "module") == 0)
            copy_text(game->module_path, sizeof(game->module_path), value);
        else if (strcmp(key, "launcher_order") == 0) {
            char *end;long order=strtol(value,&end,10);
            if(!*value || *end || order<0 || order>1000000)valid=false;
            else game->launcher_order=(int)order;
        }
        else if (strcmp(key, "role") == 0) {
            if (strcmp(value,"game") && strcmp(value,"diagnostic")) valid=false;
            game->diagnostic = strcmp(value, "diagnostic") == 0;
        }
        else if (strcmp(key, "gpu") == 0) {
            if (strcmp(value,"0") && strcmp(value,"1")) valid=false;
            game->gpu = !strcmp(value,"1");
        }
    }
    fclose(file);
    return valid && !strcmp(game->id,directory) && game->name[0] && game->module_path[0];
}

static int compare_games(const void *left, const void *right)
{
    const struct game_record *a=left,*b=right;
    if(a->diagnostic!=b->diagnostic)return a->diagnostic-b->diagnostic;
    if(a->launcher_order!=b->launcher_order)return a->launcher_order-b->launcher_order;
    return strcmp(a->name,b->name);
}

/* Discovery places the settings utility after all playable games. */


static void configure_console(struct host *host);
static void load_launcher(struct host *host)
{
    configure_console(host);
    struct console_game games[MAX_GAMES];
    for(int i=0;i<host->game_count;i++)games[i]=(struct console_game){host->games[i].id,host->games[i].name,host->games[i].diagnostic};
    chirky_console_catalog(&host->console,games,host->game_count,CONSOLE_CAN_POWER|CONSOLE_CAN_DISPLAY|CONSOLE_CAN_TIMING|
        (host->tv_supported?CONSOLE_CAN_TV:0)|(host->sound_output_supported?CONSOLE_CAN_SOUND_OUTPUT:0));
    launcher_read(&host->console.launcher,"config/launcher.conf");
    chirky_console_device_rows(&host->console);
}
static void ensure_launcher(struct host *host) {
    if(!host->console.launcher.count)load_launcher(host);
    if(host->console.selected_game<0 || host->console.selected_game>=launcher_count(&host->console.launcher,false))host->console.selected_game=0;
    if(host->console.settings_option<0 || host->console.settings_option>launcher_count(&host->console.launcher,true))host->console.settings_option=0;
}

static void discover_games(struct host *host)
{
    DIR *games = opendir("games");
    if (games == NULL) return;
    struct dirent *entry;
    while (host->game_count < MAX_GAMES && (entry = readdir(games)) != NULL) {
        if (entry->d_name[0] == '.') continue;
        struct game_record candidate = {0};
        if (load_manifest(entry->d_name, &candidate))
            host->games[host->game_count++] = candidate;
    }
    closedir(games);
    qsort(host->games,host->game_count,sizeof(host->games[0]),compare_games);
    printf("Discovered %d game(s).\n", host->game_count);
}

static bool load_game(struct host *host, int index);

static bool keyboard_binding_valid(struct controller_binding binding)
{
    return binding.kind==BINDING_NONE || (binding.kind==BINDING_KEY && binding.code<BTN_MISC &&
        binding.code!=KEY_F1 && binding.code!=KEY_F12);
}

static bool same_binding(struct controller_binding a, struct controller_binding b)
{
    return a.kind!=BINDING_NONE && a.kind==b.kind && a.code==b.code && a.direction==b.direction;
}

static bool player_binding_conflict(struct controller_binding binding,int action,const struct controller_binding *other)
{
    for(int j=0;j<CHIRKY_BUTTON_COUNT;j++)
        if(same_binding(binding,other[j]) && !(action==j && action>=CHIRKY_BUTTON_START))return true;
    return false;
}
static bool player_maps_conflict(const struct controller_binding *a,const struct controller_binding *b)
{
    for(int i=0;i<CHIRKY_BUTTON_COUNT;i++)if(player_binding_conflict(a[i],i,b))return true;
    return false;
}

static void load_host_config(struct host *host)
{
    controller_profiles_load(&host->controller_profiles);
    default_bindings(host->bindings);
    default_keyboard_bindings(host->keyboard_bindings);
    default_player_keyboard_bindings(host->keyboard2_bindings,1);
    host->controller_labels=CONTROLLER_SNES;
    host->safe_x=CHIRKY_SAFE_X; host->safe_y=CHIRKY_SAFE_Y;
    host->safe_offset_x=host->safe_offset_y=0;
    host->frame_timing_enabled=false;
    host->tv=0;host->sound_output=-1; /* -1: leave the pins as the board set them */
    host->console.timing_start_held=host->console.timing_start_toggled=false;
    int input_version=0;
    struct controller_binding player2[CHIRKY_BUTTON_COUNT];
    default_player_keyboard_bindings(player2,1);
    struct controller_binding legacy[8]={0}, snes[2*CHIRKY_BUTTON_COUNT]={0};
    bool snes_supplied[2*CHIRKY_BUTTON_COUNT]={0};
    bool supplied[2*CHIRKY_BUTTON_COUNT]={0}, old_supplied[8]={0};
    FILE *file=fopen(HOST_CONFIG_PATH,"r");
    if (!file) return;
    char line[512];
    while (fgets(line,sizeof(line),file)) {
        char *key=trim(line), *separator=strchr(key,'=');
        if (!separator || *key=='#' || *key==';') continue;
        *separator=0; key=trim(key); char *value=trim(separator+1);
        if (!strcmp(key,"boot_game")) copy_text(host->boot_game_id,sizeof(host->boot_game_id),value);
        else if (!strcmp(key,"safe_x")) { int n=atoi(value); if (n>=0 && n<=32) host->safe_x=n; }
        else if (!strcmp(key,"safe_y")) { int n=atoi(value); if (n>=0 && n<=24) host->safe_y=n; }
        else if (!strcmp(key,"safe_offset_x")) { int n=atoi(value); if(n>=-32 && n<=32)host->safe_offset_x=n; }
        else if (!strcmp(key,"safe_offset_y")) { int n=atoi(value); if(n>=-24 && n<=24)host->safe_offset_y=n; }
        else if (!strcmp(key,"input_version")) input_version=atoi(value);
        else if (!strcmp(key,"tv")) { for(int i=0;i<TV_TIMINGS;i++)if(!strcmp(value,tv_timings[i].id))host->tv=i; }
        else if (!strcmp(key,"sound_output")) { for(int i=0;i<SOUND_OUTPUTS;i++)if(!strcmp(value,sound_outputs[i].id))host->sound_output=i; }
        else if (!strcmp(key,"controller_labels")) host->controller_labels=
            !strcmp(value,"snes-pico")?CONTROLLER_SNES:CONTROLLER_GENERIC;
        else {
            int button=binding_button_for_key(key), old=legacy_binding_for_key(key), previous=snes_binding_for_key(key);
            struct controller_binding parsed;
            if (!parse_binding(value,&parsed)) continue;
            int player=player_binding_for_key(key);
            if (player>=0 && keyboard_binding_valid(parsed)) {
                if(player>=CHIRKY_BUTTON_COUNT)player2[player-CHIRKY_BUTTON_COUNT]=parsed;
            } else if (button>=0 && (button<CHIRKY_BUTTON_COUNT || keyboard_binding_valid(parsed))) {
                if (button<CHIRKY_BUTTON_COUNT) host->bindings[button]=parsed;
                else host->keyboard_bindings[button-CHIRKY_BUTTON_COUNT]=parsed;
                supplied[button]=true;
            } else if (previous>=0 && (previous<CHIRKY_BUTTON_COUNT || keyboard_binding_valid(parsed))) {
                snes[previous]=parsed; snes_supplied[previous]=true;
            } else if (old>=0 && (old<4 || keyboard_binding_valid(parsed))) {
                legacy[old]=parsed; old_supplied[old]=true;
            }
        }
    }
    fclose(file);
    if (input_version<4) for (int i=0;i<2*CHIRKY_BUTTON_COUNT;i++) {
        if (!snes_supplied[i] || supplied[i]) continue;
        if (i<CHIRKY_BUTTON_COUNT) host->bindings[i]=snes[i];
        else host->keyboard_bindings[i-CHIRKY_BUTTON_COUNT]=snes[i];
        supplied[i]=true;
    }
    if (input_version<3) {
        const int targets[]={CHIRKY_BUTTON_SECONDARY,CHIRKY_BUTTON_PRIMARY,-1,CHIRKY_BUTTON_MENU,
            CHIRKY_BUTTON_COUNT+CHIRKY_BUTTON_SECONDARY,CHIRKY_BUTTON_COUNT+CHIRKY_BUTTON_PRIMARY,
            CHIRKY_BUTTON_COUNT+CHIRKY_BUTTON_START,CHIRKY_BUTTON_COUNT+CHIRKY_BUTTON_MENU};
        for (int i=0;i<8;i++) {
            int target=targets[i];
            if (target<0 || !old_supplied[i] || supplied[target]) continue;
            if (target<CHIRKY_BUTTON_COUNT) host->bindings[target]=legacy[i];
            else host->keyboard_bindings[target-CHIRKY_BUTTON_COUNT]=legacy[i];
            supplied[target]=true;
        }
        /* A legacy Confirm has no separate game button. Dash owns B; if Dash
           was absent, retain custom Confirm as B except the obsolete Start default. */
        if (!supplied[CHIRKY_BUTTON_PRIMARY] && old_supplied[2] &&
            !(input_version<2 && legacy[2].kind==BINDING_KEY && legacy[2].code==BTN_TR2)) {
            host->bindings[CHIRKY_BUTTON_PRIMARY]=legacy[2]; supplied[CHIRKY_BUTTON_PRIMARY]=true;
        }
    }
    if (input_version<4) {
        /* New defaults must not turn a retained custom input into two buttons. */
        for (int source=0;source<2;source++) {
            struct controller_binding *map=source?host->keyboard_bindings:host->bindings;
            bool *explicit=supplied+source*CHIRKY_BUTTON_COUNT;
            for (int i=0;i<CHIRKY_BUTTON_COUNT;i++) if (!explicit[i])
                for (int j=0;j<CHIRKY_BUTTON_COUNT;j++)
                    if (explicit[j] && same_binding(map[i],map[j])) map[i]=(struct controller_binding){0};
        }
    }
    if(input_version>=5)memcpy(host->keyboard2_bindings,player2,sizeof(player2));
    if(input_version<5) {
        const unsigned old[]={KEY_LEFT,KEY_RIGHT,KEY_UP,KEY_DOWN,KEY_X,KEY_Z,KEY_ENTER,KEY_ESC};
        bool old_default=true;
        for(int b=0;b<CHIRKY_BUTTON_COUNT;b++)old_default &= host->keyboard_bindings[b].kind==BINDING_KEY && host->keyboard_bindings[b].code==old[b];
        if(old_default)default_keyboard_bindings(host->keyboard_bindings);
    }
    bool invalid=player_maps_conflict(host->keyboard_bindings,host->keyboard2_bindings);
    for(int i=0;i<CHIRKY_BUTTON_COUNT;i++)for(int j=0;j<i;j++)
        invalid |= same_binding(host->keyboard2_bindings[i],host->keyboard2_bindings[j]);
    if(invalid) {
        default_keyboard_bindings(host->keyboard_bindings);
        default_player_keyboard_bindings(host->keyboard2_bindings,1);
    }
    clamp_safe_position(host);
    host->console.display=(struct console_display){host->safe_x,host->safe_y,host->safe_offset_x,host->safe_offset_y};
}

static bool load_boot_game(struct host *host)
{
    if (!host->boot_game_id[0] || strcmp(host->boot_game_id, "launcher") == 0)
        return false;
    for (int index = 0; index < host->game_count; ++index) {
        if (strcmp(host->games[index].id, host->boot_game_id) == 0) {
            host->console.selected_game = index;
            return load_game(host, index);
        }
    }
    fprintf(stderr, "Configured boot game was not found: %s\n", host->boot_game_id);
    return false;
}


static void unload_game(struct host *host)
{
    host->pending_game=NULL;
    audio_mixer_reset(host->audio);
    for(size_t i=0;i<host->sound_pin_count;i++)asset_store_release(host->assets,host->sound_pins[i]);
    host->sound_pin_count=0;
    chirky_runtime_stop(&host->runtime);
    director_client_disconnect(host->director);
    host->active_game = NULL;
    if (host->game_library != NULL) dlclose(host->game_library);
    host->game_library = NULL;
    if(host->assets) {
        splash_free(&host->launcher_art);
        image_cache_clear(&host->images,&host->renderer);
        asset_store_clear(host->assets);
        splash_load_file_api(&host->launcher_art,&host->api,"assets/launcher/mascot.ppm");
    }
    /* A game's memory goes back to the system when it leaves. Left alone, the
       C library keeps the freed pages for itself: after Buttonbrook that was
       over 100 MB the launcher and every later game still held. */
    malloc_trim(0);
    write_status(host);
}

static bool activate_game(struct host *host,struct game_record *game)
{
    chirky_scope(&host->api,"assets.module",true);
    host->game_library = dlopen(game->module_path, RTLD_NOW | RTLD_LOCAL);
    chirky_scope(&host->api,"assets.module",false);
    if (host->game_library == NULL) {
        fprintf(stderr, "Cannot load %s: %s\n", game->module_path, dlerror());
        return false;
    }
    dlerror();
    void *symbol = dlsym(host->game_library, "chirky_game_entry");
    chirky_game_entry_fn entry = NULL;
    memcpy(&entry, &symbol, sizeof(entry));
    const char *error = dlerror();
    if (error != NULL || entry == NULL) {
        fprintf(stderr, "Invalid game module %s: %s\n", game->module_path,
                error != NULL ? error : "entry point missing");
        return false;
    }
    const struct chirky_game_api *game_api = entry();
    chirky_scope(&host->api,"assets.game_init",true);
    bool initialized=chirky_runtime_start(&host->runtime,game_api,&host->api,
                                          game->config_path);
    chirky_scope(&host->api,"assets.game_init",false);
    if (!initialized) {
        fprintf(stderr, "Game initialization failed: %s\n", game->id);
        return false;
    }
    host->active_game = game;
    if(host->assets) {
        char device[128]="plughw:0,0",line[1024];
        struct chirky_file config=chirky_file_open(&host->api,game->config_path);
        while(config.stream && fgets(line,sizeof(line),config.stream)) {
            char *key=trim(line),*equals=strchr(key,'=');
            if(equals){*equals=0;if(!strcmp(trim(key),"sound_device"))copy_text(device,sizeof(device),trim(equals+1));}
        }
        chirky_file_close(&config);
        if(!host->audio || strcmp(device,host->audio_device) ||
            audio_mixer_get_info(host->audio).state==AUDIO_FAILED) {
            chirky_scope(&host->api,"audio.startup",true);
            audio_mixer_stop(host->audio);host->audio=audio_mixer_start(device);
            chirky_scope(&host->api,"audio.startup",false);
            copy_text(host->audio_device,sizeof(host->audio_device),device);
            host->audio_reported=false;
            if(!host->audio)fprintf(stderr,"Audio unavailable on %s\n",device);
        }
    }
    chirky_console_loaded(&host->console,true);
    printf("Started game: %s\n", game->name);
    write_status(host);
    return true;
}

static bool load_game_platform(void *context,int index)
{
    struct host *host=context;
    if(!host->assets)return activate_game(host,&host->games[index]);
    char directory[1024];copy_text(directory,sizeof(directory),host->games[index].config_path);
    char *slash=strrchr(directory,'/');if(!slash)return false;*slash=0;
    host->loading_started=monotonic_us();
    if(!asset_store_prefetch(host->assets,directory))return false;
    host->pending_game=&host->games[index];write_status(host);return true;
}
static bool load_game(struct host *host,int index)
{
    if(index<0 || index>=host->game_count)return false;
    ensure_launcher(host);
    return chirky_console_launch(&host->console,index,host->games[index].diagnostic);
}

static void finish_loading(struct host *host)
{
    if(!host->pending_game)return;
    enum chirky_asset_state state=asset_store_prefetch_state(host->assets);
    if(state==CHIRKY_ASSET_LOADING)return;
    struct game_record *game=(struct game_record *)host->pending_game;host->pending_game=NULL;
    if(state!=CHIRKY_ASSET_READY) {
        fprintf(stderr,"Asset preparation failed: %s\n",game->id);chirky_console_loaded(&host->console,false);return;
    }
    struct asset_store_metrics metrics=asset_store_get_metrics(host->assets);
    uint64_t began=monotonic_us();
    chirky_scope(&host->api,"assets.activate",true);
    bool ok=activate_game(host,game);
    if(!ok)chirky_console_loaded(&host->console,false);
    chirky_scope(&host->api,"assets.activate",false);
    printf("Assets: game=%s ready=%d load_wall=%.3fms worker_cpu=%.3fms bytes=%llu resident=%zu activate=%.3fms total=%.3fms\n",
        game->id,ok,metrics.wall_ms,metrics.worker_cpu_ms,(unsigned long long)metrics.bytes_read,
        metrics.bytes_resident,(monotonic_us()-began)/1000.0,(monotonic_us()-host->loading_started)/1000.0);
    fflush(stdout);
}

static void poll_audio(struct host *host)
{
    if(!host->audio)return;
    struct audio_mixer_info info=audio_mixer_get_info(host->audio);
    if(info.state==AUDIO_STARTING || (host->audio_reported && host->audio_state==info.state))return;
    host->audio_state=info.state;host->audio_reported=true;
    printf("Audio: device=%s state=%s worker_setup_wall=%.3fms worker_setup_cpu=%.3fms\n",
        host->audio_device,info.state==AUDIO_READY?"ready":"failed",
        info.startup_wall_us/1000.0,info.startup_cpu_us/1000.0);
    fflush(stdout);
}

static void unload_service(void *context) { unload_game(context); }
static bool keyboard_conflict_service(void *context,unsigned profile,int action,struct controller_binding binding)
{
    struct host *host=context;
    return player_binding_conflict(binding,action,profile==2?host->keyboard_bindings:host->keyboard2_bindings);
}
static enum mapping_save_result save_keyboard_service(void *context,unsigned profile,const struct controller_binding *bindings)
{
    struct host *host=context;
    if(profile>2)return MAPPING_FAILED;
    if(player_maps_conflict(bindings,profile==2?host->keyboard_bindings:host->keyboard2_bindings))return MAPPING_CONFLICT;
    struct controller_binding *target=profile==2?host->keyboard2_bindings:host->keyboard_bindings;
    struct controller_binding original[CHIRKY_BUTTON_COUNT];
    memcpy(original,target,sizeof(original));memcpy(target,bindings,sizeof(original));
    if(save_bindings(host))return MAPPING_SAVED;
    memcpy(target,original,sizeof(original));return MAPPING_FAILED;
}
/* Runs a system tool and waits for it: a few milliseconds, from a menu. */
static bool run_tool(const char *const arguments[])
{
    pid_t child = fork();
    if (child == 0) {
        int quiet = open("/dev/null", O_WRONLY);
        if (quiet >= 0) { dup2(quiet, STDOUT_FILENO); dup2(quiet, STDERR_FILENO); }
        execvp(arguments[0], (char *const *)arguments);
        _exit(127);
    }
    int status = 0;
    while (child > 0 && waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    return child > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* Moves the sound pins. The unused pair is parked: the television's low, so
   its lead carries no hum, and the socket's as the board leaves it. */
static bool apply_sound_output(struct host *host)
{
    if(!host->sound_output_supported || host->sound_output<0)return false;
    bool tv=!strcmp(sound_outputs[host->sound_output].id,"tv");
    const char *const on[]={"pinctrl","set",tv?"18,19":"40,41",tv?"a5":"a0",NULL};
    const char *const off_tv[]={"pinctrl","set","40,41","ip",NULL};
    const char *const off_jack[]={"pinctrl","set","18,19","op","dl",NULL};
    bool ok=run_tool(on) && run_tool(tv?off_tv:off_jack);
    printf("Sound output: %s%s\n",sound_outputs[host->sound_output].id,ok?"":" (not applied)");
    fflush(stdout);
    return ok;
}

/* The mode for a timing: the board's own mode with the sync pulse moved. */
static drmModeModeInfo tv_mode(const struct host *host,int timing)
{
    drmModeModeInfo mode=host->tv_base;
    mode.hsync_start=mode.hdisplay+tv_timings[timing].front;
    mode.hsync_end=mode.hsync_start+tv_timings[timing].pulse;
    if(timing)mode.type=1u<<5; /* DRM_MODE_TYPE_USERDEF */
    return mode;
}

static uint32_t framebuffer_for_bo(struct host *host, struct gbm_bo *bo);
/* Called between completed flips, on the buffer that is on screen. */
static void apply_tv(struct host *host)
{
    drmModeModeInfo mode=tv_mode(host,host->tv);
    uint32_t fb=framebuffer_for_bo(host,host->front_bo);
    if(!fb || drmModeSetCrtc(host->drm_fd,host->crtc_id,fb,0,0,&host->connector_id,1,&mode)) {
        fprintf(stderr,"TV timing %s rejected, errno %d\n",tv_timings[host->tv].id,errno);
        host->tv=host->tv_active;
        return;
    }
    host->tv_active=host->tv;host->mode=mode;
    printf("TV timing: %s %u %u %u %u\n",tv_timings[host->tv].id,mode.hdisplay,mode.hsync_start,mode.hsync_end,mode.htotal);
    fflush(stdout);
    write_status(host);
}

static void action_service(void *context,enum console_action action)
{
    struct host *host=context;
    if(action==CONSOLE_POWER)power_down_pi();
    if(action==CONSOLE_TIMING)host->frame_timing_enabled=!host->frame_timing_enabled;
    if(action==CONSOLE_TV && host->tv_supported) {
        /* The display follows in next_frame; a timing it refuses is undone there. */
        host->tv=(host->tv+1)%TV_TIMINGS;save_bindings(host);
    }
    if(action==CONSOLE_SOUND_OUTPUT && host->sound_output_supported) {
        host->sound_output=((host->sound_output<0?0:host->sound_output)+1)%SOUND_OUTPUTS;
        apply_sound_output(host);save_bindings(host);write_status(host);
    }
}
static const char *setting_value_service(void *context,enum console_action action)
{
    struct host *host=context;
    if(action==CONSOLE_TV && host->tv_supported)return tv_timings[host->tv].name;
    if(action==CONSOLE_SOUND_OUTPUT && host->sound_output_supported)
        return sound_outputs[host->sound_output<0?0:host->sound_output].name;
    return NULL;
}
static void display_service(void *context,const struct console_display *display)
{
    struct host *host=context;
    host->safe_x=display->x;host->safe_y=display->y;
    host->safe_offset_x=display->offset_x;host->safe_offset_y=display->offset_y;
    update_safe_area(host);
}
static bool save_display_service(void *context) { return save_bindings(context); }
static void configure_console(struct host *host)
{
    host->console.services=(struct console_services){host,load_game_platform,unload_service,
        save_keyboard_service,action_service,display_service,save_display_service,controller_info_service,save_controller_service,keyboard_conflict_service,
        setting_value_service};
    host->console.device_name=host->device_name;
    host->console.build=host->build;
    host->console.display=(struct console_display){host->safe_x,host->safe_y,host->safe_offset_x,host->safe_offset_y};
}
/* What the link's commands need from this host (src/link.h). */
static void link_hello_service(void *context,struct link_text *out)
{
    (void)context;
    const char *renderer=(const char *)glGetString(GL_RENDERER),*version=(const char *)glGetString(GL_VERSION);
    char driver[192];snprintf(driver,sizeof(driver),"%s, %s",renderer?renderer:"unknown",version?version:"unknown");
    link_text_format(out,",\"driver\":");link_text_string(out,driver,strlen(driver));
}
static bool link_refresh_service(void *context)
{
    struct host *host=context;
    read_build(host);write_status(host);
    return true;
}
static bool link_reload_service(void *context)
{
    struct host *host=context;
    bool game=host->console.loading || host->console.game_active;
    read_build(host);
    if(game)return load_game(host,host->console.game);
    write_status(host);
    return true;
}
static bool link_launcher_service(void *context)
{
    struct host *host=context;
    read_build(host);load_launcher(host);block_transition_input(host);write_status(host);
    return true;
}
static bool link_snapshot_service(void *context,unsigned id)
{
    struct host *host=context;
    if(!host->link_asker){snapshot_requested=1;return true;} /* the control pipe's: a file in snapshots/ */
    host->link_snapshot=true;host->link_snapshot_client=host->link_asker-1;host->link_snapshot_id=id;
    return true;
}
static bool link_timing_service(void *context,bool on)
{
    struct host *host=context;host->frame_timing_enabled=on;return true; /* next_frame reports it */
}
/* As the Settings rows, by name: "tv sony", "sound jack". */
static bool link_setting_service(void *context,const char *key,const char *value)
{
    struct host *host=context;
    if(!strcmp(key,"tv") && host->tv_supported)
        for(int i=0;i<TV_TIMINGS;i++)if(!strcmp(value,tv_timings[i].id)) {
            host->tv=i;save_bindings(host);return true; /* the display follows in next_frame */
        }
    if(!strcmp(key,"sound") && host->sound_output_supported)
        for(int i=0;i<SOUND_OUTPUTS;i++)if(!strcmp(value,sound_outputs[i].id)) {
            host->sound_output=i;apply_sound_output(host);save_bindings(host);write_status(host);return true;
        }
    return false;
}
static bool link_capture_service(void *context,unsigned frames,const char *id)
{
    struct host *host=context;
    if(!trace_arm(&host->trace,frames,frame_budget_us(host)))return false;
    snprintf(host->trace.request_id,sizeof(host->trace.request_id),"%s",id);
    host->trace.gpu_mode=host->gpu_timing.supported?1:2;
    remove("run/profile.json");
    write_status(host);
    printf("Frame capture armed: %u frames\n",frames);
    return true;
}
static bool link_stop_service(void *context,bool power_off)
{
    struct host *host=context;
    if(power_off)power_down_pi();else host->running=false;
    return true;
}
static void link_send(struct host *host,int client,struct link_text *line)
{
    if(!line->failed && line->size)link_socket_send(&host->link_socket,client,line->data,line->size);
    link_text_free(line);
}
/* A command changes the screen without a button; say so. */
static void link_report(struct host *host)
{
    if(chirky_link_changed(host_link(host))){block_transition_input(host);write_status(host);}
}
static void link_line(void *context,int client,const char *line,size_t length)
{
    struct host *host=context;struct link_text out={0};
    host->link_asker=client+1;
    chirky_link_receive(host_link(host),line,length,&out);
    host->link_asker=0;
    link_send(host,client,&out);
    link_report(host);
}
static void link_joined(void *context,int client)
{
    struct host *host=context;struct link_text out={0};
    chirky_link_hello(host_link(host),&out);chirky_link_status(host_link(host),&out);
    link_send(host,client,&out);
}
static void link_log(void *context,int client,const char *line,size_t length)
{
    struct host *host=context;struct link_text out={0};
    chirky_link_log(&out,line,length);
    link_send(host,client,&out);
}
/* The link's state is the host's. Its ways back to the host are set on each
   use, so a host that was zeroed, or copied, is whole. */
static struct chirky_link *host_link(struct host *host)
{
    host->link.console=&host->console;
    host->link.services=(struct link_services){.context=host,.target="pi",
        .hello=link_hello_service,.status=link_status_service,.refresh=link_refresh_service,.reload=link_reload_service,
        .launcher_reload=link_launcher_service,.snapshot=link_snapshot_service,.timing=link_timing_service,
        .setting=link_setting_service,.capture=link_capture_service,.stop=link_stop_service,
        .save_list=save_store_list,.save_read=save_store_read,.save_write=save_store_write,.save_clear=save_store_clear};
    return &host->link;
}

/* run/control.fifo: the link's commands, one on a line, with no reply. */
static void process_control(struct host *host)
{
    char command[256];
    ssize_t length = read(host->control_fd, command, sizeof(command) - 1);
    if (length <= 0) return;
    command[length] = '\0';
    char *line = trim(command);
    char *newline = strchr(line, '\n');
    if (newline != NULL) *newline = '\0';
    struct link_text reply={0};
    if(!chirky_link_command(host_link(host),line,0,NULL,0,&reply))
        fprintf(stderr,"Control: %s\n",host->link.error);
    link_text_free(&reply);
    link_report(host);
}

#include "pixel_font.h"

static void draw_text(void *context,int x,int y,const char *value,int scale,unsigned char r,unsigned char g,unsigned char b)
{
    struct host *host=context;
    struct chirky_host_api api=host->api;api.context=host;api.fill_rect=fill_rect;
    int ox=host->safe_x+host->safe_offset_x,oy=host->safe_y+host->safe_offset_y;
    if(!rect_renderer_text(&host->renderer,x+ox,y+oy,value,scale,r,g,b,false,ox,oy,api.screen_width,api.screen_height))
        chirky_draw_text_pixels(&api,x,y,value,scale,r,g,b);
}
static void projected_sprite(void *context,chirky_asset image,float x,float y,float scale,int sx,int sy,int sw,int sh,
    unsigned char r,unsigned char g,unsigned char b,unsigned char a,bool flip)
{
    struct host *host=context;
    const struct rect_renderer_texture *t=image_cache_get(&host->images,&host->renderer,&host->api,image);
    if(t)rect_renderer_sprite_projected(&host->renderer,t,x,y,scale,sx,sy,sw,sh,r,g,b,a,flip,
        host->safe_x+host->safe_offset_x,host->safe_y+host->safe_offset_y,host->api.screen_width,host->api.screen_height);
}
static void draw_text_outlined(void *context,int x,int y,const char *value,int scale,unsigned char r,unsigned char g,unsigned char b)
{
    struct host *host=context;
    int ox=host->safe_x+host->safe_offset_x,oy=host->safe_y+host->safe_offset_y;
    if(rect_renderer_text(&host->renderer,x+ox,y+oy,value,scale,r,g,b,true,
                         ox,oy,host->api.screen_width,host->api.screen_height))return;
    for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++)if(dx || dy)draw_text(context,x+dx,y+dy,value,scale,0,0,0);
    draw_text(context,x,y,value,scale,r,g,b);
}

/* Interface service (ABI 18): the shared layout and atlas, this host's offset. */
static struct ui_gpu_target ui_target(struct host *host)
{
    return (struct ui_gpu_target){&host->ui,&host->renderer,host->safe_x+host->safe_offset_x,
        host->safe_y+host->safe_offset_y,host->api.screen_width,host->api.screen_height};
}
static int ui_text_api(void *context,enum chirky_ui_font font,int x,int baseline,const char *value,
    struct chirky_ui_colour colour)
{
    struct ui_gpu_target target=ui_target(context);struct ui_sink sink=ui_gpu_sink(&target);
    return ui_text(&sink,font,x,baseline,value,colour);
}
static void ui_panel_api(void *context,const struct chirky_ui_panel *panel)
{
    struct ui_gpu_target target=ui_target(context);struct ui_sink sink=ui_gpu_sink(&target);
    ui_panel(&sink,panel);
}
static int ui_button_cap_api(void *context,enum chirky_button action,int x,int y,struct chirky_ui_colour colour)
{
    char label[CHIRKY_INPUT_LABEL_SIZE]="";
    enum ui_cap_device device=button_source(context,action,label,sizeof(label));
    struct ui_gpu_target target=ui_target(context);struct ui_sink sink=ui_gpu_sink(&target);
    return ui_button_cap_for(&sink,device,(int)action,label,x,y,colour);
}

/* GPU service (include/chirky_gpu.h). The screen target is the EGL surface;
   the picture sits where every other draw call is offset to. */
static bool gpu_begin_api(void *context, struct chirky_gpu_frame *frame)
{
    struct host *host = context;
    if (!frame || !host->game_rendering || host->gpu_lent || !host->renderer.program) return false;
    rect_renderer_flush(&host->renderer);
    *frame = (struct chirky_gpu_frame){.framebuffer = 0,
        .width = host->mode.hdisplay, .height = host->mode.vdisplay,
        .x = host->safe_x + host->safe_offset_x, .y = host->safe_y + host->safe_offset_y,
        .picture_width = host->api.screen_width, .picture_height = host->api.screen_height};
    host->gpu_lent = true;
    return true;
}

static void gpu_end_api(void *context)
{
    struct host *host = context;
    if (!host->gpu_lent) return;
    host->gpu_lent = false;
    rect_renderer_reset(&host->renderer, 0);
}

static void clear_screen(void)
{
    glDisable(GL_SCISSOR_TEST); glClearColor(.012f,.019f,.032f,1); glClear(GL_COLOR_BUFFER_BIT);
}

static struct chirky_host_api console_api(struct host *host)
{
    struct chirky_host_api api=host->api;
    api.context=host;api.fill_rect=fill_rect;api.button_label=button_label;
    return api;
}
static void menu_text(struct host *host,int x,int y,const char *value,int scale,unsigned char r,unsigned char g,unsigned char b)
{ struct chirky_host_api ui=console_api(host); console_menu_text(&ui,x,y,value,scale,r,g,b); }

static bool keyboard_binding_down(const struct input_set *inputs, const struct controller_binding *binding);
static int axis_direction(const struct input_device *device, unsigned int code, int value);
static bool capture_axis(unsigned int code);

static void save_snapshot(struct host *host)
{
    int width = host->mode.hdisplay;
    int height = host->mode.vdisplay;
    size_t row_bytes = (size_t)width * 3u;
    GLubyte *pixels = malloc(row_bytes * (size_t)height);
    if (pixels == NULL) return;
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels);
    if (mkdir("snapshots", 0755) != 0 && errno != EEXIST) { free(pixels); return; }
    time_t now = time(NULL);
    struct tm timestamp;
    localtime_r(&now, &timestamp);
    char path[512];
    snprintf(path, sizeof(path), "snapshots/chirky-%04d%02d%02d-%02d%02d%02d-%03u.ppm",
             timestamp.tm_year + 1900, timestamp.tm_mon + 1, timestamp.tm_mday,
             timestamp.tm_hour, timestamp.tm_min, timestamp.tm_sec,
             host->snapshot_sequence++);
    FILE *file = fopen(path, "wb");
    if (file != NULL) {
        fprintf(file, "P6\n%d %d\n255\n", width, height);
        for (int row = height - 1; row >= 0; --row)
            fwrite(pixels + (size_t)row * row_bytes, 1, row_bytes, file);
        fclose(file);
        printf("Snapshot: %s\n", path);
    }
    free(pixels);
}

/* The frame just drawn, to the link client that asked for it. */
static void send_snapshot(struct host *host)
{
    unsigned width=host->mode.hdisplay,height=host->mode.vdisplay;
    GLubyte *pixels=malloc((size_t)width*height*4);
    if(!pixels)return;
    glReadPixels(0,0,(GLsizei)width,(GLsizei)height,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    struct link_text out={0};
    chirky_link_snapshot(&out,host->link_snapshot_id,width,height,pixels,4,true);
    free(pixels);
    link_send(host,host->link_snapshot_client,&out);
}

static void destroy_framebuffer(struct gbm_bo *bo, void *data)
{
    (void)bo;
    struct framebuffer *framebuffer = data;
    if (framebuffer != NULL) {
        if (framebuffer->fb_id) drmModeRmFB(framebuffer->drm_fd, framebuffer->fb_id);
        free(framebuffer);
    }
}

static uint32_t framebuffer_for_bo(struct host *host, struct gbm_bo *bo)
{
    struct framebuffer *framebuffer = gbm_bo_get_user_data(bo);
    if (framebuffer != NULL) return framebuffer->fb_id;
    framebuffer = calloc(1, sizeof(*framebuffer));
    if (framebuffer == NULL) return 0;
    framebuffer->drm_fd = host->drm_fd;
    uint32_t handles[4] = {gbm_bo_get_handle(bo).u32, 0, 0, 0};
    uint32_t pitches[4] = {gbm_bo_get_stride(bo), 0, 0, 0};
    uint32_t offsets[4] = {0, 0, 0, 0};
    if (drmModeAddFB2(host->drm_fd, gbm_bo_get_width(bo), gbm_bo_get_height(bo),
                      DRM_FORMAT_XRGB8888, handles, pitches, offsets,
                      &framebuffer->fb_id, 0) != 0) {
        free(framebuffer);
        return 0;
    }
    gbm_bo_set_user_data(bo, framebuffer, destroy_framebuffer);
    return framebuffer->fb_id;
}

static bool choose_display(struct host *host)
{
    drmModeRes *resources = drmModeGetResources(host->drm_fd);
    if (resources == NULL) return false;
    drmModeConnector *connector = NULL;
    for (int index = 0; index < resources->count_connectors; ++index) {
        drmModeConnector *candidate = drmModeGetConnector(host->drm_fd,
                                                           resources->connectors[index]);
        if (candidate != NULL && candidate->connection == DRM_MODE_CONNECTED &&
            candidate->count_modes > 0) { connector = candidate; break; }
        drmModeFreeConnector(candidate);
    }
    if (connector == NULL) { drmModeFreeResources(resources); return false; }
    drmModeEncoder *encoder = connector->encoder_id ?
        drmModeGetEncoder(host->drm_fd, connector->encoder_id) : NULL;
    if (encoder == NULL) {
        for (int index = 0; index < connector->count_encoders; ++index) {
            encoder = drmModeGetEncoder(host->drm_fd, connector->encoders[index]);
            if (encoder != NULL) break;
        }
    }
    uint32_t crtc_id = encoder != NULL ? encoder->crtc_id : 0;
    if (!crtc_id && encoder != NULL) {
        for (int index = 0; index < resources->count_crtcs; ++index) {
            if (encoder->possible_crtcs & (1u << index)) {
                crtc_id = resources->crtcs[index]; break;
            }
        }
    }
    if (!crtc_id) {
        drmModeFreeEncoder(encoder); drmModeFreeConnector(connector);
        drmModeFreeResources(resources); return false;
    }
    host->connector_id = connector->connector_id;
    host->crtc_id = crtc_id;
    host->mode = connector->modes[0];
    /* Timings are offered only on the mode they were measured against. */
    host->tv_base = host->mode;
    host->tv_supported = host->mode.clock==6400 && host->mode.hdisplay==320 && host->mode.vdisplay==240 &&
        host->mode.hsync_start==336 && host->mode.hsync_end==368 && host->mode.htotal==407 &&
        host->mode.vsync_start==243 && host->mode.vsync_end==246 && host->mode.vtotal==262;
    if (!host->tv_supported) host->tv = 0;
    host->tv_active = host->tv;
    host->mode = tv_mode(host, host->tv);
    host->saved_crtc = drmModeGetCrtc(host->drm_fd, crtc_id);
    printf("DRM mode: %s %ux%u @ %u Hz\n", host->mode.name,
           host->mode.hdisplay, host->mode.vdisplay, host->mode.vrefresh);
    drmModeFreeEncoder(encoder); drmModeFreeConnector(connector);
    drmModeFreeResources(resources);
    return true;
}

static bool init_graphics(struct host *host)
{
    host->gbm = gbm_create_device(host->drm_fd);
    if (host->gbm == NULL) return false;
    host->gbm_surface = gbm_surface_create(host->gbm, host->mode.hdisplay,
        host->mode.vdisplay, DRM_FORMAT_XRGB8888,
        GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
    if (host->gbm_surface == NULL) return false;
    host->egl_display = eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, host->gbm, NULL);
    if (host->egl_display == EGL_NO_DISPLAY)
        host->egl_display = eglGetDisplay((EGLNativeDisplayType)host->gbm);
    EGLint major = 0, minor = 0;
    if (host->egl_display == EGL_NO_DISPLAY ||
        !eglInitialize(host->egl_display, &major, &minor) ||
        !eglBindAPI(EGL_OPENGL_ES_API)) return false;
    const EGLint attributes[] = {EGL_SURFACE_TYPE,EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,
        EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,0,0x3025,16,EGL_NONE};
    EGLConfig config = NULL;
    EGLint count = 0;
    if (!eglChooseConfig(host->egl_display, attributes, &config, 1, &count) || count != 1)
        return false;
    const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    host->egl_context = eglCreateContext(host->egl_display, config, EGL_NO_CONTEXT,
                                          context_attributes);
    host->egl_surface = eglCreateWindowSurface(host->egl_display, config,
        (EGLNativeWindowType)host->gbm_surface, NULL);
    if (host->egl_context == EGL_NO_CONTEXT || host->egl_surface == EGL_NO_SURFACE ||
        !eglMakeCurrent(host->egl_display, host->egl_surface, host->egl_surface,
                        host->egl_context)) return false;
    eglSwapInterval(host->egl_display, 0);
    glViewport(0, 0, host->mode.hdisplay, host->mode.vdisplay);
    printf("EGL version: %d.%d\n", major, minor);
    gpu_timing_init(&host->gpu_timing,(const char *)glGetString(0x1f03),eglGetProcAddress);
    printf("GPU profiling: %s\n",host->gpu_timing.supported?"elapsed timer queries":"kernel trace collector");
    return rect_renderer_init(&host->renderer,host->mode.hdisplay,host->mode.vdisplay);
}

static bool input_bit(const unsigned char *bits, unsigned int code)
{
    return (bits[code / 8u] & (1u << (code % 8u))) != 0;
}

static bool controller_button_code(unsigned int code)
{
    return (code >= BTN_MISC && code <= BTN_9) ||
           (code >= BTN_JOYSTICK && code < BTN_DIGI) ||
           (code >= BTN_DPAD_UP && code <= BTN_DPAD_RIGHT) ||
           (code >= BTN_TRIGGER_HAPPY1 && code <= BTN_TRIGGER_HAPPY40);
}

static bool controller_direction_code(unsigned int code)
{
    return code == KEY_UP || code == KEY_DOWN || code == KEY_LEFT ||
           code == KEY_RIGHT ||
           (code >= BTN_DPAD_UP && code <= BTN_DPAD_RIGHT);
}

static int axis_direction(const struct input_device *device, unsigned int code,
                          int value)
{
    int minimum = device->abs_minimums[code];
    int maximum = device->abs_maximums[code];
    int centre = minimum + (maximum - minimum) / 2;
    int threshold = (maximum - minimum) / 4;
    if (device->abs_flats[code] > threshold) threshold = device->abs_flats[code];
    if (value < centre - threshold) return -1;
    if (value > centre + threshold) return 1;
    return 0;
}

static void scan_inputs(struct input_set *inputs)
{
    for (int index = 0; index < MAX_INPUTS; ++index) {
        bool found=false;
        int slot=-1;
        for(int i=0;i<inputs->count;i++) {
            if(inputs->devices[i].fd>=0 && inputs->devices[i].event_index==index)found=true;
            if(inputs->devices[i].fd<0 && slot<0)slot=i;
        }
        if(found)continue;
        if(slot<0)slot=inputs->count;
        if(slot>=MAX_INPUTS)break;
        char path[64];
        snprintf(path, sizeof(path), "/dev/input/event%d", index);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        char name[128] = "unknown";
        ioctl(fd, EVIOCGNAME(sizeof(name)), name);

        unsigned char key_bits[(KEY_MAX + 8) / 8] = {0};
        unsigned char abs_bits[(ABS_MAX + 8) / 8] = {0};
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key_bits)), key_bits);
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs_bits)), abs_bits);

        struct input_device *device = &inputs->devices[slot];
        memset(device,0,sizeof(*device));
        device->fd = fd;
        device->event_index=index;
        device->connection_id=++inputs->next_connection_id;
        copy_text(device->name, sizeof(device->name), name);
        struct input_id identity={0};ioctl(fd,EVIOCGID,&identity);
        controller_model(device->model,sizeof(device->model),&identity,name);
        device->snes_adapter=identity.vendor==0x10c4 && identity.product==0x82c0 && strcasestr(name,"GP2040");
        for (unsigned int code = 0; code <= KEY_MAX; ++code) {
            if (input_bit(key_bits, code) && controller_button_code(code))
                device->controller = true;
        }
        for (unsigned int code = 0; code <= ABS_MAX; ++code) {
            if (!input_bit(abs_bits, code)) continue;
            struct input_absinfo info;
            if (ioctl(fd, EVIOCGABS(code), &info) == 0) {
                device->abs_values[code] = info.value;
                device->abs_minimums[code] = info.minimum;
                device->abs_maximums[code] = info.maximum;
                device->abs_flats[code] = info.flat;
                device->abs_centred[code] = axis_direction(device,code,info.value)==0;
            }
            if (code >= ABS_HAT0X && code <= ABS_HAT3Y)
                device->controller = true;
        }
        if (strcasestr(name, "gamepad") != NULL ||
            strcasestr(name, "controller") != NULL ||
            strcasestr(name, "joystick") != NULL ||
            strcasestr(name, "stick") != NULL ||
            strcasestr(name, "gp2040") != NULL)
            device->controller = true;
        if(slot==inputs->count)++inputs->count;
        printf("Input: %s (%s)%s\n", path, name,
               device->controller ? " [controller]" : "");
    }
}

static void open_inputs(struct input_set *inputs)
{
    memset(inputs,0,sizeof(*inputs));
    inputs->next_connection_id=2;inputs->hotplug=true;
    scan_inputs(inputs);
}

static void disconnect_input(struct input_device *device)
{
    if(device->fd>=0)close(device->fd);
    memset(device,0,sizeof(*device));device->fd=-1;
}

static bool capture_axis(unsigned int code)
{
    return code==ABS_X || code==ABS_Y || code==ABS_RX || code==ABS_RY ||
        (code>=ABS_HAT0X && code<=ABS_HAT3Y);
}

static bool buttons_released(const struct input_set *inputs, bool keyboard,uint32_t controller_id)
{
    for (int i=0;i<inputs->count;i++) {
        const struct input_device *device=&inputs->devices[i];
        if (device->controller==keyboard || (controller_id && device->connection_id!=controller_id)) continue;
        for (unsigned int code=0;code<=KEY_MAX;code++) if (device->keys[code]) return false;
        if (!keyboard) for (unsigned int code=0;code<=ABS_MAX;code++)
            if (capture_axis(code) && device->abs_centred[code] &&
                axis_direction(device,code,device->abs_values[code])) return false;
    }
    return true;
}

static int controller_buttons_down(const struct input_set *inputs,uint32_t controller_id)
{
    int count=0;
    for (int i=0;i<inputs->count;i++) {
        const struct input_device *device=&inputs->devices[i];
        if (!device->controller || (controller_id && device->connection_id!=controller_id)) continue;
        for (unsigned int code=0;code<=KEY_MAX;code++)
            if (device->keys[code] && !controller_direction_code(code)) count++;
    }
    return count;
}

static bool keyboard_binding_down(const struct input_set *inputs, const struct controller_binding *binding)
{
    for (int i=0;i<inputs->count;i++) {
        const struct input_device *device=&inputs->devices[i];
        if (device->controller || device->fd<0) continue;
        if (binding->kind==BINDING_KEY && binding->code<=KEY_MAX && device->keys[binding->code]) return true;
    }
    return false;
}

static unsigned device_mask(const struct host *,const struct input_device *);
static unsigned controller_mask(const struct host *host)
{
    unsigned mask=0;
    for(int i=0;i<host->inputs.count;i++)if(host->inputs.devices[i].controller && host->inputs.devices[i].fd>=0)
        mask|=device_mask(host,&host->inputs.devices[i]);
    return mask;
}
static bool button_down(const struct host *host, int action)
{
    return (controller_mask(host)&(1u<<action)) ||
        keyboard_binding_down(&host->inputs,&host->keyboard_bindings[action]) ||
        (action>=CHIRKY_BUTTON_START && keyboard_binding_down(&host->inputs,&host->keyboard2_bindings[action]));
}

static unsigned device_mask(const struct host *host,const struct input_device *device)
{
    unsigned mask=0;
    const struct controller_binding *map=device->controller?device_bindings(host,device):host->keyboard_bindings;
    for(int i=0;i<CHIRKY_BUTTON_COUNT;i++) {
        const struct controller_binding *b=&map[i];
        bool down=b->kind==BINDING_KEY && b->code<=KEY_MAX && device->keys[b->code];
        if(device->controller && b->kind==BINDING_ABS && b->code<=ABS_MAX)
            down=axis_direction(device,b->code,device->abs_values[b->code])==b->direction;
        if(down)mask|=1u<<i;
    }
    return mask;
}

static unsigned player_keyboard_mask(const struct host *host,int player)
{
    unsigned mask=0;
    const struct controller_binding *map=player?host->keyboard2_bindings:host->keyboard_bindings;
    for(int b=0;b<CHIRKY_BUTTON_COUNT;b++)
        if(keyboard_binding_down(&host->inputs,&map[b]))mask|=1u<<b;
    return mask;
}

static void update_device_inputs(struct host *host)
{
    struct input_set *in=&host->inputs;
    in->state.device_count=0;
    bool has_keyboard=false;
    for(int i=0;i<in->count;i++)if(in->devices[i].fd>=0 && !in->devices[i].controller) {
        has_keyboard=true;in->devices[i].pending=0;
    }
    if(has_keyboard)for(int p=0;p<2;p++) {
        struct chirky_device_input *out=local_input_add(&in->local,&in->state,1+p,CHIRKY_DEVICE_KEYBOARD,
            player_keyboard_mask(host,p),in->keyboard_pending[p]);
        for(int b=0;b<CHIRKY_BUTTON_COUNT;b++)keyboard_name(p?&host->keyboard2_bindings[b]:&host->keyboard_bindings[b],out->labels[b],sizeof(out->labels[b]));
    }
    memset(in->keyboard_pending,0,sizeof(in->keyboard_pending));
    for(int i=0;i<in->count;i++) {
        struct input_device *d=&in->devices[i];
        if(d->fd<0 || !d->controller)continue;
        struct chirky_device_input *out=local_input_add(&in->local,&in->state,d->connection_id,
            CHIRKY_DEVICE_CONTROLLER,device_mask(host,d),d->pending);
        d->pending=0;
        if(out)for(int b=0;b<CHIRKY_BUTTON_COUNT;b++)
            controller_binding_label(&device_bindings(host,d)[b],device_label_profile(host,d),out->labels[b],sizeof(out->labels[b]));
    }
    local_input_finish(&in->local,&in->state);
}

static void update_controller_buttons(struct host *host)
{
    for (int i=0;i<CHIRKY_BUTTON_COUNT;i++) {
        bool down=button_down(host,i);
        host->inputs.state.buttons[i]=down;
        host->inputs.state.button_pressed[i]=host->inputs.pending_buttons[i] || (down && !host->inputs.previous_buttons[i]);
        host->inputs.previous_buttons[i]=down;
        host->inputs.pending_buttons[i]=false;
    }
}

static void process_input_event(struct host *host, struct input_device *device, const struct input_event *event)
{
    /* Linux autorepeat is not a physical press or release. */
    if(event->type==EV_KEY && event->value==2)return;
    unsigned device_before=device_mask(host,device);
    unsigned keyboard_before[2]={player_keyboard_mask(host,0),player_keyboard_mask(host,1)};
    bool before[CHIRKY_BUTTON_COUNT];
    for (int i=0;i<CHIRKY_BUTTON_COUNT;i++) before[i]=button_down(host,i);
    if (event->type==EV_KEY && event->code<=KEY_MAX) {
        bool pressed=event->value==1 && !device->keys[event->code];
        device->keys[event->code]=event->value!=0;
        if (!device->controller) {
            if (pressed) host->inputs.pressed[event->code]=true;
            bool down=false;
            for (int i=0;i<host->inputs.count;i++) if (!host->inputs.devices[i].controller)
                down |= host->inputs.devices[i].keys[event->code];
            host->inputs.keys[event->code]=down;
        }
        if (pressed) {
            host->last_keyboard=!device->controller;
            if(device->controller){host->last_controller_id=device->connection_id;chirky_console_controller_press(&host->console,device->connection_id);}
            if (host->console.setup.keyboard!=device->controller &&
                (!host->console.setup.keyboard || keyboard_binding_valid((struct controller_binding){BINDING_KEY,event->code,0}))) {
                if(device->controller)chirky_console_capture_controller(&host->console,device->connection_id,(struct controller_binding){BINDING_KEY,event->code,0});
                else chirky_console_capture(&host->console,(struct controller_binding){BINDING_KEY,event->code,0});
            }
        }
    } else if (event->type==EV_ABS && event->code<=ABS_MAX) {
        int old=axis_direction(device,event->code,device->abs_values[event->code]);
        device->abs_values[event->code]=event->value;
        int direction=axis_direction(device,event->code,event->value);
        /* Some digital pads advertise unused sticks fixed at their minimum.
           Require a neutral observation before raw axes affect setup/release
           gates. Explicit gameplay bindings still honour their current value. */
        if(old==0 || direction==0)device->abs_centred[event->code]=true;
        if (device->controller && old==0 && direction!=0) {
            host->last_keyboard=false;host->last_controller_id=device->connection_id;
            chirky_console_controller_press(&host->console,device->connection_id);
            if (!host->console.ui_wait_release && !host->console.setup.keyboard && capture_axis(event->code))
                chirky_console_capture_controller(&host->console,device->connection_id,(struct controller_binding){BINDING_ABS,event->code,direction});
        }
    }
    device->pending|=device_mask(host,device)&~device_before;
    if(!device->controller)for(int p=0;p<2;p++)
        host->inputs.keyboard_pending[p]|=player_keyboard_mask(host,p)&~keyboard_before[p];
    for (int i=0;i<CHIRKY_BUTTON_COUNT;i++)
        if (!before[i] && button_down(host,i)) host->inputs.pending_buttons[i]=true;
    /* A release followed by a new press may both arrive between frames. */
    if(before[CHIRKY_BUTTON_START] && !button_down(host,CHIRKY_BUTTON_START))
        chirky_console_timing(&host->console,false,0);
}

static void process_input(struct host *host, int fd)
{
    struct input_device *device=NULL;
    for (int i=0;i<host->inputs.count;i++) if (host->inputs.devices[i].fd==fd) device=&host->inputs.devices[i];
    if (!device) return;
    struct input_event events[32]; ssize_t bytes;
    while ((bytes=read(fd,events,sizeof(events)))>0)
        for (size_t i=0;i<(size_t)bytes/sizeof(events[0]);i++) process_input_event(host,device,&events[i]);
    if(bytes==0 || (bytes<0 && errno!=EAGAIN && errno!=EINTR))disconnect_input(device);
}

static bool recovery_chord(const struct input_set *inputs)
{
    for (int i=0;i<inputs->count;i++) {
        const struct input_device *d=&inputs->devices[i];
        if (d->controller && ((d->keys[BTN_START] && d->keys[BTN_SELECT]) || (d->keys[BTN_TR2] && d->keys[BTN_TL2]))) return true;
    }
    return false;
}

/* A host-wide gesture, independent of screen transitions and gameplay. Use
   elapsed time so a slow frame cannot turn two seconds into a longer hold. */


static void update_host(struct host *host)
{
    if(host->inputs.hotplug && monotonic_us()>=host->inputs.next_scan) {
        scan_inputs(&host->inputs);host->inputs.next_scan=monotonic_us()+1000000;
    }
    ensure_launcher(host);finish_loading(host);poll_audio(host);
    enum console_screen before=current_screen(host);
    struct chirky_input *input=&host->inputs.state;
    update_controller_buttons(host);
    update_device_inputs(host);
    if(!host->console.setup.active && host->inputs.pressed[KEY_F12])snapshot_requested=1;
    struct console_input frame={.logical=input,
        .keyboard_held=!buttons_released(&host->inputs,true,0),
        .controller_held=!buttons_released(&host->inputs,false,host->console.setup.active?host->console.setup.controller_id:0),
        .controller_buttons=controller_buttons_down(&host->inputs,host->console.setup.active?host->console.setup.controller_id:0),
        .cancel=host->inputs.pressed[KEY_F1],.recovery=recovery_chord(&host->inputs),.now_us=monotonic_us()};
    if(chirky_console_update(&host->console,&frame))chirky_runtime_update(&host->runtime,input);
    if(current_screen(host)!=before){block_transition_input(host);write_status(host);}
    memset(input->button_pressed,0,sizeof(input->button_pressed));
    memset(host->inputs.pressed,0,sizeof(host->inputs.pressed));
}

static uint64_t monotonic_us(void)
{
    struct timespec now;clock_gettime(CLOCK_MONOTONIC,&now);
    return (uint64_t)now.tv_sec*1000000u+(uint64_t)now.tv_nsec/1000u;
}

static unsigned int frame_budget_us(const struct host *host)
{
    if (host->mode.clock && host->mode.htotal && host->mode.vtotal)
        return (unsigned int)((uint64_t)host->mode.htotal*host->mode.vtotal*1000u/host->mode.clock);
    return 1000000u/(host->mode.vrefresh?host->mode.vrefresh:60);
}

/* Two twelve-pixel rows: text above a two-pixel timing bar. */
static void timing_bar(struct host *host,int y,const char *name,struct profile_stats stats,bool gpu)
{
    unsigned budget=frame_budget_us(host),scale=budget*2;
    int width=host->api.screen_width-6;
    char line[64];
    uint32_t average=stats.count?(uint32_t)(stats.sum/stats.count):0;
    if(stats.count)snprintf(line,sizeof(line),"%s %u.%u A%u.%u M%u.%u",name,
        stats.latest/1000,(stats.latest%1000)/100,average/1000,(average%1000)/100,
        stats.maximum/1000,(stats.maximum%1000)/100);
    else snprintf(line,sizeof(line),"%s -- A-- M--",name);
    menu_text(host,3,y+10,line,1,225,231,219);
    fill_rect(host,3,y,width,2,29,42,52);
    if(stats.count) {
        unsigned value=stats.latest>scale?scale:stats.latest;
        bool over=stats.latest>budget;
        int length=(int)((uint64_t)value*width/scale);
        if(value && !length)length=1;
        fill_rect(host,3,y,length,2,over?241:gpu?80:91,
                  over?82:gpu?174:212,over?92:gpu?235:95);
        unsigned top=stats.maximum>scale?scale:stats.maximum;
        fill_rect(host,3+(int)((uint64_t)top*(width-1)/scale),y,1,3,244,194,75);
    }
    fill_rect(host,3+width/2,y,1,3,244,236,209);
}

static void draw_frame_timing(struct host *host)
{
    const struct profile *p=&host->profile;
    uint64_t now=monotonic_us();
    struct profile_stats cpu=profile_window(p,now,false),gpu=profile_window(p,now,true);
    if(host->gpu_timing.supported) {
        const struct gpu_timing *g=&host->gpu_timing;
        gpu=(struct profile_stats){0};
        for(unsigned age=0;age<g->count;age++) {
            const struct gpu_sample *sample=&g->history[(g->head+GPU_HISTORY-1-age)%GPU_HISTORY];
            if(sample->valid)profile_stats_add(&gpu,sample->value,sample->stamp_us,now);
        }
    }
    int y=host->api.screen_height-24,width=host->api.screen_width;
    fill_rect(host,0,y,width,24,10,19,28);
    timing_bar(host,y+12,"CPU",cpu,false);
    timing_bar(host,y,"GPU",gpu,true);
    bool dropped=now<p->flash_until;
    uint64_t drops=host->timing.missed_total-p->drop_base;
    char line[32];
    if(drops>99999)snprintf(line,sizeof(line),"D99999+");
    else snprintf(line,sizeof(line),"D%llu",(unsigned long long)drops);
    int badge_width=(int)strlen(line)*6+4,x=width-badge_width-2;
    fill_rect(host,x,y+15,badge_width,9,dropped?155:10,dropped?30:19,dropped?35:28);
    draw_text(host,x+2,y+22,line,1,dropped?255:156,dropped?235:218,dropped?210:166);
    unsigned budget=frame_budget_us(host);
    snprintf(line,sizeof(line),"%u.%uMS",(budget+50)/1000,((budget+50)%1000)/100);
    draw_text(host,width-3-(int)strlen(line)*6,y+10,line,1,156,174,184);
}

static void capture_gpu_resolve(struct host *host,const struct profile_shared *shared)
{
    struct trace_capture *t=&host->trace;
    while(t->gpu_cursor<t->count) {
        struct trace_span *s=&t->spans[t->gpu_cursor];
        if(s->parent!=UINT32_MAX){t->gpu_cursor++;continue;}
        if(!s->end)return;
        if(t->gpu_mode==2) {
            if(!shared || s->end>shared->watermark)return;
            s->gpu_valid=profile_gpu(shared,s->start,s->end,&s->gpu_us);
        } else if(t->gpu_mode==1 && s->gpu_serial) {
            const struct gpu_sample *g=&host->gpu_timing.history[(s->gpu_serial-1)%GPU_HISTORY];
            if(g->serial==s->gpu_serial && g->valid){s->gpu_us=g->value;s->gpu_valid=true;}
            else if(host->gpu_timing.serial-s->gpu_serial<GPU_HISTORY)return;
        }
        t->gpu_cursor++;
    }
}

static void capture_gpu_poll(struct host *host)
{
    struct trace_capture *t=&host->trace;
    if(!t->spans)return;
    uint64_t now=monotonic_us();
    if(now<t->gpu_poll_after)return;
    t->gpu_poll_after=now+100000;
    struct profile_shared shared;
    if(t->gpu_mode==2) {
        int fd=open("/run/chirky-gpu/samples",O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
        if(fd<0)return;
        struct stat st;
        bool ok=!fstat(fd,&st) && st.st_size==sizeof(shared) && read(fd,&shared,sizeof(shared))==sizeof(shared);
        close(fd);
        if(!ok || shared.magic!=PROFILE_MAGIC || now>shared.watermark+2000000)return;
    }
    capture_gpu_resolve(host,t->gpu_mode==2?&shared:NULL);
}

static void draw_host(struct host *host)
{
    if(host->profile.enabled!=host->frame_timing_enabled) {
        profile_reset(&host->profile,host->frame_timing_enabled,host->timing.missed_total);
        write_status(host);
        memset(host->gpu_timing.history,0,sizeof(host->gpu_timing.history));
        host->gpu_timing.count=0;
    }
    if(host->frame_timing_enabled)profile_poll(&host->profile,monotonic_us());
    gpu_timing_poll(&host->gpu_timing);
    chirky_scope(&host->api,"profiler.gpu_poll",true);
    capture_gpu_poll(host);
    chirky_scope(&host->api,"profiler.gpu_poll",false);
    if(host->frame_timing_enabled || host->trace.recording)gpu_timing_begin(&host->gpu_timing);
    else host->gpu_timing.count=0;
    host->submitted_rectangles=0;
    rect_renderer_begin(&host->renderer);
    clear_screen();
    if (host->active_game != NULL) {
        chirky_scope(&host->api,host->active_game->id,true);
        host->game_rendering = true;
        chirky_runtime_render(&host->runtime);
        host->game_rendering = false;
        gpu_end_api(host); /* a render() that returned without it */
        chirky_scope(&host->api,host->active_game->id,false);
    }
    struct chirky_host_api ui=console_api(host);
    chirky_console_render(&host->console,&ui,&host->launcher_art,&host->inputs.state);
    chirky_scope(&host->api,"overlay",true);
    if (host->frame_timing_enabled) draw_frame_timing(host);
    chirky_scope(&host->api,"overlay",false);
    chirky_scope(&host->api,"renderer.flush",true);
    rect_renderer_flush(&host->renderer);
    chirky_scope(&host->api,"renderer.flush",false);
    gpu_timing_end(&host->gpu_timing);
    glDisable(GL_SCISSOR_TEST);
    if (snapshot_requested) { snapshot_requested = 0; save_snapshot(host); }
    if (host->link_snapshot) { host->link_snapshot = false; send_snapshot(host); }
}

static void flip_handler(int fd, unsigned int sequence, unsigned int tv_sec,
                         unsigned int tv_usec, void *user_data)
{
    (void)fd;
    struct host *host=user_data;
    uint64_t previous=host->timing.missed_total;
    frame_timing_present(&host->timing,sequence,(uint64_t)tv_sec*1000000u+tv_usec);
    if(host->timing.missed_total>previous)host->profile.flash_until=monotonic_us()+1000000;
    host->owed_updates+=1+(unsigned)(host->timing.missed_total-previous);
    host->flip_pending = false;
}

static void wait_for_events(struct host *host)
{
    struct pollfd fds[MAX_INPUTS + 2];
    fds[0].fd = host->drm_fd; fds[0].events = POLLIN;
    fds[1].fd = host->control_fd; fds[1].events = POLLIN;
    for (int index = 0; index < host->inputs.count; ++index) {
        fds[index + 2].fd = host->inputs.devices[index].fd; fds[index + 2].events = POLLIN;
    }
    drmEventContext context = {.version=DRM_EVENT_CONTEXT_VERSION,
        .vblank_handler=NULL,.page_flip_handler=flip_handler};
    while (host->flip_pending && host->running && !stop_requested) {
        int result = poll(fds, (nfds_t)(host->inputs.count + 2), -1);
        if (result < 0) { if (errno == EINTR) continue; host->running = false; break; }
        if (fds[0].revents & POLLIN) drmHandleEvent(host->drm_fd, &context);
        if (fds[1].revents & POLLIN) process_control(host);
        for (int index = 0; index < host->inputs.count; ++index) {
            if (fds[index + 2].revents & (POLLERR|POLLHUP|POLLNVAL)) {
                disconnect_input(&host->inputs.devices[index]);fds[index+2].fd=-1;
            } else if (fds[index + 2].revents & POLLIN) {
                process_input(host, fds[index + 2].fd);
                fds[index+2].fd=host->inputs.devices[index].fd;
            }
        }
    }
}

/* One update is one refresh; after a long stall no more than this many are
   made up in one frame (the browser host's limit, 100 ms). */
enum { MAX_UPDATES_PER_FRAME=6 };

/* A game that draws with the GPU service can take a whole refresh to draw,
   and now and then longer. Its frames are presented two ahead: the host
   draws a frame, keeps it, and only then waits for the refresh that shows
   the frame from two draws ago. The GPU then always has the next frame's
   work queued behind the one it is drawing, and a frame that takes longer
   than a refresh uses the slack instead of missing one. The cost is two
   refreshes more between a button and the picture than the shorter path,
   which every other game keeps. The surface's four buffers are exactly
   enough: on screen, waiting, kept and being drawn. */
static bool presents_ahead(const struct host *host)
{
    return host->active_game != NULL && host->active_game->gpu;
}

/* Waits for the frame presented ahead to reach the screen and makes its
   buffer the front buffer. False when the host is stopping instead. */
static bool settle_flip(struct host *host)
{
    wait_for_events(host);
    if(host->flip_pending)return false;
    if(host->ahead_bo != NULL) {
        gbm_surface_release_buffer(host->gbm_surface, host->front_bo);
        host->front_bo=host->ahead_bo;host->ahead_bo=NULL;
    }
    return true;
}

static bool first_frame(struct host *host)
{
    draw_host(host);
    if (!eglSwapBuffers(host->egl_display, host->egl_surface)) return false;
    host->front_bo = gbm_surface_lock_front_buffer(host->gbm_surface);
    if (host->front_bo == NULL) return false;
    uint32_t fb_id = framebuffer_for_bo(host, host->front_bo);
    return fb_id && drmModeSetCrtc(host->drm_fd, host->crtc_id, fb_id, 0, 0,
        &host->connector_id, 1, &host->mode) == 0;
}

/* The recording just written, to every link client. */
static void send_profile(struct host *host,const char *id)
{
    FILE *file=fopen("run/profile.json","rb");
    if(!file)return;
    struct link_text json={0},out={0};char chunk[16384];size_t got;
    while((got=fread(chunk,1,sizeof(chunk),file))>0)link_text_add(&json,chunk,got);
    fclose(file);
    if(!json.failed && json.size)chirky_link_profile(&out,id,json.data,json.size);
    link_text_free(&json);
    link_send(host,-1,&out);
}

static bool next_frame(struct host *host)
{
    link_socket_poll(&host->link_socket,link_joined,link_line,link_log,host);
    struct trace_capture *capture=&host->trace;
    unsigned frame_span=capture->count;
    uint64_t missed_before=host->timing.missed_total;
    uint64_t presented_before=host->timing.stamp_us;
    if(capture->spans && capture->frames<capture->target && !capture->invalid) {
        capture->recording=true;host->api.profile_scope=capture_scope;
        host->submitted_rectangles=0;
    }
    chirky_scope(&host->api,"frame",true);
    uint64_t began=monotonic_us();
    struct timespec cpu_start,cpu_end;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID,&cpu_start);
    chirky_scope(&host->api,"update",true);
    unsigned updates=host->owed_updates;host->owed_updates=0;
    if(updates<1)updates=1;
    if(updates>MAX_UPDATES_PER_FRAME)updates=MAX_UPDATES_PER_FRAME;
    host->updates_total+=updates;
    while(updates--)update_host(host);
    chirky_scope(&host->api,"update",false);
    bool ahead=presents_ahead(host);
    /* A frame the last game left waiting is shown before anything else flips,
       and one it left kept is not shown at all. settle_flip is false only
       when the host is stopping. */
    if(host->flip_pending && !ahead && !settle_flip(host))return true;
    if(host->tv!=host->tv_active && !host->flip_pending && host->front_bo != NULL)apply_tv(host);
    if(!ahead && host->kept_bo != NULL) {
        gbm_surface_release_buffer(host->gbm_surface, host->kept_bo);
        host->kept_bo=NULL;
    }
    struct gbm_bo *next = NULL;
    /* The buffer whose flip this frame asked for: next, or when presenting
       ahead the frame kept before it; NULL when this frame was only kept. */
    struct gbm_bo *flipped = NULL;
    {
        chirky_scope(&host->api,"render",true);
        draw_host(host);
        chirky_scope(&host->api,"render",false);
        if(capture->recording && frame_span<capture->count)
            capture->spans[frame_span].gpu_serial=host->gpu_timing.serial;
        chirky_scope(&host->api,"submit",true);
        chirky_scope(&host->api,"egl.swap",true);
        if (!eglSwapBuffers(host->egl_display, host->egl_surface)) return false;
        chirky_scope(&host->api,"egl.swap",false);
        chirky_scope(&host->api,"gbm.lock",true);
        next = gbm_surface_lock_front_buffer(host->gbm_surface);
        chirky_scope(&host->api,"gbm.lock",false);
        if (next == NULL) return false;
        uint32_t fb_id = framebuffer_for_bo(host, next);
        if (!fb_id) { gbm_surface_release_buffer(host->gbm_surface, next); return false; }
        host->timing.pending_work_us=(uint32_t)(monotonic_us()-began);
        if(ahead && host->flip_pending && host->kept_bo == NULL) {
            /* Presenting ahead, with nothing kept yet: keep this frame and
               draw the next before waiting for any refresh. */
            host->kept_bo=next;
            flipped=NULL;
        } else {
            if(host->flip_pending) {
                /* Presenting ahead: this frame was drawn while an earlier one
                   waited for its refresh. Only now wait for that refresh. */
                chirky_scope(&host->api,"present.wait",true);
                bool shown=settle_flip(host);
                chirky_scope(&host->api,"present.wait",false);
                if(!shown) { gbm_surface_release_buffer(host->gbm_surface, next); return true; }
            }
            flipped=next;
            if(host->kept_bo != NULL) {
                /* Frames reach the screen in the order they were drawn. */
                flipped=host->kept_bo;host->kept_bo=next;
                fb_id=framebuffer_for_bo(host, flipped);
            }
            host->flip_pending = true;
            if (!fb_id || drmModePageFlip(host->drm_fd, host->crtc_id, fb_id,
                                DRM_MODE_PAGE_FLIP_EVENT, host) != 0) {
                host->flip_pending = false;
                gbm_surface_release_buffer(host->gbm_surface, flipped);
                return false;
            }
        }
    }
    host->frame_number++;
    chirky_scope(&host->api,"submit",false);
    clock_gettime(CLOCK_THREAD_CPUTIME_ID,&cpu_end);
    uint64_t cpu_ns=(uint64_t)(cpu_end.tv_sec-cpu_start.tv_sec)*1000000000u+cpu_end.tv_nsec-cpu_start.tv_nsec;
    if(ahead) { if(flipped != NULL)host->ahead_bo=flipped; }
    else {
        chirky_scope(&host->api,"present.wait",true);
        wait_for_events(host);
        chirky_scope(&host->api,"present.wait",false);
    }
    if(host->frame_timing_enabled && (!host->flip_pending || host->ahead_bo))
        profile_push(&host->profile,began,monotonic_us(),(uint32_t)(cpu_ns/1000));
    if (host->timing.count && host->frame_number%300==0) {
        const struct frame_sample *s=&host->timing.history[(host->timing.head+FRAME_HISTORY-1)%FRAME_HISTORY];
        printf("Frame timing: work=%uus interval=%uus missed=%llu rects=%u batches=%u frames=%lu updates=%lu\n",
            s->work_us,s->interval_us,(unsigned long long)host->timing.missed_total,
            host->renderer.rectangles,host->renderer.batches,host->frame_number,host->updates_total);
        fflush(stdout);
    }
    if (host->ahead_bo != NULL || ahead) {
        /* Still waiting for its refresh, or kept; settle_flip makes the
           waiting frame the front buffer. */
    } else if (!host->flip_pending) {
        gbm_surface_release_buffer(host->gbm_surface, host->front_bo);
        host->front_bo = next;
    } else gbm_surface_release_buffer(host->gbm_surface, next);
    chirky_scope(&host->api,"frame",false);
    if(capture->recording) {
        if(host->flip_pending && !host->ahead_bo)capture->invalid=true;
        if(frame_span<capture->count) {
            struct trace_span *frame=&capture->spans[frame_span];
            frame->missed=(unsigned)(host->timing.missed_total-missed_before);
            frame->interval=presented_before?(unsigned)(host->timing.stamp_us-presented_before):0;
            capture->missed+=frame->missed;
        }
        capture->rectangles+=host->renderer.rectangles;capture->batches+=host->renderer.batches;
        capture->sprites+=host->renderer.sprites;
        capture->frames++;capture->recording=false;host->api.profile_scope=NULL;
        if(capture->frames==capture->target || capture->invalid)capture->finish_after=monotonic_us()+300000;
    }
    if(capture->spans && capture->finish_after && monotonic_us()>=capture->finish_after) {
        bool ok=trace_write(capture,"run/profile.json.tmp") &&
            !rename("run/profile.json.tmp","run/profile.json");
        printf("Frame capture %s: run/profile.json (%u frames)\n",ok?"saved":"write failed",capture->frames);
        if(ok && link_socket_connected(&host->link_socket))send_profile(host,capture->request_id);
        free(capture->spans);*capture=(struct trace_capture){0};
        write_status(host);
    }
    return true;
}

static void cleanup(struct host *host)
{
    free(host->trace.spans);host->trace.spans=NULL;
    splash_free(&host->launcher_art);
    unload_game(host);
    director_client_destroy(host->director);host->director=NULL;
    audio_mixer_stop(host->audio);host->audio=NULL;
    splash_free(&host->launcher_art);
    image_cache_clear(&host->images,&host->renderer);
    asset_store_destroy(host->assets);host->assets=NULL;
    for (int index = 0; index < host->inputs.count; ++index) close(host->inputs.devices[index].fd);
    if (host->saved_crtc != NULL && host->drm_fd >= 0)
        drmModeSetCrtc(host->drm_fd, host->saved_crtc->crtc_id,
            host->saved_crtc->buffer_id, host->saved_crtc->x, host->saved_crtc->y,
            &host->connector_id, 1,
            host->saved_crtc->mode_valid ? &host->saved_crtc->mode : NULL);
    if (host->kept_bo != NULL && host->gbm_surface != NULL)
        gbm_surface_release_buffer(host->gbm_surface, host->kept_bo);
    if (host->ahead_bo != NULL && host->gbm_surface != NULL)
        gbm_surface_release_buffer(host->gbm_surface, host->ahead_bo);
    if (host->front_bo != NULL && host->gbm_surface != NULL)
        gbm_surface_release_buffer(host->gbm_surface, host->front_bo);
    if (host->egl_display != EGL_NO_DISPLAY) {
        if (host->egl_context != EGL_NO_CONTEXT) {
            gpu_timing_destroy(&host->gpu_timing);
            ui_gpu_destroy(&host->ui,&host->renderer);
            rect_renderer_destroy(&host->renderer);
        }
        eglMakeCurrent(host->egl_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (host->egl_surface != EGL_NO_SURFACE)
            eglDestroySurface(host->egl_display, host->egl_surface);
        if (host->egl_context != EGL_NO_CONTEXT)
            eglDestroyContext(host->egl_display, host->egl_context);
        eglTerminate(host->egl_display);
    }
    if (host->gbm_surface != NULL) gbm_surface_destroy(host->gbm_surface);
    if (host->gbm != NULL) gbm_device_destroy(host->gbm);
    drmModeFreeCrtc(host->saved_crtc);
    if (host->drm_fd >= 0) { drmDropMaster(host->drm_fd); close(host->drm_fd); }
    if (host->control_fd >= 0) close(host->control_fd);
    link_socket_close(&host->link_socket,"run/link.sock");
    unlink("run/control.fifo");
    remove("run/status.json");
}

int main(void)
{
    struct host host;
    memset(&host, 0, sizeof(host));
    host.drm_fd = -1;
    host.control_fd = -1;
    /* A line at a time, so the link can follow what is written. */
    setvbuf(stdout,NULL,_IOLBF,0);
    host.egl_display = EGL_NO_DISPLAY;
    host.egl_context = EGL_NO_CONTEXT;
    host.egl_surface = EGL_NO_SURFACE;
    host.running = true;
    signal(SIGINT, on_stop);
    signal(SIGTERM, on_stop);
    signal(SIGUSR1, on_snapshot);

    discover_games(&host);
    load_launcher(&host);
    load_host_config(&host);
    host.drm_fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (host.drm_fd < 0 || (drmSetMaster(host.drm_fd) != 0 && errno != EINVAL) ||
        !choose_display(&host) || !init_graphics(&host)) {
        fprintf(stderr, "Chirky host initialization failed: %s\n", strerror(errno));
        cleanup(&host);
        return EXIT_FAILURE;
    }
    host.api = (struct chirky_host_api){.abi_version=CHIRKY_ABI_VERSION,
        .screen_width=host.mode.hdisplay,.screen_height=host.mode.vdisplay,
        .context=&host,.fill_rect=fill_rect,.play_sound=play_sound,
        .draw_text=draw_text,.button_label=button_label,.asset_request=request_asset,
        .asset_status=status_asset,.asset_data=data_asset,.asset_release=release_asset,
        .draw_sprite=draw_sprite,.sound_play=sound_play,.sound_play_volume=sound_play_volume,
        .sound_play_samples=sound_play_samples,.sound_stop=sound_stop,.draw_mesh=draw_mesh,.image_create=create_image,.draw_text_outlined=draw_text_outlined,
        .draw_sprite_projected=projected_sprite,
        .ui_text=ui_text_api,.ui_panel=ui_panel_api,.ui_button_cap=ui_button_cap_api,
        .gpu_begin=gpu_begin_api,.gpu_end=gpu_end_api,
        .director_connect=director_connect_api,.director_event=director_event_api,
        .director_state=director_state_api,.save_read=save_store_read,.save_write=save_store_write};
    /* The name this console answers to on the network. */
    char hostname[64]="";
    if(gethostname(hostname,sizeof(hostname)-1)==0 && hostname[0] && strcmp(hostname,"localhost"))
        snprintf(host.device_name,sizeof(host.device_name),"%s.local",hostname);
    read_build(&host);
    const char *const probe[]={"pinctrl","get","40,41",NULL};
    host.sound_output_supported=run_tool(probe);
    apply_sound_output(&host);
    load_launcher(&host); /* again, now that the display and the pins are known */
    host.assets=asset_store_create();
    host.director=director_client_create();
    if(!host.assets || !host.director){fprintf(stderr,"Could not start host services\n");cleanup(&host);return EXIT_FAILURE;}
    update_safe_area(&host);
    splash_load_file_api(&host.launcher_art,&host.api,"assets/launcher/mascot.ppm");
    open_inputs(&host.inputs);
    mkdir("run", 0755);
    if (mkfifo("run/control.fifo", 0600) != 0 && errno != EEXIST) {
        fprintf(stderr, "Cannot create control channel: %s\n", strerror(errno));
        cleanup(&host);
        return EXIT_FAILURE;
    }
    host.control_fd = open("run/control.fifo", O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (host.control_fd < 0) {
        fprintf(stderr, "Cannot open control channel: %s\n", strerror(errno));
        cleanup(&host);
        return EXIT_FAILURE;
    }
    if (!link_socket_open(&host.link_socket,"run/link.sock"))
        fprintf(stderr, "No developer link: %s\n", strerror(errno));
    load_boot_game(&host);
    write_status(&host);
    if (!first_frame(&host)) {
        cleanup(&host);
        return EXIT_FAILURE;
    }
    puts("Chirky host running. Menus: Primary selects, Secondary goes back. Games: Menu pauses, F1 recovers, F12 snapshots.");
    while (host.running && !stop_requested) {
        if (!next_frame(&host)) host.running = false;
    }
    cleanup(&host);
    puts("Console framebuffer restored.");
    return EXIT_SUCCESS;
}
