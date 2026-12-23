#include "link.h"
#include "save_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool reserve(struct link_text *t,size_t more)
{
    if(t->failed)return false;
    if(t->size+more+1<=t->capacity)return true;
    size_t capacity=t->capacity?t->capacity:256;
    while(capacity<t->size+more+1)capacity*=2;
    char *data=realloc(t->data,capacity);
    if(!data){t->failed=true;return false;}
    t->data=data;t->capacity=capacity;return true;
}
void link_text_add(struct link_text *t,const char *text,size_t length)
{
    if(!reserve(t,length))return;
    memcpy(t->data+t->size,text,length);t->size+=length;t->data[t->size]=0;
}
void link_text_format(struct link_text *t,const char *format,...)
{
    va_list args,again;va_start(args,format);va_copy(again,args);
    int length=vsnprintf(NULL,0,format,args);va_end(args);
    if(length>=0 && reserve(t,(size_t)length)) {
        vsnprintf(t->data+t->size,(size_t)length+1,format,again);t->size+=(size_t)length;
    }
    va_end(again);
}
void link_text_string(struct link_text *t,const char *text,size_t length)
{
    size_t start=0;
    link_text_add(t,"\"",1);
    for(size_t i=0;i<length;i++) {
        unsigned char c=(unsigned char)text[i];
        if(c>=32 && c!='"' && c!='\\')continue;
        link_text_add(t,text+start,i-start);start=i+1;
        if(c=='\n')link_text_add(t,"\\n",2);
        else if(c<32)link_text_format(t,"\\u%04x",c);
        else link_text_format(t,"\\%c",c);
    }
    link_text_add(t,text+start,length-start);
    link_text_add(t,"\"",1);
}
void link_text_free(struct link_text *t) { free(t->data);*t=(struct link_text){0}; }
static void text(struct link_text *t,const char *value) { link_text_add(t,value,strlen(value)); }
static void string(struct link_text *t,const char *value) { link_text_string(t,value?value:"",value?strlen(value):0); }

static const char DIGITS[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static void base64(struct link_text *t,const unsigned char *bytes,size_t size)
{
    if(!reserve(t,(size+2)/3*4))return;
    char *out=t->data+t->size;
    for(size_t i=0;i<size;i+=3) {
        unsigned v=(unsigned)bytes[i]<<16 | (i+1<size?(unsigned)bytes[i+1]<<8:0) | (i+2<size?bytes[i+2]:0);
        *out++=DIGITS[v>>18];*out++=DIGITS[v>>12&63];
        *out++=i+1<size?DIGITS[v>>6&63]:'=';*out++=i+2<size?DIGITS[v&63]:'=';
    }
    t->size=(size_t)(out-t->data);t->data[t->size]=0;
}
/* The number of bytes written, or -1 for text that is not base64 or that
   holds more than capacity. */
static long unbase64(const char *value,size_t length,unsigned char *out,size_t capacity)
{
    unsigned bits=0,held=0;size_t size=0;
    for(size_t i=0;i<length && value[i]!='=';i++) {
        const char *digit=value[i]?memchr(DIGITS,value[i],64):NULL;
        if(!digit)return -1;
        bits=bits<<6|(unsigned)(digit-DIGITS);held+=6;
        if(held<8)continue;
        held-=8;
        if(size>=capacity)return -1;
        out[size++]=(unsigned char)(bits>>held);
    }
    return (long)size;
}

/* The value of a top-level member of one JSON object. For a string, what is
   between its quotes, still escaped. */
static bool member(const char *json,size_t size,const char *key,const char **value,size_t *length,bool *is_string)
{
    size_t i=0,key_length=strlen(key);int depth=0;
    while(i<size) {
        char c=json[i];
        if(c!='"') {
            if(c=='{' || c=='[')depth++;
            else if(c=='}' || c==']')depth--;
            i++;continue;
        }
        size_t start=++i;
        while(i<size && json[i]!='"')i+=json[i]=='\\'?2:1;
        if(i>=size)return false;
        size_t end=i++,at=i;
        while(at<size && (json[at]==' ' || json[at]=='\t'))at++;
        if(depth!=1 || at>=size || json[at]!=':')continue; /* a value, or a deeper key */
        if(end-start!=key_length || memcmp(json+start,key,key_length)){i=at+1;continue;}
        do at++; while(at<size && (json[at]==' ' || json[at]=='\t'));
        if(at<size && json[at]=='"') {
            start=++at;
            while(at<size && json[at]!='"')at+=json[at]=='\\'?2:1;
            if(at>=size)return false;
            *is_string=true;
        } else {
            start=at;
            while(at<size && !strchr(",}] \t\r\n",json[at]) && json[at])at++;
            *is_string=false;
        }
        *value=json+start;*length=at-start;
        return true;
    }
    return false;
}
/* A command is plain text; nothing the workshop sends needs \u. */
static bool unescape(const char *value,size_t length,char *out,size_t capacity)
{
    size_t size=0;
    for(size_t i=0;i<length;i++) {
        char c=value[i];
        if(c=='\\') {
            if(++i>=length)return false;
            c=value[i];
            if(c!='"' && c!='\\' && c!='/')return false;
        }
        if((unsigned char)c<32 || size+1>=capacity)return false;
        out[size++]=c;
    }
    out[size]=0;return true;
}

static bool fail(struct chirky_link *l,const char *format,...)
{
    va_list args;va_start(args,format);vsnprintf(l->error,sizeof(l->error),format,args);va_end(args);
    return false;
}
static bool cannot(struct chirky_link *l,const char *what) { return fail(l,"This console cannot %s",what); }
/* A game by its id, whether or not its row is shown. */
static const struct launcher_item *game_item(const struct chirky_console *c,const char *id)
{
    for(int i=0;i<c->launcher.count;i++)
        if(c->launcher.items[i].action>=0 && !strcmp(c->launcher.items[i].id,id))return &c->launcher.items[i];
    return NULL;
}
static const char *running_game(const struct chirky_console *c)
{
    if(!c->loading && !c->game_active)return "";
    for(int i=0;i<c->launcher.count;i++)
        if(c->launcher.items[i].action>=0 && c->launcher.items[i].action==c->game)return c->launcher.items[i].id;
    return "";
}

bool chirky_link_command(struct chirky_link *l,const char *command,unsigned request,
    const void *data,size_t size,struct link_text *reply)
{
    struct chirky_console *c=l->console;const struct link_services *s=&l->services;void *host=s->context;
    char line[256];const char *word[4]={"","","",""};int words=0;
    l->error[0]=0;
    if(strlen(command)>=sizeof(line))return fail(l,"Command too long");
    strcpy(line,command);
    for(char *at=line;words<4;) {
        word[words++]=at;at=strchr(at,' ');
        if(!at)break;
        *at++=0;
    }
    const char *verb=word[0],*a=word[1],*b=word[2],*d=word[3];
#define IS(name,count) (!strcmp(verb,name) && words==(count))
    if(IS("menu",1)){chirky_console_home(c,false);return true;}
    if(IS("launch",2)) {
        const struct launcher_item *item=game_item(c,a);
        if(!item)return fail(l,"No game named \"%s\"",a);
        return chirky_console_launch(c,item->action,item->settings) || fail(l,"Could not load %s",a);
    }
    if(IS("settings",2) && !strcmp(a,"input")){chirky_console_open(c,CONSOLE_INPUT);return true;}
    if(IS("settings",2) && !strcmp(a,"display")) {
        if(!(c->capabilities&CONSOLE_CAN_DISPLAY))return cannot(l,"change its display area");
        chirky_console_open(c,CONSOLE_DISPLAY);return true;
    }
    if(IS("refresh",1))return s->refresh?s->refresh(host) || fail(l,"Could not read the build"):cannot(l,"read its build again");
    if(IS("reload",1))return s->reload?s->reload(host) || fail(l,"Could not reload"):cannot(l,"reload");
    if(IS("restart",1))return s->restart?s->restart(host) || fail(l,"Could not restart"):cannot(l,"restart itself");
    if(IS("update",1))return s->update?s->update(host) || fail(l,"Could not update"):cannot(l,"update itself: it is given a build by a deploy");
    if(IS("launcher-reload",1))
        return s->launcher_reload?s->launcher_reload(host) || fail(l,"Could not read the launcher's menu"):cannot(l,"reload its launcher");
    if(IS("snapshot",1))return s->snapshot?s->snapshot(host,request) || fail(l,"No frame to capture"):cannot(l,"capture a frame");
    if(IS("timing",2) && (!strcmp(a,"on") || !strcmp(a,"off")))
        return s->timing?s->timing(host,!strcmp(a,"on")) || fail(l,"Could not change frame timing"):cannot(l,"show frame timing");
    if(IS("tv",2) || IS("sound",2))
        return s->setting?s->setting(host,verb,a) || fail(l,"This console has no %s setting \"%s\"",verb,a):cannot(l,"change that setting");
    if(!strcmp(verb,"capture") && (words==2 || words==3)) {
        char *end;unsigned long frames=strtoul(a,&end,10);
        if(end==a || *end || frames<1 || frames>1800 || strlen(b)>32 || strspn(b,"0123456789abcdef")!=strlen(b))
            return fail(l,"capture takes 1 to 1800 frames and an optional hexadecimal id");
        return s->capture?s->capture(host,(unsigned)frames,b) || fail(l,"Capture refused: one at a time"):cannot(l,"record frames");
    }
    if(IS("quit",1))return s->stop?s->stop(host,false):cannot(l,"be stopped this way");
    if(IS("poweroff",1))return s->stop?s->stop(host,true):cannot(l,"power down");
    if(IS("saves",2)) {
        enum { NAMES=16384 };
        if(!chirky_save_name(a))return fail(l,"\"%s\" is not a game's name",a);
        if(!s->save_list)return cannot(l,"list saves");
        char *names=malloc(NAMES);
        if(!names)return fail(l,"Out of memory");
        size_t length=s->save_list(host,a,names,NAMES-1);names[length<NAMES?length:NAMES-1]=0;
        text(reply,",\"records\":[");
        bool first=true;
        for(char *at=names;*at;) {
            char *end=strchr(at,'\n'),*space=strchr(at,' ');
            if(!end)break;
            *end=0;
            if(space && space<end) {
                *space=0;
                if(!first)text(reply,",");
                first=false;
                text(reply,"{\"name\":");string(reply,at);
                link_text_format(reply,",\"size\":%lu}",strtoul(space+1,NULL,10));
            }
            at=end+1;
        }
        text(reply,"]");free(names);
        return true;
    }
    if(IS("save",4) && chirky_save_name(b) && chirky_save_name(d)) {
        if(!strcmp(a,"get")) {
            if(!s->save_read)return cannot(l,"read saves");
            unsigned char *record=malloc(CHIRKY_SAVE_LIMIT);
            if(!record)return fail(l,"Out of memory");
            size_t length=s->save_read(host,b,d,record,CHIRKY_SAVE_LIMIT);
            if(length){text(reply,",\"data\":\"");base64(reply,record,length);text(reply,"\"");}
            free(record);
            return length || fail(l,"%s has no record named \"%s\"",b,d);
        }
        if(!strcmp(a,"put")) {
            if(!s->save_write)return cannot(l,"write saves");
            if(!data || !size)return fail(l,"save put needs the record's bytes");
            return s->save_write(host,b,d,data,size) || fail(l,"Could not write %s/%s",b,d);
        }
        if(!strcmp(a,"clear")) {
            if(!s->save_clear)return cannot(l,"clear saves");
            return s->save_clear(host,b,d) || fail(l,"%s has no record named \"%s\"",b,d);
        }
    }
#undef IS
    return fail(l,"Unknown command \"%s\"",command);
}

void chirky_link_receive(struct chirky_link *l,const char *line,size_t length,struct link_text *out)
{
    const char *value;size_t size;bool is_string;
    if(!member(line,length,"type",&value,&size,&is_string) || !is_string || size!=7 || memcmp(value,"command",7))return;
    unsigned id=0;
    if(member(line,length,"id",&value,&size,&is_string) && !is_string)
        for(size_t i=0;i<size && value[i]>='0' && value[i]<='9';i++)id=id*10+(unsigned)(value[i]-'0');
    struct link_text reply={0};unsigned char *data=NULL;long data_size=0;char command[256];bool ok;
    if(!member(line,length,"command",&value,&size,&is_string) || !is_string || !unescape(value,size,command,sizeof(command)))
        ok=fail(l,"A command message needs a command of plain text");
    else {
        if(member(line,length,"data",&value,&size,&is_string) && is_string) {
            data=malloc(CHIRKY_SAVE_LIMIT);
            data_size=data?unbase64(value,size,data,CHIRKY_SAVE_LIMIT):-1;
        }
        ok=data_size<0?fail(l,"The data is not base64 of at most %u bytes",CHIRKY_SAVE_LIMIT)
            :chirky_link_command(l,command,id,data,(size_t)data_size,&reply);
        if(ok && reply.failed)ok=fail(l,"Out of memory");
    }
    link_text_format(out,"{\"type\":\"result\",\"id\":%u,\"ok\":%s",id,ok?"true":"false");
    if(ok && reply.size)link_text_add(out,reply.data,reply.size);
    if(!ok){text(out,",\"error\":");string(out,l->error);}
    text(out,"}\n");
    free(data);link_text_free(&reply);
}

void chirky_link_hello(struct chirky_link *l,struct link_text *out)
{
    link_text_format(out,"{\"type\":\"hello\",\"link\":%d,\"target\":\"%s\",\"name\":",
        CHIRKY_LINK_VERSION,l->services.target?l->services.target:"");
    string(out,l->console->device_name);text(out,",\"build\":");string(out,l->console->build);
    if(l->services.hello)l->services.hello(l->services.context,out);
    text(out,"}\n");
}
void chirky_link_status(struct chirky_link *l,struct link_text *out)
{
    static const char *const modes[]={"launcher","settings","input","setup","test","display","game","paused"};
    const struct chirky_console *c=l->console;enum console_screen screen=chirky_console_screen(c);
    link_text_format(out,"{\"type\":\"status\",\"mode\":\"%s\",\"game\":\"%s\",\"loading\":%s,\"name\":",
        modes[screen],running_game(c),c->loading?"true":"false");
    string(out,c->device_name);text(out,",\"build\":");string(out,c->build);
    if(l->services.status)l->services.status(l->services.context,out);
    text(out,"}\n");
    l->told_screen=(int)screen;l->told_game=c->game;l->told_loading=c->loading;l->told=true;
    snprintf(l->told_build,sizeof(l->told_build),"%s",c->build?c->build:"");
}
bool chirky_link_changed(const struct chirky_link *l)
{
    const struct chirky_console *c=l->console;
    return !l->told || l->told_screen!=(int)chirky_console_screen(c) || l->told_game!=c->game || l->told_loading!=c->loading ||
        strncmp(l->told_build,c->build?c->build:"",sizeof(l->told_build)-1);
}
void chirky_link_log(struct link_text *out,const char *value,size_t length)
{
    text(out,"{\"type\":\"log\",\"text\":");link_text_string(out,value,length);text(out,"}\n");
}
void chirky_link_snapshot(struct link_text *out,unsigned id,unsigned width,unsigned height,
    const unsigned char *pixels,unsigned bytes_per_pixel,bool bottom_first)
{
    link_text_format(out,"{\"type\":\"snapshot\",\"id\":%u,\"width\":%u,\"height\":%u,\"data\":\"",id,width,height);
    /* A row of whole pixels is a whole number of base64 groups. */
    unsigned char *row=malloc((size_t)width*3+1);
    if(!row)out->failed=true;
    for(unsigned y=0;y<height && row;y++) {
        const unsigned char *from=pixels+(size_t)(bottom_first?height-1-y:y)*width*bytes_per_pixel;
        for(unsigned x=0;x<width;x++)memcpy(row+(size_t)x*3,from+(size_t)x*bytes_per_pixel,3);
        base64(out,row,(size_t)width*3);
    }
    free(row);
    text(out,"\"}\n");
}
void chirky_link_profile(struct link_text *out,const char *id,const char *json,size_t size)
{
    text(out,"{\"type\":\"profile\",\"id\":");string(out,id);text(out,",\"profile\":");
    if(reserve(out,size)) {
        for(size_t i=0;i<size;i++)out->data[out->size++]=json[i]=='\n' || json[i]=='\r'?' ':json[i];
        out->data[out->size]=0;
    }
    text(out,"}\n");
}
