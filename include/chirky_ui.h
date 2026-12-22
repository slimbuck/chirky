#ifndef CHIRKY_UI_H
#define CHIRKY_UI_H
/* Helpers over the host's interface service (ABI 18). Portable and inline: a
   game includes this and needs nothing else. See docs/ui-service.md.

   Coordinates are logical pixels with a bottom-left origin. Text is placed by
   its baseline, panels and caps by their bottom-left corner.

       static const struct chirky_ui_colour cream={255,248,228,255},
           ink={80,53,35,255},white={255,255,255,255},teal={40,120,106,255};
       chirky_ui_card(api,44,70,200,76,cream,white);
       chirky_ui_text_centred(api,CHIRKY_UI_FONT_BOLD,144,128,"Paused",ink);
       const struct chirky_ui_hint hints[]={
           {CHIRKY_BUTTON_PRIMARY,"Continue",teal},{CHIRKY_BUTTON_SECONDARY,"Quit",teal}};
       chirky_ui_hints(api,144,78,hints,2,ink);
*/
#include "chirky.h"
#include <string.h>

/* Distance between baselines of consecutive lines. Part of the ABI. */
enum {
    CHIRKY_UI_TEXT_LINE=12,
    CHIRKY_UI_BOLD_LINE=13,
    CHIRKY_UI_CAP_HEIGHT=11,   /* a button cap */
    CHIRKY_UI_PANEL_MINIMUM=8, /* smallest panel width and height */
    CHIRKY_UI_SHADOW=56,       /* the standard card shadow opacity */
    CHIRKY_UI_HINT_GAP=3,      /* between a cap and its words */
    CHIRKY_UI_HINT_SPACING=8,  /* between hints in a row */
    CHIRKY_UI_LINE_BYTES=192   /* longest wrapped line, with its terminator */
};

/* True when the host offers the whole service. Check once in init. */
static inline bool chirky_ui_available(const struct chirky_host_api *api)
{ return api && api->ui_text && api->ui_panel && api->ui_button_cap; }

static inline int chirky_ui_line_height(enum chirky_ui_font font)
{ return font==CHIRKY_UI_FONT_BOLD?CHIRKY_UI_BOLD_LINE:CHIRKY_UI_TEXT_LINE; }

/* Draws text and returns the pen's x after the last character. */
static inline int chirky_ui_text(const struct chirky_host_api *api,enum chirky_ui_font font,
    int x,int baseline,const char *text,struct chirky_ui_colour colour)
{ return api->ui_text?api->ui_text(api->context,font,x,baseline,text,colour):x; }

/* Width in pixels: the sum of the characters' advances. */
static inline int chirky_ui_text_width(const struct chirky_host_api *api,enum chirky_ui_font font,const char *text)
{ return chirky_ui_text(api,font,0,0,text,(struct chirky_ui_colour){0,0,0,0}); }

/* Draws text centred on the column centre_x. */
static inline void chirky_ui_text_centred(const struct chirky_host_api *api,enum chirky_ui_font font,
    int centre_x,int baseline,const char *text,struct chirky_ui_colour colour)
{ chirky_ui_text(api,font,centre_x-chirky_ui_text_width(api,font,text)/2,baseline,text,colour); }

/* Copies the next line of text that fits width into line and returns where
   the following line starts; returns NULL when text is finished, with line
   empty. Lines break at spaces and at '\n'. A single word wider than width is
   kept whole on its own line. Lines longer than capacity-1 bytes are cut.

       char line[CHIRKY_UI_LINE_BYTES];
       for(const char *rest=text;(rest=chirky_ui_wrap(api,font,rest,width,line,sizeof(line)));y-=12)
           chirky_ui_text(api,font,x,y,line,colour);
*/
static inline const char *chirky_ui_wrap(const struct chirky_host_api *api,enum chirky_ui_font font,
    const char *text,int width,char *line,size_t capacity)
{
    if(capacity)line[0]=0;
    if(!text || !*text || capacity<2)return NULL;
    size_t used=0;
    const char *next=text;
    while(*text && *text!='\n') {
        /* Take one more word, with the spaces before it. */
        const char *end=text;
        while(*end==' ')end++;
        while(*end && *end!=' ' && *end!='\n')end++;
        size_t bytes=(size_t)(end-text);
        if(used+bytes>capacity-1)bytes=capacity-1-used;
        memcpy(line+used,text,bytes);line[used+bytes]=0;
        if(used && chirky_ui_text_width(api,font,line)>width){line[used]=0;break;}
        used+=bytes;text=end;next=end;
        if(used==capacity-1) {
            /* Drop what did not fit of an overlong word. */
            while(*next && *next!=' ' && *next!='\n')next++;
            break;
        }
    }
    while(*next==' ')next++;
    if(*next=='\n')next++;
    return next;
}

/* Draws a paragraph in a column width pixels wide whose left edge is x.
   baseline is the first line's; later lines step down by the line height.
   centred centres each line in the column. Returns the number of lines.
   A transparent colour draws nothing and still counts the lines, which is how
   a panel is sized to its text. */
static inline int chirky_ui_text_wrapped(const struct chirky_host_api *api,enum chirky_ui_font font,
    int x,int baseline,int width,const char *text,struct chirky_ui_colour colour,bool centred)
{
    char line[CHIRKY_UI_LINE_BYTES];int lines=0;
    for(const char *rest=text;(rest=chirky_ui_wrap(api,font,rest,width,line,sizeof(line)));lines++) {
        if(!colour.a)continue;
        int y=baseline-lines*chirky_ui_line_height(font);
        if(centred)chirky_ui_text_centred(api,font,x+width/2,y,line,colour);
        else chirky_ui_text(api,font,x,y,line,colour);
    }
    return lines;
}

/* Draws a rounded panel. edge.a==0 leaves out the ring; shadow 0 the shadow. */
static inline void chirky_ui_panel(const struct chirky_host_api *api,int x,int y,int width,int height,
    struct chirky_ui_colour fill,struct chirky_ui_colour edge,unsigned char shadow)
{
    struct chirky_ui_panel panel={x,y,width,height,fill,edge,shadow};
    if(api->ui_panel)api->ui_panel(api->context,&panel);
}

/* A panel with the standard drop shadow: the usual backdrop for text. */
static inline void chirky_ui_card(const struct chirky_host_api *api,int x,int y,int width,int height,
    struct chirky_ui_colour fill,struct chirky_ui_colour edge)
{ chirky_ui_panel(api,x,y,width,height,fill,edge,CHIRKY_UI_SHADOW); }

/* One button and what it does, e.g. {CHIRKY_BUTTON_PRIMARY,"Chop",teal}. */
struct chirky_ui_hint { enum chirky_button action; const char *text; struct chirky_ui_colour cap; };

/* Draws the cap for one button at its bottom-left corner; returns its width. */
static inline int chirky_ui_button_cap(const struct chirky_host_api *api,enum chirky_button action,
    int x,int y,struct chirky_ui_colour colour)
{ return api->ui_button_cap?api->ui_button_cap(api->context,action,x,y,colour):0; }

static inline int chirky_ui_hint_width(const struct chirky_host_api *api,const struct chirky_ui_hint *hint)
{
    return chirky_ui_button_cap(api,hint->action,0,0,(struct chirky_ui_colour){0,0,0,0})+
        CHIRKY_UI_HINT_GAP+chirky_ui_text_width(api,CHIRKY_UI_FONT_TEXT,hint->text);
}

/* Draws a cap and its words. x,y is the cap's bottom-left corner; the words
   stand two pixels above y. Returns the x after the words. */
static inline int chirky_ui_hint(const struct chirky_host_api *api,int x,int y,
    const struct chirky_ui_hint *hint,struct chirky_ui_colour text)
{
    x+=chirky_ui_button_cap(api,hint->action,x,y,hint->cap)+CHIRKY_UI_HINT_GAP;
    return chirky_ui_text(api,CHIRKY_UI_FONT_TEXT,x,y+2,hint->text,text);
}

/* Draws a row of hints centred on centre_x; y is the caps' bottom edge. */
static inline void chirky_ui_hints(const struct chirky_host_api *api,int centre_x,int y,
    const struct chirky_ui_hint *hints,int count,struct chirky_ui_colour text)
{
    int width=count>1?(count-1)*CHIRKY_UI_HINT_SPACING:0;
    for(int i=0;i<count;i++)width+=chirky_ui_hint_width(api,&hints[i]);
    int x=centre_x-width/2;
    for(int i=0;i<count;i++)x=chirky_ui_hint(api,x,y,&hints[i],text)+CHIRKY_UI_HINT_SPACING;
}

#endif
