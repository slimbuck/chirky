#ifndef CHIRKY_LINK_SOCKET_H
#define CHIRKY_LINK_SOCKET_H
/* How the link's lines travel on a Pi: a socket in the console's own folder
   (run/link.sock). The console opens no network port; the workshop reaches
   the socket through an SSH session running build/chirky-link. What the
   lines say is src/link.h's business, not this file's. */
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

enum { LINK_CLIENTS=4 };
struct link_client { int fd; char *in,*out; size_t in_size,out_size,out_sent; bool skipping; };
/* All zeroes is a closed socket: every call on one does nothing. */
struct link_socket {
    bool listening;int listener;
    struct link_client clients[LINK_CLIENTS];
    /* This process's own output, when it goes to a file, followed so its
       lines can be sent as they are written. */
    int log_fd;off_t log_at;
    char log_line[1024];size_t log_size;unsigned log_wait;
};
/* client: which one a line came from or is for; below zero, all of them. */
typedef void (*link_line_fn)(void *context,int client,const char *line,size_t length);
bool link_socket_open(struct link_socket *,const char *path);
void link_socket_close(struct link_socket *,const char *path);
bool link_socket_connected(const struct link_socket *);
/* Once a frame; never waits. joined: someone connected. line: one whole line
   from a client, without its newline. log: one line this process wrote, for
   every client, or for a new one the lines written before it joined. */
void link_socket_poll(struct link_socket *,void (*joined)(void *,int),link_line_fn line,link_line_fn log,void *context);
void link_socket_send(struct link_socket *,int client,const char *data,size_t size);
#endif
