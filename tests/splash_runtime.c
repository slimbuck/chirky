#include "splash_art.h"
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>

/* How often each pixel of the picture area was painted, and with what. */
static unsigned char screen[240][320][3];
static unsigned char painted[240][320];
static void paint(void *ctx,int x,int y,int w,int h,unsigned char r,unsigned char g,unsigned char b)
{
    const struct chirky_host_api *api=ctx;
    assert(x>=0 && y>=0 && w>0 && h==1 && x+w<=api->screen_width && y+h<=api->screen_height);
    for(int xx=x;xx<x+w;xx++) {
        screen[y][xx][0]=r;screen[y][xx][1]=g;screen[y][xx][2]=b;painted[y][xx]++;
    }
}
/* One art texel is one screen pixel: the picture is centred on the area, its
   middle shown when the area is smaller, the area's edges left alone when it
   is larger. Rows here count from the top, as the art does. */
static void check(const struct splash_art *art,int width,int height)
{
    struct chirky_host_api api={.screen_width=width,.screen_height=height,.fill_rect=paint};
    api.context=&api;
    memset(painted,0,sizeof(painted));
    assert(splash_draw(art,&api));
    int shown_w=art->width<width?art->width:width,shown_h=art->height<height?art->height:height;
    int left=(width-shown_w)/2,top=(height-shown_h+1)/2;
    int art_left=(art->width-shown_w)/2,art_top=(art->height-shown_h+1)/2;
    unsigned long count=0;
    for(int row=0;row<height;row++)for(int x=0;x<width;x++) {
        int y=height-1-row;
        bool inside=x>=left && x<left+shown_w && row>=top && row<top+shown_h;
        assert(painted[y][x]==(inside?1:0));
        if(!inside)continue;
        count++;
        assert(!memcmp(screen[y][x],art->pixels+((size_t)(art_top+row-top)*art->width+art_left+x-left)*3,3));
    }
    assert(count==(unsigned long)shown_w*shown_h);
}
int main(void)
{
    struct splash_art art={0};
    /* Every shipped title picture, on a browser's whole frame, two calibrated
       Pi pictures and the default one. */
    const char *games[]={"games/phosphor-run/game.conf","games/rosey-chop/game.conf","games/bramble-hollow/game.conf"};
    for(int game=0;game<3;game++) {
        assert(splash_load(&art,games[game]));
        assert((art.width==320 && art.height==240) || (art.width==288 && art.height==216));
        const int sizes[][2]={{320,240},{298,222},{294,220},{288,216},{256,192}};
        for(int i=0;i<5;i++)check(&art,sizes[i][0],sizes[i][1]);
    }
    splash_free(&art);
    /* A picture whose every texel differs, against equal, smaller and larger
       areas, mixed ones and odd differences. */
    enum { ART_W=40,ART_H=30 };
    static unsigned char distinct[ART_W*ART_H*3];
    for(int i=0;i<ART_W*ART_H;i++){distinct[i*3]=(unsigned char)(i%ART_W);distinct[i*3+1]=(unsigned char)(i/ART_W);distinct[i*3+2]=200;}
    struct splash_art made={.pixels=distinct,.width=ART_W,.height=ART_H};
    const int areas[][2]={{40,30},{32,24},{20,10},{1,1},{64,48},{320,240},{64,24},{32,48},{39,29},{41,31},{39,31},{41,29}};
    for(size_t i=0;i<sizeof(areas)/sizeof(*areas);i++)check(&made,areas[i][0],areas[i][1]);
    const struct splash_placement whole=splash_place(320,240,320,240),pi=splash_place(320,240,298,222),
        small=splash_place(288,216,320,240);
    assert(!whole.x && !whole.y && !whole.source_x && !whole.source_y && whole.width==320 && whole.height==240);
    assert(!pi.x && !pi.y && pi.source_x==11 && pi.source_y==9 && pi.width==298 && pi.height==222);
    assert(small.x==16 && small.y==12 && !small.source_x && !small.source_y && small.width==288 && small.height==216);
    char dir[]="/tmp/chirky-art-XXXXXX",path[256],config[256];
    assert(mkdtemp(dir));
    snprintf(path,sizeof(path),"%s/assets",dir);assert(!mkdir(path,0700));
    snprintf(path,sizeof(path),"%s/assets/artwork",dir);assert(!mkdir(path,0700));
    snprintf(path,sizeof(path),"%s/assets/artwork/splash.ppm",dir);
    snprintf(config,sizeof(config),"%s/game.conf",dir);
    const char *bad[]={"P6\n321 240\n255\n","P6\n1 1\n255\n\1","P3\n1 1\n255\n0 0 0","P6\n-1 1\n255\n"};
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++) {
        FILE *file=fopen(path,"wb");assert(file);fwrite(bad[i],1,strlen(bad[i]),file);fclose(file);
        assert(!splash_load(&art,config) && !art.pixels);
    }
    FILE *file=fopen(path,"wb");assert(file);
    fputs("P6\n1 1\n255\n",file);
    const unsigned char bytes[]={10,32,0};fwrite(bytes,1,3,file);fclose(file);
    assert(splash_load(&art,config) && !memcmp(art.pixels,bytes,3));
    remove(path);
    assert(!splash_load(&art,config));splash_free(&art);splash_free(&art);
    snprintf(path,sizeof(path),"%s/assets/artwork",dir);rmdir(path);
    snprintf(path,sizeof(path),"%s/assets",dir);rmdir(path);rmdir(dir);
    puts("Splash art: shipped images, pixel orientation, one texel a pixel on equal, smaller and larger pictures, invalid files and cleanup passed.");
}
