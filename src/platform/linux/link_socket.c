#include "link_socket.h"
#include "link.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

/* A client that has stopped reading is dropped once this much waits for it. */
enum { OUT_LIMIT=4<<20, LOG_BACKLOG=16384, LOG_EVERY=8 };

static void drop(struct link_client *c)
{
    if(c->fd>=0)close(c->fd);
    free(c->in);free(c->out);
    *c=(struct link_client){.fd=-1};
}
static bool gone(ssize_t result)
{ return result==0 || (errno!=EAGAIN && errno!=EWOULDBLOCK && errno!=EINTR); }

bool link_socket_open(struct link_socket *s,const char *path)
{
    *s=(struct link_socket){.listener=-1,.log_fd=-1};
    for(int i=0;i<LINK_CLIENTS;i++)s->clients[i].fd=-1;
    struct sockaddr_un address={.sun_family=AF_UNIX};
    if(strlen(path)>=sizeof(address.sun_path)){*s=(struct link_socket){0};return false;}
    strcpy(address.sun_path,path);
    unlink(path); /* left by the console that ran here before */
    s->listener=socket(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);
    if(s->listener<0){*s=(struct link_socket){0};return false;}
    if(bind(s->listener,(struct sockaddr *)&address,sizeof(address)) || chmod(path,0600) || listen(s->listener,LINK_CLIENTS)) {
        close(s->listener);unlink(path);*s=(struct link_socket){0};return false;
    }
    struct stat output;
    if(!fstat(STDOUT_FILENO,&output) && S_ISREG(output.st_mode)) {
        s->log_fd=open("/proc/self/fd/1",O_RDONLY|O_CLOEXEC);
        if(s->log_fd>=0)s->log_at=output.st_size;
    }
    s->listening=true;
    return true;
}
void link_socket_close(struct link_socket *s,const char *path)
{
    if(!s->listening)return;
    for(int i=0;i<LINK_CLIENTS;i++)drop(&s->clients[i]);
    close(s->listener);
    if(s->log_fd>=0)close(s->log_fd);
    unlink(path);
    *s=(struct link_socket){0};
}
bool link_socket_connected(const struct link_socket *s)
{
    if(!s->listening)return false;
    for(int i=0;i<LINK_CLIENTS;i++)if(s->clients[i].fd>=0)return true;
    return false;
}

static void flush(struct link_client *c)
{
    while(c->out_sent<c->out_size) {
        ssize_t sent=send(c->fd,c->out+c->out_sent,c->out_size-c->out_sent,MSG_NOSIGNAL|MSG_DONTWAIT);
        if(sent<=0){if(gone(sent))drop(c);return;}
        c->out_sent+=(size_t)sent;
    }
    free(c->out);c->out=NULL;c->out_size=c->out_sent=0;
}
void link_socket_send(struct link_socket *s,int client,const char *data,size_t size)
{
    if(!s->listening)return;
    for(int i=0;i<LINK_CLIENTS;i++) {
        struct link_client *c=&s->clients[i];
        if(c->fd<0 || (client>=0 && client!=i))continue;
        size_t done=0;
        if(!c->out_size) {
            ssize_t sent=send(c->fd,data,size,MSG_NOSIGNAL|MSG_DONTWAIT);
            if(sent>0)done=(size_t)sent;
            else if(gone(sent)){drop(c);continue;}
        }
        if(done==size)continue;
        char *out=c->out_size+size-done<=OUT_LIMIT?realloc(c->out,c->out_size+size-done):NULL;
        if(!out){drop(c);continue;}
        memcpy(out+c->out_size,data+done,size-done);
        c->out=out;c->out_size+=size-done;
    }
}
static void receive(struct link_client *c,int index,link_line_fn line,void *context)
{
    for(;;) {
        if(!c->in && !(c->in=malloc(CHIRKY_LINK_LINE))){drop(c);return;}
        ssize_t got=recv(c->fd,c->in+c->in_size,CHIRKY_LINK_LINE-c->in_size,0);
        if(got<=0){if(gone(got))drop(c);return;}
        c->in_size+=(size_t)got;
        char *start=c->in,*end;
        while((end=memchr(start,'\n',(size_t)(c->in+c->in_size-start)))) {
            if(!c->skipping)line(context,index,start,(size_t)(end-start));
            if(c->fd<0)return; /* answering it found the client gone */
            c->skipping=false;start=end+1;
        }
        c->in_size=(size_t)(c->in+c->in_size-start);
        memmove(c->in,start,c->in_size);
        /* A line longer than any the link carries is passed over whole. */
        if(c->in_size==CHIRKY_LINK_LINE){c->in_size=0;c->skipping=true;}
    }
}
static void log_bytes(struct link_socket *s,int client,const char *bytes,size_t size,link_line_fn log,void *context)
{
    for(size_t i=0;i<size;i++) {
        if(bytes[i]!='\n' && s->log_size<sizeof(s->log_line)){s->log_line[s->log_size++]=bytes[i];continue;}
        if(s->log_size)log(context,client,s->log_line,s->log_size);
        s->log_size=0;
        if(bytes[i]!='\n')s->log_line[s->log_size++]=bytes[i];
    }
}
/* What this process has written since the last look. */
static void follow(struct link_socket *s,link_line_fn log,void *context)
{
    char chunk[4096];
    for(int round=0;round<8;round++) {
        ssize_t got=pread(s->log_fd,chunk,sizeof(chunk),s->log_at);
        if(got<=0) {
            struct stat output; /* emptied or replaced under us: start again at its end */
            if(!fstat(s->log_fd,&output) && output.st_size<s->log_at)s->log_at=output.st_size;
            return;
        }
        s->log_at+=got;
        log_bytes(s,-1,chunk,(size_t)got,log,context);
        if((size_t)got<sizeof(chunk))return;
    }
}
/* The last lines written before a client joined. */
static void backlog(struct link_socket *s,int client,link_line_fn log,void *context)
{
    if(s->log_fd<0)return;
    off_t from=s->log_at>LOG_BACKLOG?s->log_at-LOG_BACKLOG:0;
    char *lines=malloc(LOG_BACKLOG);
    ssize_t got=lines?pread(s->log_fd,lines,(size_t)(s->log_at-from),from):0;
    const char *start=lines;
    if(got>0 && from) { /* from the first whole line */
        start=memchr(lines,'\n',(size_t)got);
        start=start?start+1:lines+got;
    }
    if(got>0) {
        /* The line being followed is not this client's alone; keep it. */
        char held[sizeof(s->log_line)];size_t held_size=s->log_size;
        memcpy(held,s->log_line,held_size);s->log_size=0;
        log_bytes(s,client,start,(size_t)(lines+got-start),log,context);
        memcpy(s->log_line,held,held_size);s->log_size=held_size;
    }
    free(lines);
}
void link_socket_poll(struct link_socket *s,void (*joined)(void *,int),link_line_fn line,link_line_fn log,void *context)
{
    if(!s->listening)return;
    struct pollfd fds[LINK_CLIENTS+1];
    fds[0]=(struct pollfd){s->listener,POLLIN,0};
    for(int i=0;i<LINK_CLIENTS;i++)
        fds[i+1]=(struct pollfd){s->clients[i].fd,(short)(POLLIN|(s->clients[i].out_size?POLLOUT:0)),0};
    if(poll(fds,LINK_CLIENTS+1,0)>0) {
        for(int i=0;i<LINK_CLIENTS;i++) {
            struct link_client *c=&s->clients[i];
            if(c->fd>=0 && (fds[i+1].revents&POLLOUT))flush(c);
            if(c->fd>=0 && (fds[i+1].revents&(POLLIN|POLLHUP|POLLERR)))receive(c,i,line,context);
        }
        while(fds[0].revents&POLLIN) {
            int fd=accept4(s->listener,NULL,NULL,SOCK_NONBLOCK|SOCK_CLOEXEC);
            if(fd<0)break;
            int slot=0;
            while(slot<LINK_CLIENTS && s->clients[slot].fd>=0)slot++;
            if(slot==LINK_CLIENTS){close(fd);continue;}
            /* Those already here are owed what was written up to now. */
            if(s->log_fd>=0)follow(s,log,context);
            s->clients[slot]=(struct link_client){.fd=fd};
            joined(context,slot);
            backlog(s,slot,log,context);
        }
    }
    if(s->log_fd>=0 && ++s->log_wait>=LOG_EVERY && link_socket_connected(s)){s->log_wait=0;follow(s,log,context);}
}
