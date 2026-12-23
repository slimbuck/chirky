#ifndef CHIRKY_LINK_H
#define CHIRKY_LINK_H
/* The developer's link to a console (docs/workshop.md, stage 3).

   One JSON object on one line, each way. The console sends

     {"type":"hello","link":1,"target":"pi","name":...,"build":...,...}
     {"type":"status","mode":"game","game":"bb-town","loading":false,...}
     {"type":"log","text":"Started game: Buttonbrook"}
     {"type":"result","id":7,"ok":true,...}
     {"type":"result","id":7,"ok":false,"error":"No game named x"}
     {"type":"snapshot","id":8,"width":320,"height":240,"data":"<base64>"}
     {"type":"profile","id":"<request>","profile":{...}}

   and takes

     {"type":"command","id":7,"command":"launch bb-town"}
     {"type":"command","id":9,"command":"save put bb-town progress","data":"<base64>"}

   A line of a type this console does not know is ignored, so a newer
   workshop can still reach an older console. Everything here is the same on
   every host; a host supplies how its bytes travel and the services below.
   The link is for the workshop. It is not a game's network transport. */
#include "console.h"
#include <stdarg.h>

#define CHIRKY_LINK_VERSION 1
/* The longest line a console takes: one save record as base64, and room. */
#define CHIRKY_LINK_LINE 131072u

/* Text that grows as it is written. failed: memory ran out; the text is
   then not to be sent. */
struct link_text { char *data; size_t size,capacity; bool failed; };
void link_text_add(struct link_text *,const char *text,size_t length);
void link_text_format(struct link_text *,const char *format,...);
/* A JSON string: quoted, with what must be escaped escaped. */
void link_text_string(struct link_text *,const char *text,size_t length);
void link_text_free(struct link_text *);

/* What differs between hosts. A host leaves out what it cannot do; the
   command then answers that this console cannot do it. Each returns false
   when it did not happen. */
struct link_services {
    void *context;
    const char *target; /* "pi" or "web" */
    /* This host's own members of a hello and of a status, each written as
       ,"key":value */
    void (*hello)(void *,struct link_text *);
    void (*status)(void *,struct link_text *);
    /* Read again which build is installed here, and say so. Nothing on
       screen changes. */
    bool (*refresh)(void *);
    /* refresh, and start the running game again from its files as they are
       now: its code and its data. */
    bool (*reload)(void *);
    /* Start the console itself again. A host whose console is restarted
       from outside (a Pi's, by its service) leaves this out. */
    bool (*restart)(void *);
    /* Take the build this console's site serves now, and start again the
       least that runs it. A host that is given its builds (a Pi, by a
       deploy) leaves this out. */
    bool (*update)(void *);
    /* Read the launcher's saved menu again. */
    bool (*launcher_reload)(void *);
    /* Send the next frame drawn as a snapshot message carrying this id. */
    bool (*snapshot)(void *,unsigned id);
    bool (*timing)(void *,bool on);
    /* A device setting by name: "tv" or "sound", and one of its ids. */
    bool (*setting)(void *,const char *key,const char *value);
    /* Record this many frames; the recording follows as a profile message. */
    bool (*capture)(void *,unsigned frames,const char *id);
    bool (*stop)(void *,bool power_off);
    /* The console's ordinary save store. list writes "name size\n" for each
       of a game's records and returns the length written. */
    size_t (*save_list)(void *,const char *game,char *out,size_t capacity);
    size_t (*save_read)(void *,const char *game,const char *key,void *data,size_t capacity);
    bool (*save_write)(void *,const char *game,const char *key,const void *data,size_t size);
    bool (*save_clear)(void *,const char *game,const char *key);
};
struct chirky_link {
    struct chirky_console *console;
    struct link_services services;
    /* What the last status said, for chirky_link_changed. */
    int told_screen,told_game;
    bool told_loading,told;
    char told_build[32];
    char error[160];
};

/* One command, written as a control line: "launch bb-town". request: the id
   a later message about it carries. data: the bytes the command brings, or
   NULL. reply: the result's own members, each written as ,"key":value.
   False with link->error set when it was not done. */
bool chirky_link_command(struct chirky_link *,const char *command,unsigned request,
    const void *data,size_t size,struct link_text *reply);
/* One line from the workshop. Appends the line that answers it, if any. */
void chirky_link_receive(struct chirky_link *,const char *line,size_t length,struct link_text *out);
/* Each of these appends one whole line, ending in a newline. */
void chirky_link_hello(struct chirky_link *,struct link_text *out);
void chirky_link_status(struct chirky_link *,struct link_text *out);
void chirky_link_log(struct link_text *out,const char *text,size_t length);
/* pixels: width*height of bytes_per_pixel (3 or 4) bytes, red first.
   bottom_first: as glReadPixels returns them. */
void chirky_link_snapshot(struct link_text *out,unsigned id,unsigned width,unsigned height,
    const unsigned char *pixels,unsigned bytes_per_pixel,bool bottom_first);
/* json: one JSON document, which may span lines. */
void chirky_link_profile(struct link_text *out,const char *id,const char *json,size_t size);
/* True when the screen, the game or its loading differs from what the last
   chirky_link_status said. Cheap enough for every frame. */
bool chirky_link_changed(const struct chirky_link *);
#endif
