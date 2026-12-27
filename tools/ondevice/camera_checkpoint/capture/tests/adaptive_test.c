#include "../src/adaptive_pacer.h"
#include "../src/video_pacer.h"
#include <assert.h>
#include <stdio.h>
typedef struct {unsigned n,shorts,longs; uint64_t last,min,max,next;AdaptivePacer p;} Result;
static void feed(Result *r,uint64_t now,int mode){
    const uint64_t period=33333333;
    bool due=mode==3?adaptive_due(&r->p,now):video_pacer_due(now,r->next,r->last,period);
    if(!due)return;
    if(r->last){
        uint64_t d=now-r->last;
        if(!r->min||d<r->min)r->min=d;
        if(d>r->max)r->max=d;
        r->shorts+=d<25000000;r->longs+=d>42000000;
    }
    r->n++;r->last=now;
    if(mode==3)adaptive_selected(&r->p,now);
    else r->next=video_pacer_next(now,r->next,period);
}
static void show(const char *name,Result *r){
    printf("%s accepted=%u short=%u long=%u range=%.3f..%.3f ms\n",name,r->n,r->shorts,r->longs,r->min/1e6,r->max/1e6);
}
int main(void){
    unsigned rates[]={120,60,120,60,30,120,60};
    Result phase={0},adaptive={0};
    uint64_t t=1000000000ULL;
    for(unsigned block=0;block<7;block++){
        unsigned hz=rates[block];
        for(unsigned i=0;i<hz*2;i++){
            /* ±1.8ms jitter, plus odd transition phases. Timestamps remain monotonic. */
            int jitter=((int)((i*17+block*11)%7)-3)*600000;
            uint64_t now=t+(uint64_t)i*1000000000ULL/hz+jitter;
            feed(&phase,now,2);feed(&adaptive,now,3);
        }
        t+=2000000000ULL;
    }
    show("v2 mixed", &phase);show("v3 mixed",&adaptive);
    assert(adaptive.shorts==0&&adaptive.n>=410&&adaptive.n<=430);
    for(unsigned hz=30;hz<=120;hz*=2){
        Result a={0};
        for(unsigned i=0;i<hz*10;i++)
            feed(&a,1000000000ULL+(uint64_t)i*1000000000ULL/hz,3);
        show("v3 constant",&a);assert(a.n==300&&a.shorts==0&&a.longs==0);
    }
    puts("adaptive cadence tests passed");
}
