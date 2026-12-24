#include "console.h"
#include "console_ui.h"
#include "viewport.h"

enum console_screen chirky_console_screen(const struct chirky_console *c)
{
    if(c->setup.active)return SCREEN_SETUP;
    if(c->game_active)return c->paused?SCREEN_PAUSE:SCREEN_GAME;
    if(c->display_settings)return SCREEN_DISPLAY;
    if(c->controller_settings)return c->input_test?SCREEN_TEST:SCREEN_INPUT;
    return c->settings_menu?SCREEN_SETTINGS:SCREEN_LAUNCHER;
}
void chirky_console_block(struct chirky_console *c)
{ c->ui_wait_release=true;chirky_gate_begin(&c->transition_gate); }
void chirky_console_catalog(struct chirky_console *c,const struct console_game *games,int count,unsigned caps)
{
    c->capabilities=caps;c->launcher=(struct launcher_config){0};
    for(int i=0;i<count;i++)if(!games[i].diagnostic)
        launcher_add(&c->launcher,games[i].id,games[i].name,i,false);
    launcher_add(&c->launcher,"settings","Settings",CONSOLE_SETTINGS,false);
    if(caps&CONSOLE_CAN_POWER)launcher_add(&c->launcher,"power","Power Down",CONSOLE_POWER,false);
    launcher_add(&c->launcher,"input","Input Settings",CONSOLE_INPUT,true);
    if(caps&CONSOLE_CAN_DISPLAY)launcher_add(&c->launcher,"display","Display Area",CONSOLE_DISPLAY,true);
    for(int i=0;i<count;i++)if(games[i].diagnostic)
        launcher_add(&c->launcher,games[i].id,games[i].name,i,true);
    if(caps&CONSOLE_CAN_FULLSCREEN)launcher_add(&c->launcher,"fullscreen","Full Screen",CONSOLE_FULLSCREEN,true);
    if(caps&CONSOLE_CAN_SOUND)launcher_add(&c->launcher,"sound","Mute / Unmute",CONSOLE_SOUND,true);
    if(caps&CONSOLE_CAN_CRT) {
        launcher_add(&c->launcher,"crt","CRT Filter",CONSOLE_CRT,true);
        launcher_add(&c->launcher,"tube","CRT Tube",CONSOLE_TUBE,true);
    }
    if(caps&CONSOLE_CAN_UPDATE)launcher_add(&c->launcher,"update","Update",CONSOLE_UPDATE,true);
    c->selected_game=c->settings_option=0;
    c->menu_offset=c->menu_velocity=0;
}
void chirky_console_device_rows(struct chirky_console *c)
{
    if(c->capabilities&CONSOLE_CAN_TV)launcher_add(&c->launcher,"tv","TV",CONSOLE_TV,true);
    if(c->capabilities&CONSOLE_CAN_SOUND_OUTPUT)launcher_add(&c->launcher,"sound-output","Sound",CONSOLE_SOUND_OUTPUT,true);
}
static void apply_display(struct chirky_console *c)
{ if(c->services.display)c->services.display(c->services.context,&c->display); }
static void leave_display(struct chirky_console *c)
{ if(c->display_settings){c->display=c->saved_display;apply_display(c);c->display_settings=false;} }
void chirky_console_home(struct chirky_console *c,bool settings)
{
    leave_display(c);
    c->loading=c->game_active=c->paused=c->setup.active=c->controller_settings=c->input_test=false;
    c->controller_options=false;c->controller_id=0;c->controller_activity_frames=0;
    c->settings_menu=settings;c->pause_option=0;c->controller_menu_chord_frames=0;
    c->menu_offset=c->menu_velocity=0;
    chirky_console_block(c);
    if(c->services.unload)c->services.unload(c->services.context);
}
bool chirky_console_launch(struct chirky_console *c,int index,bool diagnostic)
{
    chirky_console_home(c,diagnostic);
    c->diagnostic=diagnostic;c->loading=true;c->game=index;
    for(int i=0;i<launcher_count(&c->launcher,diagnostic);i++)
        if(launcher_at(&c->launcher,diagnostic,i)->action==index) {
            if(diagnostic)c->settings_option=i;else c->selected_game=i;
        }
    if(!c->services.load || !c->services.load(c->services.context,index)) {
        chirky_console_loaded(c,false);return false;
    }
    return true;
}
void chirky_console_loaded(struct chirky_console *c,bool success)
{
    c->loading=false;c->game_active=success;c->paused=false;
    if(!success && c->services.unload)c->services.unload(c->services.context);
    chirky_console_block(c);
}
void chirky_console_open(struct chirky_console *c,enum console_action action)
{
    if(action==CONSOLE_DISPLAY && !(c->capabilities&CONSOLE_CAN_DISPLAY))return;
    if(action==CONSOLE_INPUT && (c->input_options&CONSOLE_HIDE_KEYBOARD_MAPPING) && !c->controller_count)return;
    chirky_console_home(c,true);
    c->settings_message="";
    if(action==CONSOLE_SETTINGS)c->settings_option=0;
    for(int i=0;i<launcher_count(&c->launcher,true);i++)
        if(launcher_at(&c->launcher,true,i)->action==(int)action)c->settings_option=i;
    if(action==CONSOLE_INPUT){c->controller_settings=true;c->selected_option=0;}
    if(action==CONSOLE_DISPLAY){c->display_settings=true;c->display_option=0;c->saved_display=c->display;}
}
void chirky_console_pause(struct chirky_console *c)
{
    if(c->game_active && !c->diagnostic && !c->paused) {
        c->paused=true;c->pause_option=0;chirky_console_block(c);
    }
}
void chirky_console_capture(struct chirky_console *c,struct controller_binding binding)
{ if(!c->ui_wait_release)chirky_setup_offer(&c->setup,binding); }
void chirky_console_controller_press(struct chirky_console *c,uint32_t id)
{
    if(!c->controller_settings || c->input_test || c->setup.active || c->controller_options || !id)return;
    c->controller_activity_id=id;c->controller_activity_frames=45;
}
void chirky_console_capture_controller(struct chirky_console *c,uint32_t id,struct controller_binding binding)
{
    if(!c->setup.keyboard && c->setup.controller_id==id && id)chirky_console_capture(c,binding);
}
static const char *mapping_message(enum mapping_save_result result)
{
    return result==MAPPING_SAVED?"BUTTONS SAVED":result==MAPPING_CONFLICT?
        "KEY USED BY OTHER PLAYER":"SAVE FAILED - NOTHING CHANGED";
}
void chirky_console_timing(struct chirky_console *c,bool start,uint64_t now)
{
    if(!(c->capabilities&CONSOLE_CAN_TIMING))return;
    if(!start){c->timing_start_held=c->timing_start_toggled=false;return;}
    if(!c->timing_start_held){c->timing_start_held=true;c->timing_start_us=now;}
    if(!c->timing_start_toggled && now-c->timing_start_us>=2000000u) {
        c->timing_start_toggled=true;
        if(c->services.action)c->services.action(c->services.context,CONSOLE_TIMING);
    }
}
static void choose(struct chirky_console *c,int action,bool settings)
{
    if(action>=0)chirky_console_launch(c,action,settings);
    else if(action==CONSOLE_SETTINGS || action==CONSOLE_INPUT || action==CONSOLE_DISPLAY)chirky_console_open(c,action);
    else if(c->services.action)c->services.action(c->services.context,(enum console_action)action);
}
static void input_settings_available(struct chirky_console *c,bool available)
{
    for(int i=0;i<c->launcher.count;i++) {
        struct launcher_item *item=&c->launcher.items[i];
        if(item->action!=CONSOLE_INPUT || item->unavailable==!available)continue;
        const struct launcher_item *selected=launcher_at(&c->launcher,true,c->settings_option);
        item->unavailable=!available;
        int count=launcher_count(&c->launcher,true);
        if(!selected || c->settings_option>count)c->settings_option=count;
        else for(int row=0;row<count;row++)if(launcher_at(&c->launcher,true,row)==selected)c->settings_option=row;
        c->menu_offset=c->menu_velocity=0;
    }
    if(!available && c->controller_settings) {
        c->controller_settings=c->input_test=c->setup.active=c->controller_options=false;
        c->controller_id=0;c->controller_menu_chord_frames=0;c->settings_menu=true;
        chirky_console_block(c);
    }
}
bool chirky_console_update(struct chirky_console *c,const struct console_input *frame)
{
    const struct chirky_input *input=frame->logical;
    int old_base=c->input_options&CONSOLE_HIDE_KEYBOARD_MAPPING?1:3;
    int old_back=old_base+(int)c->controller_count;
    uint32_t selected_id=c->selected_option>=old_base && c->selected_option<old_back?
        c->controller_ids[c->selected_option-old_base]:0;
    bool hide=frame->options&CONSOLE_HIDE_KEYBOARD_MAPPING;
    int base=hide?1:3;
    uint32_t ids[CHIRKY_INPUT_DEVICES]={0};unsigned count=0;
    for(unsigned i=0;i<input->device_count;i++)if(input->devices[i].kind==CHIRKY_DEVICE_CONTROLLER)
        ids[count++]=input->devices[i].id;
    if(base!=old_base || count!=c->controller_count || memcmp(ids,c->controller_ids,sizeof(ids))) {
        int back=base+(int)count;
        if(selected_id) {
            c->selected_option=back;
            for(unsigned i=0;i<count;i++)if(ids[i]==selected_id)c->selected_option=base+(int)i;
        } else if(c->selected_option==old_back || (hide && c->selected_option>0))c->selected_option=back;
        if(c->selected_option>back)c->selected_option=back;
        c->menu_offset=c->menu_velocity=0;
        if(hide && c->setup.active && c->setup.keyboard) {
            c->setup.active=false;c->settings_message="CANCELLED - NOTHING CHANGED";
            chirky_console_block(c);
        }
    }
    c->input_options=frame->options;c->controller_count=count;
    memcpy(c->controller_ids,ids,sizeof(ids));
    input_settings_available(c,!hide || count>0);
    if(c->controller_activity_frames)c->controller_activity_frames--;
    enum console_screen before=chirky_console_screen(c);
    if(before==SCREEN_LAUNCHER || before==SCREEN_SETTINGS || before==SCREEN_INPUT || before==SCREEN_DISPLAY) {
        /* Two fixed substeps per console tick: continuous velocity on reversals,
           gentle settling, and no render-rate-dependent navigation. */
        for(int step=0;step<2;step++) {
            c->menu_velocity+=(-230*c->menu_offset-23*c->menu_velocity)/120;
            c->menu_offset+=c->menu_velocity/120;
        }
        if(c->menu_offset>-.0008f && c->menu_offset<.0008f &&
           c->menu_velocity>-.009f && c->menu_velocity<.009f)
            c->menu_offset=c->menu_velocity=0;
    }
    chirky_console_timing(c,input->buttons[CHIRKY_BUTTON_START],frame->now_us);
    if(c->loading){if(frame->cancel)chirky_console_home(c,c->settings_menu);return false;}
    /* Recovery must remain available while Menu's pause transition waits for
       release; otherwise holding Start+Menu can block its own recovery chord. */
    if(c->game_active) {
        bool recovery=frame->recovery || (input->buttons[CHIRKY_BUTTON_START] && input->buttons[CHIRKY_BUTTON_MENU]);
        c->controller_menu_chord_frames=recovery?c->controller_menu_chord_frames+1:0;
        if(frame->cancel || c->controller_menu_chord_frames>=60) {
            chirky_console_home(c,c->settings_menu);return false;
        }
    }
    if((c->controller_options || (c->setup.active && !c->setup.keyboard)) && c->services.controller_info &&
       c->services.controller_info(c->services.context,c->controller_id,c->controller_name,sizeof(c->controller_name))<0) {
        c->setup.active=c->controller_options=false;c->controller_id=0;
        c->settings_message="CONTROLLER DISCONNECTED";chirky_console_block(c);
    }
    if(c->ui_wait_release && !frame->cancel) {
        bool neutral=!frame->keyboard_held && !frame->controller_held;
        for(int i=0;i<CHIRKY_BUTTON_COUNT;i++)neutral &= !input->buttons[i] && !input->button_pressed[i];
        chirky_gate_accept(&c->transition_gate,neutral);c->ui_wait_release=c->transition_gate.blocked;
        return false;
    }
    if(c->setup.active) {
        c->controller_menu_chord_frames=frame->controller_buttons>=2?c->controller_menu_chord_frames+1:0;
        if(frame->cancel || c->controller_menu_chord_frames>=60) {
            c->setup.active=false;c->settings_message="CANCELLED - NOTHING CHANGED";c->controller_menu_chord_frames=0;
        } else {
            if(c->setup.keyboard && c->setup.ready && !frame->keyboard_held &&
               c->services.keyboard_conflict && c->services.keyboard_conflict(c->services.context,
                   c->setup.keyboard_profile,c->setup.step,c->setup.candidate)) {
                c->setup.ready=false;c->setup.message="ALREADY USED";
            }
            setup_release(&c->setup,c->setup.keyboard?!frame->keyboard_held:!frame->controller_held);
            if(c->setup.complete) {
                enum mapping_save_result result=MAPPING_FAILED;
                if(c->setup.keyboard && c->services.save_keyboard)
                    result=c->services.save_keyboard(c->services.context,c->setup.keyboard_profile,c->setup.pending);
                else if(!c->setup.keyboard && c->services.save_controller)
                    result=c->services.save_controller(c->services.context,c->setup.controller_id,c->setup.controller_profile,c->setup.pending);
                c->settings_message=mapping_message(result);c->setup.active=false;
            }
        }
    } else if(c->controller_options) {
        int choice=console_menu_update(&c->controller_option,4,input,frame->cancel || input->button_pressed[CHIRKY_BUTTON_MENU]);
        if(choice==-2 || choice==3)c->controller_options=false;
        else if(choice==0) {
            enum mapping_save_result result=c->services.save_controller?
                c->services.save_controller(c->services.context,c->controller_id,CONTROLLER_SNES,NULL):MAPPING_FAILED;
            c->settings_message=mapping_message(result);
            if(result==MAPPING_SAVED)c->controller_options=false;
        } else if(choice==1 || choice==2) {
            int profile=c->services.controller_info(c->services.context,c->controller_id,c->controller_name,sizeof(c->controller_name));
            setup_begin(&c->setup,false);c->setup.controller_id=c->controller_id;
            c->setup.controller_profile=choice==1?CONTROLLER_GENERIC:(enum controller_profile)profile;
            c->settings_message="";
        }
    } else if(c->game_active) {
        if(c->diagnostic && input->button_pressed[CHIRKY_BUTTON_MENU])
            chirky_console_home(c,c->settings_menu);
        else if(c->paused) {
            int choice=console_menu_update(&c->pause_option,2,input,input->button_pressed[CHIRKY_BUTTON_MENU]);
            if(choice==-2 || choice==0)c->paused=false;
            else if(choice==1)chirky_console_home(c,false);
        } else if(input->button_pressed[CHIRKY_BUTTON_MENU])chirky_console_pause(c);
        else return true;
    } else if(c->display_settings) {
        int direction=(int)input->button_pressed[CHIRKY_BUTTON_DOWN]-(int)input->button_pressed[CHIRKY_BUTTON_UP];
        if(direction)c->menu_offset+=console_menu_move(&c->display_option,6,direction);
        int delta=(int)input->button_pressed[CHIRKY_BUTTON_RIGHT]-(int)input->button_pressed[CHIRKY_BUTTON_LEFT];
        int *values[]={&c->display.x,&c->display.y,&c->display.offset_x,&c->display.offset_y};
        int max[]={CHIRKY_FRAMEBUFFER_WIDTH/10,CHIRKY_FRAMEBUFFER_HEIGHT/10,c->display.x,c->display.y};
        if(c->display_option<4 && delta) {
            int i=c->display_option,min=i<2?0:-max[i];*values[i]+=delta;
            if(*values[i]<min)*values[i]=min;
            if(*values[i]>max[i])*values[i]=max[i];
            if(c->display.offset_x>c->display.x)c->display.offset_x=c->display.x;
            if(c->display.offset_x<-c->display.x)c->display.offset_x=-c->display.x;
            if(c->display.offset_y>c->display.y)c->display.offset_y=c->display.y;
            if(c->display.offset_y<-c->display.y)c->display.offset_y=-c->display.y;
            apply_display(c);
        }
        if(frame->cancel || input->button_pressed[CHIRKY_BUTTON_SECONDARY] || (!direction && input->button_pressed[CHIRKY_BUTTON_PRIMARY] && c->display_option==5))leave_display(c);
        else if(!direction && input->button_pressed[CHIRKY_BUTTON_PRIMARY] && c->display_option==4) {
            if(c->services.save_display && c->services.save_display(c->services.context))c->display_settings=false;
            else c->settings_message="SAVE FAILED - TRY AGAIN";
        }
    } else if(c->controller_settings && c->input_test) {
        c->controller_menu_chord_frames=input->buttons[CHIRKY_BUTTON_MENU]?c->controller_menu_chord_frames+1:0;
        if(frame->cancel || c->controller_menu_chord_frames>=60){c->input_test=false;c->controller_menu_chord_frames=0;}
    } else if(c->controller_settings) {
        int previous=c->selected_option;
        int count=base+(int)c->controller_count+1;
        int choice=console_menu_update(&c->selected_option,count,input,frame->cancel || input->button_pressed[CHIRKY_BUTTON_MENU]);
        c->menu_offset+=c->selected_option-previous;
        if(choice==-2 || choice==count-1)c->controller_settings=false;
        else if(choice==0){c->input_test=true;c->controller_menu_chord_frames=0;}
        else if(choice>0 && choice<base){setup_begin(&c->setup,true);c->setup.keyboard_profile=(unsigned)choice;
            c->settings_message="";c->controller_menu_chord_frames=0;}
        else if(choice>=base && choice<count-1 && c->services.controller_info) {
            uint32_t id=c->controller_ids[choice-base];
            if(c->services.controller_info(c->services.context,id,c->controller_name,sizeof(c->controller_name))>=0) {
                c->controller_id=id;c->controller_options=true;c->controller_option=0;c->settings_message="";
                c->menu_offset=c->menu_velocity=0;chirky_console_block(c);
            }
        }
    } else if(c->settings_menu) {
        int previous=c->settings_option;
        int count=launcher_count(&c->launcher,true),choice=console_menu_update(&c->settings_option,count+1,input,frame->cancel);
        c->menu_offset+=c->settings_option-previous;
        if(choice==-2 || choice==count)c->settings_menu=false;
        else if(choice>=0)choose(c,launcher_at(&c->launcher,true,choice)->action,true);
    } else {
        int previous=c->selected_game;
        int choice=console_menu_update(&c->selected_game,launcher_count(&c->launcher,false),input,false);
        c->menu_offset+=c->selected_game-previous;
        if(choice>=0)choose(c,launcher_at(&c->launcher,false,choice)->action,false);
    }
    if(before!=chirky_console_screen(c)){c->menu_offset=c->menu_velocity=0;chirky_console_block(c);}
    return false;
}
void chirky_console_draw_display(const struct chirky_console *c,const struct chirky_host_api *api)
{
    int w=api->screen_width,h=api->screen_height;
    launcher_rect(api,0,0,w,1,launcher_gold,0,h);launcher_rect(api,0,h-1,w,1,launcher_gold,0,h);
    launcher_rect(api,0,0,1,h,launcher_gold,0,h);launcher_rect(api,w-1,0,1,h,launcher_gold,0,h);
    const char *names[]={"Side margin","Top / bottom margin","Horizontal offset","Vertical offset"};
    int values[]={c->display.x,c->display.y,c->display.offset_x,c->display.offset_y};
    char rows[4][64];const char *labels[6];
    for(int i=0;i<4;i++){snprintf(rows[i],sizeof(rows[i]),"%s: %d",names[i],values[i]);labels[i]=rows[i];}labels[4]="Save";labels[5]="Back";
    console_scroll_list(api,labels,NULL,6,c->display_option,c->menu_offset,45,h-78);
    char direction[52],hint[96];
    chirky_direction_label(api,CHIRKY_BUTTON_LEFT,2,direction,sizeof(direction));
    snprintf(hint,sizeof(hint),"%s adjusts - keep edges visible",direction);
    console_menu_text(api,12,34,c->settings_message && *c->settings_message?c->settings_message:hint,1,201,191,173);
    console_menu_footer(api,true);
}
void chirky_console_render(struct chirky_console *c,const struct chirky_host_api *api,struct splash_art *art,const struct chirky_input *input)
{
    switch(chirky_console_screen(c)) {
    case SCREEN_PAUSE:console_draw_pause_menu(api,c->pause_option);break;
    case SCREEN_GAME:break;
    case SCREEN_DISPLAY:console_page(api,art,"Display area");chirky_console_draw_display(c,api);break;
    case SCREEN_TEST:
        console_draw_live_inputs(api,input,c->input_options&CONSOLE_HIDE_KEYBOARD_TEST);
        console_draw_controller_settings(api,&c->setup,true,c->selected_option,c->settings_message,c->menu_offset,c->controller_count,c->input_options&CONSOLE_HIDE_KEYBOARD_MAPPING,c->controller_activity_frames?c->controller_activity_id:0,c->controller_ids);
        break;
    case SCREEN_INPUT:case SCREEN_SETUP:
        console_page(api,art,c->controller_options && !c->setup.active?"Controller setup":c->setup.active?(c->setup.keyboard?
            (c->setup.keyboard_profile==2?"Map keyboard 2":"Map keyboard 1"):
            "Map controller"):"Input settings");
        if(c->controller_options && !c->setup.active)
            console_draw_controller_profile(api,c->controller_name,c->controller_option,c->settings_message);
        else console_draw_controller_settings(api,&c->setup,c->input_test,c->selected_option,c->settings_message,c->menu_offset,c->controller_count,c->input_options&CONSOLE_HIDE_KEYBOARD_MAPPING,c->controller_activity_frames?c->controller_activity_id:0,c->controller_ids);
        break;
    case SCREEN_SETTINGS: {
        /* A row with choices reads "TV: Sony Trinitron". */
        char rows[LAUNCHER_MAX][64];const char *labels[LAUNCHER_MAX+1];
        int count=launcher_count(&c->launcher,true);
        for(int i=0;i<count;i++) {
            const struct launcher_item *item=launcher_at(&c->launcher,true,i);
            const char *value=c->services.setting_value?
                c->services.setting_value(c->services.context,(enum console_action)item->action):NULL;
            if(value){snprintf(rows[i],sizeof(rows[i]),"%s: %s",item->label,value);labels[i]=rows[i];}
            else labels[i]=item->label;
        }
        labels[count]="Back";
        console_page(api,art,"Settings");console_identity(api,c->device_name,c->build);
        console_draw_settings_menu(api,labels,count+1,c->settings_option,c->menu_offset);break;
    }
    default:console_draw_launcher(api,art,&c->launcher,c->selected_game,c->menu_offset);
        console_device_name(api,c->device_name);break;
    }
    if(c->loading)console_draw_loading(api);
}
