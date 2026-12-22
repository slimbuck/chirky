/* Interface service on the real renderer (docs/ui-service.md). Draws the
   sample sheet exactly as both hosts do, through ui_gpu.h and rect_renderer,
   and compares the framebuffer with the software compositor: exact where a
   pixel is opaque or untouched, within one step for each layer the GPU
   blended there (overlapping glyph edges blend twice).
   Runs on software EGL/GLES2 and in browser WebGL 2. */
#include "../src/ui_gpu.h"
#include "../src/drawing.h"
#include "../src/viewport.h"
#include "ui_software.h"
#include "ui_sheet.h"
#include <GLES2/gl2.h>
#include <assert.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#else
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif

enum { W=CHIRKY_FRAMEBUFFER_WIDTH,H=CHIRKY_FRAMEBUFFER_HEIGHT,OX=CHIRKY_SAFE_X,OY=CHIRKY_SAFE_Y };
_Static_assert(UI_SHEET_WIDTH==CHIRKY_VIEWPORT_WIDTH && UI_SHEET_HEIGHT==CHIRKY_VIEWPORT_HEIGHT,"The sheet fills the default viewport");
static unsigned char actual[H][W][4],expected[UI_SHEET_HEIGHT][UI_SHEET_WIDTH][3],blended[UI_SHEET_HEIGHT][UI_SHEET_WIDTH];
static struct ui_canvas canvas={&expected[0][0][0],UI_SHEET_WIDTH,UI_SHEET_WIDTH,UI_SHEET_HEIGHT,&blended[0][0]};
static const struct ui_sink software={ui_canvas_quad,&canvas};
static struct rect_renderer renderer;
static struct ui_gpu gpu;
static struct chirky_host_api api;

/* The host side, as src/platform/linux/host.c and src/platform/web/host.c
   write it, with the software compositor fed the same calls. */
static struct ui_gpu_target target(void)
{ return (struct ui_gpu_target){&gpu,&renderer,OX,OY,api.screen_width,api.screen_height}; }
static void fill(void *context,int x,int y,int w,int h,unsigned char r,unsigned char g,unsigned char b)
{
    (void)context;ui_canvas_fill(&canvas,x,y,w,h,r,g,b);
    if(chirky_clip_rect(&api,&x,&y,&w,&h))rect_renderer_rect(&renderer,x+OX,y+OY,w,h,r,g,b);
}
static int text(void *context,enum chirky_ui_font font,int x,int baseline,const char *value,struct chirky_ui_colour colour)
{
    (void)context;struct ui_gpu_target t=target();struct ui_sink sink=ui_gpu_sink(&t);
    int pen=ui_text(&sink,font,x,baseline,value,colour);
    assert(ui_text(&software,font,x,baseline,value,colour)==pen);return pen;
}
static void panel(void *context,const struct chirky_ui_panel *p)
{
    (void)context;struct ui_gpu_target t=target();struct ui_sink sink=ui_gpu_sink(&t);
    ui_panel(&sink,p);ui_panel(&software,p);
}
static int cap(void *context,enum chirky_button action,int x,int y,struct chirky_ui_colour colour)
{
    (void)context;struct ui_gpu_target t=target();struct ui_sink sink=ui_gpu_sink(&t);
    int width=ui_button_cap(&sink,ui_sheet_labels[action],x,y,colour);
    assert(ui_button_cap(&software,ui_sheet_labels[action],x,y,colour)==width);return width;
}

static void tests(void)
{
    api=(struct chirky_host_api){.abi_version=CHIRKY_ABI_VERSION,.screen_width=UI_SHEET_WIDTH,.screen_height=UI_SHEET_HEIGHT,
        .fill_rect=fill,.ui_text=text,.ui_panel=panel,.ui_button_cap=cap};
    const struct chirky_ui_colour white={255,255,255,255};

    /* Without a renderer the service measures and draws nothing. */
    assert(!ui_gpu_ready(&gpu,&renderer) && !gpu.failed);
    int measured=chirky_ui_text(&api,CHIRKY_UI_FONT_TEXT,7,9,"Measure",white);
    assert(measured>7+20 && !gpu.atlas.id);
    memset(expected,0,sizeof(expected));memset(blended,0,sizeof(blended));

    assert(rect_renderer_init(&renderer,W,H));
    unsigned char clear[4];
    for(int frame=0;frame<2;frame++) {
        /* A colour no part of the sheet uses, to show the clip. */
        glDisable(GL_SCISSOR_TEST);glClearColor(1,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
        glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,clear);
        rect_renderer_begin(&renderer);
        unsigned atlas=gpu.atlas.id;
        ui_sheet_draw(&api);
        rect_renderer_flush(&renderer);
        /* The atlas is uploaded by the first draw and kept. */
        assert(gpu.atlas.id && !gpu.failed && (frame==0 || gpu.atlas.id==atlas));
        assert(gpu.atlas.width==UI_ATLAS_WIDTH && gpu.atlas.height==UI_ATLAS_HEIGHT);
        assert(renderer.sprites>500 && renderer.batches<=20);
        assert(chirky_ui_text(&api,CHIRKY_UI_FONT_TEXT,7,9,"Measure",(struct chirky_ui_colour){0,0,0,0})==measured);
    }
    glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,actual);
    assert(glGetError()==GL_NO_ERROR);
    int worst=0,soft=0,inexact=0;uint32_t hash=2166136261u;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
        const unsigned char *a=actual[y][x];
        if(x<OX || y<OY || x>=OX+UI_SHEET_WIDTH || y>=OY+UI_SHEET_HEIGHT) {
            /* Nothing escapes the logical viewport. */
            if(memcmp(a,clear,3)){fprintf(stderr,"pixel (%d,%d) outside the viewport was drawn\n",x,y);assert(0);}
            continue;
        }
        const unsigned char *e=expected[y-OY][x-OX];int layers=blended[y-OY][x-OX];
        soft+=layers>0;
        for(int c=0;c<3;c++) {
            int delta=abs((int)a[c]-e[c]);
            hash=(hash^a[c])*16777619u;
            if(delta>layers) {
                fprintf(stderr,"pixel (%d,%d) channel %d: GPU %u, software %u, %d blended layer(s)\n",x-OX,y-OY,c,a[c],e[c],layers);
                assert(0);
            }
            if(delta>worst)worst=delta;
            inexact+=delta!=0;
        }
    }
    assert(soft>2000);
    printf("PASS interface sheet: %u quads in %u batches; %d blended pixels; largest difference from software %d on %d channels; frame hash %08x\n",
        renderer.sprites,renderer.batches,soft,worst,inexact,(unsigned)hash);
    /* The approved image is the same sheet, so the GPU matches it too. */
    if(!ui_canvas_matches(&canvas,"ui-service"))assert(!"software sheet differs from tests/references/ui-service.ppm");
    ui_gpu_destroy(&gpu,&renderer);assert(!gpu.atlas.id);
    rect_renderer_destroy(&renderer);
    assert(glGetError()==GL_NO_ERROR);
}

int main(void)
{
#ifdef __EMSCRIPTEN__
    EmscriptenWebGLContextAttributes attrs;emscripten_webgl_init_context_attributes(&attrs);
    attrs.depth=true;attrs.alpha=false;attrs.antialias=false;attrs.majorVersion=2;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context=emscripten_webgl_create_context("#canvas",&attrs);
    assert(context>0 && emscripten_webgl_make_context_current(context)==EMSCRIPTEN_RESULT_SUCCESS);
#else
    PFNEGLGETPLATFORMDISPLAYEXTPROC get_display=(PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    assert(get_display);
    EGLDisplay display=get_display(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,NULL);
    EGLint major,minor;assert(eglInitialize(display,&major,&minor));assert(eglBindAPI(EGL_OPENGL_ES_API));
    const EGLint attributes[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,16,EGL_NONE};
    EGLConfig config;EGLint count;assert(eglChooseConfig(display,attributes,&config,1,&count) && count);
    const EGLint context_attributes[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    EGLContext context=eglCreateContext(display,config,EGL_NO_CONTEXT,context_attributes);assert(context!=EGL_NO_CONTEXT);
    const EGLint surface_attributes[]={EGL_WIDTH,W,EGL_HEIGHT,H,EGL_NONE};
    EGLSurface surface=eglCreatePbufferSurface(display,config,surface_attributes);assert(surface!=EGL_NO_SURFACE);
    assert(eglMakeCurrent(display,surface,surface,context));
#endif
    glViewport(0,0,W,H);glDisable(GL_DITHER);
    tests();puts("UI_RENDERER_TESTS_PASSED");
#ifdef __EMSCRIPTEN__
    emscripten_run_script("document.body.dataset.textureTests='passed';");
    emscripten_webgl_destroy_context(context);
#else
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroySurface(display,surface);eglDestroyContext(display,context);eglTerminate(display);
#endif
    return 0;
}
