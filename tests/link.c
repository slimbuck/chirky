/* The link's messages and commands, on a console with no host behind it. */
#include "link.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct fixture {
    struct chirky_console console;struct chirky_link link;
    int loads,unloads,reloads,updates,snapshots,stops;unsigned snapshot_id;bool load_ok,timing,power;
    char setting[32],record[64];size_t record_size;
};
static bool load(void *context,int index){struct fixture *f=context;assert(index==0 || index==1);f->loads++;return f->load_ok;}
static void unload(void *context){((struct fixture *)context)->unloads++;}
static void hello(void *context,struct link_text *out){(void)context;link_text_format(out,",\"driver\":\"test\"");}
static void status(void *context,struct link_text *out){(void)context;link_text_format(out,",\"pid\":7,\"width\":320");}
static bool reload(void *context){((struct fixture *)context)->reloads++;return true;}
static bool refresh(void *context){((struct fixture *)context)->console.build="def5678";return true;}
static bool update(void *context){((struct fixture *)context)->updates++;return true;}
static bool snapshot(void *context,unsigned id){struct fixture *f=context;f->snapshots++;f->snapshot_id=id;return true;}
static bool timing(void *context,bool on){((struct fixture *)context)->timing=on;return true;}
static bool setting(void *context,const char *key,const char *value)
{
    struct fixture *f=context;
    if(strcmp(key,"tv") || strcmp(value,"sony"))return false;
    snprintf(f->setting,sizeof(f->setting),"%s=%s",key,value);return true;
}
static bool stop(void *context,bool power){struct fixture *f=context;f->stops++;f->power=power;return true;}
/* One record, "progress", of the game "alpha". */
static size_t save_list(void *context,const char *game,char *out,size_t capacity)
{
    struct fixture *f=context;
    if(strcmp(game,"alpha") || !f->record_size)return 0;
    return (size_t)snprintf(out,capacity,"progress %zu\n",f->record_size);
}
static size_t save_read(void *context,const char *game,const char *key,void *data,size_t capacity)
{
    struct fixture *f=context;
    if(strcmp(game,"alpha") || strcmp(key,"progress") || f->record_size>capacity)return 0;
    memcpy(data,f->record,f->record_size);return f->record_size;
}
static bool save_write(void *context,const char *game,const char *key,const void *data,size_t size)
{
    struct fixture *f=context;
    if(strcmp(game,"alpha") || strcmp(key,"progress") || size>sizeof(f->record))return false;
    memcpy(f->record,data,size);f->record_size=size;return true;
}
static bool save_clear(void *context,const char *game,const char *key)
{
    struct fixture *f=context;
    if(strcmp(game,"alpha") || strcmp(key,"progress") || !f->record_size)return false;
    f->record_size=0;return true;
}
static void init(struct fixture *f)
{
    memset(f,0,sizeof(*f));f->load_ok=true;
    f->console.services=(struct console_services){.context=f,.load=load,.unload=unload};
    f->console.device_name="test.local";f->console.build="abc1234+9f0e";
    const struct console_game games[]={{"alpha","Alpha",false},{"probe","Probe",true}};
    chirky_console_catalog(&f->console,games,2,CONSOLE_CAN_DISPLAY);
    f->link=(struct chirky_link){.console=&f->console,.services={.context=f,.target="pi",.hello=hello,.status=status,
        .refresh=refresh,.reload=reload,.snapshot=snapshot,.timing=timing,.setting=setting,.stop=stop,
        .save_list=save_list,.save_read=save_read,.save_write=save_write,.save_clear=save_clear}};
}
/* What the console answers to one line. The text is the caller's to free. */
static char *answer(struct fixture *f,const char *line)
{
    struct link_text out={0};
    chirky_link_receive(&f->link,line,strlen(line),&out);
    assert(!out.failed);
    return out.data?out.data:calloc(1,1);
}
static void expect(struct fixture *f,const char *line,const char *reply)
{
    char *got=answer(f,line);
    if(strcmp(got,reply)){fprintf(stderr,"sent     %s\nexpected %sgot      %s",line,reply,got);abort();}
    free(got);
}

int main(void)
{
    struct fixture f;init(&f);
    struct link_text out={0};

    chirky_link_hello(&f.link,&out);
    assert(!strcmp(out.data,"{\"type\":\"hello\",\"link\":1,\"target\":\"pi\",\"name\":\"test.local\",\"build\":\"abc1234+9f0e\",\"driver\":\"test\"}\n"));
    out.size=0;
    assert(chirky_link_changed(&f.link));
    chirky_link_status(&f.link,&out);
    assert(!strcmp(out.data,"{\"type\":\"status\",\"mode\":\"launcher\",\"game\":\"\",\"loading\":false,\"name\":\"test.local\",\"build\":\"abc1234+9f0e\",\"pid\":7,\"width\":320}\n"));
    assert(!chirky_link_changed(&f.link));

    /* A game by id, from any screen; the status then names it. */
    expect(&f,"{\"type\":\"command\",\"id\":3,\"command\":\"launch alpha\"}","{\"type\":\"result\",\"id\":3,\"ok\":true}\n");
    assert(f.loads==1 && f.console.loading && chirky_link_changed(&f.link));
    out.size=0;chirky_link_status(&f.link,&out);
    assert(strstr(out.data,"\"mode\":\"launcher\",\"game\":\"alpha\",\"loading\":true"));
    chirky_console_loaded(&f.console,true);
    assert(chirky_link_changed(&f.link));
    out.size=0;chirky_link_status(&f.link,&out);
    assert(strstr(out.data,"\"mode\":\"game\",\"game\":\"alpha\",\"loading\":false") && !chirky_link_changed(&f.link));
    /* A diagnostic is a game too, reached through Settings. */
    expect(&f,"{\"type\":\"command\",\"id\":4,\"command\":\"launch probe\"}","{\"type\":\"result\",\"id\":4,\"ok\":true}\n");
    assert(f.loads==2 && f.console.diagnostic && f.console.game==1);
    expect(&f,"{\"type\":\"command\",\"id\":5,\"command\":\"launch nothing\"}",
        "{\"type\":\"result\",\"id\":5,\"ok\":false,\"error\":\"No game named \\\"nothing\\\"\"}\n");
    f.load_ok=false;
    expect(&f,"{\"type\":\"command\",\"id\":6,\"command\":\"launch alpha\"}",
        "{\"type\":\"result\",\"id\":6,\"ok\":false,\"error\":\"Could not load alpha\"}\n");
    f.load_ok=true;
    expect(&f,"{\"id\":7,\"command\":\"menu\",\"type\":\"command\"}","{\"type\":\"result\",\"id\":7,\"ok\":true}\n");
    assert(chirky_console_screen(&f.console)==SCREEN_LAUNCHER);
    out.size=0;chirky_link_status(&f.link,&out);
    assert(strstr(out.data,"\"game\":\"\""));
    expect(&f,"{\"type\":\"command\",\"id\":8,\"command\":\"settings display\"}","{\"type\":\"result\",\"id\":8,\"ok\":true}\n");
    assert(chirky_console_screen(&f.console)==SCREEN_DISPLAY);
    expect(&f,"{\"type\":\"command\",\"id\":9,\"command\":\"settings input\"}","{\"type\":\"result\",\"id\":9,\"ok\":true}\n");
    assert(chirky_console_screen(&f.console)==SCREEN_INPUT);

    /* What the host does. */
    expect(&f,"{\"type\":\"command\",\"id\":10,\"command\":\"reload\"}","{\"type\":\"result\",\"id\":10,\"ok\":true}\n");
    expect(&f,"{\"type\":\"command\",\"id\":11,\"command\":\"snapshot\"}","{\"type\":\"result\",\"id\":11,\"ok\":true}\n");
    assert(f.reloads==1 && f.snapshots==1 && f.snapshot_id==11);
    expect(&f,"{\"type\":\"command\",\"id\":12,\"command\":\"timing on\"}","{\"type\":\"result\",\"id\":12,\"ok\":true}\n");
    assert(f.timing);
    expect(&f,"{\"type\":\"command\",\"id\":13,\"command\":\"tv sony\"}","{\"type\":\"result\",\"id\":13,\"ok\":true}\n");
    assert(!strcmp(f.setting,"tv=sony"));
    expect(&f,"{\"type\":\"command\",\"id\":14,\"command\":\"tv other\"}",
        "{\"type\":\"result\",\"id\":14,\"ok\":false,\"error\":\"This console has no tv setting \\\"other\\\"\"}\n");
    expect(&f,"{\"type\":\"command\",\"id\":15,\"command\":\"poweroff\"}","{\"type\":\"result\",\"id\":15,\"ok\":true}\n");
    assert(f.stops==1 && f.power);
    /* A build installed under a running console: it says which it is now. */
    out.size=0;chirky_link_status(&f.link,&out);assert(!chirky_link_changed(&f.link));
    expect(&f,"{\"type\":\"command\",\"id\":30,\"command\":\"refresh\"}","{\"type\":\"result\",\"id\":30,\"ok\":true}\n");
    assert(chirky_link_changed(&f.link));
    out.size=0;chirky_link_status(&f.link,&out);
    assert(strstr(out.data,"\"build\":\"def5678\"") && !chirky_link_changed(&f.link));
    expect(&f,"{\"type\":\"command\",\"id\":31,\"command\":\"restart\"}",
        "{\"type\":\"result\",\"id\":31,\"ok\":false,\"error\":\"This console cannot restart itself\"}\n");
    /* A console that is given its builds says so; one that fetches its own
       is told to, and the answer is that it has started, not that it is done. */
    expect(&f,"{\"type\":\"command\",\"id\":32,\"command\":\"update\"}",
        "{\"type\":\"result\",\"id\":32,\"ok\":false,\"error\":\"This console cannot update itself: it is given a build by a deploy\"}\n");
    f.link.services.update=update;
    expect(&f,"{\"type\":\"command\",\"id\":33,\"command\":\"update\"}","{\"type\":\"result\",\"id\":33,\"ok\":true}\n");
    assert(f.updates==1);
    expect(&f,"{\"type\":\"command\",\"id\":34,\"command\":\"update now\"}",
        "{\"type\":\"result\",\"id\":34,\"ok\":false,\"error\":\"Unknown command \\\"update now\\\"\"}\n");
    f.link.services.update=NULL;
    /* A host that cannot says so; nothing is half done. */
    expect(&f,"{\"type\":\"command\",\"id\":16,\"command\":\"launcher-reload\"}",
        "{\"type\":\"result\",\"id\":16,\"ok\":false,\"error\":\"This console cannot reload its launcher\"}\n");
    expect(&f,"{\"type\":\"command\",\"id\":17,\"command\":\"capture 60 ab12\"}",
        "{\"type\":\"result\",\"id\":17,\"ok\":false,\"error\":\"This console cannot record frames\"}\n");
    expect(&f,"{\"type\":\"command\",\"id\":18,\"command\":\"capture 0\"}",
        "{\"type\":\"result\",\"id\":18,\"ok\":false,\"error\":\"capture takes 1 to 1800 frames and an optional hexadecimal id\"}\n");
    expect(&f,"{\"type\":\"command\",\"id\":19,\"command\":\"dance\"}",
        "{\"type\":\"result\",\"id\":19,\"ok\":false,\"error\":\"Unknown command \\\"dance\\\"\"}\n");
    expect(&f,"{\"type\":\"command\",\"id\":20,\"command\":\"menu now\"}",
        "{\"type\":\"result\",\"id\":20,\"ok\":false,\"error\":\"Unknown command \\\"menu now\\\"\"}\n");

    /* Saves go through the console's own store. "aGVsbG8h" is "hello!". */
    expect(&f,"{\"type\":\"command\",\"id\":21,\"command\":\"saves alpha\"}","{\"type\":\"result\",\"id\":21,\"ok\":true,\"records\":[]}\n");
    expect(&f,"{\"type\":\"command\",\"id\":22,\"command\":\"save put alpha progress\",\"data\":\"aGVsbG8h\"}","{\"type\":\"result\",\"id\":22,\"ok\":true}\n");
    assert(f.record_size==6 && !memcmp(f.record,"hello!",6));
    expect(&f,"{\"type\":\"command\",\"id\":23,\"command\":\"saves alpha\"}",
        "{\"type\":\"result\",\"id\":23,\"ok\":true,\"records\":[{\"name\":\"progress\",\"size\":6}]}\n");
    expect(&f,"{\"type\":\"command\",\"id\":24,\"command\":\"save get alpha progress\"}","{\"type\":\"result\",\"id\":24,\"ok\":true,\"data\":\"aGVsbG8h\"}\n");
    /* Padding both ways: "hi" is "aGk=". */
    expect(&f,"{\"type\":\"command\",\"id\":25,\"command\":\"save put alpha progress\",\"data\":\"aGk=\"}","{\"type\":\"result\",\"id\":25,\"ok\":true}\n");
    assert(f.record_size==2);
    expect(&f,"{\"type\":\"command\",\"id\":26,\"command\":\"save get alpha progress\"}","{\"type\":\"result\",\"id\":26,\"ok\":true,\"data\":\"aGk=\"}\n");
    expect(&f,"{\"type\":\"command\",\"id\":27,\"command\":\"save put alpha progress\"}",
        "{\"type\":\"result\",\"id\":27,\"ok\":false,\"error\":\"save put needs the record's bytes\"}\n");
    expect(&f,"{\"type\":\"command\",\"id\":28,\"command\":\"save put alpha progress\",\"data\":\"not base64!\"}",
        "{\"type\":\"result\",\"id\":28,\"ok\":false,\"error\":\"The data is not base64 of at most 65536 bytes\"}\n");
    assert(f.record_size==2);
    expect(&f,"{\"type\":\"command\",\"id\":29,\"command\":\"save get alpha ../progress\"}",
        "{\"type\":\"result\",\"id\":29,\"ok\":false,\"error\":\"Unknown command \\\"save get alpha ../progress\\\"\"}\n");
    expect(&f,"{\"type\":\"command\",\"id\":30,\"command\":\"save clear alpha progress\"}","{\"type\":\"result\",\"id\":30,\"ok\":true}\n");
    expect(&f,"{\"type\":\"command\",\"id\":31,\"command\":\"save clear alpha progress\"}",
        "{\"type\":\"result\",\"id\":31,\"ok\":false,\"error\":\"alpha has no record named \\\"progress\\\"\"}\n");

    /* What this console does not know, it leaves alone: a newer workshop
       must still be able to reach it. Broken lines change nothing. */
    expect(&f,"{\"type\":\"update\",\"id\":40,\"files\":[\"a\"]}","");
    expect(&f,"{\"note\":{\"type\":\"command\",\"command\":\"poweroff\"},\"type\":\"note\"}","");
    expect(&f,"","");expect(&f,"{\"type\":\"command","");expect(&f,"launch alpha","");
    expect(&f,"{\"type\":\"command\",\"id\":41}",
        "{\"type\":\"result\",\"id\":41,\"ok\":false,\"error\":\"A command message needs a command of plain text\"}\n");
    expect(&f,"{\"type\":\"command\",\"id\":42,\"command\":\"menu\\u0000\"}",
        "{\"type\":\"result\",\"id\":42,\"ok\":false,\"error\":\"A command message needs a command of plain text\"}\n");
    assert(f.stops==1);

    /* The same commands, as the Pi's control pipe gives them. */
    struct link_text reply={0};
    assert(chirky_link_command(&f.link,"launch alpha",0,NULL,0,&reply) && f.console.game==0);
    assert(!chirky_link_command(&f.link,"launch",0,NULL,0,&reply) && strstr(f.link.error,"Unknown command"));
    link_text_free(&reply);

    /* A frame: two pixels by two, bottom row first, four bytes each. */
    const unsigned char pixels[]={1,2,3,255, 4,5,6,255,  7,8,9,255, 10,11,12,255};
    out.size=0;chirky_link_snapshot(&out,5,2,2,pixels,4,true);
    assert(!strcmp(out.data,"{\"type\":\"snapshot\",\"id\":5,\"width\":2,\"height\":2,\"data\":\"BwgJCgsMAQIDBAUG\"}\n"));
    out.size=0;chirky_link_snapshot(&out,6,2,1,(const unsigned char[]){1,2,3,4,5,6},3,false);
    assert(!strcmp(out.data,"{\"type\":\"snapshot\",\"id\":6,\"width\":2,\"height\":1,\"data\":\"AQIDBAUG\"}\n"));

    out.size=0;chirky_link_log(&out,"Cannot load \"x\\y\"\tnow",21);
    assert(!strcmp(out.data,"{\"type\":\"log\",\"text\":\"Cannot load \\\"x\\\\y\\\"\\u0009now\"}\n"));
    out.size=0;chirky_link_profile(&out,"ab12","{\"frames\":2,\n\"valid\":true}\n",27);
    assert(!strcmp(out.data,"{\"type\":\"profile\",\"id\":\"ab12\",\"profile\":{\"frames\":2, \"valid\":true} }\n"));
    link_text_free(&out);
    puts("link: ok");
    return 0;
}
