/* Software screenshots: the host's 5x7 font and the interface service's
   compositor. Portable; no GPU or platform headers. */
#include "chirky.h"
#include "pixel_font.h"
#include "ui_software.h"
#include "../games/rosey-chop/game_state.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const struct chirky_game_api *chirky_game_entry(void);
static unsigned char pixels[240][320][3];
static int draws, sounds;
static struct chirky_host_api test_host;
static const struct chirky_game_api *game;
static struct chirky_input controls;

static void rectangle(void *ctx, int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b)
{
    (void)ctx; draws++;
    assert(w >= 0 && h >= 0);
    for (int yy=y; yy<y+h; yy++) for (int xx=x; xx<x+w; xx++)
        if (xx>=0 && xx<test_host.screen_width && yy>=0 && yy<test_host.screen_height) {
            pixels[yy][xx][0]=r; pixels[yy][xx][1]=g; pixels[yy][xx][2]=b;
        }
}
static void lettering(void *ctx, int x, int y, const char *s, int scale, unsigned char r, unsigned char g, unsigned char b)
{
    assert(x >= 0 && x+(int)chirky_text_length(s)*6*scale-scale <= test_host.screen_width);
    assert(y-6*scale >= 0 && y+scale <= test_host.screen_height);
    for (; *s; x+=6*scale) {
        const uint8_t *rows=glyph(chirky_text_next(&s));
        for (int row=0; row<7; row++) for (int col=0; col<5; col++)
            if (rows[row] & (1u<<(4-col))) rectangle(ctx,x+col*scale,y-row*scale,scale,scale,r,g,b);
    }
}
static void effect(void *ctx, const char *device, const char *path)
{
    (void)ctx; (void)device;
    FILE *f=fopen(path,"rb"); assert(f);
    char magic[4]; assert(fread(magic,1,4,f)==4 && !memcmp(magic,"RIFF",4)); fclose(f); sounds++;
}
/* An SNES pad, then a keyboard and a generic controller for the layout checks. */
static const char *const label_sets[3][CHIRKY_BUTTON_COUNT]={
    {CHIRKY_ARROW_LEFT,CHIRKY_ARROW_RIGHT,CHIRKY_ARROW_UP,CHIRKY_ARROW_DOWN,"B","Y","START","SELECT"},
    {"A","D","W","S","N","M","ENTER","ESC"},
    {"AX0 NEG","AX0 POS","AX1 NEG","AX1 POS","BTN 1","BTN 12","BTN 9","BTN 8"}};
static int label_set;
static void label(void *ctx, enum chirky_button action, char *s, size_t n)
{
    (void)ctx; snprintf(s,n,"%s",label_sets[label_set][action]);
}
/* Interface service: the shared layout, composited into the same pixels.
   Every quad must lie inside the viewport at every supported size. */
static int quads;
static struct ui_canvas canvas(void)
{ return (struct ui_canvas){&pixels[0][0][0],320,test_host.screen_width,test_host.screen_height,NULL}; }
static void quad(void *ctx, const struct ui_quad *q)
{
    (void)ctx; quads++;
    assert(q->x>=0 && q->y>=0 && q->x+q->w<=test_host.screen_width && q->y+q->h<=test_host.screen_height);
    struct ui_canvas target=canvas(); ui_canvas_quad(&target,q);
}
static const struct ui_sink sink={quad,NULL};
static int ui_lettering(void *ctx, enum chirky_ui_font font, int x, int baseline, const char *s, struct chirky_ui_colour c)
{ (void)ctx; return ui_text(&sink,font,x,baseline,s,c); }
static void ui_card(void *ctx, const struct chirky_ui_panel *panel)
{ (void)ctx; ui_panel(&sink,panel); }
static int ui_cap(void *ctx, enum chirky_button action, int x, int y, struct chirky_ui_colour c)
{ char s[CHIRKY_INPUT_LABEL_SIZE]; label(ctx,action,s,sizeof(s)); return ui_button_cap(&sink,s,x,y,c); }
static void preview(const char *name)
{
    draws=0; game->render(); assert(draws>0 && draws<(garden.phase==TITLE?320*240:5000));
    char path[256]; snprintf(path,sizeof(path),"build/rosey-%s.ppm",name);
    struct ui_canvas shot=canvas(); assert(ui_canvas_write(&shot,path));
}
/* A screen that uses the interface service, compared byte for byte with its
   approved image in tests/references. */
static void approved(const char *name)
{
    quads=0; preview(name); assert(quads>40);
    char reference[64]; snprintf(reference,sizeof(reference),"rosey-%s",name);
    struct ui_canvas shot=canvas(); assert(ui_canvas_matches(&shot,reference));
}
static void begin(void)
{
    memset(&controls,0,sizeof(controls));
    game->update(&controls);game->update(&controls);
    garden.result_age=41; controls.button_pressed[CHIRKY_BUTTON_PRIMARY]=true;
    game->update(&controls); controls.button_pressed[CHIRKY_BUTTON_PRIMARY]=false;
    assert(garden.phase==PLAY && garden.elapsed==0 && garden.remaining==18);
    game->update(&controls);game->update(&controls);
}
int main(void)
{
    test_host=(struct chirky_host_api){.abi_version=CHIRKY_ABI_VERSION,
        .screen_width=288,.screen_height=216,.fill_rect=rectangle,
        .play_sound=effect,.draw_text=lettering,.button_label=label,
        .ui_text=ui_lettering,.ui_panel=ui_card,.ui_button_cap=ui_cap};
    game=chirky_game_entry(); assert(game->abi_version==CHIRKY_ABI_VERSION);
    assert(game->init(&test_host,"games/rosey-chop/game.conf"));
    assert(garden.total==18 && garden.rose_count==96 && garden.phase==TITLE);
    for (int i=0;i<3600;i++) game->update(&controls);
    assert(garden.phase==TITLE && !garden.elapsed); approved("title");
    controls.button_pressed[CHIRKY_BUTTON_START]=true;game->update(&controls);
    controls.button_pressed[CHIRKY_BUTTON_START]=false;assert(garden.phase==PLAY);
    game->update(&controls);game->update(&controls);preview("garden");
    controls.buttons[CHIRKY_BUTTON_LEFT]=true;
    for (int i=0;i<150;i++) game->update(&controls);
    assert(garden.x==10); controls.buttons[CHIRKY_BUTTON_LEFT]=false;
    garden.phase=STORM; begin();
    /* A full route uses real directional input, held chop and timed jump, with wasps enabled. */
    int route_ticks=0;
    while (garden.phase==PLAY && route_ticks++<garden.storm_ticks) {
        const struct rose *nearest=NULL; float best=1e9f;
        for (int i=0;i<garden.rose_count;i++) {
            struct rose *r=&garden.roses[i];
            float dx=r->x-garden.x,dy=r->y-garden.y,d=dx*dx+dy*dy;
            if (r->kind=='d' && !r->cut && d<best) { nearest=r; best=d; }
        }
        assert(nearest);
        controls.buttons[CHIRKY_BUTTON_LEFT]=nearest->x<garden.x-2;
        controls.buttons[CHIRKY_BUTTON_RIGHT]=nearest->x>garden.x+2;
        controls.buttons[CHIRKY_BUTTON_UP]=nearest->y<garden.y-2;
        controls.buttons[CHIRKY_BUTTON_DOWN]=nearest->y>garden.y+2;
        controls.buttons[CHIRKY_BUTTON_PRIMARY]=true;
        float dx=garden.wasp_x-garden.x,dy=garden.wasp_y-garden.y;
        controls.button_pressed[CHIRKY_BUTTON_SECONDARY]=garden.wasp_life && dx*dx+dy*dy<40*40;
        game->update(&controls);
    }
    assert(garden.phase==WON && garden.remaining==0);
    for (int i=0;i<garden.rose_count;i++) assert(garden.roses[i].cut==(garden.roses[i].kind=='d'));
    printf("Rosey Chop: complete input-driven route in %.2f seconds.\n",garden.elapsed/60.f);
    approved("win"); int elapsed=garden.elapsed;
    for (int i=0;i<40;i++) game->update(&controls);
    assert(garden.elapsed==elapsed); begin();
    for (int i=0;i<garden.rose_count;i++) assert(!garden.roses[i].cut);
    assert(!garden.wasp_life && !garden.warning && !garden.z && !garden.chop);
    garden.elapsed=garden.next_wasp-1; game->update(&controls); assert(garden.warning==89 && !garden.wasp_life);
    for (int i=0;i<89;i++) game->update(&controls);
    assert(!garden.warning && garden.wasp_life==garden.wasp_duration);
    garden.wasp_life=1; garden.wasp_x=10; garden.wasp_y=10;
    game->update(&controls); assert(!garden.wasp_life && garden.next_wasp==garden.elapsed+garden.wasp_interval);
    garden.wasp_x=garden.x; garden.wasp_y=garden.y; garden.wasp_life=60;
    garden.z=12; garden.vz=0; game->update(&controls); assert(garden.phase==PLAY);
    preview("wasp");
    garden.z=garden.vz=0; garden.wasp_x=garden.x; garden.wasp_y=garden.y;
    game->update(&controls); assert(garden.phase==STUNG); approved("sting"); begin();
    controls.button_pressed[CHIRKY_BUTTON_SECONDARY]=true; game->update(&controls);
    controls.button_pressed[CHIRKY_BUTTON_SECONDARY]=false; assert(garden.z>0);
    for (int i=0;i<35;i++) game->update(&controls);
    assert(garden.z==0 && garden.vz==0);
    garden.elapsed=garden.storm_ticks-1; game->update(&controls);
    assert(garden.phase==STORM); preview("storm"); begin();
    /* All phases fit the supported CRT-safe areas, including custom labels. */
    const int sizes[][2]={{320,240},{288,216},{256,192}};
    for (int i=0;i<3;i++) for (label_set=0;label_set<3;label_set++) {
        test_host.screen_width=sizes[i][0]; test_host.screen_height=sizes[i][1];
        for (int phase=TITLE;phase<=STORM;phase++) { garden.phase=phase; quads=0; game->render(); assert(quads>40 || phase==PLAY); }
    }
    label_set=0;
    game->shutdown(); game->shutdown();
    /* The game needs the interface service and says so at init. */
    struct chirky_host_api bare=test_host; bare.ui_text=NULL;
    assert(!game->init(&bare,"games/rosey-chop/game.conf")); game->shutdown();
    assert(!game->init(&test_host,"/tmp/rosey-missing-config"));
    assert(game->init(&test_host,"games/rosey-chop/game.conf"));
    memset(&controls,0,sizeof(controls));
    controls.buttons[CHIRKY_BUTTON_PRIMARY]=controls.button_pressed[CHIRKY_BUTTON_PRIMARY]=true;
    game->update(&controls);assert(garden.phase==PLAY);
    controls.button_pressed[CHIRKY_BUTTON_PRIMARY]=false;
    for(int i=0;i<10;i++)game->update(&controls);
    assert(garden.chop==0); /* Beginning a run must not also chop. */
    controls.buttons[CHIRKY_BUTTON_SECONDARY]=controls.button_pressed[CHIRKY_BUTTON_SECONDARY]=true;
    game->update(&controls);assert(garden.z==0 && garden.chop==0);
    memset(&controls,0,sizeof(controls));game->update(&controls);game->update(&controls);
    controls.buttons[CHIRKY_BUTTON_PRIMARY]=controls.button_pressed[CHIRKY_BUTTON_PRIMARY]=true;
    game->update(&controls);assert(garden.chop>0);
    game->shutdown();
    assert(sounds>0);
    puts("Rosey Chop: controls, healthy roses, win/replay, warning, sting, jump, storm and CRT layouts passed.");
}
