#ifndef CHIRKY_TEST_UI_SHEET_H
#define CHIRKY_TEST_UI_SHEET_H
/* The interface sample sheet: every glyph of both faces, wrapping, panels,
   caps and clipping, drawn only through the game-facing API. The software
   test compares it with an approved image; the GPU test compares the real
   renderer with the software result. */
#include "chirky_ui.h"

enum { UI_SHEET_WIDTH=288, UI_SHEET_HEIGHT=216 };

/* The labels the sheet's host reports: an SNES pad. */
static const char *const ui_sheet_labels[CHIRKY_BUTTON_COUNT]=
    {"\xe2\x86\x90","\xe2\x86\x92","\xe2\x86\x91","\xe2\x86\x93","B","Y","START","SELECT"};

static inline void ui_sheet_draw(const struct chirky_host_api *api)
{
    const struct chirky_ui_colour navy={37,36,51,255},cream={255,248,228,255},ink={80,53,35,255},
        soft={135,98,74,255},white={255,255,255,255},gold={255,229,161,255},teal={40,120,106,255},
        amber={185,102,41,255},rose={185,58,85,255},clear={0,0,0,0};
    const int w=api->screen_width,h=api->screen_height;
    api->fill_rect(api->context,0,0,w,h,navy.r,navy.g,navy.b);

    /* Every ASCII glyph and the extras, in both faces. The euro sign is not
       in the font and draws the fallback. */
    const char *rows[]={" !\"#$%&'()*+,-./0123456789:;<=>?@","ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`","abcdefghijklmnopqrstuvwxyz{|}~",
        "‘single’ “double” … · × café – — ←↑→↓ €"};
    int y=h-12;
    for(int font=0;font<2;font++)for(int i=0;i<4;i++,y-=chirky_ui_line_height(font))
        chirky_ui_text(api,font,4,y,rows[i],font?gold:cream);
    chirky_ui_text(api,CHIRKY_UI_FONT_BOLD,220,h-4,"Top edge",cream);

    /* Bars of colour, so blended edges are tested on more than one
       background: opaque text clipped at both sides, and translucent text. */
    const unsigned char bars[6][3]={{37,36,51},{32,61,54},{120,40,60},{240,240,235},{20,20,24},{90,110,170}};
    for(int i=0;i<6;i++)api->fill_rect(api->context,i*48,84,48,26,bars[i][0],bars[i][1],bars[i][2]);
    chirky_ui_text(api,CHIRKY_UI_FONT_BOLD,-9,98,"Sphinx of black quartz, judge my vow: 0123456789 clipped",white);
    chirky_ui_text(api,CHIRKY_UI_FONT_TEXT,4,87,"Half-transparent text keeps its anti-aliased edges",
        (struct chirky_ui_colour){255,255,255,128});
    chirky_ui_panel(api,246,86,36,10,(struct chirky_ui_colour){255,255,255,96},clear,0);

    /* A card with a centred title, a wrapped paragraph and a row of hints. */
    chirky_ui_card(api,6,14,160,64,cream,white);
    chirky_ui_text_centred(api,CHIRKY_UI_FONT_BOLD,86,63,"Garden saved",rose);
    int lines=chirky_ui_text_wrapped(api,CHIRKY_UI_FONT_TEXT,14,50,144,
        "Every dead rose is gone, and the rain held off.",ink,true);
    const struct chirky_ui_hint hints[]={{CHIRKY_BUTTON_PRIMARY,"Play again",teal},{CHIRKY_BUTTON_MENU,"Quit",amber}};
    chirky_ui_hints(api,86,50-lines*CHIRKY_UI_TEXT_LINE-6,hints,2,soft);
    chirky_ui_text(api,CHIRKY_UI_FONT_BOLD,40,-3,"Bottom edge gjpqy",cream);

    /* A selected row: a panel with a ring and no shadow. */
    chirky_ui_panel(api,174,62,108,16,gold,teal,0);
    chirky_ui_text(api,CHIRKY_UI_FONT_TEXT,180,66,"Selected row",ink);
    /* The smallest panel, with and without a ring; a shadowed one; one that
       is clipped by the right edge; one that is too small to draw. */
    chirky_ui_panel(api,174,46,8,8,cream,clear,0);
    chirky_ui_panel(api,186,46,8,8,cream,rose,0);
    chirky_ui_panel(api,198,44,24,12,teal,white,CHIRKY_UI_SHADOW);
    chirky_ui_panel(api,w-12,42,40,14,rose,white,CHIRKY_UI_SHADOW);
    chirky_ui_panel(api,230,46,7,8,rose,white,0);

    /* Every button's cap. */
    int x=174;
    for(int b=0;b<6;b++)x+=chirky_ui_button_cap(api,b,x,24,b<4?soft:b==CHIRKY_BUTTON_PRIMARY?teal:amber)+2;
    x=174;
    for(int b=6;b<CHIRKY_BUTTON_COUNT;b++)x+=chirky_ui_button_cap(api,b,x,8,soft)+2;
}

#endif
