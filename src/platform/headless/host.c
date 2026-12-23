/* chirky-play: the console without a display, a controller or a clock.

   It loads each game as a module through src/runtime.c, drives the shared
   console in src/console.c, and renders with the software rect_renderer in
   renderer.c. Each frame is one scripted input, one console/game update and
   one render, so a run is a pure function of the working tree and the script.
   Nothing here reads the time, the network, saved data or the user's console
   configuration. See docs/scripted-play.md. */
#include "chirky.h"
#include "asset_store.h"
#include "console.h"
#include "drawing.h"
#include "image_cache.h"
#include "local_input.h"
#include "rect_renderer.h"
#include "runtime.h"
#include "save_data.h"
#include "viewport.h"
#include "renderer.h"
#include "ui_gpu.h"
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum { MAX_GAMES=32, MAX_STEPS=4096, MAX_SAVES=64, FRAME_LIMIT=216000 };

struct game_record {
    char id[64],name[128],config_path[512];
    bool diagnostic;
    int launcher_order;
};
struct script_step { unsigned frames,masks[CHIRKY_INPUT_DEVICES]; };
struct save_record { char game[96],key[96]; unsigned char *data; size_t size; };
struct sound_path { chirky_asset asset; char path[512]; };

static struct game_record games[MAX_GAMES];
static int game_count;
static struct chirky_console console;
static struct chirky_runtime runtime;
static struct chirky_host_api api;
static struct rect_renderer renderer;
static struct asset_store *assets;
static struct image_cache images;
static struct splash_art art;
static void *game_library;
/* Modules compiled for scripted play (see portable_math.h), one <id>.so each. */
static const char *modules="build/play/games";
static int safe_x=CHIRKY_SAFE_X,safe_y=CHIRKY_SAFE_Y,safe_offset_x,safe_offset_y;
static struct save_record saves[MAX_SAVES];
static struct sound_path sound_paths[ASSET_STORE_SLOTS];
static unsigned long frame_number;
static FILE *sound_log;

static const char *const button_names[CHIRKY_BUTTON_COUNT]={
    "left","right","up","down","primary","secondary","start","menu"};
/* Scripted sources are controllers using the console's SNES preset legends. */
static const char *const pad_labels[CHIRKY_BUTTON_COUNT]={
    "\xe2\x86\x90","\xe2\x86\x92","\xe2\x86\x91","\xe2\x86\x93","B","Y","START","SELECT"};

static char *trim(char *text)
{
    while(*text==' ' || *text=='\t')text++;
    size_t length=strlen(text);
    while(length && strchr(" \t\r\n",text[length-1]))text[--length]=0;
    return text;
}

/* The same manifest keys and ordering as the native host and tools/game-catalog.js. */
static bool load_manifest(const char *directory,struct game_record *game)
{
    *game=(struct game_record){.launcher_order=1000};
    if(snprintf(game->config_path,sizeof(game->config_path),"games/%s/game.conf",directory)>=(int)sizeof(game->config_path))return false;
    FILE *file=fopen(game->config_path,"r");
    if(!file)return false;
    char line[1024];bool valid=true,has_module=false,gpu=false;
    while(fgets(line,sizeof(line),file)) {
        char *key=trim(line),*equals=strchr(key,'=');
        if(!*key || *key=='#' || *key==';' || !equals)continue;
        *equals=0;key=trim(key);
        const char *value=trim(equals+1);
        if(!strcmp(key,"id"))snprintf(game->id,sizeof(game->id),"%s",value);
        else if(!strcmp(key,"name"))snprintf(game->name,sizeof(game->name),"%s",value);
        else if(!strcmp(key,"module"))has_module=*value!=0; /* the native host's path; see modules */
        else if(!strcmp(key,"launcher_order")) {
            char *end;long order=strtol(value,&end,10);
            if(!*value || *end || order<0 || order>1000000)valid=false;else game->launcher_order=(int)order;
        } else if(!strcmp(key,"role")) {
            if(strcmp(value,"game") && strcmp(value,"diagnostic"))valid=false;
            game->diagnostic=!strcmp(value,"diagnostic");
        } else if(!strcmp(key,"gpu")) {
            if(strcmp(value,"0") && strcmp(value,"1"))valid=false;
            gpu=!strcmp(value,"1");
        }
    }
    fclose(file);
    /* This host has no GPU service, so a game that needs it is not listed. */
    return valid && !gpu && !strcmp(game->id,directory) && game->name[0] && has_module;
}

static int compare_games(const void *left,const void *right)
{
    const struct game_record *a=left,*b=right;
    if(a->diagnostic!=b->diagnostic)return a->diagnostic-b->diagnostic;
    if(a->launcher_order!=b->launcher_order)return a->launcher_order-b->launcher_order;
    int names=strcmp(a->name,b->name);
    return names?names:strcmp(a->id,b->id);
}

static void discover_games(void)
{
    DIR *directory=opendir("games");
    if(!directory)return;
    struct dirent *entry;
    while(game_count<MAX_GAMES && (entry=readdir(directory))) {
        if(entry->d_name[0]=='.')continue;
        struct game_record candidate;
        if(!load_manifest(entry->d_name,&candidate))continue;
        /* Only games built for scripted play are listed: one installed from
           another repository has a manifest here but no module. */
        char module[1200];snprintf(module,sizeof(module),"%s/%s.so",modules,candidate.id);
        FILE *built=fopen(module,"rb");
        if(!built)continue;
        fclose(built);
        games[game_count++]=candidate;
    }
    closedir(directory);
    qsort(games,(size_t)game_count,sizeof(games[0]),compare_games);
}

/* ---- host services -------------------------------------------------------- */

static int offset_x(void) { return safe_x+safe_offset_x; }
static int offset_y(void) { return safe_y+safe_offset_y; }

static chirky_asset request_asset(void *unused,const char *path,enum chirky_asset_type type)
{
    (void)unused;
    chirky_asset asset=asset_store_request(assets,path,type);
    if(asset && type==CHIRKY_ASSET_SOUND) {
        struct sound_path *slot=NULL;
        for(unsigned i=0;i<ASSET_STORE_SLOTS && !slot;i++)
            if(sound_paths[i].asset==asset || !sound_paths[i].asset)slot=&sound_paths[i];
        if(slot){slot->asset=asset;snprintf(slot->path,sizeof(slot->path),"%s",path);}
    }
    return asset;
}
static enum chirky_asset_state status_asset(void *unused,chirky_asset asset)
{ (void)unused;return asset_store_state(assets,asset); }
static struct chirky_asset_view data_asset(void *unused,chirky_asset asset)
{ (void)unused;return asset_store_view(assets,asset); }
static void release_asset(void *unused,chirky_asset asset)
{ (void)unused;asset_store_release(assets,asset); }
static chirky_asset create_image(void *unused,unsigned w,unsigned h,const void *rgba,size_t size)
{ (void)unused;return asset_store_image_create(assets,w,h,rgba,size); }

static void fill(void *unused,int x,int y,int w,int h,unsigned char r,unsigned char g,unsigned char b)
{
    (void)unused;
    if(chirky_clip_rect(&api,&x,&y,&w,&h))rect_renderer_rect(&renderer,x+offset_x(),y+offset_y(),w,h,r,g,b);
}
static void sprite(void *unused,chirky_asset image,int x,int y,int w,int h,
    int sx,int sy,int sw,int sh,unsigned char r,unsigned char g,unsigned char b,unsigned char a,bool flip)
{
    (void)unused;
    image_cache_draw(&images,&renderer,&api,image,x,y,w,h,sx,sy,sw,sh,r,g,b,a,flip,offset_x(),offset_y());
}
static void projected_sprite(void *unused,chirky_asset image,float x,float y,float scale,int sx,int sy,int sw,int sh,
    unsigned char r,unsigned char g,unsigned char b,unsigned char a,bool flip)
{
    (void)unused;
    const struct rect_renderer_texture *t=image_cache_get(&images,&renderer,&api,image);
    if(t)rect_renderer_sprite_projected(&renderer,t,x,y,scale,sx,sy,sw,sh,r,g,b,a,flip,
        offset_x(),offset_y(),api.screen_width,api.screen_height);
}
static bool mesh(void *unused,const struct chirky_mesh_vertex *v,size_t count,float ambient)
{
    (void)unused;
    return rect_renderer_mesh(&renderer,v,count,ambient,offset_x(),offset_y(),api.screen_width,api.screen_height);
}
static void text(void *unused,int x,int y,const char *value,int scale,unsigned char r,unsigned char g,unsigned char b)
{
    (void)unused;
    if(!rect_renderer_text(&renderer,x+offset_x(),y+offset_y(),value,scale,r,g,b,false,
                          offset_x(),offset_y(),api.screen_width,api.screen_height))
        chirky_draw_text_pixels(&api,x,y,value,scale,r,g,b);
}
static void outlined(void *unused,int x,int y,const char *value,int scale,unsigned char r,unsigned char g,unsigned char b)
{
    (void)unused;
    if(rect_renderer_text(&renderer,x+offset_x(),y+offset_y(),value,scale,r,g,b,true,
                         offset_x(),offset_y(),api.screen_width,api.screen_height))return;
    for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++)if(dx || dy)text(NULL,x+dx,y+dy,value,scale,0,0,0);
    text(NULL,x,y,value,scale,r,g,b);
}
static void label(void *unused,enum chirky_button button,char *out,size_t size)
{
    (void)unused;
    if(size)snprintf(out,size,"%s",button>=0 && button<CHIRKY_BUTTON_COUNT?pad_labels[button]:"UNBOUND");
}
/* Interface service (ABI 18): the shared layout and atlas, drawn by the
   software renderer as the GPU hosts draw it. */
static struct ui_gpu ui;
static struct ui_gpu_target ui_target(void)
{
    return (struct ui_gpu_target){&ui,&renderer,offset_x(),offset_y(),api.screen_width,api.screen_height};
}
static int ui_text_api(void *unused,enum chirky_ui_font font,int x,int baseline,const char *value,
    struct chirky_ui_colour colour)
{
    (void)unused;struct ui_gpu_target target=ui_target();struct ui_sink sink=ui_gpu_sink(&target);
    return ui_text(&sink,font,x,baseline,value,colour);
}
static void ui_panel_api(void *unused,const struct chirky_ui_panel *panel)
{
    (void)unused;struct ui_gpu_target target=ui_target();struct ui_sink sink=ui_gpu_sink(&target);
    ui_panel(&sink,panel);
}
static int ui_button_cap_api(void *unused,enum chirky_button action,int x,int y,struct chirky_ui_colour colour)
{
    char text[CHIRKY_INPUT_LABEL_SIZE]="";
    if((int)action>=0 && action<CHIRKY_BUTTON_COUNT)label(unused,action,text,sizeof(text));
    struct ui_gpu_target target=ui_target();struct ui_sink sink=ui_gpu_sink(&target);
    return ui_button_cap_for(&sink,UI_CAP_SNES,(int)action,text,x,y,colour);
}

/* Sound is an event log: which cue, at what gain, on which frame. */
static void log_sound(const char *path,unsigned volume)
{ if(sound_log)fprintf(sound_log,"%06lu %u %s\n",frame_number,volume,path); }
static void play_sound(void *unused,const char *device,const char *path)
{ (void)unused;(void)device;log_sound(path,100); }
static void sound_play_volume(void *unused,chirky_asset asset,unsigned volume)
{
    (void)unused;
    if(!asset || !volume)return;
    const char *path="unknown";
    for(unsigned i=0;i<ASSET_STORE_SLOTS && sound_paths[i].asset;i++)
        if(sound_paths[i].asset==asset)path=sound_paths[i].path;
    log_sound(path,volume>100?100:volume);
}
static void sound_play(void *unused,chirky_asset asset) { sound_play_volume(unused,asset,100); }
/* Samples a game made are named by their length, rate and contents (FNV-1a),
   so a changed sound changes the log; a voice is its number in the run. */
static unsigned sample_voice;
static unsigned sound_play_samples(void *unused,const int16_t *samples,size_t frames,unsigned rate,unsigned volume)
{
    (void)unused;
    if(!samples || !frames || frames>CHIRKY_SOUND_SAMPLES_MAX || rate<8000 || rate>48000 || !volume)return 0;
    uint32_t hash=2166136261u;
    for(size_t i=0;i<frames;i++) {
        hash=(hash^((uint16_t)samples[i]&255u))*16777619u;
        hash=(hash^((uint16_t)samples[i]>>8))*16777619u;
    }
    char name[96];
    snprintf(name,sizeof(name),"samples:%u:%zu@%u:%08x",++sample_voice,frames,rate,(unsigned)hash);
    log_sound(name,volume>100?100:volume);
    return sample_voice;
}
static void sound_stop(void *unused,unsigned voice)
{
    (void)unused;
    if(!voice || voice>sample_voice)return;
    char name[32];snprintf(name,sizeof(name),"stop:%u",voice);log_sound(name,0);
}

/* The world director is reported as unavailable: games must run standalone. */
static bool director_connect(void *unused,const char *url,const char *game,const char *world)
{ (void)unused;(void)url;(void)game;(void)world;return false; }
static bool director_event(void *unused,const char *json,size_t size)
{ (void)unused;(void)json;(void)size;return false; }
static size_t director_state(void *unused,uint32_t after,char *out,size_t capacity,uint32_t *revision)
{ (void)unused;(void)after;(void)out;(void)capacity;(void)revision;return 0; }

/* Saves start empty and live only for this run. */
static struct save_record *find_save(const char *game,const char *key,bool create)
{
    struct save_record *empty=NULL;
    for(int i=0;i<MAX_SAVES;i++) {
        if(saves[i].data && !strcmp(saves[i].game,game) && !strcmp(saves[i].key,key))return &saves[i];
        if(!saves[i].data && !empty)empty=&saves[i];
    }
    return create?empty:NULL;
}
static size_t save_read(void *unused,const char *game,const char *key,void *data,size_t capacity)
{
    (void)unused;
    if(!chirky_save_name(game) || !chirky_save_name(key) || !data || !capacity)return 0;
    const struct save_record *record=find_save(game,key,false);
    if(!record || record->size>capacity)return 0;
    memcpy(data,record->data,record->size);return record->size;
}
static bool save_write(void *unused,const char *game,const char *key,const void *data,size_t size)
{
    (void)unused;
    if(!chirky_save_name(game) || !chirky_save_name(key) || !data || !size || size>CHIRKY_SAVE_LIMIT)return false;
    struct save_record *record=find_save(game,key,true);
    unsigned char *copy=record?malloc(size):NULL;
    if(!copy)return false;
    memcpy(copy,data,size);free(record->data);
    snprintf(record->game,sizeof(record->game),"%s",game);snprintf(record->key,sizeof(record->key),"%s",key);
    record->data=copy;record->size=size;return true;
}

/* ---- console services ----------------------------------------------------- */

static void load_mascot(void) { splash_load_file_api(&art,&api,"assets/launcher/mascot.ppm"); }

static void unload_service(void *unused)
{
    (void)unused;
    chirky_runtime_stop(&runtime);
    if(game_library){dlclose(game_library);game_library=NULL;}
    splash_free(&art);image_cache_clear(&images,&renderer);
    asset_store_clear(assets);memset(sound_paths,0,sizeof(sound_paths));sample_voice=0;
    load_mascot();
}

/* Loading is synchronous here, so a launch never shows a timing-dependent
   number of loading frames. */
static bool load_service(void *unused,int index)
{
    (void)unused;
    if(index<0 || index>=game_count)return false;
    const struct game_record *game=&games[index];
    char directory[512];snprintf(directory,sizeof(directory),"%s",game->config_path);
    *strrchr(directory,'/')=0;
    if(!asset_store_prefetch(assets,directory) || asset_store_prefetch_state(assets)!=CHIRKY_ASSET_READY) {
        fprintf(stderr,"chirky-play: cannot prepare assets in %s\n",directory);return false;
    }
    char module[1200];snprintf(module,sizeof(module),"%s/%s.so",modules,game->id);
    game_library=dlopen(module,RTLD_NOW|RTLD_LOCAL);
    if(!game_library){fprintf(stderr,"chirky-play: cannot load %s: %s\n",module,dlerror());return false;}
    void *symbol=dlsym(game_library,"chirky_game_entry");
    chirky_game_entry_fn entry=NULL;memcpy(&entry,&symbol,sizeof(entry));
    if(!entry || !chirky_runtime_start(&runtime,entry(),&api,game->config_path)) {
        fprintf(stderr,"chirky-play: %s did not start\n",game->id);return false;
    }
    chirky_console_loaded(&console,true);
    return true;
}

static void update_safe_area(void)
{
    if(safe_offset_x<-safe_x)safe_offset_x=-safe_x;
    if(safe_offset_x>safe_x)safe_offset_x=safe_x;
    if(safe_offset_y<-safe_y)safe_offset_y=-safe_y;
    if(safe_offset_y>safe_y)safe_offset_y=safe_y;
    console.display=(struct console_display){safe_x,safe_y,safe_offset_x,safe_offset_y};
    api.screen_width=CHIRKY_FRAMEBUFFER_WIDTH-safe_x*2;
    api.screen_height=CHIRKY_FRAMEBUFFER_HEIGHT-safe_y*2;
}
static void display_service(void *unused,const struct console_display *display)
{
    (void)unused;
    safe_x=display->x;safe_y=display->y;safe_offset_x=display->offset_x;safe_offset_y=display->offset_y;
    update_safe_area();
}
static bool save_display_service(void *unused) { (void)unused;return true; }
static void action_service(void *unused,enum console_action action) { (void)unused;(void)action; }
static enum mapping_save_result save_keyboard_service(void *unused,unsigned profile,const struct controller_binding *bindings)
{ (void)unused;(void)profile;(void)bindings;return MAPPING_FAILED; }
static bool keyboard_conflict_service(void *unused,unsigned profile,int action,struct controller_binding binding)
{ (void)unused;(void)profile;(void)action;(void)binding;return false; }
static unsigned device_count;
static int controller_info_service(void *unused,uint32_t id,char *name,size_t size)
{
    (void)unused;
    if(!id || id>device_count)return -1;
    snprintf(name,size,"Script pad %u",(unsigned)id);return CONTROLLER_SNES;
}
static enum mapping_save_result save_controller_service(void *unused,uint32_t id,enum controller_profile profile,const struct controller_binding *bindings)
{ (void)unused;(void)profile;(void)bindings;return id && id<=device_count?MAPPING_SAVED:MAPPING_FAILED; }

/* ---- script --------------------------------------------------------------- */

static struct script_step steps[MAX_STEPS];
static unsigned step_count;

static bool parse_buttons(const char *text,unsigned *mask)
{
    *mask=0;
    if(!*text)return true;
    char *end;unsigned long value=strtoul(text,&end,0);
    if(end!=text && !*end){*mask=(unsigned)value;return value<1u<<CHIRKY_BUTTON_COUNT;}
    char copy[128];
    if(snprintf(copy,sizeof(copy),"%s",text)>=(int)sizeof(copy))return false;
    for(char *name=strtok(copy,"+");name;name=strtok(NULL,"+")) {
        int button=-1;
        for(int i=0;i<CHIRKY_BUTTON_COUNT;i++)if(!strcmp(name,button_names[i]))button=i;
        if(button<0 && strcmp(name,"none"))return false;
        if(button>=0)*mask|=1u<<button;
    }
    return true;
}

/* FRAMES:BUTTONS[/BUTTONS...] separated by commas. BUTTONS is a bit mask in
   enum chirky_button order, or names joined by '+'. Each '/' adds a source. */
static bool parse_script(const char *script)
{
    char *copy=malloc(strlen(script)+1),*cursor=copy;
    if(!copy)return false;
    strcpy(copy,script);
    bool valid=true;
    while(valid && cursor && *cursor) {
        char *next=strchr(cursor,',');
        if(next)*next++=0;
        char *entry=trim(cursor),*colon=strchr(entry,':');
        cursor=next;
        if(!*entry)continue;
        char *end;unsigned long frames=strtoul(entry,&end,10);
        if(!colon || end!=colon || !frames || frames>FRAME_LIMIT || step_count>=MAX_STEPS){valid=false;break;}
        struct script_step *step=&steps[step_count++];
        *step=(struct script_step){.frames=(unsigned)frames};
        unsigned source=0;
        for(char *field=colon+1;valid && field;) {
            char *slash=strchr(field,'/');
            if(slash)*slash++=0;
            if(source>=CHIRKY_INPUT_DEVICES || !parse_buttons(trim(field),&step->masks[source]))valid=false;
            source++;field=slash;
        }
        if(source>device_count)device_count=source;
    }
    free(copy);
    return valid;
}

static const struct script_step *step_at(unsigned long frame)
{
    static const struct script_step idle;
    for(unsigned i=0;i<step_count;i++) {
        if(frame<steps[i].frames)return &steps[i];
        frame-=steps[i].frames;
    }
    return &idle;
}

/* ---- capture -------------------------------------------------------------- */

static enum { CAPTURE_LAST, CAPTURE_ALL, CAPTURE_EVERY, CAPTURE_LIST } capture_mode;
static unsigned long capture_every,capture_list[1024];
static unsigned capture_count;

static bool parse_capture(const char *text)
{
    if(!strcmp(text,"last")){capture_mode=CAPTURE_LAST;return true;}
    if(!strcmp(text,"all")){capture_mode=CAPTURE_ALL;return true;}
    if(!strcmp(text,"none")){capture_mode=CAPTURE_LIST;return true;}
    char *end;
    if(!strncmp(text,"every:",6)) {
        capture_every=strtoul(text+6,&end,10);capture_mode=CAPTURE_EVERY;
        return end!=text+6 && !*end && capture_every;
    }
    capture_mode=CAPTURE_LIST;
    for(const char *cursor=text;;cursor=end+1) {
        unsigned long value=strtoul(cursor,&end,10);
        if(end==cursor || (*end && *end!=',') || capture_count>=1024)return false;
        capture_list[capture_count++]=value;
        if(!*end)return true;
    }
}

static bool captured(unsigned long frame,unsigned long total)
{
    if(capture_mode==CAPTURE_ALL)return true;
    if(capture_mode==CAPTURE_LAST)return frame+1==total;
    if(capture_mode==CAPTURE_EVERY)return frame%capture_every==0 || frame+1==total;
    for(unsigned i=0;i<capture_count;i++)if(capture_list[i]==frame)return true;
    return false;
}

static bool make_directories(const char *path)
{
    char copy[1024];
    if(snprintf(copy,sizeof(copy),"%s",path)>=(int)sizeof(copy))return false;
    for(char *slash=copy+1;;slash++) {
        if(*slash && *slash!='/')continue;
        char saved=*slash;*slash=0;
        if(mkdir(copy,0755) && errno!=EEXIST)return false;
        if(!saved)return true;
        *slash=saved;
    }
}

static const char *screen_name(void)
{
    static const char *const names[]={"launcher","settings","input","setup","test","display","game","paused"};
    return console.loading?"loading":names[chirky_console_screen(&console)];
}

/* The picture's margins inside the 320x240 frame, as a calibrated Pi has
   them: "X,Y" within the console's Display Area limits. 0,0 is the whole
   frame, which is what a browser shows. */
static bool parse_safe(const char *text)
{
    char *end;
    long x=strtol(text,&end,10);
    if(end==text || *end!=',')return false;
    const char *second=end+1;
    long y=strtol(second,&end,10);
    if(end==second || *end || x<0 || x>CHIRKY_FRAMEBUFFER_WIDTH/10 || y<0 || y>CHIRKY_FRAMEBUFFER_HEIGHT/10)return false;
    safe_x=(int)x;safe_y=(int)y;
    return true;
}

static int usage(void)
{
    fputs("usage: chirky-play [--game=ID] [--input=SCRIPT] [--frames=N] [--capture=WHICH] [--safe=X,Y]\n"
          "                   [--name=NAME] [--build=ID] [--out=DIR]\n"
          "       chirky-play --scenario=DIR [--out=DIR]\n"
          "  Either form also takes --modules=DIR, the directory holding <id>.so (default build/play/games).\n"
          "  Run from the repository root after building the game modules.\n"
          "  --game=ID       launch this game before frame 0; without it the run starts at the launcher\n"
          "  --input=SCRIPT  FRAMES:BUTTONS[/BUTTONS...],... e.g. 30:0,2:start,90:right+primary\n"
          "                  buttons: left right up down primary secondary start menu, or a bit mask\n"
          "                  (1 2 4 8 16 32 64 128); each /-separated field is another controller\n"
          "  --frames=N      total frames; default is the length of the script (buttons released after it)\n"
          "  --capture=WHICH last (default), all, none, every:N, or a list such as 0,60,120\n"
          "  --safe=X,Y      the picture's margins in the 320x240 frame (default 16,12, a 288x216 picture;\n"
          "                  0,0 is the whole frame, as in a browser; at most 32,24)\n"
          "  --name=NAME     the network name the console shows (a Pi's \"chirky-2.local\"); none by default\n"
          "  --build=ID      the build id Settings shows (\"464c614+a3f2\"); none by default\n"
          "  --out=DIR       frames.txt, sounds.txt, keys.txt and frame-NNNNNN.ppm go here (default build/play/run)\n"
          "  --scenario=DIR  take game=, input=, frames=, keys= and safe= from DIR/scenario.conf and compare with\n"
          "                  DIR/frames.txt and DIR/sounds.txt; also writes the first differing frame.\n"
          "                  Exit status: 0 identical, 1 different or no reference yet, 2 could not run.\n",stderr);
    return 2;
}

/* ---- scenarios ------------------------------------------------------------ */

static char scenario_game[64],scenario_keys[4096],*scenario_input;
/* What a Pi or a browser reads from its system and its installed build. */
static char device_name[80],build_id[32];
static unsigned long scenario_frames;

static bool load_scenario(const char *directory)
{
    char path[1200],line[8192];
    snprintf(path,sizeof(path),"%s/scenario.conf",directory);
    FILE *file=fopen(path,"r");
    if(!file){fprintf(stderr,"chirky-play: cannot read %s\n",path);return false;}
    size_t used=0;bool valid=true;
    while(valid && fgets(line,sizeof(line),file)) {
        char *key=trim(line),*equals=strchr(key,'=');
        if(!*key || *key=='#')continue;
        if(!equals){valid=false;break;}
        *equals=0;key=trim(key);
        const char *value=trim(equals+1);
        if(!strcmp(key,"game"))valid=snprintf(scenario_game,sizeof(scenario_game),"%s",value)<(int)sizeof(scenario_game);
        else if(!strcmp(key,"keys"))valid=snprintf(scenario_keys,sizeof(scenario_keys),"%s",value)<(int)sizeof(scenario_keys);
        else if(!strcmp(key,"frames")) {
            char *end;scenario_frames=strtoul(value,&end,10);valid=*value && !*end && scenario_frames;
        } else if(!strcmp(key,"safe"))valid=parse_safe(value);
        else if(!strcmp(key,"name"))valid=snprintf(device_name,sizeof(device_name),"%s",value)<(int)sizeof(device_name);
        else if(!strcmp(key,"build"))valid=snprintf(build_id,sizeof(build_id),"%s",value)<(int)sizeof(build_id);
        else if(!strcmp(key,"input")) { /* repeated lines continue the script */
            size_t length=strlen(value);
            char *grown=realloc(scenario_input,used+length+2);
            if(!grown){valid=false;break;}
            scenario_input=grown;
            if(used)scenario_input[used++]=',';
            memcpy(scenario_input+used,value,length+1);used+=length;
        } else valid=false;
        if(!valid)fprintf(stderr,"chirky-play: %s: bad line \"%s\"\n",path,key);
    }
    fclose(file);
    return valid;
}

/* One line per frame, as written to frames.txt. */
struct reference { char (*lines)[40]; unsigned long count; bool present; };
static struct reference load_reference(const char *directory)
{
    struct reference r={0};
    char path[1200],line[256];
    snprintf(path,sizeof(path),"%s/frames.txt",directory);
    FILE *file=fopen(path,"r");
    if(!file)return r;
    r.present=true;r.lines=calloc(FRAME_LIMIT,sizeof(*r.lines));
    while(r.lines && r.count<FRAME_LIMIT && fgets(line,sizeof(line),file))
        snprintf(r.lines[r.count++],sizeof(*r.lines),"%s",trim(line));
    fclose(file);
    return r;
}

static bool same_file(const char *a,const char *b)
{
    FILE *left=fopen(a,"rb"),*right=fopen(b,"rb");
    bool same=left && right;
    while(same) {
        int x=fgetc(left),y=fgetc(right);
        if(x!=y)same=false;
        if(x==EOF)break;
    }
    if(left)fclose(left);
    if(right)fclose(right);
    return same;
}

int main(int argc,char **argv)
{
    const char *game_id=NULL,*out="build/play/run",*script="",*capture="last",*scenario=NULL;
    unsigned long total=0;
    bool safe_given=false,identity_given=false;
    for(int i=1;i<argc;i++) {
        const char *a=argv[i];char *end;
        if(!strncmp(a,"--game=",7))game_id=a+7;
        else if(!strncmp(a,"--input=",8))script=a+8;
        else if(!strncmp(a,"--out=",6))out=a+6;
        else if(!strncmp(a,"--capture=",10))capture=a+10;
        else if(!strncmp(a,"--scenario=",11))scenario=a+11;
        else if(!strncmp(a,"--modules=",10))modules=a+10;
        else if(!strncmp(a,"--safe=",7)) {
            if(!parse_safe(a+7))return usage();
            safe_given=true;
        } else if(!strncmp(a,"--name=",7)) {
            if(snprintf(device_name,sizeof(device_name),"%s",a+7)>=(int)sizeof(device_name))return usage();
            identity_given=true;
        } else if(!strncmp(a,"--build=",8)) {
            if(snprintf(build_id,sizeof(build_id),"%s",a+8)>=(int)sizeof(build_id))return usage();
            identity_given=true;
        } else if(!strncmp(a,"--frames=",9)) {
            total=strtoul(a+9,&end,10);
            if(end==a+9 || *end || !total)return usage();
        } else return usage();
    }
    struct reference reference={0};
    if(scenario) {
        if(game_id || *script || total || safe_given || identity_given || strcmp(capture,"last"))return usage();
        if(!load_scenario(scenario))return 2;
        if(*scenario_game)game_id=scenario_game;
        if(scenario_input)script=scenario_input;
        if(*scenario_keys)capture=scenario_keys;
        total=scenario_frames;
        reference=load_reference(scenario);
    }
    if(!parse_script(script)){fprintf(stderr,"chirky-play: invalid --input script\n");return usage();}
    if(!parse_capture(capture)){fprintf(stderr,"chirky-play: invalid --capture\n");return usage();}
    if(!device_count)device_count=1;
    if(!total)for(unsigned i=0;i<step_count;i++)total+=steps[i].frames;
    if(!total)total=1;
    if(total>FRAME_LIMIT){fprintf(stderr,"chirky-play: at most %d frames\n",FRAME_LIMIT);return 2;}

    discover_games();
    int launch=-1;
    for(int i=0;i<game_count;i++)if(game_id && !strcmp(games[i].id,game_id))launch=i;
    if(game_id && launch<0){fprintf(stderr,"chirky-play: no game \"%s\" in games/*/game.conf\n",game_id);return 2;}

    char path[1200];
    if(!make_directories(out)){fprintf(stderr,"chirky-play: cannot create %s\n",out);return 2;}
    snprintf(path,sizeof(path),"%s/frames.txt",out);FILE *frames=fopen(path,"w");
    snprintf(path,sizeof(path),"%s/sounds.txt",out);sound_log=fopen(path,"w");
    /* The frames the capture choice selected, as opposed to older files in OUT. */
    snprintf(path,sizeof(path),"%s/keys.txt",out);FILE *keys=fopen(path,"w");
    unsigned char *pixels=malloc((size_t)CHIRKY_FRAMEBUFFER_WIDTH*CHIRKY_FRAMEBUFFER_HEIGHT*3);
    assets=asset_store_create();
    if(!frames || !sound_log || !keys || !pixels || !assets ||
       !rect_renderer_init(&renderer,CHIRKY_FRAMEBUFFER_WIDTH,CHIRKY_FRAMEBUFFER_HEIGHT)) {
        fprintf(stderr,"chirky-play: cannot start (%s)\n",out);return 2;
    }
    api=(struct chirky_host_api){.abi_version=CHIRKY_ABI_VERSION,
        .fill_rect=fill,.play_sound=play_sound,.draw_text=text,.button_label=label,
        .asset_request=request_asset,.asset_status=status_asset,.asset_data=data_asset,.asset_release=release_asset,
        .draw_sprite=sprite,.sound_play=sound_play,.sound_play_volume=sound_play_volume,
        .sound_play_samples=sound_play_samples,.sound_stop=sound_stop,.draw_mesh=mesh,
        .image_create=create_image,.draw_text_outlined=outlined,.draw_sprite_projected=projected_sprite,
        .director_connect=director_connect,.director_event=director_event,.director_state=director_state,
        .save_read=save_read,.save_write=save_write,
        .ui_text=ui_text_api,.ui_panel=ui_panel_api,.ui_button_cap=ui_button_cap_api};
    console.services=(struct console_services){NULL,load_service,unload_service,save_keyboard_service,
        action_service,display_service,save_display_service,controller_info_service,save_controller_service,
        keyboard_conflict_service,NULL};
    update_safe_area();
    console.device_name=device_name;console.build=build_id;
    struct console_game catalog[MAX_GAMES];
    for(int i=0;i<game_count;i++)catalog[i]=(struct console_game){games[i].id,games[i].name,games[i].diagnostic};
    /* The Pi's menu entries. Frame-timing overlays measure real time and are left out. */
    chirky_console_catalog(&console,catalog,game_count,CONSOLE_CAN_POWER|CONSOLE_CAN_DISPLAY);
    load_mascot();
    if(launch>=0 && !chirky_console_launch(&console,launch,games[launch].diagnostic))return 2;

    struct chirky_input input={0};
    struct local_input_bank bank={0};
    unsigned previous=0,written=0;
    uint64_t hash=0;
    bool mismatch=false;
    unsigned long first_difference=0;
    for(frame_number=0;frame_number<total;frame_number++) {
        const struct script_step *step=step_at(frame_number);
        unsigned combined=0,held=0;
        input.device_count=0;
        for(unsigned d=0;d<device_count;d++) {
            struct chirky_device_input *device=local_input_add(&bank,&input,d+1,CHIRKY_DEVICE_CONTROLLER,step->masks[d],0);
            for(int b=0;device && b<CHIRKY_BUTTON_COUNT;b++)snprintf(device->labels[b],sizeof(device->labels[b]),"%s",pad_labels[b]);
            combined|=step->masks[d];
            for(int b=0;b<CHIRKY_BUTTON_COUNT;b++)held+=step->masks[d]>>b&1;
        }
        local_input_finish(&bank,&input);
        for(int b=0;b<CHIRKY_BUTTON_COUNT;b++) {
            input.buttons[b]=(combined&(1u<<b))!=0;
            input.button_pressed[b]=input.buttons[b] && !(previous&(1u<<b));
        }
        previous=combined;
        enum console_screen before=chirky_console_screen(&console);
        struct console_input tick={.logical=&input,.controller_held=combined!=0,.controller_buttons=held,
            .now_us=(uint64_t)frame_number*1000000u/60u};
        if(chirky_console_update(&console,&tick))chirky_runtime_update(&runtime,&input);
        if(chirky_console_screen(&console)!=before)chirky_console_block(&console);

        rect_renderer_begin(&renderer);
        headless_clear(3,5,8); /* the native host's clear colour */
        chirky_runtime_render(&runtime);
        chirky_console_render(&console,&api,&art,&input);
        rect_renderer_flush(&renderer);

        headless_read(pixels);
        hash=UINT64_C(14695981039346656037);
        for(size_t i=0;i<(size_t)CHIRKY_FRAMEBUFFER_WIDTH*CHIRKY_FRAMEBUFFER_HEIGHT*3;i++)
            hash=(hash^pixels[i])*UINT64_C(1099511628211);
        char line[40];
        snprintf(line,sizeof(line),"%06lu %016" PRIx64 " %s",frame_number,hash,screen_name());
        fprintf(frames,"%s\n",line);
        bool differs=reference.present && !mismatch &&
            (frame_number>=reference.count || strcmp(line,reference.lines[frame_number]));
        if(differs){mismatch=true;first_difference=frame_number;}
        if(captured(frame_number,total))fprintf(keys,"%lu\n",frame_number);
        if(captured(frame_number,total) || differs) {
            snprintf(path,sizeof(path),"%s/frame-%06lu.ppm",out,frame_number);
            FILE *image=fopen(path,"wb");
            bool ok=image && fprintf(image,"P6\n%d %d\n255\n",CHIRKY_FRAMEBUFFER_WIDTH,CHIRKY_FRAMEBUFFER_HEIGHT)>0 &&
                fwrite(pixels,3,(size_t)CHIRKY_FRAMEBUFFER_WIDTH*CHIRKY_FRAMEBUFFER_HEIGHT,image)==
                    (size_t)CHIRKY_FRAMEBUFFER_WIDTH*CHIRKY_FRAMEBUFFER_HEIGHT;
            if(image && fclose(image))ok=false;
            if(!ok){fprintf(stderr,"chirky-play: cannot write %s\n",path);return 2;}
            written++;
        }
    }
    bool ok=!fclose(frames);
    ok=!fclose(sound_log) && ok;sound_log=NULL;
    ok=!fclose(keys) && ok;
    int status=0;
    if(!scenario)
        printf("chirky-play: %s, %lu frames, %u controller%s, %u image%s in %s, last frame %016" PRIx64 " (%s)\n",
            game_id?game_id:"launcher",total,device_count,device_count==1?"":"s",written,written==1?"":"s",out,hash,screen_name());
    else if(!reference.present) {
        printf("new   %s: %lu frames, no reference yet\n",scenario,total);status=1;
    } else if(mismatch) {
        printf("FAIL  %s: first differing frame %lu of %lu\n",scenario,first_difference,total);status=1;
    } else if(reference.count!=total) {
        printf("FAIL  %s: %lu frames, the reference has %lu\n",scenario,total,reference.count);status=1;
    } else {
        char theirs[1200];
        snprintf(path,sizeof(path),"%s/sounds.txt",out);snprintf(theirs,sizeof(theirs),"%s/sounds.txt",scenario);
        if(!same_file(path,theirs)){printf("FAIL  %s: every frame matches, sound events differ\n",scenario);status=1;}
        else printf("ok    %s: %lu frames\n",scenario,total);
    }
    free(reference.lines);free(scenario_input);
    unload_service(NULL);
    splash_free(&art);image_cache_clear(&images,&renderer);
    asset_store_destroy(assets);ui_gpu_destroy(&ui,&renderer);rect_renderer_destroy(&renderer);
    for(int i=0;i<MAX_SAVES;i++)free(saves[i].data);
    free(pixels);
    return ok?status:2;
}
