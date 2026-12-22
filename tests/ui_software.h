#ifndef CHIRKY_TEST_UI_SOFTWARE_H
#define CHIRKY_TEST_UI_SOFTWARE_H
/* Software compositor for the interface service: the pixel oracle the GPU
   paths are compared with, and the way tests take screenshots without a GPU.
   Arithmetic is integer and defined here, so its output is byte-exact on any
   machine. Sampling follows rect_renderer_sprite_clipped. */
#include "../src/ui.h"
#include <stdio.h>
#include <string.h>

/* Opaque RGB8. Pixel (x,y), bottom-left origin, is at rgb[(y*stride+x)*3].
   Drawing is clipped to width by height. blended is optional, one byte per
   pixel in the same layout: how many partly transparent layers were drawn
   there since the last opaque one. Each such layer is one 8-bit blend on a
   GPU, and each blend may round one step differently. */
struct ui_canvas { unsigned char *rgb; int stride,width,height; unsigned char *blended; };

static inline void ui_canvas_fill(struct ui_canvas *canvas,int x,int y,int w,int h,
    unsigned char r,unsigned char g,unsigned char b)
{
    for(int yy=y<0?0:y;yy<y+h && yy<canvas->height;yy++)
        for(int xx=x<0?0:x;xx<x+w && xx<canvas->width;xx++) {
            unsigned char *d=canvas->rgb+((size_t)yy*canvas->stride+xx)*3;d[0]=r;d[1]=g;d[2]=b;
            if(canvas->blended)canvas->blended[(size_t)yy*canvas->stride+xx]=0;
        }
}

/* A ui_sink callback; context is a struct ui_canvas. */
static inline void ui_canvas_quad(void *context,const struct ui_quad *q)
{
    struct ui_canvas *canvas=context;
    unsigned char tint[3]={q->colour.r,q->colour.g,q->colour.b};
    for(int yy=q->y<0?0:q->y;yy<q->y+q->h && yy<canvas->height;yy++)
        for(int xx=q->x<0?0:q->x;xx<q->x+q->w && xx<canvas->width;xx++) {
            int sx=q->sx+((xx-q->x+1)*q->sw-1)/q->w,sy=q->sy+((q->y+q->h-yy)*q->sh-1)/q->h;
            int i=sy*UI_ATLAS_WIDTH+sx;
            unsigned level=(ui_atlas_levels[i/2]>>(i&1?0:4))&15u;
            /* Opacity 0..65025: the texel's level times the tint's alpha. */
            unsigned alpha=level*17u*q->colour.a;
            unsigned char *d=canvas->rgb+((size_t)yy*canvas->stride+xx)*3;
            for(int c=0;c<3;c++)d[c]=(unsigned char)((tint[c]*alpha+d[c]*(65025u-alpha)+32512u)/65025u);
            if(canvas->blended && alpha) {
                unsigned char *layers=canvas->blended+(size_t)yy*canvas->stride+xx;
                if(alpha==65025u)*layers=0;else if(*layers<255)++*layers;
            }
        }
}

/* Writes the canvas as a top-down binary PPM. */
static inline bool ui_canvas_write(const struct ui_canvas *canvas,const char *path)
{
    FILE *f=fopen(path,"wb");if(!f)return false;
    fprintf(f,"P6\n%d %d\n255\n",canvas->width,canvas->height);
    for(int y=canvas->height-1;y>=0;y--)
        fwrite(canvas->rgb+(size_t)y*canvas->stride*3,3,(size_t)canvas->width,f);
    return fclose(f)==0;
}

/* Compares the canvas byte for byte with tests/references/<name>.ppm. On a
   difference it writes build/<name>-actual.ppm to look at. Run a test with
   CHIRKY_UPDATE_REFERENCES=1 to replace the references after reviewing an
   intended visual change. */
static inline bool ui_canvas_matches(const struct ui_canvas *canvas,const char *name)
{
    char path[256],header[32];
    snprintf(path,sizeof(path),"tests/references/%s.ppm",name);
    if(getenv("CHIRKY_UPDATE_REFERENCES")) {
        if(!ui_canvas_write(canvas,path))return false;
        printf("Updated %s\n",path);return true;
    }
    int length=snprintf(header,sizeof(header),"P6\n%d %d\n255\n",canvas->width,canvas->height);
    size_t size=(size_t)canvas->width*canvas->height*3;
    unsigned char *approved=malloc(size+(size_t)length+1);
    FILE *f=fopen(path,"rb");
    size_t got=f && approved?fread(approved,1,size+(size_t)length+1,f):0;
    if(f)fclose(f);
    bool same=got==size+(size_t)length && !memcmp(approved,header,(size_t)length);
    for(int y=canvas->height-1,row=0;same && y>=0;y--,row++)
        for(int x=0;x<canvas->width;x++) {
            const unsigned char *a=canvas->rgb+((size_t)y*canvas->stride+x)*3;
            const unsigned char *e=approved+length+((size_t)row*canvas->width+x)*3;
            if(memcmp(a,e,3)) {
                fprintf(stderr,"%s: pixel (%d,%d from the top) is %u,%u,%u; approved %u,%u,%u\n",
                    name,x,row,a[0],a[1],a[2],e[0],e[1],e[2]);
                same=false;break;
            }
        }
    free(approved);
    if(!same) {
        char actual[256];snprintf(actual,sizeof(actual),"build/%s-actual.ppm",name);
        ui_canvas_write(canvas,actual);
        fprintf(stderr,"%s differs from %s; wrote %s\n",name,path,actual);
    }
    return same;
}

#endif
