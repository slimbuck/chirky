#include "game_state.h"
#include "splash_art.h"
#include "chirky_ui.h"
#include "text_encoding.h"
#include <stdio.h>
#include <string.h>

static struct splash_art title_art;
void title_art_load(const char *config) { splash_load_api(&title_art,host,config); }
void title_art_free(void) { splash_free(&title_art); }

static int camera_x, camera_y;
/* Art uses top-down coordinates; the CRT host's origin is bottom-left. */
static void rect(int x, int y, int w, int h, unsigned int c)
{
    host->fill_rect(host->context, x, host->screen_height-y-h, w, h, c>>16, c>>8, c);
}
static void world(int x, int y, int w, int h, unsigned int c)
{
    x -= camera_x; y += 28-camera_y;
    if (x+w <= 0 || x >= host->screen_width || y+h <= 28 || y >= host->screen_height-14) return;
    rect(x, y, w, h, c);
}
static void text(int x, int y, const char *s, int scale, unsigned int c)
{
    host->draw_text(host->context, x, host->screen_height-y-scale, s, scale, c>>16, c>>8, c);
}
static void center(int y, const char *s, int scale, unsigned int c)
{
    text((host->screen_width-((int)chirky_text_length(s)*6-1)*scale)/2, y, s, scale, c);
}

static void rose_art(int x, int y, char kind, bool cut)
{
    world(x-6, y-1, 13, 3, 0x234f40);
    if (cut) {
        world(x-1,y-4,2,5,0x897864); world(x-3,y-1,2,1,0xc2ae80);
        return;
    }
    bool dead = kind == 'd';
    world(x-1,y-10,2,11,dead ? 0x777167 : 0x8fa95b);
    world(x-6,y-6,5,3,dead ? 0x4e4c43 : 0x427547);
    world(x+1,y-8,5,3,dead ? 0x5d5849 : 0x6da353);
    world(x-5,y-6,3,1,dead ? 0x858071 : 0xb0c675);
    unsigned int dark = dead ? 0x101320 : kind == 'r' ? 0x9b3055 : kind == 'p' ? 0xa85183 : kind == 'a' ? 0xb55f43 : 0xaa9995;
    unsigned int mid = dead ? 0x292838 : kind == 'r' ? 0xda4f6a : kind == 'p' ? 0xe591ba : kind == 'a' ? 0xedaa60 : 0xe9d7b8;
    unsigned int light = dead ? 0x514656 : kind == 'r' ? 0xff9a9b : kind == 'p' ? 0xffc5d6 : kind == 'a' ? 0xffd986 : 0xfff3d6;
    int sway = !dead && (garden.tick/40+x/16)%5 == 0 ? 1 : 0;
    x += sway;
    world(x-5,y-17,10,11,dark); world(x-7,y-14,14,6,dark);
    world(x-4,y-17,7,2,mid); world(x-6,y-14,4,5,mid);
    world(x+2,y-13,4,5,mid); world(x-3,y-9,6,3,mid);
    world(x-3,y-15,4,2,light); world(x-2,y-13,5,3,dark);
    world(x,y-12,3,2,light); world(x-2,y-10,2,1,light);
    if (dead) { world(x+5,y-7,2,2,0x292838); world(x-6,y-3,2,1,0x514656); }
}

static void gardener(void)
{
    int x = (int)garden.x, feet = (int)garden.y, y = feet-(int)garden.z;
    int step = garden.moving && !garden.z ? (garden.tick/6)%2 : 0;
    world(x-5,feet-1,11,3,0x23483b);
    world(x-4,y-4-step,3,5,0x363448); world(x+2,y-4+step,3,5,0x363448);
    world(x-5,y-11,11,7,0xa84267); world(x-3,y-10,7,5,0xdb6e8a);
    world(x-2,y-8,5,4,0xf5d7ac);
    world(x-5,y-17,10,7,0x654139); world(x-3,y-16,7,6,0xf3be95);
    world(x+(garden.facing > 0 ? 2 : -2),y-14,1,2,0x363448);
    world(x-5,y-21,10,5,0xe9bf7a); world(x-8,y-17,16,2,0xf8d899);
    world(x-4,y-18,9,1,0xa85b64); world(x-6,y-19,3,2,0xe17d99);
    int side = garden.facing;
    world(x+side*7-1,y-9,3,6,0x865b43);
    world(x+side*8-3,y-11,6,3,0xd5e5d0);
    if (garden.chop > 7) {
        /* A readable all-around sweep matches the circular hit area. */
        int reach = 22-(20-garden.chop)/2;
        world(x-reach,y-10,2,9,0xffedc6); world(x+reach-1,y-10,2,9,0xffedc6);
        world(x-reach+3,y-15,8,2,0xffc99b); world(x+reach-10,y-15,8,2,0xffc99b);
        world(x-8,y+4,16,2,0xffedc6);
    }
}

static void wasp_art(void)
{
    int x = (int)garden.wasp_x, y = (int)garden.wasp_y;
    world(x-5,y,10,3,0x254839);
    int flap = (garden.tick/3)%2;
    world(x-7,y-13-flap*2,6,4,0xd2e9df); world(x+1,y-13-flap*2,6,4,0xf3f4d6);
    world(x-6,y-10,12,6,0x262435); world(x-4,y-10,3,6,0xf2c464);
    world(x+1,y-10,3,6,0xf2c464); world(x+5,y-9,2,2,0xfff0ba);
    world(x-8,y-7,2,1,0xf0dcb9);
}

static void scenery(void)
{
    rect(0,28,host->screen_width,host->screen_height-42,0x386b4e);
    for (int row = 0; row < GARDEN_ROWS; row++) for (int col = 0; col < GARDEN_COLS; col++) {
        int x = col*TILE, y = row*TILE;
        if ((row+col)%2) world(x,y,TILE,TILE,0x3b7051);
        if (col == 0 || col == 23 || row == 0 || row == 15) {
            world(x,y,16,16,0x264f40); world(x+1,y+2,13,9,0x42754c);
            world(x+3,y+2,6,2,0x699253);
        } else if (col == 11 || col == 12 || row == 7 || row == 8) {
            world(x,y,16,16,0xb7a57d); world(x+1,y+2,13,11,0xc9b98e);
            world(x+3,y+3,8,1,0xdfcda0); world(x+12,y+12,2,1,0x998d6f);
        } else {
            world(x+3,y+9,1,3,0x699057); world(x+4,y+10,2,1,0x699057);
            if ((row*7+col)%9 == 0) world(x+11,y+4,2,2,0xd5c58e);
        }
    }
    /* Small lily fountain at the crossing. It is decorative and walkable. */
    world(180,115,25,24,0x897f70); world(178,119,29,16,0xe0cca0);
    world(181,118,23,18,0x568e8e); world(184,120,17,13,0x79b8aa);
    world(185+(garden.tick/18)%5,123,9,1,0xc8e5c8);
    world(193,130,6,3,0x477c55); world(196,128,2,2,0xf5bac4);
    for (int row = 0; row < GARDEN_ROWS; row++) {
        for (int i = 0; i < garden.rose_count; i++) {
            const struct rose *r = &garden.roses[i];
            if (r->y/TILE == row) rose_art(r->x,r->y,r->kind,r->cut);
        }
        if ((int)garden.y/TILE == row) gardener();
    }
    for (int i = 0; i < MAX_PETALS; i++) {
        const struct petal *p = &garden.petals[i];
        if (p->life) world((int)p->x,(int)p->y,2,2,p->colour);
    }
    if (garden.wasp_life) wasp_art();
}

static void hud(void)
{
    int w = host->screen_width, h = host->screen_height;
    char label[48];
    rect(0,0,w,28,0x203d36); rect(0,26,w,2,0x8aa575);
    text(6,5,"ROSEY CHOP",1,0xf7d6b4);
    snprintf(label,sizeof(label),"DEAD %02d",garden.remaining);
    text(6,16,label,1,0xc6d5ad);
    int seconds = (garden.storm_ticks-garden.elapsed+59)/60;
    snprintf(label,sizeof(label),"RAIN %02d",seconds);
    text(w-49,5,label,1,seconds <= 10 ? 0xff9b9b : 0xf7d6b4);
    rect(w-95,17,89,4,0x142b29);
    rect(w-95,17,89*(garden.storm_ticks-garden.elapsed)/garden.storm_ticks,4,seconds <= 10 ? 0xdb7790 : 0x95bca8);
    rect(0,h-14,w,14,0x203d36);
    const char *status = garden.warning ? "WASP INCOMING - KEEP MOVING" : garden.wasp_life ? "WASP CHASING - JUMP TO DODGE" : "LEVEL 1 / THE ROSE GARDEN";
    center(h-10,status,1,garden.warning || garden.wasp_life ? 0xffd483 : 0xa9c49e);
    /* Compact map: every remaining dead rose, the player, and the wasp. */
    int mx = w-53, my = h-53;
    rect(mx-2,my-2,52,36,0x203d36); rect(mx,my,48,32,0x54785b);
    for (int i = 0; i < garden.rose_count; i++) {
        const struct rose *r = &garden.roses[i];
        if (r->kind == 'd' && !r->cut) rect(mx+r->x/8-1,my+r->y/8-1,2,2,0x171828);
    }
    if (garden.wasp_life) rect(mx+(int)garden.wasp_x/8-1,my+(int)garden.wasp_y/8-1,2,2,0xffd483);
    rect(mx+(int)garden.x/8-1,my+(int)garden.y/8-1,2,2,0xffd4c3);
}

/* Title and result screens use the host's interface service: proportional
   text, a rounded card and button caps (docs/ui-service.md). As elsewhere in
   this file, y counts down from the top; text is placed by its baseline. */
static struct chirky_ui_colour colour(unsigned int c)
{
    return (struct chirky_ui_colour){(unsigned char)(c>>16),(unsigned char)(c>>8),(unsigned char)c,255};
}
static void say(enum chirky_ui_font font, int baseline, const char *s, unsigned int c)
{
    chirky_ui_text_centred(host,font,host->screen_width/2,host->screen_height-baseline,s,colour(c));
}
/* The controls, as two centred rows of caps whose tops are at y and y+14. */
static void controls(int y)
{
    const struct chirky_ui_colour chop=colour(0xb9475f),jump=colour(0xa8742f),other=colour(0x55705f),words=colour(0xaacb9f);
    const struct chirky_ui_hint actions[]={{CHIRKY_BUTTON_PRIMARY,"Chop",chop},
        {CHIRKY_BUTTON_SECONDARY,"Jump",jump},{CHIRKY_BUTTON_MENU,"Pause",other}};
    chirky_ui_hints(host,host->screen_width/2,host->screen_height-y-CHIRKY_UI_CAP_HEIGHT,actions,3,words);
    /* The four directions share one word. */
    const struct chirky_ui_hint begin={CHIRKY_BUTTON_PRIMARY,"Begin",chop};
    const struct chirky_ui_colour unseen={0,0,0,0};
    int width=CHIRKY_UI_HINT_GAP+chirky_ui_text_width(host,CHIRKY_UI_FONT_TEXT,"Move")+
        CHIRKY_UI_HINT_SPACING+chirky_ui_hint_width(host,&begin);
    for (int b = CHIRKY_BUTTON_LEFT; b <= CHIRKY_BUTTON_DOWN; b++)
        width += chirky_ui_button_cap(host,(enum chirky_button)b,0,0,unseen)+1;
    int x = (host->screen_width-width)/2, bottom = host->screen_height-y-14-CHIRKY_UI_CAP_HEIGHT;
    for (int b = CHIRKY_BUTTON_LEFT; b <= CHIRKY_BUTTON_DOWN; b++)
        x += chirky_ui_button_cap(host,(enum chirky_button)b,x,bottom,other)+1;
    x = chirky_ui_text(host,CHIRKY_UI_FONT_TEXT,x-1+CHIRKY_UI_HINT_GAP,bottom+2,"Move",words);
    chirky_ui_hint(host,x+CHIRKY_UI_HINT_SPACING,bottom,&begin,colour(0xffb8c6));
}

static void overlay(void)
{
    int w = host->screen_width, h = host->screen_height;
    int width = w-24 < 224 ? w-24 : 224, height = 106, left = (w-width)/2, top = (h-height)/2;
    chirky_ui_card(host,left,h-top-height,width,height,colour(0x203d36),colour(0xefd8ac));
    if (garden.phase == TITLE) {
        /* Shown only when the title artwork is unavailable. */
        say(CHIRKY_UI_FONT_BOLD,top+19,"Rosey Chop",0xffb8c6);
        say(CHIRKY_UI_FONT_TEXT,top+36,"Chop every black rose before the rain",0xffedcc);
        say(CHIRKY_UI_FONT_TEXT,top+49,"One wasp sting ends the run",0xe9b76a);
        controls(top+62);
    } else {
        bool won = garden.phase == WON;
        say(CHIRKY_UI_FONT_BOLD,top+19,won ? "Garden saved" : "Game over",won ? 0xffb8c6 : 0xe9b76a);
        say(CHIRKY_UI_FONT_TEXT,top+36,won ? "Every dead rose is gone" : garden.phase == STUNG ? "The wasp stung you" : "The rainstorm has arrived",0xffedcc);
        char line[80];
        snprintf(line,sizeof(line),"%d of %d black roses chopped",garden.total-garden.remaining,garden.total);
        say(CHIRKY_UI_FONT_TEXT,top+50,line,0xaacb9f);
        if (won) snprintf(line,sizeof(line),"Time: %d.%02d seconds",garden.elapsed/60,(garden.elapsed%60)*100/60);
        else snprintf(line,sizeof(line),"%s",garden.phase == STUNG ? "Keep moving, and time your jump to clear the wasp." : "Hold chop as you run past the black roses.");
        /* Advice may take two lines on a narrow viewport. */
        chirky_ui_text_wrapped(host,CHIRKY_UI_FONT_TEXT,left+10,h-(top+64),width-20,line,colour(0xf7d6b4),true);
        const struct chirky_ui_hint again={CHIRKY_BUTTON_PRIMARY,"Play again",colour(0xb9475f)};
        chirky_ui_hints(host,w/2,h-(top+height-8),&again,1,colour(0xffb8c6));
    }
}

static void render_scene(void)
{
    if (garden.phase==TITLE && splash_draw(&title_art,host)) {
        int top=host->screen_height-57;
        rect(0,top,host->screen_width,57,0x203d36);
        say(CHIRKY_UI_FONT_TEXT,top+12,"Chop black roses before the rain",0xffedcc);
        say(CHIRKY_UI_FONT_TEXT,top+24,"Dodge the wasp: one sting ends the run",0xe9b76a);
        controls(top+29);
        return;
    }
    int view_h = host->screen_height-42;
    camera_x = (int)clamp_value(garden.x-host->screen_width/2,0,WORLD_W-host->screen_width > 0 ? WORLD_W-host->screen_width : 0);
    camera_y = (int)clamp_value(garden.y-view_h/2,0,WORLD_H-view_h > 0 ? WORLD_H-view_h : 0);
    chirky_scope(host,"world",true);scenery();chirky_scope(host,"world",false);
    chirky_scope(host,"rain",true);
    if (garden.elapsed > garden.storm_ticks-15*60 || garden.phase == STORM) {
        int drops = garden.phase == STORM ? 65 : 14;
        for (int i = 0; i < drops; i++) {
            int x = (i*47+garden.tick*2)%host->screen_width;
            int y = 28+(i*31+garden.tick*5)%view_h;
            rect(x,y,1,5,0x93b5ba);
        }
    }
    chirky_scope(host,"rain",false);
    chirky_scope(host,"hud",true);hud();chirky_scope(host,"hud",false);
    if (garden.phase != PLAY) {
        chirky_scope(host,"result",true);overlay();chirky_scope(host,"result",false);
    }
}

void garden_render(void)
{
    const char *scene=garden.phase==TITLE?"scene.title":garden.phase==PLAY?"scene.play":
        garden.phase==WON?"scene.won":garden.phase==STUNG?"scene.stung":"scene.storm";
    chirky_scope(host,scene,true);render_scene();chirky_scope(host,scene,false);
}
