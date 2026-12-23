/* Interface service (docs/ui-service.md): layout rules, and a sample sheet
   composited in software and compared byte for byte with an approved image.
   Portable: no GPU, no platform headers. */
#include "ui_software.h"
#include "ui_sheet.h"
#include <assert.h>

static unsigned char pixels[UI_SHEET_HEIGHT][UI_SHEET_WIDTH][3];
static struct ui_canvas canvas={&pixels[0][0][0],UI_SHEET_WIDTH,UI_SHEET_WIDTH,UI_SHEET_HEIGHT,NULL};
static int quads,stretched;
static const char *const *labels=ui_sheet_labels;

/* Every quad the service emits must stay inside the atlas, and only a
   single-texel source may be stretched: one texel per framebuffer pixel. */
static void quad(void *context,const struct ui_quad *q)
{
    quads++;
    assert(q->w>0 && q->h>0 && q->sw>0 && q->sh>0 && q->colour.a);
    assert(q->sx>=0 && q->sy>=0 && q->sx+q->sw<=UI_ATLAS_WIDTH && q->sy+q->sh<=UI_ATLAS_HEIGHT);
    assert(q->w==q->sw || q->sw==1);assert(q->h==q->sh || q->sh==1);
    if(q->w!=q->sw || q->h!=q->sh)stretched++;
    ui_canvas_quad(context,q);
}
static const struct ui_sink sink={quad,&canvas};
static void fill(void *context,int x,int y,int w,int h,unsigned char r,unsigned char g,unsigned char b)
{ ui_canvas_fill(context,x,y,w,h,r,g,b); }
static int text(void *context,enum chirky_ui_font font,int x,int baseline,const char *value,struct chirky_ui_colour colour)
{ (void)context;return ui_text(&sink,font,x,baseline,value,colour); }
static void panel(void *context,const struct chirky_ui_panel *p)
{ (void)context;ui_panel(&sink,p); }
static int cap(void *context,enum chirky_button action,int x,int y,struct chirky_ui_colour colour)
{ (void)context;return ui_button_cap(&sink,action<CHIRKY_BUTTON_COUNT?labels[action]:"UNBOUND",x,y,colour); }

static bool blank(void)
{
    for(size_t i=0;i<sizeof(pixels);i++)if((&pixels[0][0][0])[i])return false;
    return true;
}

int main(void)
{
    const struct chirky_host_api api={.abi_version=CHIRKY_ABI_VERSION,.screen_width=UI_SHEET_WIDTH,
        .screen_height=UI_SHEET_HEIGHT,.context=&canvas,.fill_rect=fill,
        .ui_text=text,.ui_panel=panel,.ui_button_cap=cap};
    const struct chirky_ui_colour white={255,255,255,255},clear={255,255,255,0};
    const enum chirky_ui_font TEXT=CHIRKY_UI_FONT_TEXT,BOLD=CHIRKY_UI_FONT_BOLD;
    assert(chirky_ui_available(&api));
    assert(!chirky_ui_available(&(struct chirky_host_api){.ui_text=text,.ui_panel=panel}));

    /* The header's constants are the atlas's metrics. */
    assert(ui_faces[TEXT].line==CHIRKY_UI_TEXT_LINE && ui_faces[BOLD].line==CHIRKY_UI_BOLD_LINE);
    assert(UI_CAP_SIZE==CHIRKY_UI_CAP_HEIGHT && UI_PANEL_MINIMUM==CHIRKY_UI_PANEL_MINIMUM);
    assert(ui_shape_box.w==9 && ui_shape_box.h==9 && ui_shape_ring.w==9 && ui_shape_ring.h==9);
    assert(ui_shape_cap.w==UI_CAP_SIZE && ui_shape_cap.h==UI_CAP_SIZE);
    for(int f=0;f<UI_FACE_COUNT;f++)for(int i=0;i<UI_GLYPH_COUNT;i++) {
        const struct ui_glyph *g=&ui_faces[f].glyphs[i];
        assert(i<95?g->code==32u+(unsigned)i:g->code>ui_faces[f].glyphs[i-1].code);
        assert(g->advance>0 && g->x+g->w<=UI_ATLAS_WIDTH && g->y+g->h<=UI_ATLAS_HEIGHT);
        /* No glyph rises above or hangs below its line. */
        assert(g->top<=ui_faces[f].ascent && g->top-g->h>=-ui_faces[f].descent);
    }

    /* UTF-8: the supported characters decode, and a bad byte cannot stall. */
    const char *p="A\xc3\xa9\xe2\x86\x92\xf0\x9f\x98\x80\xff\xc3";
    assert(ui_next(&p)=='A' && ui_next(&p)==0xe9 && ui_next(&p)==0x2192);
    assert(ui_next(&p)=='?' && ui_next(&p)=='?' && ui_next(&p)=='?' && ui_next(&p)==0 && ui_next(&p)==0);
    assert(ui_glyph(&ui_faces[TEXT],0x20ac)==ui_glyph(&ui_faces[TEXT],'?'));
    assert(ui_glyph(&ui_faces[TEXT],0x2190)->code==0x2190 && ui_glyph(&ui_faces[BOLD],0xe9)->code==0xe9);

    /* Measuring draws nothing, and drawing returns the same pen. */
    assert(chirky_ui_text_width(&api,TEXT,"")==0 && !quads);
    int width=chirky_ui_text_width(&api,TEXT,"Chop roses");
    assert(width>30 && width<70 && !quads && blank());
    assert(chirky_ui_text_width(&api,BOLD,"Chop roses")>width);
    assert(chirky_ui_text_width(&api,TEXT,"Chop")+chirky_ui_text_width(&api,TEXT," roses")==width);
    assert(chirky_ui_text(&api,TEXT,40,100,"Chop roses",white)==40+width);
    assert(quads==9 && !stretched && !blank()); /* one quad per visible glyph; the space has none */
    assert(chirky_ui_text(&api,(enum chirky_ui_font)7,5,5,"x",white)==5 && quads==9);
    assert(ui_text(NULL,TEXT,3,0,"x",white)==3+ui_faces[TEXT].glyphs['x'-32].advance);
    assert(ui_text(&sink,TEXT,INT_MAX,INT_MAX,"far away",white)==INT_MAX && quads==9);
    assert(ui_text(&sink,TEXT,INT_MIN,INT_MIN,"x",white)<0 && quads==9);

    /* Wrapping: at spaces and newlines, never inside a word. */
    char line[CHIRKY_UI_LINE_BYTES];
    const char *rest=chirky_ui_wrap(&api,TEXT,"Chop every black rose",chirky_ui_text_width(&api,TEXT,"Chop every"),line,sizeof(line));
    assert(!strcmp(line,"Chop every") && !strcmp(rest,"black rose"));
    rest=chirky_ui_wrap(&api,TEXT,rest,1000,line,sizeof(line));
    assert(!strcmp(line,"black rose") && rest && !*rest);
    assert(!chirky_ui_wrap(&api,TEXT,rest,1000,line,sizeof(line)) && !*line);
    rest=chirky_ui_wrap(&api,TEXT,"Extraordinarily long",10,line,sizeof(line));
    assert(!strcmp(line,"Extraordinarily") && !strcmp(rest,"long"));
    rest=chirky_ui_wrap(&api,TEXT,"One\n\nTwo",1000,line,sizeof(line));
    assert(!strcmp(line,"One") && !strcmp(rest,"\nTwo"));
    rest=chirky_ui_wrap(&api,TEXT,rest,1000,line,sizeof(line));
    assert(!*line && !strcmp(rest,"Two"));
    char small[6];
    rest=chirky_ui_wrap(&api,TEXT,"Extraordinarily long",1000,small,sizeof(small));
    assert(!strcmp(small,"Extra") && !strcmp(rest,"long"));
    assert(!chirky_ui_wrap(&api,TEXT,NULL,10,line,sizeof(line)) && !chirky_ui_wrap(&api,TEXT,"",10,line,sizeof(line)));
    quads=0;
    assert(chirky_ui_text_wrapped(&api,TEXT,0,100,chirky_ui_text_width(&api,TEXT,"Chop every"),"Chop every black rose",clear,true)==2 && !quads);
    assert(chirky_ui_text_wrapped(&api,TEXT,0,100,1000,"",white,false)==0 && !quads);

    /* Panels: nine slices, a hollow ring, and only the visible shadow. */
    const struct chirky_ui_colour fill_colour={255,248,228,255};
    chirky_ui_panel(&api,10,10,40,30,fill_colour,clear,0);assert(quads==9 && stretched==5);
    quads=stretched=0;chirky_ui_panel(&api,10,10,40,30,fill_colour,white,0);assert(quads==17);
    quads=0;chirky_ui_card(&api,10,10,40,30,fill_colour,white);assert(quads==20);
    quads=0;chirky_ui_panel(&api,10,10,8,8,fill_colour,white,0);assert(quads==8); /* corners only */
    quads=0;chirky_ui_panel(&api,10,10,7,30,fill_colour,white,56);chirky_ui_panel(&api,10,10,30,7,fill_colour,white,56);
    chirky_ui_panel(&api,10,10,40,30,clear,clear,0);api.ui_panel(api.context,NULL);assert(!quads);

    /* Caps: a circle for one character, wider for a word, measured unseen. */
    assert(ui_button_cap(NULL,"B",0,0,clear)==UI_CAP_SIZE && ui_button_cap(NULL,"",0,0,clear)==UI_CAP_SIZE);
    assert(ui_button_cap(NULL,"\xe2\x86\x91",0,0,clear)==UI_CAP_SIZE && ui_button_cap(NULL,NULL,0,0,clear)==UI_CAP_SIZE);
    int select=ui_button_cap(NULL,"SELECT",0,0,clear);
    assert(select>30 && select<50 && ui_button_cap(NULL,"UNBOUND",0,0,clear)>select);
    char compact[CHIRKY_INPUT_LABEL_SIZE];
    assert(!strcmp(ui_cap_label("AX1 NEG",compact),"A1-") && !strcmp(ui_cap_label("AX12 POS",compact),"A12+"));
    assert(!strcmp(ui_cap_label("BTN 3",compact),"B3") && !strcmp(ui_cap_label("SELECT",compact),"SELECT"));
    assert(ui_button_cap(NULL,"AX1 NEG",0,0,clear)==ui_button_cap(NULL,"A1-",0,0,clear));
    quads=stretched=0;
    assert(chirky_ui_button_cap(&api,CHIRKY_BUTTON_PRIMARY,20,20,white)==UI_CAP_SIZE && quads==4 && stretched==0);
    quads=0;assert(chirky_ui_button_cap(&api,CHIRKY_BUTTON_MENU,20,20,white)==select && quads==9 && stretched==1);
    quads=0;assert(chirky_ui_button_cap(&api,CHIRKY_BUTTON_MENU,20,20,clear)==select && !quads);
    /* A cap follows the device in the player's hands: a key for a keyboard,
       the pad's own colours for a SNES pad, the on-screen buttons' for touch,
       and the game's colour only for a controller the console does not know.
       Its width never depends on the device, and its opacity is the caller's. */
    const struct chirky_ui_colour game={40,120,106,255},faded={40,120,106,128};
    struct ui_cap_look look=ui_cap_look(UI_CAP_GENERIC,CHIRKY_BUTTON_PRIMARY,"B3",game);
    assert(!look.key && !memcmp(&look.fill,&game,sizeof(game)) && look.ink.r==255);
    look=ui_cap_look(UI_CAP_SNES,CHIRKY_BUTTON_PRIMARY,"B",game);
    assert(!look.key && look.fill.r>200 && look.fill.g>150 && look.fill.b<100 && look.ink.r<100); /* yellow, dark letter */
    look=ui_cap_look(UI_CAP_SNES,CHIRKY_BUTTON_SECONDARY,"Y",game);assert(look.fill.g>look.fill.r && look.fill.g>look.fill.b);
    look=ui_cap_look(UI_CAP_SNES,CHIRKY_BUTTON_PRIMARY,"A",game);assert(look.fill.r>look.fill.g*2 && look.fill.r>look.fill.b*2);
    look=ui_cap_look(UI_CAP_SNES,CHIRKY_BUTTON_PRIMARY,"X",game);assert(look.fill.b>look.fill.r && look.fill.b>look.fill.g);
    struct ui_cap_look start=ui_cap_look(UI_CAP_SNES,CHIRKY_BUTTON_START,"START",game);
    assert(memcmp(&start.fill,&game,sizeof(game)) && memcmp(&start.fill,&look.fill,sizeof(game)) && start.ink.r==255);
    look=ui_cap_look(UI_CAP_KEYBOARD,CHIRKY_BUTTON_START,"ENTER",faded);
    assert(look.key && look.fill.a==128 && look.ink.a==128 && look.lip.a==128 && look.fill.r>look.lip.r);
    struct ui_cap_look key=ui_cap_look(UI_CAP_KEYBOARD,CHIRKY_BUTTON_PRIMARY,"N",game),
        touch=ui_cap_look(UI_CAP_TOUCH,CHIRKY_BUTTON_PRIMARY,"A",game);
    assert(key.key && !touch.key && !memcmp(&key.fill,&touch.fill,sizeof(key.fill)) && memcmp(&key.fill,&look.fill,3));
    for(int device=UI_CAP_GENERIC;device<=UI_CAP_TOUCH;device++)
        assert(ui_button_cap_for(NULL,(enum ui_cap_device)device,CHIRKY_BUTTON_MENU,"SELECT",0,0,clear)==select);
    quads=stretched=0;
    assert(ui_button_cap_for(&sink,UI_CAP_KEYBOARD,CHIRKY_BUTTON_PRIMARY,"N",20,20,white)==UI_CAP_SIZE && quads==5 && stretched==4);
    quads=0;assert(ui_button_cap_for(&sink,UI_CAP_SNES,CHIRKY_BUTTON_PRIMARY,"B",20,20,white)==UI_CAP_SIZE && quads==4);
    quads=stretched=0;
    const struct chirky_ui_hint hint={CHIRKY_BUTTON_MENU,"Pause",white};
    assert(chirky_ui_hint_width(&api,&hint)==select+CHIRKY_UI_HINT_GAP+chirky_ui_text_width(&api,TEXT,"Pause"));
    assert(chirky_ui_hint(&api,50,20,&hint,white)==50+chirky_ui_hint_width(&api,&hint));

    /* The atlas a host uploads: white, with the sixteen opacities. */
    static unsigned char rgba[UI_ATLAS_WIDTH*UI_ATLAS_HEIGHT*4];bool seen[16]={false};
    ui_atlas_rgba(rgba);
    for(int i=0;i<UI_ATLAS_WIDTH*UI_ATLAS_HEIGHT;i++) {
        assert(rgba[i*4]==255 && rgba[i*4+1]==255 && rgba[i*4+2]==255 && rgba[i*4+3]%17==0);
        seen[rgba[i*4+3]/17]=true;
    }
    for(int i=0;i<16;i++)assert(seen[i]);

    /* The sample sheet, byte for byte. */
    memset(pixels,0,sizeof(pixels));quads=stretched=0;
    ui_sheet_draw(&api);
    assert(quads>500 && stretched>20);
    if(!ui_canvas_matches(&canvas,"ui-service"))return 1;
    printf("Interface service: metrics, UTF-8, measuring, wrapping, panels, caps and a byte-exact sample sheet (%d quads) passed.\n",quads);
    return 0;
}
