#ifndef CHIRKY_UI_SERVICE_H
#define CHIRKY_UI_SERVICE_H
/* Interface service layout (docs/ui-service.md). Portable: turns text, panels
   and button caps into tinted quads from the atlas in ui_atlas.h. Both hosts
   send the quads to the GPU through ui_gpu.h; tests composite them in software.
   Nothing here knows about GL, offsets or clipping. */
#include "chirky.h"
#include "ui_atlas.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Destination in logical pixels, bottom-left origin. Source in atlas texels,
   top-left origin. Glyph quads have w==sw and h==sh; only the flat middle of a
   panel or cap is stretched, from a single texel. */
struct ui_quad { int x,y,w,h,sx,sy,sw,sh; struct chirky_ui_colour colour; };
/* A sink with quad==NULL measures without drawing. */
struct ui_sink { void (*quad)(void *context,const struct ui_quad *quad); void *context; };

enum { UI_PANEL_MINIMUM=8, UI_CAP_SIZE=11, UI_CAP_PADDING=3, UI_SHADOW_DROP=2, UI_COORDINATE_LIMIT=1<<20 };

/* The atlas as tightly packed top-down RGBA8: white at sixteen opacities. */
static inline void ui_atlas_rgba(unsigned char *rgba)
{
    for(int i=0;i<UI_ATLAS_WIDTH*UI_ATLAS_HEIGHT;i++) {
        unsigned level=(ui_atlas_levels[i/2]>>(i&1?0:4))&15u;
        rgba[i*4]=rgba[i*4+1]=rgba[i*4+2]=255;rgba[i*4+3]=(unsigned char)(level*17);
    }
}

/* Decodes one UTF-8 character. A byte that does not start a valid sequence is
   consumed alone and reported as '?', so a bad string cannot stall a caller. */
static inline unsigned ui_next(const char **text)
{
    const unsigned char *p=(const unsigned char *)*text;
    unsigned c=p[0];
    if(!c)return 0;
    if(c<0x80){*text+=1;return c;}
    if(c>=0xc2 && c<=0xdf && (p[1]&0xc0)==0x80){*text+=2;return (c&0x1f)<<6|(p[1]&0x3f);}
    if(c>=0xe0 && c<=0xef && (p[1]&0xc0)==0x80 && (p[2]&0xc0)==0x80) {
        unsigned code=(c&0x0f)<<12|(p[1]&0x3f)<<6|(p[2]&0x3f);
        *text+=3;return code>=0x800?code:'?';
    }
    if(c>=0xf0 && c<=0xf4 && (p[1]&0xc0)==0x80 && (p[2]&0xc0)==0x80 && (p[3]&0xc0)==0x80){*text+=4;return '?';}
    *text+=1;return '?';
}

static inline const struct ui_face *ui_face(enum chirky_ui_font font)
{ return (int)font>=0 && (int)font<UI_FACE_COUNT?&ui_faces[font]:NULL; }

static inline const struct ui_glyph *ui_glyph(const struct ui_face *face,unsigned code)
{
    if(code>=32 && code<=126)return &face->glyphs[code-32];
    for(int i=95;i<UI_GLYPH_COUNT;i++)if(face->glyphs[i].code==code)return &face->glyphs[i];
    return &face->glyphs['?'-32];
}

static inline bool ui_coordinate(int64_t value)
{ return value>=-UI_COORDINATE_LIMIT && value<=UI_COORDINATE_LIMIT; }

static inline void ui_emit(const struct ui_sink *sink,int64_t x,int64_t y,int w,int h,
    int sx,int sy,int sw,int sh,struct chirky_ui_colour colour)
{
    if(!sink || !sink->quad || !colour.a || w<=0 || h<=0 || !ui_coordinate(x) || !ui_coordinate(y))return;
    struct ui_quad quad={(int)x,(int)y,w,h,sx,sy,sw,sh,colour};
    sink->quad(sink->context,&quad);
}

/* Returns the pen after the last character. Far-off pens stop at INT_MIN/MAX. */
static inline int ui_text(const struct ui_sink *sink,enum chirky_ui_font font,int x,int baseline,
    const char *text,struct chirky_ui_colour colour)
{
    const struct ui_face *face=ui_face(font);
    if(!face || !text)return x;
    int64_t pen=x;
    for(unsigned code;(code=ui_next(&text));) {
        const struct ui_glyph *g=ui_glyph(face,code);
        if(g->w)ui_emit(sink,pen+g->left,(int64_t)baseline+g->top-g->h,g->w,g->h,g->x,g->y,g->w,g->h,colour);
        pen+=g->advance;
    }
    return pen<INT_MIN?INT_MIN:pen>INT_MAX?INT_MAX:(int)pen;
}

/* Nine slices of a 9x9 mask. Slices are named from the top: rows 0 (top
   corners), 1 (stretched middle) and 2 (bottom corners). */
static inline void ui_slice9(const struct ui_sink *sink,const struct ui_shape *shape,
    int x,int y,int w,int h,struct chirky_ui_colour colour,int first_row,bool hollow)
{
    /* The mask's corners are its first and last four texels; its middle
       texel stretches. The same split serves columns and rows. */
    const int source[3]={0,4,5},extent[3]={4,1,4};
    const int dx[3]={0,4,w-4},dw[3]={4,w-8,4},dy[3]={h-4,4,0},dh[3]={4,h-8,4};
    for(int row=first_row;row<3;row++)for(int col=0;col<3;col++) {
        if(hollow && row==1 && col==1)continue;
        ui_emit(sink,(int64_t)x+dx[col],(int64_t)y+dy[row],dw[col],dh[row],
            shape->x+source[col],shape->y+source[row],extent[col],extent[row],colour);
    }
}

static inline void ui_panel(const struct ui_sink *sink,const struct chirky_ui_panel *panel)
{
    if(!panel || panel->width<UI_PANEL_MINIMUM || panel->height<UI_PANEL_MINIMUM ||
       panel->width>UI_COORDINATE_LIMIT || panel->height>UI_COORDINATE_LIMIT)return;
    /* Only the strip of shadow that shows below the panel is drawn: every
       blended pixel costs GPU time on the Pi. */
    if(panel->shadow && ui_coordinate((int64_t)panel->y-UI_SHADOW_DROP))
        ui_slice9(sink,&ui_shape_box,panel->x,panel->y-UI_SHADOW_DROP,panel->width,panel->height,
            (struct chirky_ui_colour){0,0,0,panel->shadow},2,false);
    ui_slice9(sink,&ui_shape_box,panel->x,panel->y,panel->width,panel->height,panel->fill,0,false);
    ui_slice9(sink,&ui_shape_ring,panel->x,panel->y,panel->width,panel->height,panel->edge,0,true);
}

/* Generic controller identifiers are shortened as in the console's input
   test: "AX1 NEG" to "A1-", "AX1 POS" to "A1+", "BTN 3" to "B3". */
static inline const char *ui_cap_label(const char *label,char out[CHIRKY_INPUT_LABEL_SIZE])
{
    unsigned code;char direction[8];
    if(!label)return "";
    if(sscanf(label,"AX%u %7s",&code,direction)==2 && (!strcmp(direction,"NEG") || !strcmp(direction,"POS")))
        snprintf(out,CHIRKY_INPUT_LABEL_SIZE,"A%u%s",code,direction[0]=='N'?"-":"+");
    else if(sscanf(label,"BTN %u",&code)==1)snprintf(out,CHIRKY_INPUT_LABEL_SIZE,"B%u",code);
    else return label;
    return out;
}

/* What a cap looks like follows what the player is holding, not the game: a
   key for a keyboard, the pad's own colours for a controller the console
   knows, the on-screen buttons' colours for touch. Only a controller the
   console does not know is drawn in the colour the game passed. */
enum ui_cap_device { UI_CAP_GENERIC, UI_CAP_KEYBOARD, UI_CAP_SNES, UI_CAP_TOUCH };
struct ui_cap_look { struct chirky_ui_colour fill,ink,lip; bool key; };

static inline struct ui_cap_look ui_cap_look(enum ui_cap_device device,int action,const char *label,
    struct chirky_ui_colour colour)
{
    const struct chirky_ui_colour white={255,255,255,255},dark={37,36,51,255},
        coral={250,114,110,255},teal={85,212,194,255},slate={92,90,108,255};
    struct ui_cap_look look={colour,white,colour,false};
    if(device==UI_CAP_KEYBOARD) {
        /* A key: a light face over a darker front edge. Primary and
           Secondary carry the colours the browser's own key legend uses. */
        look=(struct ui_cap_look){{228,226,236,255},dark,{140,136,160,255},true};
        if(action==CHIRKY_BUTTON_PRIMARY){look.fill=coral;look.lip=(struct chirky_ui_colour){178,70,76,255};}
        if(action==CHIRKY_BUTTON_SECONDARY){look.fill=teal;look.lip=(struct chirky_ui_colour){44,142,132,255};}
    } else if(device==UI_CAP_SNES) {
        /* The four face buttons of a Super Famicom or European pad. */
        look.fill=slate;
        if(label && label[0] && !label[1])switch(label[0]) {
            case 'A':look.fill=(struct chirky_ui_colour){214,50,54,255};break;
            case 'B':look.fill=(struct chirky_ui_colour){244,196,48,255};look.ink=dark;break;
            case 'X':look.fill=(struct chirky_ui_colour){44,96,204,255};break;
            case 'Y':look.fill=(struct chirky_ui_colour){34,150,78,255};break;
        }
    } else if(device==UI_CAP_TOUCH) {
        look.fill=slate;
        if(action==CHIRKY_BUTTON_PRIMARY){look.fill=coral;look.ink=dark;}
        if(action==CHIRKY_BUTTON_SECONDARY){look.fill=teal;look.ink=dark;}
    }
    look.fill.a=look.lip.a=look.ink.a=colour.a;
    return look;
}

/* A cap for one button, with its bottom-left corner at x,y. The ink, not the
   advance, is centred, so a single letter sits in the middle of its circle.
   Returns the width, which depends on the label alone; a clear colour or a
   NULL sink only measures. colour's opacity fades the whole cap. */
static inline int ui_button_cap_for(const struct ui_sink *sink,enum ui_cap_device device,int action,
    const char *label,int x,int y,struct chirky_ui_colour colour)
{
    const struct ui_face *face=&ui_faces[CHIRKY_UI_FONT_BOLD];
    char compact[CHIRKY_INPUT_LABEL_SIZE];
    label=ui_cap_label(label,compact);
    int pen=0,left=INT_MAX,right=INT_MIN,characters=0;
    for(const char *p=label;;) {
        unsigned code=ui_next(&p);if(!code)break;
        const struct ui_glyph *g=ui_glyph(face,code);characters++;
        if(g->w) {
            if(pen+g->left<left)left=pen+g->left;
            if(pen+g->left+g->w>right)right=pen+g->left+g->w;
        }
        pen+=g->advance;
    }
    /* One character keeps the circle unless it would touch the rim; a word
       needs room inside the round ends. */
    int ink=right>left?right-left:0,width=ink+(characters>1?UI_CAP_PADDING:1)*2;
    if(width<UI_CAP_SIZE)width=UI_CAP_SIZE;
    if(!colour.a)return width;
    struct ui_cap_look look=ui_cap_look(device,action,label,colour);
    int baseline=y+2;
    if(look.key) {
        /* Square corners one pixel deep, from the atlas's one solid texel:
           the front edge is the bottom two rows, the face the nine above. */
        int sx=ui_shape_box.x+4,sy=ui_shape_box.y+4;
        ui_emit(sink,(int64_t)x+1,y,width-2,1,sx,sy,1,1,look.lip);
        ui_emit(sink,x,(int64_t)y+1,width,1,sx,sy,1,1,look.lip);
        ui_emit(sink,x,(int64_t)y+2,width,UI_CAP_SIZE-3,sx,sy,1,1,look.fill);
        ui_emit(sink,(int64_t)x+1,(int64_t)y+UI_CAP_SIZE-1,width-2,1,sx,sy,1,1,look.fill);
        baseline=y+3;
    } else {
        const struct ui_shape *cap=&ui_shape_cap;
        ui_emit(sink,x,y,5,UI_CAP_SIZE,cap->x,cap->y,5,UI_CAP_SIZE,look.fill);
        ui_emit(sink,(int64_t)x+5,y,width-10,UI_CAP_SIZE,cap->x+5,cap->y,1,UI_CAP_SIZE,look.fill);
        ui_emit(sink,(int64_t)x+width-5,y,5,UI_CAP_SIZE,cap->x+6,cap->y,5,UI_CAP_SIZE,look.fill);
    }
    if(ink && ui_coordinate(x) && ui_coordinate(y))
        ui_text(sink,CHIRKY_UI_FONT_BOLD,x+(width-ink+1)/2-left,baseline,label,look.ink);
    return width;
}

/* The cap of a controller the console does not know: the caller's colour. */
static inline int ui_button_cap(const struct ui_sink *sink,const char *label,int x,int y,
    struct chirky_ui_colour colour)
{ return ui_button_cap_for(sink,UI_CAP_GENERIC,-1,label,x,y,colour); }

#endif
