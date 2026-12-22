/* Software implementation of rect_renderer.h for the headless script host.
   It draws into a 320x240 RGB framebuffer with integer arithmetic wherever the
   GLES renderer's result is defined by integers, so a frame is the same bytes
   on every machine. It mirrors src/rect_renderer.c: change both together.

   Exact by construction: rectangles, 1:1 and nearest-scaled sprites, flips,
   clipping, text, opaque and binary-alpha pixels.
   Reference semantics only (a GPU may differ by one level): partial alpha or
   tint products, which round to nearest here, and mesh shading/coverage. */
#include "renderer.h"
#include "rect_renderer.h"
#include "pixel_font.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { TEXTURES=192 };
struct texture { unsigned char *rgba; int width,height; };
static struct texture textures[TEXTURES];
static unsigned char *frame; /* bottom-up RGB, like glReadPixels */
static double *depth;
static int frame_width,frame_height;

bool rect_renderer_init(struct rect_renderer *r,int width,int height)
{
    memset(r,0,sizeof(*r));
    if(width<=0 || height<=0)return false;
    free(frame);free(depth);
    frame=calloc((size_t)width*height,3);depth=malloc((size_t)width*height*sizeof(*depth));
    if(!frame || !depth){free(frame);free(depth);frame=NULL;depth=NULL;return false;}
    frame_width=r->width=width;frame_height=r->height=height;
    r->program=r->texture_program=1; /* "initialized" for shared helpers such as image_cache.h */
    return true;
}

void rect_renderer_destroy(struct rect_renderer *r)
{
    for(int i=0;i<TEXTURES;i++){free(textures[i].rgba);textures[i]=(struct texture){0};}
    free(frame);free(depth);frame=NULL;depth=NULL;frame_width=frame_height=0;
    memset(r,0,sizeof(*r));
}

void rect_renderer_begin(struct rect_renderer *r)
{ r->rectangles=0;r->sprites=0;r->batches=0; }
void rect_renderer_flush(struct rect_renderer *r) { (void)r; }

void headless_clear(unsigned char red,unsigned char green,unsigned char blue)
{
    for(size_t i=0;i<(size_t)frame_width*frame_height;i++) {
        frame[i*3]=red;frame[i*3+1]=green;frame[i*3+2]=blue;
    }
}

void headless_read(unsigned char *rgb)
{
    for(int row=0;row<frame_height;row++)
        memcpy(rgb+(size_t)row*frame_width*3,frame+(size_t)(frame_height-1-row)*frame_width*3,(size_t)frame_width*3);
}

void rect_renderer_rect(struct rect_renderer *r,int x,int y,int w,int h,uint8_t red,uint8_t green,uint8_t blue)
{
    if(w<=0 || h<=0)return;
    int64_t x0=x,y0=y,x1=(int64_t)x+w,y1=(int64_t)y+h;
    if(x0<0)x0=0;
    if(y0<0)y0=0;
    if(x1>r->width)x1=r->width;
    if(y1>r->height)y1=r->height;
    for(int64_t yy=y0;yy<y1;yy++)for(int64_t xx=x0;xx<x1;xx++) {
        unsigned char *p=frame+((size_t)yy*r->width+xx)*3;
        p[0]=red;p[1]=green;p[2]=blue;
    }
    r->rectangles++;
}

bool rect_renderer_texture_create(struct rect_renderer *r,struct rect_renderer_texture *t,
                                 int width,int height,const void *rgba,size_t size)
{
    if(!r || !r->program || !t || t->id)return false;
    memset(t,0,sizeof(*t));
    if(!rgba || width<=0 || height<=0 || (size_t)width>SIZE_MAX/4/(size_t)height ||
       size<(size_t)width*(size_t)height*4)return false;
    for(int i=0;i<TEXTURES;i++)if(!textures[i].rgba) {
        size_t bytes=(size_t)width*height*4;
        textures[i].rgba=malloc(bytes);
        if(!textures[i].rgba)return false;
        memcpy(textures[i].rgba,rgba,bytes);
        textures[i].width=width;textures[i].height=height;
        t->id=(unsigned)i+1;t->width=width;t->height=height;return true;
    }
    return false;
}

void rect_renderer_texture_delete(struct rect_renderer *r,struct rect_renderer_texture *t)
{
    (void)r;
    if(!t)return;
    if(t->id && t->id<=TEXTURES){free(textures[t->id-1].rgba);textures[t->id-1]=(struct texture){0};}
    memset(t,0,sizeof(*t));
}

static inline unsigned div255(unsigned value) { return (value+127)/255; }

/* Straight-alpha source-over of one texel times the tint, rounded to nearest. */
static void blend(int x,int y,const unsigned char *texel,const unsigned char *tint)
{
    unsigned alpha=div255((unsigned)texel[3]*tint[3]);
    if(!alpha)return;
    unsigned char *p=frame+((size_t)y*frame_width+x)*3;
    for(int c=0;c<3;c++) {
        unsigned colour=div255((unsigned)texel[c]*tint[c]);
        p[c]=(unsigned char)div255(colour*alpha+p[c]*(255-alpha));
    }
}

static const unsigned char *texel_at(const struct texture *image,int64_t x,int64_t y)
{
    /* CLAMP_TO_EDGE */
    if(x<0)x=0;
    if(y<0)y=0;
    if(x>=image->width)x=image->width-1;
    if(y>=image->height)y=image->height-1;
    return image->rgba+((size_t)y*image->width+(size_t)x)*4;
}

static const struct texture *lookup(const struct rect_renderer_texture *t)
{ return t && t->id && t->id<=TEXTURES && textures[t->id-1].rgba?&textures[t->id-1]:NULL; }

void rect_renderer_sprite(struct rect_renderer *r,const struct rect_renderer_texture *t,
                          int x,int y,int width,int height,int sx,int sy,int sw,int sh,
                          uint8_t red,uint8_t green,uint8_t blue,uint8_t alpha,bool flip_x)
{
    rect_renderer_sprite_clipped(r,t,x,y,width,height,sx,sy,sw,sh,red,green,blue,alpha,flip_x,
                                 0,0,r->width,r->height);
}

void rect_renderer_sprite_clipped(struct rect_renderer *r,const struct rect_renderer_texture *t,
                                  int x,int y,int width,int height,int sx,int sy,int sw,int sh,
                                  uint8_t red,uint8_t green,uint8_t blue,uint8_t alpha,bool flip_x,
                                  int clip_x,int clip_y,int clip_w,int clip_h)
{
    const struct texture *image=lookup(t);
    if(!image || width<=0 || height<=0 || !alpha || clip_w<=0 || clip_h<=0 ||
       sx<0 || sy<0 || sw<=0 || sh<=0 || sw>t->width || sh>t->height ||
       sx>t->width-sw || sy>t->height-sh)return;
    int64_t x0=x,y0=y,x1=(int64_t)x+width,y1=(int64_t)y+height;
    int64_t cx1=(int64_t)clip_x+clip_w,cy1=(int64_t)clip_y+clip_h;
    if(x0<clip_x)x0=clip_x;
    if(y0<clip_y)y0=clip_y;
    if(x1>cx1)x1=cx1;
    if(y1>cy1)y1=cy1;
    if(x0<0)x0=0;
    if(y0<0)y0=0;
    if(x1>r->width)x1=r->width;
    if(y1>r->height)y1=r->height;
    if(x0>=x1 || y0>=y1)return;
    const unsigned char tint[]={red,green,blue,alpha};
    /* rect_renderer.h: source=floor(((p+1)*s-1)/d), rows counted from the top. */
    for(int64_t yy=y0;yy<y1;yy++) {
        int64_t row=(int64_t)y+height-1-yy;
        int64_t v=sy+((row+1)*sh-1)/height;
        for(int64_t xx=x0;xx<x1;xx++) {
            int64_t column=((xx-x+1)*sw-1)/width;
            int64_t u=flip_x?sx+sw-1-column:sx+column;
            blend((int)xx,(int)yy,texel_at(image,u,v),tint);
        }
    }
    r->sprites++;
}

void rect_renderer_sprite_projected(struct rect_renderer *r,const struct rect_renderer_texture *t,
    float x,float y,float scale,int sx,int sy,int sw,int sh,uint8_t red,uint8_t green,uint8_t blue,uint8_t alpha,
    bool flip,int offset_x,int offset_y,int clip_w,int clip_h)
{
    const struct texture *image=lookup(t);
    if(!image || !alpha || !isfinite(x) || !isfinite(y) ||
       !isfinite(scale) || scale<.25f || scale>16 || sx<0 || sy<0 || sw<=0 || sh<=0 ||
       sw>t->width || sh>t->height || sx>t->width-sw || sy>t->height-sh || clip_w<=0 || clip_h<=0)return;
    double x0=fmax(0,fmax(offset_x,round((double)x)+offset_x));
    double y0=fmax(0,fmax(offset_y,round((double)y)+offset_y));
    double x1=fmin(r->width,fmin((double)offset_x+clip_w,round((double)x+sw*(double)scale)+offset_x));
    double y1=fmin(r->height,fmin((double)offset_y+clip_h,round((double)y+sh*(double)scale)+offset_y));
    if(x0>=x1 || y0>=y1)return;
    const unsigned char tint[]={red,green,blue,alpha};
    /* The same source coordinate the GL path interpolates, taken at each pixel centre. */
    for(int yy=(int)y0;yy<(int)y1;yy++) {
        double v=sh-(yy+.5-offset_y-(double)y)/(double)scale+.00001;
        for(int xx=(int)x0;xx<(int)x1;xx++) {
            double u=(xx+.5-offset_x-(double)x)/(double)scale-.00001;
            if(flip)u=sw-u;
            blend(xx,yy,texel_at(image,sx+(int64_t)floor(u),sy+(int64_t)floor(v)),tint);
        }
    }
    r->sprites++;
}

static bool font_pixel(const uint8_t *rows,int x,int y,int scale)
{ return x>=0 && y>=0 && x<5*scale && y<7*scale && (rows[y/scale]&(1<<(4-x/scale))); }

bool rect_renderer_text(struct rect_renderer *r,int x,int y,const char *text,int scale,
                        uint8_t red,uint8_t green,uint8_t blue,bool outline,
                        int clip_x,int clip_y,int clip_w,int clip_h)
{
    if(!r || !r->program || !text || scale<1 || scale>8)return false;
    int edge=outline?1:0;
    int64_t px=x,bottom=(int64_t)y-6*scale-edge;
    if(bottom<INT_MIN || bottom>INT_MAX)return true;
    int64_t cx0=clip_x<0?0:clip_x,cy0=clip_y<0?0:clip_y;
    int64_t cx1=(int64_t)clip_x+clip_w,cy1=(int64_t)clip_y+clip_h;
    if(cx1>r->width)cx1=r->width;
    if(cy1>r->height)cy1=r->height;
    for(const char *p=text;*p;px+=6*scale) {
        unsigned code=chirky_text_next(&p);
        if(code==' ' || px-edge<INT_MIN || px-edge>INT_MAX)continue;
        /* The GL atlas holds the printable ASCII range and four arrows. */
        const uint8_t *rows=glyph(code>=0x2190 && code<=0x2193?code:(code>=32 && code<128?code:'?'));
        int top=(int)bottom+7*scale+2*edge-1;
        for(int row=0;row<7*scale+2*edge;row++)for(int col=0;col<5*scale+2*edge;col++) {
            int gx=col-edge,gy=row-edge;
            bool ink=font_pixel(rows,gx,gy,scale),border=false;
            if(outline && !ink)for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++)
                border|=font_pixel(rows,gx+dx,gy+dy,scale);
            if(!ink && !border)continue;
            int64_t dx=px-edge+col,dy=(int64_t)top-row;
            if(dx<cx0 || dx>=cx1 || dy<cy0 || dy>=cy1)continue;
            unsigned char *pixel=frame+((size_t)dy*r->width+(size_t)dx)*3;
            pixel[0]=ink?red:0;pixel[1]=ink?green:0;pixel[2]=ink?blue:0;
        }
        r->sprites++;
    }
    return true;
}

/* Opaque triangles: one depth layer per call, top-left fill rule at pixel
   centres, vertices snapped to 1/16 pixel, per-vertex lighting interpolated
   across the face as the GLES shader's varying is. */
bool rect_renderer_mesh(struct rect_renderer *r,const struct chirky_mesh_vertex *v,
                        size_t count,float ambient,int ox,int oy,int width,int height)
{
    if(!r || !r->program || !v || !count || count>12288 || count%3 ||
       !isfinite(ambient) || ambient<0 || ambient>1 || width<=0 || height<=0)return false;
    for(size_t i=0;i<count;i++)if(!isfinite(v[i].x) || !isfinite(v[i].y) ||
        !isfinite(v[i].z) || fabsf(v[i].z)>1 || !isfinite(v[i].nx) ||
        !isfinite(v[i].ny) || !isfinite(v[i].nz))return false;
    int cx0=ox<0?0:ox,cy0=oy<0?0:oy;
    int64_t cx1=(int64_t)ox+width,cy1=(int64_t)oy+height;
    if(cx1>r->width)cx1=r->width;
    if(cy1>r->height)cy1=r->height;
    for(int64_t yy=cy0;yy<cy1;yy++)for(int64_t xx=cx0;xx<cx1;xx++)depth[(size_t)yy*r->width+xx]=1;
    const double light_length=sqrt(.35*.35+.60*.60+.72*.72);
    const double lx=-.35/light_length,ly=.60/light_length,lz=.72/light_length;
    for(size_t i=0;i<count;i+=3) {
        int64_t px[3],py[3];double z[3],colour[3][3];
        for(int k=0;k<3;k++) {
            const struct chirky_mesh_vertex *p=&v[i+k];
            px[k]=llround(((double)p->x+ox)*16);py[k]=llround(((double)p->y+oy)*16);z[k]=-(double)p->z;
            double nx=p->nx,ny=p->ny,nz=p->nz,length=sqrt(nx*nx+ny*ny+nz*nz);
            if(length>0){nx/=length;ny/=length;nz/=length;}
            if(nz<0){nx=-nx;ny=-ny;nz=-nz;}
            double facing=nx*lx+ny*ly+nz*lz;
            double light=ambient+(1.-ambient)*(facing>0?facing:0),glow=p->emissive/255.;
            double shade=light*(1-glow)+glow;
            colour[k][0]=p->r/255.*shade;colour[k][1]=p->g/255.*shade;colour[k][2]=p->b/255.*shade;
        }
        int64_t area=(px[1]-px[0])*(py[2]-py[0])-(px[2]-px[0])*(py[1]-py[0]);
        if(!area)continue;
        if(area<0) { /* no culling: wind every triangle counter-clockwise */
            int64_t t=px[1];px[1]=px[2];px[2]=t;t=py[1];py[1]=py[2];py[2]=t;
            double d=z[1];z[1]=z[2];z[2]=d;
            for(int c=0;c<3;c++){d=colour[1][c];colour[1][c]=colour[2][c];colour[2][c]=d;}
            area=-area;
        }
        int64_t minx=px[0],maxx=px[0],miny=py[0],maxy=py[0];
        for(int k=1;k<3;k++) {
            if(px[k]<minx)minx=px[k];
            if(px[k]>maxx)maxx=px[k];
            if(py[k]<miny)miny=py[k];
            if(py[k]>maxy)maxy=py[k];
        }
        int64_t fx0=minx>>4,fx1=(maxx>>4)+1,fy0=miny>>4,fy1=(maxy>>4)+1;
        if(fx0<cx0)fx0=cx0;
        if(fy0<cy0)fy0=cy0;
        if(fx1>cx1)fx1=cx1;
        if(fy1>cy1)fy1=cy1;
        for(int64_t yy=fy0;yy<fy1;yy++)for(int64_t xx=fx0;xx<fx1;xx++) {
            int64_t sx=xx*16+8,sy=yy*16+8,w[3];bool inside=true;
            for(int k=0;k<3 && inside;k++) {
                int a=(k+1)%3,b=(k+2)%3;
                int64_t ex=px[b]-px[a],ey=py[b]-py[a];
                w[k]=ex*(sy-py[a])-ey*(sx-px[a]);
                /* With y up and counter-clockwise winding: a left edge descends,
                   a top edge is horizontal and runs right to left. */
                bool top_left=ey<0 || (!ey && ex<0);
                inside=w[k]>0 || (!w[k] && top_left);
            }
            if(!inside)continue;
            double b0=(double)w[0]/(double)area,b1=(double)w[1]/(double)area,b2=(double)w[2]/(double)area;
            double zz=b0*z[0]+b1*z[1]+b2*z[2];
            double *stored=&depth[(size_t)yy*r->width+xx];
            if(zz>*stored)continue;
            *stored=zz;
            unsigned char *pixel=frame+((size_t)yy*r->width+xx)*3;
            for(int c=0;c<3;c++) {
                double value=b0*colour[0][c]+b1*colour[1][c]+b2*colour[2][c];
                value=value<0?0:value>1?1:value;
                pixel[c]=(unsigned char)floor(value*255+.5);
            }
        }
    }
    r->batches++;
    return true;
}
