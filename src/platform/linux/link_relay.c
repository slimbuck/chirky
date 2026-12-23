/* chirky-link: joins its input and output to the console's link socket, so
   that one SSH session carries the link:

     ssh retro@chirky.local 'cd chirky && build/chirky-link'

   It understands nothing of what passes through. It ends when either side
   closes: 0 when its input ended, 2 when the console went away, 1 when no
   console was listening. */
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int copy(int from,int to)
{
    char bytes[65536];
    ssize_t got=read(from,bytes,sizeof(bytes));
    if(got<=0)return got<0 && errno==EINTR;
    for(ssize_t sent=0;sent<got;) {
        ssize_t wrote=write(to,bytes+sent,(size_t)(got-sent));
        if(wrote<0 && errno==EINTR)continue;
        if(wrote<=0)return 0;
        sent+=wrote;
    }
    return 1;
}
int main(int argc,char **argv)
{
    const char *path=argc>1?argv[1]:"run/link.sock";
    struct sockaddr_un address={.sun_family=AF_UNIX};
    if(strlen(path)>=sizeof(address.sun_path)){fprintf(stderr,"chirky-link: path too long\n");return 1;}
    strcpy(address.sun_path,path);
    signal(SIGPIPE,SIG_IGN);
    int console=socket(AF_UNIX,SOCK_STREAM,0);
    if(console<0 || connect(console,(struct sockaddr *)&address,sizeof(address))) {
        fprintf(stderr,"chirky-link: no console is listening at %s (%s)\n",path,strerror(errno));
        return 1;
    }
    struct pollfd fds[2]={{STDIN_FILENO,POLLIN,0},{console,POLLIN,0}};
    for(;;) {
        if(poll(fds,2,-1)<0){if(errno==EINTR)continue;return 1;}
        if((fds[1].revents&(POLLIN|POLLHUP|POLLERR)) && !copy(console,STDOUT_FILENO))return 2;
        if((fds[0].revents&(POLLIN|POLLHUP|POLLERR)) && !copy(STDIN_FILENO,console))return 0;
    }
}
