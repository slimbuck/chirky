/* Exercise host input and layout without DRM, a controller, or the live Pi. */
#define main unused_host_main
#include "../src/platform/linux/host.c"
#undef main
#include <assert.h>

/* Fixture-only views and deterministic clock adapter. Production renders through the console core. */
static int launcher_game_count(const struct host *host)
{
    int count=0;
    while(count<host->game_count && !host->games[count].diagnostic)count++;
    return count;
}

static void draw_launcher(struct host *host)
{ struct chirky_host_api ui=console_api(host); clear_screen();ensure_launcher(host);console_draw_launcher(&ui,&host->launcher_art,&host->console.launcher,host->console.selected_game,host->console.menu_offset); }

static void draw_settings_menu(struct host *host)
{
    struct chirky_host_api ui=console_api(host);const char *labels[LAUNCHER_MAX+1];
    int count=launcher_count(&host->console.launcher,true);
    for(int i=0;i<count;i++)labels[i]=launcher_at(&host->console.launcher,true,i)->label;
    labels[count]="Back";
    clear_screen();ensure_launcher(host);console_page(&ui,&host->launcher_art,"Settings");
    console_draw_settings_menu(&ui,labels,count+1,host->console.settings_option,host->console.menu_offset);
}

static void draw_controller_settings(struct host *host)
{
    struct chirky_host_api ui=console_api(host);
    clear_screen();chirky_console_render(&host->console,&ui,&host->launcher_art,&host->inputs.state);
}

static void draw_display_settings(struct host *host)
{ struct chirky_host_api ui=console_api(host);clear_screen();console_page(&ui,&host->launcher_art,"Display area");chirky_console_draw_display(&host->console,&ui); }

static void update_timing_toggle(struct host *host,uint64_t now_us)
{
    ensure_launcher(host);
    chirky_console_timing(&host->console,host->inputs.state.buttons[CHIRKY_BUTTON_START],now_us);
}

static unsigned char framebuffer[240][320][3], clear_colour[3];
static float clear_float[3];
static void check_capture_gpu(void)
{
    struct host h={0};
    assert(trace_arm(&h.trace,2,16667));h.trace.recording=true;h.trace.gpu_mode=2;
    trace_scope_at(&h.trace,"frame",true,0,100,10);
    trace_scope_at(&h.trace,"frame",false,0,200,20);
    trace_scope_at(&h.trace,"frame",true,0,200,20);
    trace_scope_at(&h.trace,"frame",false,0,300,30);
    static struct profile_shared shared={.watermark=150,.total=2};
    shared.jobs[0]=(struct profile_job){1,120,170,2};
    shared.jobs[1]=(struct profile_job){2,190,230,2};
    capture_gpu_resolve(&h,&shared);assert(!h.trace.gpu_cursor);
    /* A job that runs across the frames' boundary counts in each for the
       part inside it. */
    shared.watermark=300;capture_gpu_resolve(&h,&shared);
    assert(h.trace.gpu_cursor==2 && h.trace.spans[0].gpu_valid && h.trace.spans[0].gpu_us==60);
    assert(h.trace.spans[1].gpu_valid && h.trace.spans[1].gpu_us==30);
    /* Time nothing is known about leaves its frame without a GPU time. */
    h.trace.gpu_cursor=0;h.trace.spans[0].gpu_valid=h.trace.spans[1].gpu_valid=false;
    shared.jobs[2]=(struct profile_job){3,240,250,0};shared.total=3;
    capture_gpu_resolve(&h,&shared);
    assert(h.trace.spans[0].gpu_valid && h.trace.spans[0].gpu_us==60);
    assert(!h.trace.spans[1].gpu_valid);
    h.trace.gpu_cursor=0;h.trace.gpu_mode=1;h.trace.spans[0].gpu_valid=false;
    h.trace.spans[0].gpu_serial=1;h.gpu_timing.serial=1;
    h.gpu_timing.history[0]=(struct gpu_sample){.serial=1,.value=99};
    capture_gpu_resolve(&h,NULL);assert(!h.trace.gpu_cursor && !h.trace.spans[0].gpu_valid);
    h.gpu_timing.history[0].valid=true;capture_gpu_resolve(&h,NULL);
    assert(h.trace.spans[0].gpu_valid && h.trace.spans[0].gpu_us==99);
    free(h.trace.spans);
}
static int scissor_x,scissor_y,scissor_w,scissor_h;
static bool scissor;
void glDisable(GLenum cap) { (void)cap; scissor=false; }
void glEnable(GLenum cap) { (void)cap; scissor=true; }
void glClearColor(GLfloat r,GLfloat g,GLfloat b,GLfloat a)
{ (void)a;clear_float[0]=r;clear_float[1]=g;clear_float[2]=b;clear_colour[0]=(unsigned char)(r*255);clear_colour[1]=(unsigned char)(g*255);clear_colour[2]=(unsigned char)(b*255); }
void glScissor(GLint x,GLint y,GLsizei w,GLsizei h)
{ scissor_x=x;scissor_y=y;scissor_w=w;scissor_h=h; }
void glClear(GLbitfield mask)
{
    (void)mask;
    int left=scissor?scissor_x:0,bottom=scissor?scissor_y:0;
    int right=scissor?left+scissor_w:320,top=scissor?bottom+scissor_h:240;
    assert(left>=0 && bottom>=0 && right<=320 && top<=240);
    for(int y=bottom;y<top;y++) for(int x=left;x<right;x++) memcpy(framebuffer[y][x],clear_colour,3);
}
void glReadPixels(GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,void *pixels)
{ (void)x;(void)y;(void)w;(void)h;(void)format;(void)type;(void)pixels; }

static void event(struct host *host,int device,int type,int code,int value)
{
    struct input_event input={.type=(unsigned short)type,.code=(unsigned short)code,.value=value};
    process_input_event(host,&host->inputs.devices[device],&input);
}
static void tap(struct host *host,int device,int code)
{
    /* Ordinary test taps are distinct gestures. Boundary/bounce tests below
       drive raw events explicitly, without this neutral settling period. */
    if(host->console.ui_wait_release)for(int i=0;i<3;i++)update_host(host);
    event(host,device,EV_KEY,code,1);event(host,device,EV_KEY,code,0);update_host(host);
    if(host->console.ui_wait_release)for(int i=0;i<3;i++)update_host(host);
}
static void write_preview(const char *path)
{
    FILE *file=fopen(path,"wb");assert(file);fputs("P6\n320 240\n255\n",file);
    for(int y=239;y>=0;y--) fwrite(framebuffer[y],1,sizeof(framebuffer[y]),file);
    fclose(file);
}
static unsigned int game_updates;
static void fake_update(const struct chirky_input *input) { (void)input;game_updates++; }
static void fake_shutdown(void) {}

static void check_timing_toggle(void)
{
    struct host h={0};default_bindings(h.bindings);default_keyboard_bindings(h.keyboard_bindings);
    h.inputs.count=2;h.inputs.devices[0].controller=true;h.inputs.devices[0].snes_adapter=true;h.inputs.devices[0].connection_id=3;
    assert(!h.frame_timing_enabled);
    event(&h,0,EV_KEY,BTN_TR2,1);update_controller_buttons(&h);
    update_timing_toggle(&h,0);update_timing_toggle(&h,1999999);assert(!h.frame_timing_enabled);
    update_timing_toggle(&h,2000000);assert(h.frame_timing_enabled);
    update_timing_toggle(&h,9000000);assert(h.frame_timing_enabled);
    event(&h,0,EV_KEY,BTN_TR2,0);update_controller_buttons(&h);update_timing_toggle(&h,9000001);
    /* Keyboard Start works inside setup and while transition input is blocked. */
    h.console.controller_settings=true;h.console.setup.active=true;block_transition_input(&h);
    event(&h,1,EV_KEY,KEY_ENTER,1);update_controller_buttons(&h);
    update_timing_toggle(&h,10000000);update_timing_toggle(&h,11999999);assert(h.frame_timing_enabled);
    update_timing_toggle(&h,12000000);assert(!h.frame_timing_enabled);
    event(&h,1,EV_KEY,KEY_ENTER,0);update_controller_buttons(&h);update_timing_toggle(&h,12000001);
    event(&h,1,EV_KEY,KEY_ENTER,1);update_controller_buttons(&h);update_timing_toggle(&h,13000000);
    event(&h,1,EV_KEY,KEY_ENTER,0);update_controller_buttons(&h);update_timing_toggle(&h,14000000);
    event(&h,1,EV_KEY,KEY_ENTER,1);update_controller_buttons(&h);update_timing_toggle(&h,14500000);
    update_timing_toggle(&h,16000000);assert(!h.frame_timing_enabled);
    update_timing_toggle(&h,16500000);assert(h.frame_timing_enabled);
    event(&h,1,EV_KEY,KEY_ENTER,0);event(&h,1,EV_KEY,KEY_ENTER,1);update_controller_buttons(&h);
    update_timing_toggle(&h,17000000);update_timing_toggle(&h,18999999);assert(h.frame_timing_enabled);
    update_timing_toggle(&h,19000000);assert(!h.frame_timing_enabled);
}

static struct host *pause_render_host;
static unsigned int pause_renders;
static void fake_pause_render(void)
{
    pause_renders++;
    fill_rect(pause_render_host,0,0,pause_render_host->api.screen_width,pause_render_host->api.screen_height,21,42,63);
}

static void check_pause_menu(const char *output_dir)
{
    struct host h={0};default_bindings(h.bindings);default_keyboard_bindings(h.keyboard_bindings);
    h.inputs.count=2;h.inputs.devices[0].controller=true;h.inputs.devices[0].snes_adapter=true;h.inputs.devices[0].connection_id=3;
    h.mode.hdisplay=320;h.mode.vdisplay=240;h.safe_x=32;h.safe_y=24;update_safe_area(&h);
    strcpy(h.games[0].id,"phosphor-run");strcpy(h.games[0].name,"Phosphor Run");h.game_count=1;
    const struct chirky_game_api fake={.update=fake_update,.shutdown=fake_shutdown,.render=fake_pause_render};
    pause_render_host=&h;pause_renders=0;
    h.console.game_active=true;h.active_game=&h.games[0];h.runtime=(struct chirky_runtime){.game=&fake,.active=true};
    unsigned int saved_updates=game_updates;
    event(&h,1,EV_KEY,KEY_ESC,1);update_host(&h);
    assert(h.console.paused && h.active_game && current_screen(&h)==SCREEN_PAUSE);
    for(int i=0;i<600;i++)update_host(&h);
    assert(h.console.paused && game_updates==saved_updates);
    event(&h,1,EV_KEY,KEY_ESC,0);for(int i=0;i<3;i++)update_host(&h);
    draw_host(&h);
    assert(pause_renders==1 && game_updates==saved_updates);
    /* The frozen game remains visible outside the centered pause panel. */
    assert(framebuffer[h.safe_y+4][h.safe_x+4][0]==21);
    assert(framebuffer[h.safe_y+4][h.safe_x+4][1]==42);
    assert(framebuffer[h.safe_y+4][h.safe_x+4][2]==63);
    int panel_x=h.safe_x+(h.api.screen_width-232)/2;
    int panel_y=h.safe_y+(h.api.screen_height-132)/2;
    assert(!memcmp(framebuffer[panel_y][panel_x+8],(unsigned char[]){60,57,74},3));
    draw_host(&h);assert(pause_renders==2 && game_updates==saved_updates);
    char path[512];snprintf(path,sizeof(path),"%s/pause-menu.ppm",output_dir);write_preview(path);
    event(&h,1,EV_KEY,KEY_N,1);update_host(&h);assert(!h.console.paused && h.active_game);
    for(int i=0;i<30;i++)update_host(&h);
    assert(game_updates==saved_updates);
    event(&h,1,EV_KEY,KEY_N,0);for(int i=0;i<3;i++)update_host(&h);
    assert(game_updates==saved_updates+1);
    tap(&h,1,KEY_ESC);assert(h.console.paused);
    tap(&h,1,KEY_M);assert(!h.console.paused && h.active_game);
    tap(&h,1,KEY_ESC);tap(&h,1,KEY_DOWN);assert(h.console.paused && h.console.pause_option==1);
    tap(&h,1,KEY_N);assert(!h.active_game && !h.console.paused && current_screen(&h)==SCREEN_LAUNCHER);
    game_updates=saved_updates;
}

/* One line arriving on run/control.fifo. */
static void control(struct host *h,const char *line)
{
    int ends[2];assert(pipe(ends)==0);
    assert(write(ends[1],line,strlen(line))==(ssize_t)strlen(line));
    h->control_fd=ends[0];process_control(h);h->control_fd=-1;
    close(ends[0]);close(ends[1]);
}
static void check_settings_shortcuts(void)
{
    struct host h={0};h.mode.hdisplay=320;h.mode.vdisplay=240;h.safe_x=16;h.safe_y=12;
    ensure_launcher(&h); /* as every frame does: what this console can do */
    control(&h,"settings display\n");
    assert(current_screen(&h)==SCREEN_DISPLAY && h.console.settings_menu && h.console.ui_wait_release);
    h.safe_x=20;h.safe_offset_x=2;
    control(&h,"settings input\n");
    assert(current_screen(&h)==SCREEN_INPUT && h.safe_x==16 && h.safe_offset_x==0);
    assert(h.console.selected_option==0 && !h.console.setup.active);
    h.console.setup.active=true;
    control(&h,"settings display\n");
    assert(!h.console.setup.active && current_screen(&h)==SCREEN_DISPLAY && h.console.saved_display.x==16);
    /* A line the console does not know changes nothing, and the next one still works. */
    control(&h,"settings nowhere\n");
    assert(current_screen(&h)==SCREEN_DISPLAY && strstr(h.link.error,"Unknown command"));
    control(&h,"menu\n");
    assert(current_screen(&h)==SCREEN_LAUNCHER && !h.console.settings_menu);
}

static void check_launcher_menu(void)
{
    struct host h={0};default_bindings(h.bindings);default_keyboard_bindings(h.keyboard_bindings);
    h.inputs.count=2;h.inputs.devices[0].controller=true;h.inputs.devices[0].snes_adapter=true;h.inputs.devices[0].connection_id=3;
    h.game_count=3;
    strcpy(h.games[0].id,"diagnostic-fixture");strcpy(h.games[0].name,"Diagnostic fixture");h.games[0].diagnostic=true;
    strcpy(h.games[1].id,"rosey-chop");strcpy(h.games[1].name,"Rosey Chop");
    strcpy(h.games[2].id,"phosphor-run");strcpy(h.games[2].name,"Phosphor Run");
    qsort(h.games,h.game_count,sizeof(h.games[0]),compare_games);
    assert(launcher_game_count(&h)==2);
    assert(!strcmp(h.games[0].id,"phosphor-run") && !strcmp(h.games[1].id,"rosey-chop"));
    tap(&h,1,KEY_DOWN);assert(h.console.selected_game==1);
    tap(&h,1,KEY_DOWN);assert(h.console.selected_game==2);
    tap(&h,1,KEY_N);assert(current_screen(&h)==SCREEN_SETTINGS);
    tap(&h,1,KEY_DOWN);tap(&h,1,KEY_DOWN);assert(h.console.settings_option==2);
    const struct chirky_game_api fake={.update=fake_update,.shutdown=fake_shutdown};
    h.console.game_active=true;h.console.diagnostic=true;h.active_game=&h.games[2];h.runtime=(struct chirky_runtime){.game=&fake,.active=true};
    tap(&h,1,KEY_ESC);assert(current_screen(&h)==SCREEN_SETTINGS && h.console.settings_option==2);
    tap(&h,1,KEY_M);assert(current_screen(&h)==SCREEN_LAUNCHER && h.console.selected_game==2);
    tap(&h,1,KEY_N);assert(current_screen(&h)==SCREEN_SETTINGS);
    tap(&h,1,KEY_UP);assert(h.console.settings_option==0);
    for(int i=0;i<4;i++)tap(&h,1,KEY_DOWN);
    assert(h.console.settings_option==3);
    tap(&h,1,KEY_N);assert(current_screen(&h)==SCREEN_LAUNCHER);
    tap(&h,1,KEY_N);tap(&h,1,KEY_ESC);assert(current_screen(&h)==SCREEN_SETTINGS);
    tap(&h,1,KEY_N);assert(current_screen(&h)==SCREEN_INPUT);
    tap(&h,1,KEY_M);assert(current_screen(&h)==SCREEN_SETTINGS);
    tap(&h,1,KEY_M);assert(current_screen(&h)==SCREEN_LAUNCHER);
    tap(&h,1,KEY_DOWN);assert(h.console.selected_game==3);
    tap(&h,1,KEY_DOWN);assert(h.console.selected_game==3);
    for(int i=0;i<5;i++)tap(&h,1,KEY_UP);
    assert(h.console.selected_game==0);
}

static void check_transition_gates(void)
{
    struct host h={0};default_bindings(h.bindings);default_keyboard_bindings(h.keyboard_bindings);
    h.inputs.count=2;h.inputs.devices[0].controller=true;h.inputs.devices[0].snes_adapter=true;h.inputs.devices[0].connection_id=3;
    h.inputs.devices[0].abs_minimums[ABS_HAT0X]=-1;h.inputs.devices[0].abs_maximums[ABS_HAT0X]=1;
    event(&h,0,EV_KEY,BTN_EAST,1);update_host(&h);
    assert(h.console.settings_menu && !h.console.controller_settings && h.console.ui_wait_release);
    for(int i=0;i<30;i++){event(&h,0,EV_KEY,BTN_EAST,2);update_host(&h);}
    assert(!h.console.setup.active);
    /* A brief release followed by bounce, or a second input source, must
       not activate the first item on the new screen. */
    event(&h,0,EV_KEY,BTN_EAST,0);update_host(&h);
    event(&h,0,EV_KEY,BTN_EAST,1);event(&h,1,EV_KEY,KEY_N,1);update_host(&h);
    event(&h,0,EV_KEY,BTN_EAST,0);for(int i=0;i<4;i++)update_host(&h);
    assert(h.console.ui_wait_release && !h.console.setup.active);
    event(&h,1,EV_KEY,KEY_N,0);update_host(&h);assert(h.console.ui_wait_release);
    update_host(&h);assert(!h.console.ui_wait_release && !h.console.setup.active);
    event(&h,0,EV_KEY,BTN_EAST,2);update_host(&h);assert(!h.console.setup.active);
    event(&h,0,EV_KEY,BTN_EAST,1);update_host(&h);assert(h.console.controller_settings && !h.console.setup.active);
    event(&h,0,EV_KEY,BTN_EAST,0);for(int i=0;i<3;i++)update_host(&h);
    for(int i=0;i<3;i++)tap(&h,1,KEY_DOWN);
    event(&h,0,EV_KEY,BTN_EAST,1);update_host(&h);assert(h.console.controller_options);
    event(&h,0,EV_KEY,BTN_EAST,0);for(int i=0;i<3;i++)update_host(&h);
    h.console.controller_option=2;
    event(&h,0,EV_KEY,BTN_EAST,1);update_host(&h);assert(h.console.setup.active && h.console.setup.step==0);
    for(int i=0;i<5;i++)update_host(&h);
    assert(!h.console.setup.ready);
    event(&h,0,EV_KEY,BTN_EAST,0);for(int i=0;i<3;i++)update_host(&h);
    event(&h,0,EV_ABS,ABS_HAT0X,-1);update_host(&h);assert(h.console.setup.ready && h.console.setup.step==0);
    event(&h,0,EV_ABS,ABS_HAT0X,0);update_host(&h);assert(h.console.setup.step==1);
    event(&h,1,EV_KEY,KEY_F1,1);update_host(&h);assert(!h.console.setup.active && h.console.controller_settings);
    event(&h,1,EV_KEY,KEY_F1,0);for(int i=0;i<3;i++)update_host(&h);
    tap(&h,0,BTN_SOUTH);assert(!h.console.controller_options);
    event(&h,0,EV_KEY,BTN_SOUTH,1);update_host(&h);assert(!h.console.controller_settings);
    for(int i=0;i<4;i++)update_host(&h);
    assert(!h.console.controller_settings);
    /* The shared game filter suppresses both held and edge-triggered buttons. */
    struct chirky_input_gate gate={0};struct chirky_input in={0},out;
    chirky_gate_begin(&gate);in.buttons[CHIRKY_BUTTON_PRIMARY]=true;
    in.button_pressed[CHIRKY_BUTTON_SECONDARY]=true;
    chirky_gate_filter(&gate,&in,&out);
    assert(!out.buttons[CHIRKY_BUTTON_PRIMARY] && !out.button_pressed[CHIRKY_BUTTON_SECONDARY]);
    memset(&in,0,sizeof(in));chirky_gate_filter(&gate,&in,&out);assert(gate.blocked);
    chirky_gate_filter(&gate,&in,&out);assert(!gate.blocked);
    in.button_pressed[CHIRKY_BUTTON_PRIMARY]=true;chirky_gate_filter(&gate,&in,&out);assert(out.button_pressed[CHIRKY_BUTTON_PRIMARY]);
}

static void check_uninitialized_controller_axes(void)
{
    struct host h={0};default_bindings(h.bindings);default_keyboard_bindings(h.keyboard_bindings);
    h.inputs.count=2;h.inputs.devices[0].controller=true;h.inputs.devices[0].snes_adapter=true;h.inputs.devices[0].connection_id=3;
    struct input_device *pad=&h.inputs.devices[0];
    /* Digital USB controllers can advertise unused 0..255 sticks which stay
       at zero. They must not hold every menu's release gate forever. */
    pad->abs_maximums[ABS_X]=pad->abs_maximums[ABS_Y]=255;
    tap(&h,0,BTN_EAST);assert(current_screen(&h)==SCREEN_SETTINGS);
    assert(!h.console.ui_wait_release);
    tap(&h,0,BTN_EAST);assert(current_screen(&h)==SCREEN_INPUT);
    for(int i=0;i<3;i++)tap(&h,1,KEY_DOWN);
    tap(&h,0,BTN_EAST);assert(h.console.controller_options);
    h.console.controller_option=2;tap(&h,0,BTN_EAST);
    assert(current_screen(&h)==SCREEN_SETUP && !h.console.setup.wait_release);
    event(&h,0,EV_ABS,ABS_X,0);update_host(&h);assert(h.console.setup.step==0);
    /* Once a real stick has centred, capture and release tracking work. */
    event(&h,0,EV_ABS,ABS_X,127);update_host(&h);
    event(&h,0,EV_ABS,ABS_X,0);update_host(&h);
    assert(h.console.setup.candidate.kind==BINDING_ABS && h.console.setup.candidate.code==ABS_X);
    assert(!buttons_released(&h.inputs,false,0));
    event(&h,0,EV_ABS,ABS_X,127);update_host(&h);assert(h.console.setup.step==1);
    /* An explicitly mapped, initially deflected stick still drives gameplay. */
    h.bindings[CHIRKY_BUTTON_LEFT]=(struct controller_binding){BINDING_ABS,ABS_Y,-1};
    assert(button_down(&h,CHIRKY_BUTTON_LEFT));
}

static void check_frame_timing(struct host *host,const char *output_dir)
{
    struct frame_timing t={0};t.pending_work_us=2100;
    frame_timing_present(&t,100,1000000);assert(t.count==0);
    frame_timing_present(&t,101,1016667);assert(t.count==1 && !t.missed_total);
    assert(t.history[0].work_us==2100 && t.history[0].interval_us==16667);
    t.pending_work_us=22000;frame_timing_present(&t,103,1050000);
    assert(t.missed_total==1 && t.history[1].missed==1 && t.history[1].interval_us==33333);
    /* Delayed callback execution alone is not a miss; only display sequence gaps count. */
    t.pending_work_us=1000;frame_timing_present(&t,104,1066667);assert(t.missed_total==1);
    frame_timing_present(&t,104,1066667);assert(t.count==3);
    t.sequence=UINT32_MAX;t.stamp_us=2000000;
    frame_timing_present(&t,0,2016667);assert(t.count==4 && t.missed_total==1);
    for(int i=0;i<120;i++)frame_timing_present(&t,(uint32_t)i+1,2016667+(uint64_t)(i+1)*16667);
    assert(t.count==FRAME_HISTORY && t.head<FRAME_HISTORY);
    /* Restarted DRM counters rebase rather than creating billions of misses. */
    frame_timing_present(&t,1,5000000);assert(t.missed_total==1);
    host->timing=t;host->mode.vrefresh=60;assert(frame_budget_us(host)==16666);
    host->timing.pending_work_us=23000;
    frame_timing_present(&host->timing,3,5033333);
    draw_launcher(host);draw_frame_timing(host);
    char output[512];snprintf(output,sizeof(output),"%s/frame-timing.ppm",output_dir);write_preview(output);
    profile_reset(&host->profile,true,0);
    uint64_t now=monotonic_us();
    for(unsigned i=0;i<PROFILE_HISTORY;i++) {
        profile_push(&host->profile,now-20000,now-1000,2000+i*10);
        struct profile_frame *f=&host->profile.frames[i];f->resolved=f->valid=true;f->gpu=500+i*2;
    }
    host->profile.flash_until=now+1000000;
    draw_launcher(host);draw_frame_timing(host);
    snprintf(output,sizeof(output),"%s/frame-timing-gpu.ppm",output_dir);write_preview(output);
    profile_reset(&host->profile,false,0);
    /* Batched geometry retains clipping, native pixel positions and painter order. */
    struct rect_vertex vertices[18];
    host->renderer=(struct rect_renderer){.program=1,.vertices=vertices,.width=320,.height=240};
    fill_rect(host,-3,-4,8,9,255,40,80);fill_rect(host,1,1,2,2,10,200,30);
    assert(host->renderer.count==12 && host->renderer.rectangles==2);
    assert(vertices[0].x==2.f*host->safe_x/320-1.f);
    assert(vertices[0].y==2.f*host->safe_y/240-1.f);
    assert(vertices[2].x==2.f*(host->safe_x+5)/320-1.f);
    assert(vertices[2].y==2.f*(host->safe_y+5)/240-1.f);
    assert(vertices[0].r==255 && vertices[6].g==200 && vertices[6].a==255);
    memset(&host->renderer,0,sizeof(host->renderer));
}

static void check_migration(void)
{
    assert(rename(HOST_CONFIG_PATH,"config/before-migration.conf")==0);
    FILE *f=fopen(HOST_CONFIG_PATH,"w");assert(f);
    fputs("input_version=2\nbind_jump=key:307\nbind_dash=key:305\nbind_confirm=key:313\nbind_menu=key:312\nkey_jump=key:19\nkey_confirm=key:28\n",f);fclose(f);
    struct host migrated={0};load_host_config(&migrated);
    assert(migrated.bindings[CHIRKY_BUTTON_SECONDARY].code==BTN_NORTH);
    assert(migrated.bindings[CHIRKY_BUTTON_PRIMARY].code==BTN_EAST);
    assert(migrated.bindings[CHIRKY_BUTTON_SECONDARY].code==BTN_NORTH);
    assert(migrated.keyboard_bindings[CHIRKY_BUTTON_SECONDARY].code==KEY_R);
    assert(migrated.keyboard_bindings[CHIRKY_BUTTON_START].code==KEY_ENTER);
    assert(save_bindings(&migrated));
    char saved[4096]={0};f=fopen(HOST_CONFIG_PATH,"r");assert(f);assert(fread(saved,1,sizeof(saved)-1,f)>0);fclose(f);
    assert(strstr(saved,"input_version=5") && strstr(saved,"bind_secondary=key:307") && !strstr(saved,"bind_a="));
    assert(!strstr(saved,"bind_jump=") && !strstr(saved,"bind_confirm=") && !strstr(saved,"key_confirm="));
    struct host reloaded={0};load_host_config(&reloaded);
    assert(reloaded.bindings[CHIRKY_BUTTON_SECONDARY].code==BTN_NORTH);
    f=fopen(HOST_CONFIG_PATH,"w");assert(f);
    fputs("input_version=2\nbind_y=key:304\nbind_jump=key:307\nkey_y=key:44\nkey_jump=key:19\n",f);fclose(f);
    load_host_config(&migrated);
    assert(migrated.bindings[CHIRKY_BUTTON_SECONDARY].code==BTN_SOUTH);
    assert(migrated.keyboard_bindings[CHIRKY_BUTTON_SECONDARY].code==KEY_Z);
    f=fopen(HOST_CONFIG_PATH,"w");assert(f);
    fputs("input_version=3\nbind_b=key:310\nbind_y=key:311\nbind_select=key:312\nkey_b=key:44\nkey_y=key:45\nkey_select=key:1\nbind_a=key:307\n",f);fclose(f);
    load_host_config(&migrated);
    assert(migrated.bindings[CHIRKY_BUTTON_PRIMARY].code==310);
    assert(migrated.bindings[CHIRKY_BUTTON_SECONDARY].code==311);
    assert(migrated.bindings[CHIRKY_BUTTON_MENU].code==312);
    assert(migrated.keyboard_bindings[CHIRKY_BUTTON_PRIMARY].code==KEY_Z);
    assert(migrated.keyboard_bindings[CHIRKY_BUTTON_SECONDARY].code==KEY_X);
    assert(save_bindings(&migrated));
    load_host_config(&reloaded);
    assert(reloaded.bindings[CHIRKY_BUTTON_PRIMARY].code==310);
    f=fopen(HOST_CONFIG_PATH,"w");assert(f);
    fputs("input_version=3\nkey_primary=key:19\nkey_b=key:44\nbind_b=key:304\n",f);fclose(f);
    load_host_config(&migrated);
    assert(migrated.keyboard_bindings[CHIRKY_BUTTON_PRIMARY].code==KEY_R);
    assert(migrated.bindings[CHIRKY_BUTTON_PRIMARY].code==BTN_SOUTH);
    assert(migrated.bindings[CHIRKY_BUTTON_SECONDARY].kind==BINDING_NONE);
    f=fopen(HOST_CONFIG_PATH,"w");assert(f);
    fputs("input_version=4\nkey_left=key:105\nkey_right=key:106\nkey_up=key:103\nkey_down=key:108\nkey_primary=key:45\nkey_secondary=key:44\nkey_start=key:28\nkey_menu=key:1\n",f);fclose(f);
    load_host_config(&migrated);
    assert(migrated.keyboard_bindings[CHIRKY_BUTTON_PRIMARY].code==KEY_N);
    assert(migrated.keyboard_bindings[CHIRKY_BUTTON_SECONDARY].code==KEY_M);
    assert(migrated.keyboard2_bindings[CHIRKY_BUTTON_PRIMARY].code==KEY_F);
    assert(remove(HOST_CONFIG_PATH)==0);
    assert(rename("config/before-migration.conf",HOST_CONFIG_PATH)==0);
}

static void check_live_inputs(struct host *host,const char *output_dir)
{
    assert(CHIRKY_BUTTON_COUNT==8);
    host->console.controller_settings=true;host->console.selected_option=0;
    tap(host,1,KEY_N);assert(host->console.input_test);
    /* Every keyboard key addresses one Chirky button, independent of UI behavior. */
    for(int i=0;i<CHIRKY_BUTTON_COUNT;i++) {
        unsigned int key=host->keyboard_bindings[i].code;
        event(host,1,EV_KEY,key,1);update_controller_buttons(host);assert(host->inputs.state.buttons[i]);
        event(host,1,EV_KEY,key,0);update_controller_buttons(host);assert(!host->inputs.state.buttons[i]);
    }
    update_host(host);
    char name[96];host->last_keyboard=true;
    button_label(host,CHIRKY_BUTTON_SECONDARY,name,sizeof(name));assert(!strcmp(name,"R"));
    host->last_keyboard=false;
    button_label(host,CHIRKY_BUTTON_SECONDARY,name,sizeof(name));assert(!strcmp(name,"Y"));
    button_label(host,CHIRKY_BUTTON_PRIMARY,name,sizeof(name));assert(!strcmp(name,"START"));
    /* Labels follow the physical binding, not the action or evdev BTN name. */
    const char *snes[]={"Y","B","X","A","L","R"};
    for(unsigned i=0;i<6;i++) {
        struct controller_binding binding={BINDING_KEY,304+i,0};
        controller_binding_label(&binding,CONTROLLER_SNES,name,sizeof(name));assert(!strcmp(name,snes[i]));
        controller_binding_label(&binding,CONTROLLER_GENERIC,name,sizeof(name));assert(strstr(name,"BTN "));
    }
    controller_binding_label(&(struct controller_binding){BINDING_ABS,ABS_HAT0Y,-1},CONTROLLER_SNES,name,sizeof(name));
    assert(!strcmp(name,CHIRKY_ARROW_UP));
    const char *directions[]={CHIRKY_ARROW_UP,CHIRKY_ARROW_DOWN,CHIRKY_ARROW_LEFT,CHIRKY_ARROW_RIGHT};
    for(unsigned i=0;i<4;i++) {
        struct controller_binding binding={BINDING_KEY,BTN_TRIGGER_HAPPY1+i,0};
        controller_binding_label(&binding,CONTROLLER_SNES,name,sizeof(name));assert(!strcmp(name,directions[i]));
        controller_binding_label(&binding,CONTROLLER_GENERIC,name,sizeof(name));assert(strstr(name,"BTN "));
    }
    keyboard_name(&(struct controller_binding){BINDING_KEY,KEY_LEFT,0},name,sizeof(name));assert(!strcmp(name,CHIRKY_ARROW_LEFT));
    keyboard_name(&(struct controller_binding){BINDING_KEY,KEY_W,0},name,sizeof(name));assert(!strcmp(name,"W"));
    controller_binding_label(&(struct controller_binding){BINDING_ABS,ABS_RX,1},CONTROLLER_GENERIC,name,sizeof(name));
    assert(!strcmp(name,"AX3 POS"));
    button_label(host,CHIRKY_BUTTON_COUNT,name,sizeof(name));assert(!strcmp(name,"UNBOUND"));
    char tiny[2]={'?','?'};button_label(host,CHIRKY_BUTTON_PRIMARY,tiny,sizeof(tiny));assert(tiny[1]==0);
    button_label(host,CHIRKY_BUTTON_PRIMARY,NULL,0);
    event(host,0,EV_KEY,BTN_SOUTH,1);event(host,1,EV_KEY,KEY_R,1);
    event(host,0,EV_KEY,BTN_MODE,1);event(host,1,EV_KEY,KEY_T,1);
    event(host,0,EV_ABS,ABS_HAT0X,-1);update_host(host);
    assert(host->console.input_test && host->inputs.state.buttons[CHIRKY_BUTTON_SECONDARY]);
    draw_controller_settings(host);
    char output[512];snprintf(output,sizeof(output),"%s/input-test.ppm",output_dir);write_preview(output);
    /* Each connected source has its own coloured row, including both keyboard layouts. */
    assert(host->inputs.state.device_count==3);
    for(unsigned row=0;row<3;row++) {
        struct launcher_colour colour=console_device_colour(row);
        int y=host->safe_y+host->api.screen_height-49-(int)row*24,x=host->safe_x+4;
        assert(framebuffer[y][x][0]==colour.r && framebuffer[y][x][1]==colour.g && framebuffer[y][x][2]==colour.b);
    }
    event(host,1,EV_KEY,KEY_R,0);update_host(host);draw_controller_settings(host);
    assert(host->inputs.state.buttons[CHIRKY_BUTTON_SECONDARY]);
    assert(!host->inputs.state.devices[0].buttons[CHIRKY_BUTTON_SECONDARY]);
    assert(host->inputs.state.devices[2].buttons[CHIRKY_BUTTON_SECONDARY]);
    event(host,0,EV_KEY,BTN_SOUTH,0);event(host,0,EV_KEY,BTN_MODE,0);event(host,1,EV_KEY,KEY_T,0);
    event(host,0,EV_ABS,ABS_HAT0X,0);update_host(host);
    tap(host,0,BTN_TR2);tap(host,0,BTN_TL2);assert(host->console.input_test);
    event(host,1,EV_KEY,KEY_R,1);for(int i=0;i<65;i++) update_host(host);assert(host->console.input_test);
    event(host,1,EV_KEY,KEY_R,0);update_host(host);
    event(host,1,EV_KEY,KEY_ESC,1);for(int i=0;i<59;i++) update_host(host);assert(host->console.input_test);
    update_host(host);assert(!host->console.input_test && host->console.controller_settings);
    event(host,1,EV_KEY,KEY_ESC,0);for(int i=0;i<3;i++)update_host(host);
}

static void check_separate_devices(void)
{
    struct host h={0};default_bindings(h.bindings);default_keyboard_bindings(h.keyboard_bindings);
    default_player_keyboard_bindings(h.keyboard2_bindings,1);
    h.controller_labels=CONTROLLER_SNES;
    h.inputs.count=3;
    for(int i=0;i<2;i++) {
        h.inputs.devices[i].controller=true;h.inputs.devices[i].snes_adapter=true;h.inputs.devices[i].connection_id=3+i;
    }
    event(&h,0,EV_KEY,BTN_EAST,1);update_controller_buttons(&h);update_device_inputs(&h);
    assert(h.inputs.state.buttons[CHIRKY_BUTTON_PRIMARY]);
    assert(h.inputs.state.device_count==4 && h.inputs.state.devices[2].id==3 && h.inputs.state.devices[3].id==4);
    assert(h.inputs.state.devices[2].button_pressed[CHIRKY_BUTTON_PRIMARY]);
    assert(!h.inputs.state.devices[3].buttons[CHIRKY_BUTTON_PRIMARY]);
    event(&h,1,EV_KEY,BTN_EAST,1);event(&h,1,EV_KEY,BTN_EAST,0);
    update_controller_buttons(&h);update_device_inputs(&h);
    assert(!h.inputs.state.button_pressed[CHIRKY_BUTTON_PRIMARY]); /* Combined input remains held. */
    assert(h.inputs.state.devices[3].button_pressed[CHIRKY_BUTTON_PRIMARY]); /* Independent short tap. */
    assert(!h.inputs.state.devices[3].buttons[CHIRKY_BUTTON_PRIMARY]);
    assert(!strcmp(h.inputs.state.devices[2].labels[CHIRKY_BUTTON_PRIMARY],"B"));
    event(&h,2,EV_KEY,KEY_N,1);event(&h,2,EV_KEY,KEY_F,1);
    update_device_inputs(&h);
    assert(h.inputs.state.devices[0].buttons[CHIRKY_BUTTON_PRIMARY]);
    assert(h.inputs.state.devices[1].buttons[CHIRKY_BUTTON_PRIMARY]);
    event(&h,2,EV_KEY,KEY_N,0);event(&h,2,EV_KEY,KEY_F,0);
    event(&h,2,EV_KEY,KEY_ENTER,1);event(&h,2,EV_KEY,KEY_ENTER,0);
    update_controller_buttons(&h);update_device_inputs(&h);
    assert(h.inputs.state.button_pressed[CHIRKY_BUTTON_START]);
    for(int p=0;p<2;p++)assert(h.inputs.state.devices[p].button_pressed[CHIRKY_BUTTON_START]);
    event(&h,2,EV_KEY,KEY_X,1);update_controller_buttons(&h);update_device_inputs(&h);
    for(int p=0;p<2;p++)assert(!h.inputs.state.devices[p].buttons[CHIRKY_BUTTON_PRIMARY]);
    event(&h,2,EV_KEY,KEY_X,0);
    struct controller_binding conflict[CHIRKY_BUTTON_COUNT];memcpy(conflict,h.keyboard_bindings,sizeof(conflict));
    conflict[CHIRKY_BUTTON_PRIMARY]=h.keyboard2_bindings[CHIRKY_BUTTON_PRIMARY];
    assert(save_keyboard_service(&h,1,conflict)==MAPPING_CONFLICT);
    assert(!player_maps_conflict(h.keyboard_bindings,h.keyboard2_bindings));
    for(unsigned profile=1;profile<=2;profile++) {
        const struct controller_binding *own=profile==2?h.keyboard2_bindings:h.keyboard_bindings;
        const struct controller_binding *other=profile==2?h.keyboard_bindings:h.keyboard2_bindings;
        for(int action=0;action<CHIRKY_BUTTON_COUNT;action++) {
            assert(!keyboard_conflict_service(&h,profile,action,own[action]));
            assert(keyboard_conflict_service(&h,profile,action,other[action])==(action<CHIRKY_BUTTON_START));
        }
        assert(keyboard_conflict_service(&h,profile,CHIRKY_BUTTON_MENU,other[CHIRKY_BUTTON_PRIMARY]));
        assert(keyboard_conflict_service(&h,profile,CHIRKY_BUTTON_MENU,other[CHIRKY_BUTTON_START]));
    }
    h.keyboard_bindings[CHIRKY_BUTTON_PRIMARY]=(struct controller_binding){BINDING_KEY,KEY_Q,0};
    event(&h,2,EV_KEY,KEY_Q,1);update_device_inputs(&h);
    assert(h.inputs.state.devices[0].id==1 && h.inputs.state.devices[0].buttons[CHIRKY_BUTTON_PRIMARY]);
    assert(!strcmp(h.inputs.state.devices[0].labels[CHIRKY_BUTTON_PRIMARY],"Q"));
    h.inputs.devices[0].fd=-1;disconnect_input(&h.inputs.devices[0]);
    update_controller_buttons(&h);update_device_inputs(&h);
    assert(h.inputs.state.device_count==3 && h.inputs.state.devices[2].id==4);
    h.inputs.devices[0]=(struct input_device){.fd=0,.controller=true,.connection_id=5};
    update_device_inputs(&h);assert(h.inputs.state.devices[2].id==5);
}

static void check_controller_profiles(void)
{
    struct host h={0};default_bindings(h.bindings);h.controller_labels=CONTROLLER_SNES;
    h.inputs.count=3;
    const struct input_id usb={.bustype=BUS_USB,.vendor=0x10c4,.product=0x82c0,.version=0x111};
    for(int i=0;i<3;i++) {
        struct input_device *d=&h.inputs.devices[i];d->controller=true;d->connection_id=3+i;
        snprintf(d->name,sizeof(d->name),"%s",i==2?"Other joystick":"GP2040");
        controller_model(d->model,sizeof(d->model),&usb,d->name);
    }
    assert(device_label_profile(&h,&h.inputs.devices[0])==CONTROLLER_SNES);
    assert(device_bindings(&h,&h.inputs.devices[0])[CHIRKY_BUTTON_PRIMARY].code==BTN_EAST);
    assert(!device_mask(&h,&h.inputs.devices[0]));
    assert(save_controller_service(&h,3,CONTROLLER_SNES,NULL)==MAPPING_SAVED);
    assert(device_bindings(&h,&h.inputs.devices[1])[CHIRKY_BUTTON_PRIMARY].code==BTN_EAST);
    assert(device_bindings(&h,&h.inputs.devices[2])[CHIRKY_BUTTON_PRIMARY].code==BTN_EAST);
    event(&h,0,EV_KEY,BTN_EAST,1);update_device_inputs(&h);
    assert(h.inputs.state.devices[0].buttons[CHIRKY_BUTTON_PRIMARY]);
    assert(!h.inputs.state.devices[1].buttons[CHIRKY_BUTTON_PRIMARY]);
    assert(!strcmp(h.inputs.state.devices[0].labels[CHIRKY_BUTTON_PRIMARY],"B"));
    struct controller_binding map[CHIRKY_BUTTON_COUNT];default_bindings(map);
    map[CHIRKY_BUTTON_PRIMARY].code=BTN_NORTH;
    assert(save_controller_service(&h,5,CONTROLLER_GENERIC,map)==MAPPING_SAVED);
    assert(device_bindings(&h,&h.inputs.devices[0])[CHIRKY_BUTTON_PRIMARY].code==BTN_EAST);
    assert(device_bindings(&h,&h.inputs.devices[2])[CHIRKY_BUTTON_PRIMARY].code==BTN_NORTH);
    assert(mkdir(CONTROLLER_PROFILES_PATH ".tmp",0700)==0);
    assert(save_controller_service(&h,3,CONTROLLER_GENERIC,map)==MAPPING_FAILED);
    assert(device_label_profile(&h,&h.inputs.devices[0])==CONTROLLER_SNES);
    assert(rmdir(CONTROLLER_PROFILES_PATH ".tmp")==0);
    h.inputs.devices[0].fd=-1;
    assert(save_controller_service(&h,3,CONTROLLER_SNES,NULL)==MAPPING_FAILED);
    h.inputs.devices[0].fd=0;h.inputs.devices[0].connection_id=6;
    controller_profiles_load(&h.controller_profiles);
    assert(h.controller_profiles.count==2 && device_label_profile(&h,&h.inputs.devices[0])==CONTROLLER_SNES);
    assert(device_bindings(&h,&h.inputs.devices[2])[CHIRKY_BUTTON_PRIMARY].code==BTN_NORTH);
    setup_begin(&h.console.setup,false);h.console.setup.controller_id=6;h.console.setup.wait_release=false;
    event(&h,1,EV_KEY,BTN_SOUTH,1);assert(!h.console.setup.ready);
    assert(buttons_released(&h.inputs,false,6)==false); /* selected pad is still held */
    event(&h,0,EV_KEY,BTN_EAST,0);assert(buttons_released(&h.inputs,false,6));
    assert(controller_buttons_down(&h.inputs,6)==0);
    event(&h,0,EV_KEY,BTN_SOUTH,1);assert(h.console.setup.ready);
    FILE *file=fopen(CONTROLLER_PROFILES_PATH,"a");assert(file);
    fputs("bad data\n1 broken 9\n",file);fclose(file);
    controller_profiles_load(&h.controller_profiles);assert(h.controller_profiles.count==2);
    assert(unlink(CONTROLLER_PROFILES_PATH)==0);
}

/* Presentation, run through the real frame loop against a scripted display:
   a GBM surface with the four buffers Mesa's has, DRM framebuffers and page
   flips whose completion arrives on a pipe. Every call the host makes is
   appended to display_log with the buffer it concerns, so a frame reads as
   one line. */
#include "frame_fixture.h"
#include <stdarg.h>
#define SURFACE_BUFFERS 4
struct gbm_bo { bool locked;void *data;void (*destroy)(struct gbm_bo *,void *); };
static struct gbm_bo surface_bos[SURFACE_BUFFERS];
static unsigned surface_cursor;
static char display_log[256];
static int flip_pipe[2];
static void *flip_context;
static unsigned flip_sequence;
static bool flip_fails;
static void display_event(const char *format,...)
{
    size_t used=strlen(display_log);va_list arguments;va_start(arguments,format);
    vsnprintf(display_log+used,sizeof(display_log)-used,format,arguments);va_end(arguments);
}
static unsigned buffer_of(const struct gbm_bo *bo) { return (unsigned)(bo-surface_bos); }
EGLBoolean eglSwapBuffers(EGLDisplay display,EGLSurface surface)
{ (void)display;(void)surface;display_event("swap ");return 1; }
/* A surface hands out the buffer just drawn, which must be one nothing holds:
   a host that needed a fifth buffer stops here. */
struct gbm_bo *gbm_surface_lock_front_buffer(struct gbm_surface *surface)
{
    (void)surface;
    struct gbm_bo *bo=&surface_bos[surface_cursor++%SURFACE_BUFFERS];
    assert(!bo->locked);bo->locked=true;display_event("lock:%u ",buffer_of(bo));return bo;
}
void gbm_surface_release_buffer(struct gbm_surface *surface,struct gbm_bo *bo)
{ (void)surface;assert(bo && bo->locked);bo->locked=false;display_event("release:%u ",buffer_of(bo)); }
uint32_t gbm_bo_get_width(struct gbm_bo *bo) { (void)bo;return 320; }
uint32_t gbm_bo_get_height(struct gbm_bo *bo) { (void)bo;return 240; }
uint32_t gbm_bo_get_stride(struct gbm_bo *bo) { (void)bo;return 1280; }
union gbm_bo_handle gbm_bo_get_handle(struct gbm_bo *bo) { return (union gbm_bo_handle){.u32=buffer_of(bo)+1}; }
void *gbm_bo_get_user_data(struct gbm_bo *bo) { return bo->data; }
void gbm_bo_set_user_data(struct gbm_bo *bo,void *data,void (*destroy)(struct gbm_bo *,void *))
{ bo->data=data;bo->destroy=destroy; }
/* A framebuffer's id says which buffer it shows. */
int drmModeAddFB2(int fd,uint32_t width,uint32_t height,uint32_t format,const uint32_t handles[4],
                  const uint32_t pitches[4],const uint32_t offsets[4],uint32_t *id,uint32_t flags)
{
    (void)fd;(void)offsets;
    assert(width==320 && height==240 && format==DRM_FORMAT_XRGB8888 && pitches[0]==1280 && !flags);
    *id=100+handles[0]-1;return 0;
}
int drmModeRmFB(int fd,uint32_t id) { (void)fd;assert(id>=100);return 0; }
/* A change of the television's timing: the mode it asked for. */
static drmModeModeInfo crtc_mode;static unsigned crtc_sets;
int drmModeSetCrtc(int fd,uint32_t crtc,uint32_t fb,uint32_t x,uint32_t y,uint32_t *connectors,int count,drmModeModeInfo *mode)
{
    (void)fd;(void)connectors;
    assert(crtc==7 && fb>=100 && fb<100+SURFACE_BUFFERS && !x && !y && count==1);
    crtc_mode=*mode;crtc_sets++;return 0;
}
int drmModePageFlip(int fd,uint32_t crtc,uint32_t fb,uint32_t flags,void *context)
{
    (void)fd;assert(crtc==7 && flags==DRM_MODE_PAGE_FLIP_EVENT && fb>=100 && fb<100+SURFACE_BUFFERS);
    if(flip_fails){errno=EBUSY;return -1;}
    display_event("flip:%u ",fb-100);flip_context=context;
    assert(write(flip_pipe[1],"",1)==1);return 0;
}
int drmHandleEvent(int fd,drmEventContext *context)
{
    char byte;assert(read(fd,&byte,1)==1);display_event("shown ");flip_sequence++;
    context->page_flip_handler(fd,flip_sequence,flip_sequence/60,flip_sequence%60*16667,flip_context);
    return 0;
}

/* One host frame; the display must have seen exactly this. */
static void frame(struct host *h,const char *format,...)
{
    char expected[sizeof(display_log)];va_list arguments;va_start(arguments,format);
    vsnprintf(expected,sizeof(expected),format,arguments);va_end(arguments);
    display_log[0]=0;
    assert(next_frame(h));
    if(strcmp(display_log,expected)){fprintf(stderr,"expected \"%s\", display saw \"%s\"\n",expected,display_log);abort();}
}
/* The frame every game but a GPU game gets, and the console's own screens:
   draw, ask for the flip, wait for its refresh, give the old picture back. */
static void ordinary_frame(struct host *h)
{
    unsigned old=buffer_of(h->front_bo),drawn=surface_cursor%SURFACE_BUFFERS;
    frame(h,"swap lock:%u flip:%u shown release:%u ",drawn,drawn,old);
    assert(!h->flip_pending && !h->ahead_bo && !h->kept_bo && buffer_of(h->front_bo)==drawn);
}
static unsigned buffers_held(void)
{
    unsigned held=0;for(int i=0;i<SURFACE_BUFFERS;i++)held+=surface_bos[i].locked;
    return held;
}

static struct frame_fixture *launch_fixture(struct host *h,const char *build_dir,bool gpu)
{
    struct game_record *game=&h->games[0];
    game->gpu=gpu;
    snprintf(game->module_path,sizeof(game->module_path),"%s/tests/frame-module.so",build_dir);
    unsetenv(FRAME_FIXTURE_ENDED);
    assert(activate_game(h,game) && h->active_game==game && current_screen(h)==SCREEN_GAME);
    struct frame_fixture *fixture=dlsym(h->game_library,"frame_fixture");
    assert(fixture && fixture->inits==1);
    return fixture;
}
static void leave_game(struct host *h)
{
    chirky_console_home(&h->console,false);
    assert(!h->active_game && !h->game_library);
    /* Unloading ran the module's own exit handlers: what frees a C++ game's
       static objects. */
    assert(getenv(FRAME_FIXTURE_ENDED));
}

static void check_presentation(const char *build_dir)
{
    int idle[2];assert(pipe(flip_pipe)==0 && pipe(idle)==0);
    static struct host h;
    default_bindings(h.bindings);default_keyboard_bindings(h.keyboard_bindings);
    h.inputs.count=2;h.inputs.devices[0].controller=true;h.inputs.devices[0].snes_adapter=true;
    h.inputs.devices[0].connection_id=3;h.inputs.devices[0].fd=h.inputs.devices[1].fd=idle[0];
    h.mode.hdisplay=320;h.mode.vdisplay=240;h.mode.vrefresh=60;
    h.safe_x=11;h.safe_y=9;h.safe_offset_x=10;h.safe_offset_y=-3;update_safe_area(&h);
    h.api.abi_version=CHIRKY_ABI_VERSION;h.api.context=&h;h.api.fill_rect=fill_rect;
    h.drm_fd=flip_pipe[0];h.control_fd=-1;h.crtc_id=7;h.running=true;
    h.gbm=(struct gbm_device *)&h;h.gbm_surface=(struct gbm_surface *)&h;
    h.front_bo=gbm_surface_lock_front_buffer(h.gbm_surface);
    strcpy(h.games[0].id,"fixture");strcpy(h.games[0].name,"Fixture");
    strcpy(h.games[0].config_path,"fixture.conf");h.game_count=1;

    /* The console's own screens, and a game that draws with the host's
       calls: one buffer on screen, one being drawn. */
    for(int i=0;i<5;i++)ordinary_frame(&h);
    struct frame_fixture *f=launch_fixture(&h,build_dir,false);
    for(unsigned i=1;i<=6;i++){ordinary_frame(&h);assert(f->renders==i && buffers_held()==1);}
    assert(f->updates);
    leave_game(&h);ordinary_frame(&h);

    /* The television's timing changes between flips, on the buffer that is
       on screen: the picture keeps its size and its line length, and only
       the sync pulse moves. */
    h.tv_base=h.mode;h.tv_base.hsync_start=336;h.tv_base.hsync_end=368;h.tv_base.htotal=407;
    h.tv_supported=true;h.tv=1;ordinary_frame(&h);
    assert(crtc_sets==1 && h.tv_active==1 && crtc_mode.hdisplay==320 && crtc_mode.htotal==407);
    assert(crtc_mode.hsync_start==335 && crtc_mode.hsync_end==368 && h.mode.hsync_start==335);
    ordinary_frame(&h);assert(crtc_sets==1);
    h.tv=0;ordinary_frame(&h);
    assert(crtc_sets==2 && h.tv_active==0 && crtc_mode.hsync_start==336 && crtc_mode.hsync_end==368);

    /* A GPU game is presented two frames ahead. Its first frame is flipped
       without waiting and its second is kept; from the third, each frame is
       drawn, then the refresh that shows the frame from two draws before is
       waited for, then the kept frame is flipped and this one kept. Frames
       reach the screen in the order they were drawn, and the four buffers
       are all in use: on screen, waiting, kept and being drawn. */
    f=launch_fixture(&h,build_dir,true);
    unsigned shown=buffer_of(h.front_bo),first=surface_cursor%SURFACE_BUFFERS;
    unsigned second=(first+1)%SURFACE_BUFFERS;
    frame(&h,"swap lock:%u flip:%u ",first,first);
    assert(h.flip_pending && buffer_of(h.ahead_bo)==first && !h.kept_bo && buffer_of(h.front_bo)==shown);
    frame(&h,"swap lock:%u ",second);
    assert(h.flip_pending && buffer_of(h.ahead_bo)==first && buffer_of(h.kept_bo)==second && f->renders==2);
    for(unsigned i=3;i<=12;i++) {
        unsigned front=buffer_of(h.front_bo),waiting=buffer_of(h.ahead_bo),kept=buffer_of(h.kept_bo);
        unsigned drawn=surface_cursor%SURFACE_BUFFERS;
        frame(&h,"swap lock:%u shown release:%u flip:%u ",drawn,front,kept);
        assert(h.flip_pending && buffer_of(h.front_bo)==waiting && buffer_of(h.ahead_bo)==kept);
        assert(buffer_of(h.kept_bo)==drawn && f->renders==i && buffers_held()==3);
    }
    assert(f->updates);
    /* Leaving: the waiting frame is shown, the kept one is not, and the
       console's frame follows in the ordinary way. */
    {
        unsigned front=buffer_of(h.front_bo),waiting=buffer_of(h.ahead_bo),kept=buffer_of(h.kept_bo);
        unsigned drawn=surface_cursor%SURFACE_BUFFERS;
        leave_game(&h);
        frame(&h,"shown release:%u release:%u swap lock:%u flip:%u shown release:%u ",front,kept,drawn,drawn,waiting);
        assert(!h.flip_pending && !h.ahead_bo && !h.kept_bo && buffer_of(h.front_bo)==drawn && buffers_held()==1);
    }
    for(int i=0;i<5;i++)ordinary_frame(&h);

    /* Leaving after one frame, with a frame waiting and nothing kept. */
    f=launch_fixture(&h,build_dir,true);
    {
        unsigned front=buffer_of(h.front_bo),waiting=surface_cursor%SURFACE_BUFFERS;
        frame(&h,"swap lock:%u flip:%u ",waiting,waiting);
        unsigned drawn=surface_cursor%SURFACE_BUFFERS;
        leave_game(&h);
        frame(&h,"shown release:%u swap lock:%u flip:%u shown release:%u ",front,drawn,drawn,waiting);
        assert(!h.flip_pending && !h.ahead_bo && !h.kept_bo && buffers_held()==1);
    }
    /* An ordinary game straight after a GPU game is not presented ahead. */
    f=launch_fixture(&h,build_dir,true);
    for(int i=0;i<4;i++)assert(next_frame(&h));
    leave_game(&h);
    f=launch_fixture(&h,build_dir,false);
    assert(next_frame(&h) && !h.flip_pending && !h.ahead_bo && !h.kept_bo && buffers_held()==1);
    for(int i=0;i<5;i++)ordinary_frame(&h);
    leave_game(&h);ordinary_frame(&h);

    /* A flip the display refuses stops the host and holds no buffer. */
    flip_fails=true;display_log[0]=0;
    assert(!next_frame(&h) && !h.flip_pending && buffers_held()==1 && h.front_bo->locked);
    flip_fails=false;
    for(int i=0;i<SURFACE_BUFFERS;i++)free(surface_bos[i].data);
    close(flip_pipe[0]);close(flip_pipe[1]);close(idle[0]);close(idle[1]);
}

int main(int argc,char **argv)
{
    check_separate_devices();
    assert(argc==2);
    struct game_record ordered[3]={0};
    assert(load_manifest("bramble-hollow",&ordered[0]));
    assert(load_manifest("rosey-chop",&ordered[1]));
    assert(load_manifest("phosphor-run",&ordered[2]));
    qsort(ordered,3,sizeof(*ordered),compare_games);
    assert(!strcmp(ordered[0].id,"phosphor-run") && !strcmp(ordered[1].id,"rosey-chop") && !strcmp(ordered[2].id,"bramble-hollow"));
    static const uint8_t expected_colon[7]={0,4,4,0,4,4,0};
    assert(!memcmp(glyph(':'),expected_colon,sizeof(expected_colon)));
    assert(memcmp(glyph(':'),glyph('?'),sizeof(expected_colon)));
    char directory[]="/tmp/chirky-host-test-XXXXXX";assert(mkdtemp(directory));assert(chdir(directory)==0);
    assert(mkdir("config",0700)==0);
    check_controller_profiles();
    check_pause_menu(argv[1]);
    check_settings_shortcuts();
    check_launcher_menu();
    check_transition_gates();
    check_uninitialized_controller_axes();
    check_timing_toggle();check_capture_gpu();
    check_presentation(argv[1]);
    FILE *profile=fopen(HOST_CONFIG_PATH,"w");assert(profile);
    fputs("controller_labels=generic\n",profile);fclose(profile);
    static struct host generic;
    load_host_config(&generic);assert(generic.controller_labels==CONTROLLER_GENERIC);
    assert(generic.bindings[CHIRKY_BUTTON_PRIMARY].code==BTN_EAST);
    assert(save_bindings(&generic));load_host_config(&generic);
    assert(generic.controller_labels==CONTROLLER_GENERIC);
    struct controller_binding player_map[CHIRKY_BUTTON_COUNT];
    memcpy(player_map,generic.keyboard_bindings,sizeof(player_map));
    player_map[CHIRKY_BUTTON_PRIMARY].code=KEY_Q;
    assert(save_keyboard_service(&generic,1,player_map)==MAPPING_SAVED);
    load_host_config(&generic);
    assert(generic.keyboard_bindings[CHIRKY_BUTTON_PRIMARY].code==KEY_Q);
    assert(generic.keyboard2_bindings[CHIRKY_BUTTON_PRIMARY].code==KEY_F);
    assert(generic.keyboard_bindings[CHIRKY_BUTTON_PRIMARY].code==KEY_Q);
    assert(mkdir(HOST_CONFIG_PATH ".tmp",0700)==0);
    player_map[CHIRKY_BUTTON_PRIMARY].code=KEY_R;
    assert(save_keyboard_service(&generic,1,player_map)==MAPPING_FAILED);
    assert(generic.keyboard_bindings[CHIRKY_BUTTON_PRIMARY].code==KEY_Q);
    assert(rmdir(HOST_CONFIG_PATH ".tmp")==0);
    FILE *config=fopen(HOST_CONFIG_PATH,"w");assert(config);
    fputs("boot_game=launcher\n# Keep this comment\nbind_confirm=key:313\nframe_timing=1\n",config);fclose(config);
    static struct host host;
    char art_path[1024];snprintf(art_path,sizeof(art_path),"%s/../assets/launcher/mascot.ppm",argv[1]);
    assert(splash_load_file(&host.launcher_art,art_path));
    host.api.context=&host;host.api.fill_rect=fill_rect;
    host.mode.hdisplay=320;host.mode.vdisplay=240;
    load_host_config(&host);update_safe_area(&host);
    assert(!host.frame_timing_enabled);
    assert(host.bindings[CHIRKY_BUTTON_PRIMARY].code==BTN_EAST);
    assert(host.api.screen_width==288 && host.api.screen_height==216);
    host.inputs.count=2;host.inputs.devices[0].controller=true;
    strcpy(host.inputs.devices[0].name,"GP2040");
    host.inputs.devices[0].connection_id=3;host.inputs.devices[0].snes_adapter=true;
    strcpy(host.inputs.devices[0].model,"test-snes");
    for(int axis=ABS_HAT0X;axis<=ABS_HAT0Y;axis++) {
        host.inputs.devices[0].abs_minimums[axis]=-1;host.inputs.devices[0].abs_maximums[axis]=1;
    }
    clear_screen();fill_rect(&host,-10,-10,400,400,255,255,255);
    assert(scissor_x==16 && scissor_y==12 && scissor_w==288 && scissor_h==216);
    /* Every launcher item uses exactly the same confirmation policy. */
    tap(&host,0,BTN_TR2);assert(!host.console.controller_settings);
    tap(&host,0,BTN_SOUTH);assert(!host.console.controller_settings);
    tap(&host,0,BTN_EAST);assert(host.console.settings_menu && !host.console.controller_settings);
    tap(&host,0,BTN_EAST);assert(host.console.controller_settings);
    for(int i=0;i<3;i++)tap(&host,1,KEY_DOWN);
    tap(&host,0,BTN_EAST);assert(host.console.controller_options);
    host.console.controller_option=2;tap(&host,0,BTN_EAST);
    assert(host.console.setup.active && !host.console.setup.keyboard);
    update_host(&host);assert(!host.console.setup.wait_release);
    /* D-pad must return to neutral, and another event cannot overwrite capture. */
    event(&host,0,EV_ABS,ABS_HAT0X,-1);event(&host,0,EV_KEY,BTN_SOUTH,1);update_host(&host);
    assert(host.console.setup.step==0 && host.console.setup.candidate.code==ABS_HAT0X);
    event(&host,0,EV_KEY,BTN_SOUTH,0);update_host(&host);assert(host.console.setup.step==0);
    event(&host,0,EV_ABS,ABS_HAT0X,0);update_host(&host);assert(host.console.setup.step==1);
    event(&host,0,EV_ABS,ABS_HAT0X,1);update_host(&host);
    event(&host,0,EV_ABS,ABS_HAT0X,0);update_host(&host);
    event(&host,0,EV_ABS,ABS_HAT0Y,-1);event(&host,0,EV_ABS,ABS_HAT0Y,0);update_host(&host);
    event(&host,0,EV_ABS,ABS_HAT0Y,1);event(&host,0,EV_ABS,ABS_HAT0Y,0);update_host(&host);
    assert(host.console.setup.step==4);
    tap(&host,0,BTN_TR2);assert(host.console.setup.step==5);
    tap(&host,0,BTN_TR2);assert(host.console.setup.step==5 && *host.console.setup.message);
    tap(&host,0,BTN_SOUTH);assert(host.console.setup.step==6);
    tap(&host,0,BTN_EAST);
    assert(host.console.setup.step==7 && host.console.setup.active);
    tap(&host,0,BTN_TL2);assert(!host.console.setup.active && host.console.controller_settings);
    assert(device_bindings(&host,&host.inputs.devices[0])[CHIRKY_BUTTON_PRIMARY].code==BTN_TR2);
    update_host(&host);
    /* Keyboard setup captures Escape as a mapping; only F1 cancels. */
    host.console.controller_options=false;host.console.selected_option=1;tap(&host,1,KEY_N);update_host(&host);
    assert(host.console.setup.active && host.console.setup.keyboard);
    const int keyboard[]={KEY_H,KEY_L,KEY_I,KEY_K,KEY_N,KEY_R,KEY_ENTER,KEY_ESC};
    for(int i=0;i<CHIRKY_BUTTON_COUNT;i++) tap(&host,1,keyboard[i]);
    assert(!host.console.setup.active && host.keyboard_bindings[CHIRKY_BUTTON_SECONDARY].code==KEY_R);
    update_host(&host);
    /* Keyboard and controller states are independent; quick taps survive polling. */
    event(&host,1,EV_KEY,KEY_R,1);event(&host,1,EV_KEY,KEY_R,0);update_controller_buttons(&host);
    assert(host.inputs.state.button_pressed[CHIRKY_BUTTON_SECONDARY]);
    event(&host,0,EV_KEY,KEY_ESC,1);assert(!host.inputs.pressed[KEY_ESC]);event(&host,0,EV_KEY,KEY_ESC,0);
    update_host(&host);
    tap(&host,1,KEY_N);update_host(&host);tap(&host,1,KEY_Q);tap(&host,1,KEY_F1);
    assert(!host.console.setup.active && host.keyboard_bindings[CHIRKY_BUTTON_LEFT].code==KEY_H);
    update_host(&host);
    struct host reloaded={0};load_host_config(&reloaded);
    assert(reloaded.keyboard_bindings[CHIRKY_BUTTON_SECONDARY].code==KEY_R);
    assert(controller_profile_find(&reloaded.controller_profiles,"test-snes")->bindings[CHIRKY_BUTTON_PRIMARY].code==BTN_TR2);
    check_migration();
    check_live_inputs(&host,argv[1]);
    /* A controller-only user can cancel without consuming Start/Select as back. */
    setup_begin(&host.console.setup,false);host.console.setup.controller_id=host.console.controller_id=3;update_host(&host);
    event(&host,0,EV_KEY,BTN_EAST,1);event(&host,0,EV_KEY,BTN_SOUTH,1);
    for(int i=0;i<60;i++) update_host(&host);
    assert(!host.console.setup.active && device_bindings(&host,&host.inputs.devices[0])[CHIRKY_BUTTON_PRIMARY].code==BTN_TR2);
    event(&host,0,EV_KEY,BTN_EAST,0);event(&host,0,EV_KEY,BTN_SOUTH,0);update_host(&host);
    /* Failed persistence must not change the live mappings. */
    for(int i=0;i<3;i++)update_host(&host);
    assert(rename(HOST_CONFIG_PATH,"config/saved.conf")==0);assert(mkdir(HOST_CONFIG_PATH,0700)==0);
    setup_begin(&host.console.setup,true);host.console.setup.complete=true;
    default_keyboard_bindings(host.console.setup.pending);update_host(&host);
    assert(!host.console.setup.active && host.keyboard_bindings[CHIRKY_BUTTON_SECONDARY].code==KEY_R);
    assert(rmdir(HOST_CONFIG_PATH)==0);assert(rename("config/saved.conf",HOST_CONFIG_PATH)==0);update_host(&host);
    host.console.controller_settings=false;host.console.settings_menu=true;host.console.settings_option=1;
    tap(&host,0,BTN_TR2);assert(host.console.display_settings);
    tap(&host,1,KEY_L);assert(host.safe_x==17);
    tap(&host,1,KEY_R);assert(!host.console.display_settings && host.safe_x==16);
    tap(&host,0,BTN_TR2);tap(&host,1,KEY_L);tap(&host,1,KEY_K);tap(&host,1,KEY_L);
    assert(host.safe_x==17 && host.safe_y==13);
    tap(&host,1,KEY_K);tap(&host,1,KEY_L); /* horizontal +1 */
    tap(&host,1,KEY_K);tap(&host,1,KEY_L); /* vertical +1 */
    assert(host.safe_offset_x==1 && host.safe_offset_y==1);
    assert(host.api.screen_width==286 && host.api.screen_height==214);
    fill_rect(&host,0,0,8,8,255,255,255);
    assert(scissor_x==18 && scissor_y==14 && scissor_w==8 && scissor_h==8);
    tap(&host,1,KEY_K);tap(&host,0,BTN_TR2);assert(!host.console.display_settings);
    load_host_config(&reloaded);assert(reloaded.safe_x==17 && reloaded.safe_y==13);
    assert(reloaded.safe_offset_x==1 && reloaded.safe_offset_y==1);
    tap(&host,0,BTN_TR2);host.console.display_option=2;tap(&host,1,KEY_H);
    host.console.display_option=3;tap(&host,1,KEY_H);
    assert(host.safe_offset_x==0 && host.safe_offset_y==0);
    tap(&host,1,KEY_R);assert(host.safe_offset_x==1 && host.safe_offset_y==1);
    /* Offsets cannot push the logical viewport outside the physical framebuffer. */
    struct host moved={0};moved.mode.hdisplay=320;moved.mode.vdisplay=240;
    moved.safe_x=16;moved.safe_y=12;moved.safe_offset_x=32;moved.safe_offset_y=-24;
    update_safe_area(&moved);assert(moved.safe_offset_x==16 && moved.safe_offset_y==-12);
    fill_rect(&moved,-10,-10,400,400,255,255,255);
    assert(scissor_x==32 && scissor_y==0 && scissor_w==288 && scissor_h==216);
    struct rect_vertex translated[6];
    moved.renderer=(struct rect_renderer){.program=1,.vertices=translated,.width=320,.height=240};
    fill_rect(&moved,0,0,8,8,255,255,255);
    assert(translated[0].x==2.f*32/320-1.f && translated[0].y==-1.f);
    assert(translated[2].x==2.f*40/320-1.f && translated[2].y==2.f*8/240-1.f);
    moved.safe_x=moved.safe_y=0;update_safe_area(&moved);
    assert(!moved.safe_offset_x && !moved.safe_offset_y);
    /* Gameplay chord is Start+Select, not ordinary jump+dash. */
    const struct chirky_game_api fake={.update=fake_update,.shutdown=fake_shutdown};
    host.console.game_active=true;host.active_game=&host.games[0];host.runtime=(struct chirky_runtime){.game=&fake,.active=true};
    event(&host,0,EV_KEY,BTN_SOUTH,1);event(&host,0,EV_KEY,BTN_EAST,1);
    for(int i=0;i<65;i++) update_host(&host);
    assert(host.active_game && game_updates==65);
    event(&host,0,EV_KEY,BTN_SOUTH,0);event(&host,0,EV_KEY,BTN_EAST,0);
    host.active_game=NULL;host.runtime=(struct chirky_runtime){0};
    /* Default calibration with the actual shipped menu labels and artwork. */
    host.safe_x=16;host.safe_y=12;host.safe_offset_x=host.safe_offset_y=0;
    update_safe_area(&host);host.game_count=2;host.console.selected_game=0;
    snprintf(host.games[0].id,sizeof(host.games[0].id),"phosphor-run");
    snprintf(host.games[0].name,sizeof(host.games[0].name),"Phosphor Run");
    snprintf(host.games[1].id,sizeof(host.games[1].id),"rosey-chop");
    snprintf(host.games[1].name,sizeof(host.games[1].name),"Rosey Chop");
    host.console.launcher.count=0;
    draw_launcher(&host);
    char artwork_preview[1024];snprintf(artwork_preview,sizeof(artwork_preview),"%s/launcher-art.ppm",argv[1]);write_preview(artwork_preview);
    /* Render fixtures at the maximum margins as well as the default. */
    host.safe_offset_x=host.safe_offset_y=0;
    host.safe_x=32;host.safe_y=24;update_safe_area(&host);host.game_count=6;host.console.selected_game=7;
    for(int i=0;i<6;i++) snprintf(host.games[i].name,sizeof(host.games[i].name),"GAME %d",i+1);
    draw_launcher(&host);char output[512];snprintf(output,sizeof(output),"%s/launcher.ppm",argv[1]);write_preview(output);
    host.console.settings_message="";host.console.selected_option=0;
    draw_controller_settings(&host);snprintf(output,sizeof(output),"%s/input-settings.ppm",argv[1]);write_preview(output);
    setup_begin(&host.console.setup,false);host.console.setup.controller_id=host.console.controller_id=3;host.console.setup.step=6;host.console.setup.wait_release=false;
    memcpy(host.console.setup.pending,host.bindings,sizeof(host.bindings));
    draw_controller_settings(&host);snprintf(output,sizeof(output),"%s/button-setup.ppm",argv[1]);write_preview(output);
    host.console.settings_message="";
    draw_display_settings(&host);snprintf(output,sizeof(output),"%s/display-area.ppm",argv[1]);write_preview(output);
    host.console.setup.active=false;host.console.controller_settings=false;
    draw_settings_menu(&host);snprintf(output,sizeof(output),"%s/settings.ppm",argv[1]);write_preview(output);
    check_frame_timing(&host,argv[1]);
    splash_free(&host.launcher_art);
    assert(remove(HOST_CONFIG_PATH)==0);assert(remove(CONTROLLER_PROFILES_PATH)==0);assert(rmdir("config")==0);
    assert(remove("run/status.json")==0);assert(rmdir("run")==0);
    assert(chdir("/tmp")==0);assert(rmdir(directory)==0);
    puts("Host: Chirky buttons, migration, live controller/keyboard indicators, test mode, viewport, setup, persistence and direct presentation passed.");
}
