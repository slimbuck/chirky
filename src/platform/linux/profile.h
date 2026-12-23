#ifndef CHIRKY_PROFILE_H
#define CHIRKY_PROFILE_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#define PROFILE_HISTORY 120
#define PROFILE_JOBS 1024
#define PROFILE_MAGIC UINT64_C(0x434849524b594732)
/* One span a stage of the GPU spent on a job (tools/gpu-profiler.py). stage:
   1 the binner, 2 the renderer, 0 a stretch of time nothing is known about. */
struct profile_job { uint64_t serial,start,end,stage; };
struct profile_shared {
    uint64_t magic,generation,watermark,total;
    struct profile_job jobs[PROFILE_JOBS];
};
struct profile_frame {
    uint64_t start,end;
    uint32_t cpu,gpu;
    bool resolved,valid;
};
struct profile {
    struct profile_frame frames[PROFILE_HISTORY];
    unsigned head,count;
    uint64_t drop_base,flash_until,retry_after;
    bool enabled;
};
struct profile_stats {
    uint64_t sum,latest_stamp;
    uint32_t latest,maximum,count;
};
static inline void profile_stats_add(struct profile_stats *s,uint32_t value,uint64_t stamp,uint64_t now)
{
    if(stamp>now || now-stamp>=1000000)return;
    if(!s->count || stamp>s->latest_stamp){s->latest=value;s->latest_stamp=stamp;}
    s->sum+=value;s->count++;
    if(value>s->maximum)s->maximum=value;
}
static inline struct profile_stats profile_window(const struct profile *p,uint64_t now,bool gpu)
{
    struct profile_stats s={0};
    for(unsigned age=0;age<p->count;age++) {
        const struct profile_frame *f=&p->frames[(p->head+PROFILE_HISTORY-1-age)%PROFILE_HISTORY];
        if(!gpu || f->valid)profile_stats_add(&s,gpu?f->gpu:f->cpu,f->end,now);
    }
    return s;
}
static inline void profile_reset(struct profile *p,bool enabled,uint64_t drops)
{
    memset(p,0,sizeof(*p));p->enabled=enabled;p->drop_base=drops;
}
/* How long the GPU was working between start and end: the union of every
   span that falls in that time, each cut to it, so two stages at once and a
   job that runs across the frame's end are each counted once. That is a
   frame's GPU time: it is no more than the frame is long, and a GPU that is
   never idle is a console that is about to miss frames. False when part of
   that time is unknown (events lost, tracing not yet on, history overwritten)
   rather than an optimistic small number. */
static inline bool profile_gpu(const struct profile_shared *s,uint64_t start,uint64_t end,uint32_t *us)
{
    static struct profile_job jobs[PROFILE_JOBS];unsigned count=0;
    uint64_t first=s->total>PROFILE_JOBS?s->total-PROFILE_JOBS+1:1;
    if(!s->total || end<=start)return false;
    if(first>1 && s->jobs[(first-1)%PROFILE_JOBS].end>=start)return false;
    for(uint64_t serial=first;serial<=s->total;serial++) {
        struct profile_job j=s->jobs[(serial-1)%PROFILE_JOBS];
        if(j.serial!=serial || j.end<j.start)return false;
        if(j.end<=start || j.start>=end)continue;
        if(j.stage!=1 && j.stage!=2)return false;
        if(j.start<start)j.start=start;
        if(j.end>end)j.end=end;
        unsigned i=count++;
        while(i && jobs[i-1].start>j.start){jobs[i]=jobs[i-1];i--;}
        jobs[i]=j;
    }
    uint64_t total=0;
    if(count) {
        uint64_t begin=jobs[0].start,finish=jobs[0].end;
        for(unsigned i=1;i<count;i++) {
            if(jobs[i].start>finish){total+=finish-begin;begin=jobs[i].start;}
            if(jobs[i].end>finish)finish=jobs[i].end;
        }
        total+=finish-begin;
    }
    *us=total>UINT32_MAX?UINT32_MAX:(uint32_t)total;return true;
}
static inline void profile_poll(struct profile *p,uint64_t now)
{
    if(now<p->retry_after)return;
    p->retry_after=now+20000;
    int fd=open("/run/chirky-gpu/samples",O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return;
    struct profile_shared s;struct stat st;
    bool ok=!fstat(fd,&st) && st.st_size==sizeof(s) && read(fd,&s,sizeof(s))==sizeof(s);
    close(fd);
    if(!ok || s.magic!=PROFILE_MAGIC || now>s.watermark+2000000)return;
    for(unsigned i=0;i<p->count;i++) {
        struct profile_frame *f=&p->frames[(p->head+PROFILE_HISTORY-1-i)%PROFILE_HISTORY];
        if(f->resolved || f->end>s.watermark)continue;
        f->resolved=true;f->valid=profile_gpu(&s,f->start,f->end,&f->gpu);
    }
}
static inline void profile_push(struct profile *p,uint64_t start,uint64_t end,uint32_t cpu)
{
    p->frames[p->head]=(struct profile_frame){.start=start,.end=end,.cpu=cpu};
    p->head=(p->head+1)%PROFILE_HISTORY;if(p->count<PROFILE_HISTORY)p->count++;
}
#endif
