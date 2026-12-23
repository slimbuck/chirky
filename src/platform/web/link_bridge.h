/* The developer's link in a browser (src/link.h). web/player.js carries the
   lines, and only when the workshop served the page; everything a line says
   is decided in src/link.c, as on a Pi. */
#include "link.h"
static struct chirky_link link;
static bool link_snapshot_wanted;
static unsigned link_snapshot_id;
EM_JS(void,link_send_lines,(const char *lines),{Module.onLinkSend(UTF8ToString(lines));});
EM_JS(void,link_start_again,(int game),{Module.onLinkRefresh(game);});
EM_JS(void,link_update_page,(int game),{Module.onLinkUpdate(game);});
EM_JS(void,link_restart_page,(void),{Module.onLinkRestart();});
EM_JS(void,link_agent,(char *out,int size),{stringToUTF8(navigator.userAgent,out,size);});
EM_JS(int,link_save_names,(const char *game,char *out,int size),{
    const names=Module.onSaveList(UTF8ToString(game));
    if(lengthBytesUTF8(names)>=size)return 0;
    stringToUTF8(names,out,size);return lengthBytesUTF8(names);
});
EM_JS(int,link_save_remove,(const char *game,const char *key),{
    return Module.onSaveClear(UTF8ToString(game),UTF8ToString(key))?1:0;
});
static void link_send(struct link_text *lines)
{
    if(!lines->failed && lines->size)link_send_lines(lines->data);
    link_text_free(lines);
}
static void link_hello_service(void *unused,struct link_text *out)
{
    (void)unused;
    const char *renderer=(const char *)glGetString(GL_RENDERER),*version=(const char *)glGetString(GL_VERSION);
    char driver[192],agent[256];
    snprintf(driver,sizeof(driver),"%s, %s",renderer?renderer:"unknown",version?version:"unknown");
    link_agent(agent,sizeof(agent));
    link_text_format(out,",\"driver\":");link_text_string(out,driver,strlen(driver));
    link_text_format(out,",\"agent\":");link_text_string(out,agent,strlen(agent));
}
static void link_status_service(void *unused,struct link_text *out)
{
    (void)unused;
    link_text_format(out,",\"width\":%d,\"height\":%d,\"viewport_width\":%d,\"viewport_height\":%d",
        CHIRKY_FRAMEBUFFER_WIDTH,CHIRKY_FRAMEBUFFER_HEIGHT,api.screen_width,api.screen_height);
}
/* A page runs one release (web/install.js), so which build it is does not
   change behind it: refresh has nothing to read again. reload starts the
   running game again from that release's files. */
static int link_running_game(void){return console.loading || console.game_active?console.game:-1;}
static bool link_refresh_service(void *unused){(void)unused;return true;}
static bool link_reload_service(void *unused){(void)unused;link_start_again(link_running_game());return true;}
/* The page takes the release its site serves now and reports back through
   web_link_build, or loads again when the console itself has changed. A
   game that changed starts again; its module loads beside the old one
   under its own name. */
static bool link_update_service(void *unused){(void)unused;link_update_page(link_running_game());return true;}
/* Console code is the page: it takes a new one by loading again. */
static bool link_restart_service(void *unused){(void)unused;link_restart_page();return true;}
static bool link_snapshot_service(void *unused,unsigned id)
{(void)unused;link_snapshot_wanted=true;link_snapshot_id=id;return true;}
static size_t link_save_list_service(void *unused,const char *game,char *out,size_t capacity)
{(void)unused;return (size_t)link_save_names(game,out,(int)capacity);}
static bool link_save_clear_service(void *unused,const char *game,const char *key)
{(void)unused;return link_save_remove(game,key)!=0;}
static void link_init(void)
{
    link=(struct chirky_link){.console=&console,.services={.target="web",
        .hello=link_hello_service,.status=link_status_service,.refresh=link_refresh_service,
        .reload=link_reload_service,.restart=link_restart_service,.update=link_update_service,
        .snapshot=link_snapshot_service,.save_list=link_save_list_service,
        .save_read=save_read_api,.save_write=save_write_api,.save_clear=link_save_clear_service}};
}
/* The frame just drawn, when a snapshot was asked for. */
static void link_frame(void)
{
    if(!link_snapshot_wanted)return;
    link_snapshot_wanted=false;
    unsigned char *pixels=malloc((size_t)CHIRKY_FRAMEBUFFER_WIDTH*CHIRKY_FRAMEBUFFER_HEIGHT*4);
    if(!pixels)return;
    glReadPixels(0,0,CHIRKY_FRAMEBUFFER_WIDTH,CHIRKY_FRAMEBUFFER_HEIGHT,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    struct link_text out={0};
    chirky_link_snapshot(&out,link_snapshot_id,CHIRKY_FRAMEBUFFER_WIDTH,CHIRKY_FRAMEBUFFER_HEIGHT,pixels,4,true);
    free(pixels);link_send(&out);
}
/* The page has reached the workshop: say who this is and what it shows. */
EMSCRIPTEN_KEEPALIVE void web_link_open(void)
{
    struct link_text out={0};
    chirky_link_hello(&link,&out);chirky_link_status(&link,&out);link_send(&out);
}
/* Once a frame while the link is open. */
EMSCRIPTEN_KEEPALIVE void web_link_poll(void)
{
    if(!chirky_link_changed(&link))return;
    struct link_text out={0};
    chirky_link_status(&link,&out);link_send(&out);
}
/* Which build the page now is. */
EMSCRIPTEN_KEEPALIVE void web_link_build(const char *build)
{
    snprintf(build_id,sizeof(build_id),"%s",build?build:"");
    web_link_poll();
}
EMSCRIPTEN_KEEPALIVE void web_link_receive(const char *line)
{
    struct link_text out={0};
    chirky_link_receive(&link,line,strlen(line),&out);link_send(&out);
    web_link_poll();
}
