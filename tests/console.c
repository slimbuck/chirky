#include "console.h"
#include "console_ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct fixture {struct chirky_console console;int loads,unloads,saves,actions;unsigned controllers,options,first_id;unsigned profile;bool conflict;bool save_ok,load_ok;};
static bool load(void *context,int index){struct fixture *f=context;assert(index==0 || index==1);f->loads++;return f->load_ok;}
static void unload(void *context){((struct fixture *)context)->unloads++;}
static enum mapping_save_result save(void *context,unsigned profile,const struct controller_binding *bindings)
{struct fixture *f=context;assert(profile<=2);assert(bindings[7].code==107);f->saves++;f->profile=profile;return f->conflict?MAPPING_CONFLICT:f->save_ok;}
static void action(void *context,enum console_action action){(void)action;((struct fixture *)context)->actions++;}
static void init(struct fixture *f,unsigned caps)
{
    *f=(struct fixture){.save_ok=true,.load_ok=true,.controllers=1,.first_id=9};
    f->console.services=(struct console_services){.context=f,.load=load,.unload=unload,.save_keyboard=save,.action=action};
    const struct console_game games[]={{"game","Game",false},{"diagnostic","Diagnostic",true}};
    chirky_console_catalog(&f->console,games,2,caps);
}
static bool tick(struct fixture *f,int button,bool pressed,bool cancel)
{
    struct chirky_input input={.device_count=f->controllers};
    for(unsigned i=0;i<f->controllers;i++)input.devices[i]=(struct chirky_device_input){.id=f->first_id+i,.kind=CHIRKY_DEVICE_CONTROLLER};
    if(button>=0){input.buttons[button]=true;input.button_pressed[button]=pressed;}
    return chirky_console_update(&f->console,&(struct console_input){.logical=&input,.options=f->options,.cancel=cancel});
}
static void settle(struct fixture *f){for(int i=0;i<3;i++)tick(f,-1,false,false);}
static void tap(struct fixture *f,int button){settle(f);tick(f,button,true,false);settle(f);}
static int controller_info(void *context,uint32_t id,char *name,size_t size)
{struct fixture *f=context;snprintf(name,size,"Test pad");return id>=f->first_id && id<f->first_id+f->controllers?(int)f->profile:-1;}
static enum mapping_save_result controller_save(void *context,uint32_t id,enum controller_profile profile,const struct controller_binding *map)
{struct fixture *f=context;assert(id==9);assert(map || profile==CONTROLLER_SNES);f->saves++;if(f->save_ok)f->profile=profile;return f->save_ok?MAPPING_SAVED:MAPPING_FAILED;}
static void controller_profiles(unsigned capabilities)
{
    struct fixture f;init(&f,capabilities);struct chirky_console *c=&f.console;
    c->services.controller_info=controller_info;c->services.save_controller=controller_save;
    c->controller_settings=true;settle(&f);c->selected_option=3;
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->controller_options && c->controller_id==9);
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(f.saves==1 && f.profile==CONTROLLER_SNES && !c->controller_options);
    tap(&f,CHIRKY_BUTTON_PRIMARY);settle(&f);
    c->controller_option=2;tap(&f,CHIRKY_BUTTON_PRIMARY);
    assert(c->setup.active && c->setup.controller_profile==CONTROLLER_SNES);
    chirky_console_capture_controller(c,8,(struct controller_binding){BINDING_KEY,100,0});
    tick(&f,-1,false,false);assert(c->setup.step==0 && !c->setup.ready);
    for(unsigned i=0;i<8;i++){chirky_console_capture_controller(c,9,(struct controller_binding){BINDING_KEY,100+i,0});tick(&f,-1,false,false);}
    assert(f.saves==2 && f.profile==CONTROLLER_SNES && !c->setup.active);
    c->controller_option=1;tap(&f,CHIRKY_BUTTON_PRIMARY);
    assert(c->setup.controller_profile==CONTROLLER_GENERIC);
    f.save_ok=false;
    for(unsigned i=0;i<8;i++){chirky_console_capture_controller(c,9,(struct controller_binding){BINDING_KEY,100+i,0});tick(&f,-1,false,false);}
    assert(f.saves==3 && f.profile==CONTROLLER_SNES && !strcmp(c->settings_message,"SAVE FAILED - NOTHING CHANGED"));
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->setup.active);
    c->controller_id=8;tick(&f,-1,false,false);
    assert(!c->setup.active && !c->controller_options && c->controller_settings);
    assert(!strcmp(c->settings_message,"CONTROLLER DISCONNECTED"));
}
static bool reject_keyboard_key(void *context,unsigned profile,int action,struct controller_binding binding)
{(void)context;assert(profile==2 && action>=0 && action<8);return binding.code==108;}
static void keyboard_conflict_prompt(void)
{
    struct fixture f;init(&f,0);struct chirky_console *c=&f.console;
    c->services.keyboard_conflict=reject_keyboard_key;
    chirky_console_open(c,CONSOLE_INPUT);settle(&f);c->selected_option=2;
    tap(&f,CHIRKY_BUTTON_PRIMARY);
    for(int step=0;step<8;step++) {
        chirky_console_capture(c,(struct controller_binding){BINDING_KEY,108,0});
        tick(&f,-1,false,false);
        assert(c->setup.active && c->setup.step==step && !c->setup.complete);
        assert(!c->setup.wait_release && !c->setup.ready && f.saves==0);
        assert(!strcmp(c->setup.message,"ALREADY USED"));
        chirky_console_capture(c,(struct controller_binding){BINDING_KEY,100+step,0});
        tick(&f,-1,false,false);
        assert(c->setup.step==step+1 && !*c->setup.message);
    }
    assert(!c->setup.active && f.saves==1 && f.profile==2);
}
static void shared_trace(unsigned caps)
{
    struct fixture f;init(&f,caps);struct chirky_console *c=&f.console;
    tap(&f,CHIRKY_BUTTON_MENU);assert(chirky_console_screen(c)==SCREEN_LAUNCHER);
    tap(&f,CHIRKY_BUTTON_DOWN);tap(&f,CHIRKY_BUTTON_PRIMARY);
    assert(chirky_console_screen(c)==SCREEN_SETTINGS);
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(chirky_console_screen(c)==SCREEN_INPUT);
    tap(&f,CHIRKY_BUTTON_DOWN);tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->setup.active && c->setup.keyboard);
    for(unsigned i=0;i<8;i++) {
        chirky_console_capture(c,(struct controller_binding){BINDING_KEY,100+i,0});
        tick(&f,-1,false,false);
    }
    assert(!c->setup.active && f.saves==1 && !strcmp(c->settings_message,"BUTTONS SAVED"));
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->setup.active);
    chirky_console_capture(c,(struct controller_binding){BINDING_KEY,100,0});tick(&f,-1,false,false);
    chirky_console_capture(c,(struct controller_binding){BINDING_KEY,100,0});tick(&f,-1,false,false);
    assert(c->setup.step==1 && f.saves==1);
    tick(&f,-1,false,true);assert(!c->setup.active && f.saves==1);
    f.save_ok=false;settle(&f);tap(&f,CHIRKY_BUTTON_PRIMARY);
    for(unsigned i=0;i<8;i++){chirky_console_capture(c,(struct controller_binding){BINDING_KEY,100+i,0});tick(&f,-1,false,false);}
    assert(f.saves==2 && !strcmp(c->settings_message,"SAVE FAILED - NOTHING CHANGED"));
    for(unsigned profile=1;profile<=2;profile++) {
        c->selected_option=profile;f.conflict=profile==2;f.save_ok=true;
        tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->setup.keyboard_profile==profile);
        for(unsigned i=0;i<8;i++){chirky_console_capture(c,(struct controller_binding){BINDING_KEY,100+i,0});tick(&f,-1,false,false);}
        assert(f.profile==profile);
        assert(!strcmp(c->settings_message,f.conflict?"KEY USED BY OTHER PLAYER":"BUTTONS SAVED"));
    }
    chirky_console_home(c,false);settle(&f);tap(&f,CHIRKY_BUTTON_UP);tap(&f,CHIRKY_BUTTON_PRIMARY);
    assert(c->loading && !c->game_active && f.loads==1);
    assert(!tick(&f,CHIRKY_BUTTON_PRIMARY,true,false));
    chirky_console_loaded(c,true);
    for(int i=0;i<10;i++)assert(!tick(&f,CHIRKY_BUTTON_PRIMARY,true,false));
    settle(&f);assert(tick(&f,-1,false,false));
    tap(&f,CHIRKY_BUTTON_MENU);assert(c->paused);
    for(int i=0;i<100;i++)assert(!tick(&f,-1,false,false));
    tap(&f,CHIRKY_BUTTON_SECONDARY);assert(!c->paused && c->game_active);
    chirky_console_launch(c,1,true);chirky_console_loaded(c,true);settle(&f);
    tap(&f,CHIRKY_BUTTON_MENU);assert(chirky_console_screen(c)==SCREEN_SETTINGS);
    chirky_console_launch(c,0,false);tick(&f,-1,false,true);
    assert(!c->loading && !c->game_active && chirky_console_screen(c)==SCREEN_LAUNCHER);
    f.load_ok=false;assert(!chirky_console_launch(c,0,false));assert(!c->loading && !c->game_active);
    f.load_ok=true;chirky_console_launch(c,0,false);chirky_console_loaded(c,false);assert(!c->game_active && !c->loading);
    chirky_console_launch(c,0,false);chirky_console_loaded(c,true);settle(&f);
    struct chirky_input chord={0};chord.buttons[CHIRKY_BUTTON_START]=chord.buttons[CHIRKY_BUTTON_MENU]=true;
    chord.button_pressed[CHIRKY_BUTTON_MENU]=true;
    for(int i=0;i<60;i++) {
        assert(!chirky_console_update(c,&(struct console_input){.logical=&chord,.controller_held=true}));
        chord.button_pressed[CHIRKY_BUTTON_MENU]=false;
    }
    assert(!c->game_active && !c->paused && chirky_console_screen(c)==SCREEN_LAUNCHER);
}
static void input_menu_devices(void)
{
    struct fixture f;init(&f,0);struct chirky_console *c=&f.console;
    c->services.controller_info=controller_info;
    f.controllers=0;chirky_console_open(c,CONSOLE_INPUT);settle(&f);
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->input_test);
    tick(&f,-1,false,true);settle(&f);
    for(unsigned profile=1;profile<=2;profile++) {
        tap(&f,CHIRKY_BUTTON_DOWN);tap(&f,CHIRKY_BUTTON_PRIMARY);
        assert(c->setup.active && c->setup.keyboard && c->setup.keyboard_profile==profile);
        tick(&f,-1,false,true);settle(&f);
    }
    tap(&f,CHIRKY_BUTTON_DOWN);assert(c->selected_option==3);
    f.controllers=2;settle(&f);assert(c->selected_option==5); /* Back stays Back on connection. */
    tap(&f,CHIRKY_BUTTON_UP);assert(c->selected_option==4);
    chirky_console_controller_press(c,9);tick(&f,-1,false,false);
    assert(c->controller_activity_id==9 && c->controller_activity_frames && c->selected_option==4);
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->controller_options && c->controller_id==10);
    tap(&f,CHIRKY_BUTTON_MENU);assert(!c->controller_options && c->controller_settings);
    f.first_id=10;f.controllers=1;settle(&f);assert(c->selected_option==3); /* Same device, new row. */
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->controller_id==10 && c->controller_options);
    c->controller_option=2;tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->setup.active);
    f.controllers=0;settle(&f);
    assert(!c->setup.active && !c->controller_options && c->selected_option==3);
    assert(!strcmp(c->settings_message,"CONTROLLER DISCONNECTED"));
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(!c->controller_settings);
}
static int pause_text_bottom,pause_selection_top;
static void touch_input_availability(void)
{
    struct fixture f;init(&f,CONSOLE_CAN_FULLSCREEN|CONSOLE_CAN_SOUND);
    struct chirky_console *c=&f.console;c->services.controller_info=controller_info;
    f.controllers=0;f.options=CONSOLE_HIDE_KEYBOARD_MAPPING|CONSOLE_HIDE_KEYBOARD_TEST;
    chirky_console_open(c,CONSOLE_SETTINGS);settle(&f);
    assert(launcher_at(&c->launcher,true,0)->action==1); /* Diagnostic is now first. */
    chirky_console_open(c,CONSOLE_INPUT);assert(chirky_console_screen(c)==SCREEN_SETTINGS);
    c->settings_option=launcher_count(&c->launcher,true);
    f.controllers=1;settle(&f);
    assert(c->settings_option==launcher_count(&c->launcher,true)); /* Back stays selected. */
    assert(launcher_at(&c->launcher,true,0)->action==CONSOLE_INPUT);
    chirky_console_open(c,CONSOLE_INPUT);settle(&f);tap(&f,CHIRKY_BUTTON_PRIMARY);
    assert(c->input_test);
    f.controllers=0;settle(&f);
    assert(chirky_console_screen(c)==SCREEN_SETTINGS && !c->input_test);
    assert(launcher_at(&c->launcher,true,c->settings_option)->action==1);
    f.options=0;settle(&f); /* First physical key makes setup available. */
    assert(launcher_at(&c->launcher,true,0)->action==CONSOLE_INPUT);
    assert(launcher_at(&c->launcher,true,c->settings_option)->action==1);
    chirky_console_open(c,CONSOLE_INPUT);settle(&f);assert(c->controller_settings);
    /* Removing the last controller during a draft also leaves safely. */
    f.options=CONSOLE_HIDE_KEYBOARD_MAPPING;f.controllers=1;settle(&f);
    tap(&f,CHIRKY_BUTTON_DOWN);tap(&f,CHIRKY_BUTTON_PRIMARY);
    c->controller_option=2;tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->setup.active);
    f.controllers=0;settle(&f);
    assert(chirky_console_screen(c)==SCREEN_SETTINGS && !c->setup.active && !c->controller_options && !f.saves);
    /* Runtime availability must not overwrite a saved hidden preference. */
    for(int i=0;i<c->launcher.count;i++)if(c->launcher.items[i].action==CONSOLE_INPUT)c->launcher.items[i].visible=false;
    f.options=0;settle(&f);assert(launcher_at(&c->launcher,true,0)->action==1);
}
static void touch_input_menu(void)
{
    struct fixture f;init(&f,0);struct chirky_console *c=&f.console;
    c->services.controller_info=controller_info;
    f.options=CONSOLE_HIDE_KEYBOARD_MAPPING|CONSOLE_HIDE_KEYBOARD_TEST;
    chirky_console_open(c,CONSOLE_INPUT);settle(&f);
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->input_test);
    tick(&f,-1,false,true);settle(&f);
    tap(&f,CHIRKY_BUTTON_DOWN);tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->controller_options);
    tap(&f,CHIRKY_BUTTON_MENU);tap(&f,CHIRKY_BUTTON_DOWN);
    assert(c->selected_option==2);tap(&f,CHIRKY_BUTTON_PRIMARY);assert(!c->controller_settings && !c->setup.active);
    chirky_console_open(c,CONSOLE_INPUT);settle(&f);
    c->selected_option=2;f.options=0;settle(&f);assert(c->selected_option==4);
    tap(&f,CHIRKY_BUTTON_UP);tap(&f,CHIRKY_BUTTON_UP);tap(&f,CHIRKY_BUTTON_PRIMARY);assert(c->setup.active && c->setup.keyboard_profile==2);
    f.options=CONSOLE_HIDE_KEYBOARD_MAPPING;settle(&f);
    assert(!c->setup.active && c->selected_option==2 && f.saves==0);
}
static void pause_rect(void *unused,int x,int y,int w,int h,unsigned char r,unsigned char g,unsigned char b)
{
    (void)unused;(void)x;(void)w;(void)h;
    if(r==244 && g==233 && b==202 && y>132 && y<pause_text_bottom)pause_text_bottom=y;
    if(r==244 && g==184 && b==69 && y+h>pause_selection_top)pause_selection_top=y+h;
}
static unsigned char launcher_pixels[240][320][3];
static int mascot_draws;
static enum chirky_asset_state mascot_status(void *unused,chirky_asset handle)
{(void)unused;assert(handle==1);return CHIRKY_ASSET_READY;}
static struct chirky_asset_view mascot_data(void *unused,chirky_asset handle)
{(void)unused;assert(handle==1);return (struct chirky_asset_view){.width=64,.height=64};}
static void mascot_draw(void *context,chirky_asset handle,int x,int y,int w,int h,int sx,int sy,int sw,int sh,
    unsigned char r,unsigned char g,unsigned char b,unsigned char a,bool flip)
{
    const struct chirky_host_api *api=context;
    assert(handle==1 && w==64 && h==64 && sw==w && sh==h && sx==0 && sy==0);
    assert(x>=0 && y>=0 && x+w<=api->screen_width && y+h<=api->screen_height);
    assert(r==255 && g==255 && b==255 && a==255 && !flip);mascot_draws++;
}
static void launcher_paint(void *context,int x,int y,int w,int h,unsigned char r,unsigned char g,unsigned char b)
{
    const struct chirky_host_api *api=context;
    assert(x>=0 && y>=0 && w>0 && h>0 && x+w<=api->screen_width && y+h<=api->screen_height);
    for(int yy=y;yy<y+h;yy++)for(int xx=x;xx<x+w;xx++) {
        launcher_pixels[yy][xx][0]=r;launcher_pixels[yy][xx][1]=g;launcher_pixels[yy][xx][2]=b;
    }
}
static void scrolling_launcher(void)
{
    struct fixture f;init(&f,0);
    const struct console_game games[]={{"phosphor-run","Phosphor Run",false},{"rosey-chop","Rosey Chop",false},{"bramble-hollow","Bramble Hollow",false}};
    for(int i=0;i<3;i++)assert(console_icon(games[i].id));
    assert(!console_icon("settings") && !console_icon("unknown-game"));
    chirky_console_catalog(&f.console,games,3,0);
    tick(&f,CHIRKY_BUTTON_UP,true,false);
    assert(f.console.selected_game==0 && f.console.menu_offset==0);
    assert(f.console.menu_offset==0 && f.console.menu_velocity==0);
    tick(&f,CHIRKY_BUTTON_DOWN,true,false);
    assert(f.console.selected_game==1 && f.console.menu_offset==1);
    for(int i=0;i<4;i++)tick(&f,-1,false,false);
    assert(f.console.menu_offset>0 && f.console.menu_offset<1);
    tick(&f,CHIRKY_BUTTON_UP,true,false);assert(f.console.selected_game==0);
    for(int i=0;i<90;i++)tick(&f,-1,false,false);
    assert(f.console.menu_offset==0 && f.console.menu_velocity==0);
    const int sizes[][2]={{256,192},{288,216},{320,240}};
    const float offsets[]={0,.35f,-.6f,2.2f,-3.7f};struct splash_art art={0};
    art.asset_requested=true;art.image=1;art.asset_api.asset_status=mascot_status;art.asset_api.asset_data=mascot_data;
    for(int size=0;size<3;size++) {
        struct chirky_host_api api={.screen_width=sizes[size][0],.screen_height=sizes[size][1],.fill_rect=launcher_paint,.draw_sprite=mascot_draw};api.context=&api;
        int centre=(28+api.screen_height-78)/2;
        for(unsigned frame=0;frame<sizeof(offsets)/sizeof(*offsets);frame++) {
            memset(launcher_pixels,0,sizeof(launcher_pixels));
            console_draw_launcher(&api,&art,&f.console.launcher,frame%4,offsets[frame]);
            for(int y=centre-9;y<centre+9;y++)assert(!memcmp(launcher_pixels[y][13],(unsigned char[]){244,184,69},3));
            assert(memcmp(launcher_pixels[centre-18][13],(unsigned char[]){244,184,69},3));
        }
    }
    assert(mascot_draws==15);
    for(int i=0;i<10;i++)tap(&f,CHIRKY_BUTTON_DOWN);
    assert(f.console.selected_game==3);
    for(int i=0;i<90;i++)tick(&f,-1,false,false);
    tick(&f,CHIRKY_BUTTON_DOWN,true,false);
    assert(f.console.menu_offset==0 && f.console.menu_velocity==0);
    /* No repeated cards or labels beyond either end of a settled list. */
    struct chirky_host_api api={.screen_width=288,.screen_height=216,.fill_rect=launcher_paint};api.context=&api;
    const char *labels[]={"First","Middle","Last"};
    for(int selected=0;selected<=2;selected+=2) {
        memset(launcher_pixels,0,sizeof(launcher_pixels));
        console_scroll_list(&api,labels,NULL,3,selected,0,28,138);
        int y=selected==0?113:53;
        for(int x=12;x<276;x++)assert(!memcmp(launcher_pixels[y][x],(unsigned char[]){0,0,0},3));
    }
}
static void shared_menu_layouts(void)
{
    struct fixture f;init(&f,CONSOLE_CAN_DISPLAY);
    const enum console_action pages[]={CONSOLE_SETTINGS,CONSOLE_INPUT,CONSOLE_DISPLAY};
    const int counts[]={4,5,6};
    struct chirky_console *c=&f.console;
    for(int page=0;page<3;page++) {
        chirky_console_open(c,pages[page]);settle(&f);
        tick(&f,CHIRKY_BUTTON_UP,true,false);
        int *selected=page==0?&c->settings_option:page==1?&c->selected_option:&c->display_option;
        assert(*selected==0 && c->menu_offset==0 && c->menu_velocity==0);
        for(int i=0;i<counts[page]+3;i++)tap(&f,CHIRKY_BUTTON_DOWN);
        assert(*selected==counts[page]-1);
        for(int i=0;i<90;i++)tick(&f,-1,false,false);
        assert(c->menu_offset==0 && c->menu_velocity==0);
        tick(&f,CHIRKY_BUTTON_DOWN,true,false);
        assert(c->menu_offset==0 && c->menu_velocity==0);
        tick(&f,CHIRKY_BUTTON_UP,true,false);
        assert(c->menu_offset==-1 && *selected==counts[page]-2);
        tick(&f,CHIRKY_BUTTON_SECONDARY,true,false);
        assert(c->menu_offset==0 && c->menu_velocity==0);
    }
    struct splash_art art={.asset_requested=true,.image=1};
    art.asset_api.asset_status=mascot_status;art.asset_api.asset_data=mascot_data;
    const int sizes[][2]={{256,192},{288,216},{320,240}};
    for(int size=0;size<3;size++) {
        struct chirky_host_api api={.screen_width=sizes[size][0],.screen_height=sizes[size][1],.fill_rect=launcher_paint,.draw_sprite=mascot_draw};api.context=&api;
        for(int page=0;page<3;page++) {
            chirky_console_open(c,pages[page]);c->menu_offset=-.6f;
            chirky_console_render(c,&api,&art,&(struct chirky_input){0});
        }
        chirky_console_open(c,CONSOLE_INPUT);c->input_test=true;
        struct chirky_input devices={.device_count=CHIRKY_INPUT_DEVICES};
        for(unsigned i=0;i<CHIRKY_INPUT_DEVICES;i++) {
            devices.devices[i].id=i+1;devices.devices[i].kind=i<2?CHIRKY_DEVICE_KEYBOARD:CHIRKY_DEVICE_CONTROLLER;
            devices.devices[i].buttons[CHIRKY_BUTTON_PRIMARY]=true;
            snprintf(devices.devices[i].labels[CHIRKY_BUTTON_PRIMARY],CHIRKY_INPUT_LABEL_SIZE,"B");
        }
        chirky_console_render(c,&api,&art,&devices);
        c->input_options=CONSOLE_HIDE_KEYBOARD_MAPPING|CONSOLE_HIDE_KEYBOARD_TEST;
        chirky_console_render(c,&api,&art,&devices);
        c->input_test=false;c->selected_option=2;
        chirky_console_render(c,&api,&art,&devices);
        c->input_options=0;
        c->input_test=false;setup_begin(&c->setup,true);
        for(int step=0;step<8;step++) {
            c->setup.step=step;
            chirky_console_render(c,&api,&art,&(struct chirky_input){0});
        }
    }
}
static void input_table_states(void)
{
    struct chirky_input input={.device_count=2};
    const char *labels[][8]={{CHIRKY_ARROW_LEFT,CHIRKY_ARROW_RIGHT,CHIRKY_ARROW_UP,CHIRKY_ARROW_DOWN,"N","M","ENTER","ESC"},
        {CHIRKY_ARROW_LEFT,CHIRKY_ARROW_RIGHT,CHIRKY_ARROW_UP,CHIRKY_ARROW_DOWN,"B","Y","START","SELECT"}};
    for(int row=0;row<2;row++) {
        input.devices[row].kind=row?CHIRKY_DEVICE_CONTROLLER:CHIRKY_DEVICE_KEYBOARD;
        for(int b=0;b<8;b++)snprintf(input.devices[row].labels[b],CHIRKY_INPUT_LABEL_SIZE,"%s",labels[row][b]);
    }
    const int sizes[][2]={{256,192},{288,216},{320,240}};
    for(int size=0;size<3;size++) {
        struct chirky_host_api api={.screen_width=sizes[size][0],.screen_height=sizes[size][1],.fill_rect=launcher_paint};api.context=&api;
        console_draw_live_inputs(&api,&input,false);
        int x=101,y=api.screen_height-69,ink=0;
        for(int yy=y;yy<y+20;yy++)for(int xx=x;xx<x+34;xx++)
            ink+=!memcmp(launcher_pixels[yy][xx],&console_muted,3);
        assert(ink>0); /* The unpressed mapped N is visible. */
        assert(!memcmp(launcher_pixels[y][x],&console_card,3));
        input.devices[0].button_pressed[CHIRKY_BUTTON_PRIMARY]=true;
        console_draw_live_inputs(&api,&input,false);
        struct launcher_colour active=console_device_colour(0);
        assert(!memcmp(launcher_pixels[y][x],&active,3));
        input.devices[0].button_pressed[CHIRKY_BUTTON_PRIMARY]=false;
        console_draw_live_inputs(&api,&input,false);
        assert(!memcmp(launcher_pixels[y][x],&console_card,3));
        unsigned char before[sizeof(launcher_pixels)];memcpy(before,launcher_pixels,sizeof(before));
        input.devices[2]=(struct chirky_device_input){.kind=CHIRKY_DEVICE_TOUCH};input.device_count=3;
        console_draw_live_inputs(&api,&input,false);
        assert(!memcmp(before,launcher_pixels,sizeof(before))); /* Fixed touch controls never add a row. */
        input.device_count=2;
        input.devices[0].buttons[CHIRKY_BUTTON_UP]=true;
        console_draw_live_inputs(&api,&input,false);
        assert(!memcmp(launcher_pixels[y+13][60],&active,3));
        assert(!memcmp(launcher_pixels[y+2][39],&console_card,3));
        input.devices[0].buttons[CHIRKY_BUTTON_UP]=false;
    }
}
static void physical_label(void *context,enum chirky_button action,char *out,size_t size)
{snprintf(out,size,"%s",((const char *const *)context)[action]);}
static void check_direction_labels(void)
{
    const char *labels[]={CHIRKY_ARROW_LEFT,CHIRKY_ARROW_RIGHT,CHIRKY_ARROW_UP,CHIRKY_ARROW_DOWN,"B","Y","START","SELECT"};
    struct chirky_host_api api={.context=labels,.button_label=physical_label};
    char text[100];
    chirky_direction_label(&api,0,4,text,sizeof(text));assert(!strcmp(text,CHIRKY_ARROW_LEFT CHIRKY_ARROW_RIGHT CHIRKY_ARROW_UP CHIRKY_ARROW_DOWN));
    assert(chirky_text_length(text)==4 && launcher_text_width(text,0)==28);
    chirky_direction_label(&api,2,2,text,sizeof(text));assert(!strcmp(text,CHIRKY_ARROW_UP CHIRKY_ARROW_DOWN));
    labels[2]="W";labels[3]="S";
    chirky_direction_label(&api,2,2,text,sizeof(text));assert(!strcmp(text,"W/S"));
    labels[2]=CHIRKY_ARROW_UP;labels[3]=CHIRKY_ARROW_DOWN;
    chirky_direction_label(&api,0,4,text,2);assert(text[0]==0);
    chirky_direction_label(&api,0,4,text,5);assert(!strcmp(text,CHIRKY_ARROW_LEFT));
    chirky_text_copy(text,sizeof(text),CHIRKY_ARROW_LEFT " MOVE",3);assert(!strcmp(text,CHIRKY_ARROW_LEFT " M"));
    assert(chirky_text_length("\xe2")==1 && chirky_text_length("\xe2\x86")==2);
    static const uint8_t up[7]={4,14,21,4,4,4,0};assert(!memcmp(glyph(0x2191),up,sizeof(up)));
    chirky_direction_label(&api,0,4,NULL,0);
    api.button_label=NULL;chirky_input_label(&api,CHIRKY_BUTTON_PRIMARY,text,sizeof(text));assert(!strcmp(text,"UNBOUND"));
}
static const char *setting_value(void *context,enum console_action action)
{ (void)context;return action==CONSOLE_TV?"Sony Trinitron":action==CONSOLE_SOUND_OUTPUT?"TV":NULL; }
static int drawn_rows;
static void count_rect(void *context,int x,int y,int w,int h,unsigned char r,unsigned char g,unsigned char b)
{ (void)context;(void)x;(void)y;(void)w;(void)h;(void)r;(void)g;(void)b;drawn_rows++; }
/* Rows for what one device has are added after the shared menu, cycle in
   place when selected, and are absent where the host cannot offer them. */
static void device_rows(void)
{
    struct fixture f;init(&f,CONSOLE_CAN_DISPLAY|CONSOLE_CAN_TV|CONSOLE_CAN_SOUND_OUTPUT);struct chirky_console *c=&f.console;
    c->services.setting_value=setting_value;c->device_name="chirky-2.local";
    int before=launcher_count(&c->launcher,true);
    chirky_console_device_rows(c);
    assert(launcher_count(&c->launcher,true)==before+2);
    assert(launcher_at(&c->launcher,true,before)->action==CONSOLE_TV);
    assert(launcher_at(&c->launcher,true,before+1)->action==CONSOLE_SOUND_OUTPUT);
    chirky_console_open(c,CONSOLE_SETTINGS);settle(&f);c->settings_option=before;
    tap(&f,CHIRKY_BUTTON_PRIMARY);assert(f.actions==1 && chirky_console_screen(c)==SCREEN_SETTINGS && !f.loads);
    c->settings_option=before+1;tap(&f,CHIRKY_BUTTON_PRIMARY);assert(f.actions==2 && chirky_console_screen(c)==SCREEN_SETTINGS);
    const struct chirky_host_api api={.screen_width=288,.screen_height=216,.fill_rect=count_rect};
    struct splash_art art={0};
    drawn_rows=0;chirky_console_render(c,&api,&art,&(struct chirky_input){0});int named=drawn_rows;
    c->device_name=NULL;drawn_rows=0;chirky_console_render(c,&api,&art,&(struct chirky_input){0});
    assert(named>drawn_rows && drawn_rows>0);
    struct fixture plain;init(&plain,CONSOLE_CAN_DISPLAY);before=launcher_count(&plain.console.launcher,true);
    chirky_console_device_rows(&plain.console);assert(launcher_count(&plain.console.launcher,true)==before);
    /* A console that can be told to take its site's build has a row for it,
       last of the shared ones; choosing it is the host's to act on, in place. */
    struct fixture held;init(&held,CONSOLE_CAN_FULLSCREEN|CONSOLE_CAN_SOUND|CONSOLE_CAN_UPDATE);
    int rows=launcher_count(&held.console.launcher,true);
    assert(launcher_at(&held.console.launcher,true,rows-1)->action==CONSOLE_UPDATE);
    chirky_console_open(&held.console,CONSOLE_SETTINGS);settle(&held);held.console.settings_option=rows-1;
    tap(&held,CHIRKY_BUTTON_PRIMARY);
    assert(held.actions==1 && chirky_console_screen(&held.console)==SCREEN_SETTINGS && !held.loads);
    struct fixture published;init(&published,CONSOLE_CAN_FULLSCREEN|CONSOLE_CAN_SOUND);
    assert(launcher_count(&published.console.launcher,true)==rows-1);
    for(int row=0;row<rows-1;row++)assert(launcher_at(&published.console.launcher,true,row)->action!=CONSOLE_UPDATE);
}
int main(void)
{
    device_rows();
    check_direction_labels();
    scrolling_launcher();
    shared_menu_layouts();
    input_table_states();
    pause_text_bottom=999;pause_selection_top=-1;
    const struct chirky_host_api api={.screen_width=288,.screen_height=216,.fill_rect=pause_rect};
    console_draw_pause_menu(&api,0);
    assert(pause_selection_top>=0 && pause_text_bottom-(pause_selection_top+1)>=3);
    shared_trace(CONSOLE_CAN_POWER|CONSOLE_CAN_DISPLAY|CONSOLE_CAN_TIMING);
    shared_trace(CONSOLE_CAN_FULLSCREEN|CONSOLE_CAN_SOUND);
    input_menu_devices();
    keyboard_conflict_prompt();
    touch_input_menu();
    touch_input_availability();
    controller_profiles(CONSOLE_CAN_POWER|CONSOLE_CAN_DISPLAY|CONSOLE_CAN_TIMING);
    controller_profiles(CONSOLE_CAN_FULLSCREEN|CONSOLE_CAN_SOUND);
    struct fixture web;init(&web,CONSOLE_CAN_FULLSCREEN|CONSOLE_CAN_SOUND);
    chirky_console_open(&web.console,CONSOLE_DISPLAY);assert(chirky_console_screen(&web.console)==SCREEN_LAUNCHER);
    chirky_console_timing(&web.console,true,0);chirky_console_timing(&web.console,true,3000000);assert(!web.actions);
    assert(launcher_count(&web.console.launcher,true)==4);
    init(&web,CONSOLE_CAN_FULLSCREEN|CONSOLE_CAN_SOUND|CONSOLE_CAN_CRT);
    const struct launcher_item *crt=launcher_at(&web.console.launcher,true,4);
    assert(crt && crt->action==CONSOLE_CRT && !strcmp(crt->label,"CRT Filter"));
    chirky_console_open(&web.console,CONSOLE_SETTINGS);
    web.console.settings_option=4;tap(&web,CHIRKY_BUTTON_PRIMARY);
    assert(web.actions==1 && chirky_console_screen(&web.console)==SCREEN_SETTINGS);
    const struct launcher_item *tube=launcher_at(&web.console.launcher,true,5);
    assert(tube && tube->action==CONSOLE_TUBE && !strcmp(tube->label,"CRT Tube"));
    tap(&web,CHIRKY_BUTTON_DOWN);tap(&web,CHIRKY_BUTTON_PRIMARY);
    assert(web.actions==2 && web.console.settings_option==5);
    puts("Console: same navigation, mapping, release gates, pause, diagnostics and load failures across platform capabilities.");
}
