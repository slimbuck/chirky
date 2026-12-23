#include "../src/platform/linux/profile.h"
#include <assert.h>
#include <stdio.h>
static void job(struct profile_shared *s,uint64_t begin,uint64_t end,uint64_t stage)
{
    uint64_t n=++s->total;s->jobs[(n-1)%PROFILE_JOBS]=(struct profile_job){n,begin,end,stage};
}
int main(void)
{
    enum { UNKNOWN,BIN,RENDER };
    static struct profile_shared s;uint32_t us=0;
    assert(!profile_gpu(&s,100,200,&us)); /* nothing published yet */
    job(&s,110,130,BIN);job(&s,120,150,RENDER);job(&s,160,170,RENDER);
    assert(profile_gpu(&s,100,200,&us) && us==50); /* two stages at once counted once */
    /* A job that runs across the frame's end is cut to the frame: the two
       frames it is in share it, and together count all of it. */
    assert(profile_gpu(&s,115,200,&us) && us==45);
    assert(profile_gpu(&s,100,145,&us) && us==35);
    assert(profile_gpu(&s,145,200,&us) && us==15);
    assert(profile_gpu(&s,100,125,&us) && us==15);
    assert(profile_gpu(&s,125,165,&us) && us==30);
    assert(profile_gpu(&s,165,200,&us) && us==5);
    assert(profile_gpu(&s,200,300,&us) && us==0); /* idle is known, and nothing */
    assert(!profile_gpu(&s,200,200,&us));
    job(&s,175,180,UNKNOWN);
    assert(!profile_gpu(&s,100,200,&us)); /* events were lost in this frame */
    assert(profile_gpu(&s,100,175,&us) && us==50 && profile_gpu(&s,180,300,&us) && !us);
    job(&s,190,195,7);assert(!profile_gpu(&s,185,200,&us)); /* not a stage this reads */
    s.total--;s.jobs[0].serial=7;assert(!profile_gpu(&s,100,170,&us));
    memset(&s,0,sizeof(s));
    /* Tracing began at 500: a frame reaching back before it has no GPU time. */
    job(&s,0,500,UNKNOWN);job(&s,520,530,RENDER);
    assert(!profile_gpu(&s,490,600,&us) && profile_gpu(&s,500,600,&us) && us==10);
    memset(&s,0,sizeof(s));
    for(unsigned i=0;i<PROFILE_JOBS+2;i++)job(&s,100+i*10,105+i*10,RENDER);
    assert(!profile_gpu(&s,100,3000,&us)); /* overwritten history */
    assert(profile_gpu(&s,2600,2700,&us) && us==50);
    assert(profile_gpu(&s,2602,2700,&us) && us==48);
    struct profile p={0};profile_reset(&p,true,100);
    for(unsigned i=0;i<PROFILE_HISTORY+5;i++)profile_push(&p,i*100,i*100+90,i);
    assert(p.count==PROFILE_HISTORY && p.drop_base==100);
    profile_reset(&p,false,101);assert(!p.count && !p.enabled);
    /* Window is a wall-clock second, not a fixed frame count: works at 30 Hz,
       after stalls, and when GPU results arrive late. */
    profile_push(&p,0,900000,90000);
    p.frames[0].valid=true;p.frames[0].gpu=80000;
    profile_push(&p,0,1500000,2000);
    p.frames[1].valid=true;p.frames[1].gpu=500;
    profile_push(&p,0,1900000,4000); /* GPU result still pending. */
    struct profile_stats cpu=profile_window(&p,2000000,false);
    struct profile_stats gpu=profile_window(&p,2000000,true);
    assert(cpu.count==2 && cpu.latest==4000 && cpu.sum/cpu.count==3000 && cpu.maximum==4000);
    assert(gpu.count==1 && gpu.latest==500 && gpu.maximum==500);
    p.frames[2].valid=true;p.frames[2].gpu=700;
    gpu=profile_window(&p,2000000,true);assert(gpu.count==2 && gpu.latest==700 && gpu.sum/2==600);
    cpu=profile_window(&p,2500000,false);assert(cpu.count==1 && cpu.maximum==4000);
    assert(!profile_window(&p,2900000,false).count); /* exactly one second expires */
    struct profile_stats future={0};profile_stats_add(&future,9000,3000000,2000000);assert(!future.count);
    puts("Profile: GPU busy time as a union cut to the frame, unknown time, overwritten history and session reset passed.");
}
