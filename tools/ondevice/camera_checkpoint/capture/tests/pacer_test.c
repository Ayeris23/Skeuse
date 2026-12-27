#include "../src/video_pacer.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct { unsigned n,shorts,longs; uint64_t next,last,min,max; } Result;
static void feed(Result *r,uint64_t now,int phase){
    const uint64_t period=33333333;
    bool due=phase?video_pacer_due(now,r->next,r->last,period):!r->next||now>=r->next;
    if(!due)return;
    if(r->last){
        uint64_t d=now-r->last;
        if(!r->min||d<r->min)r->min=d;
        if(d>r->max)r->max=d;
        r->shorts+=d<25000000;r->longs+=d>42000000;
    }
    r->n++;
    r->next=phase?video_pacer_next(now,r->next,period):(!r->next||now>r->next+period?now+period:r->next+period);
    r->last=now;
}
int main(void){
    Result old={0},new={0};
    for(unsigned i=0;i<600;i++){
        int jitter= i==0?0: (i%4==2 ? -1500000 : i%4==0 ? 1500000 : 0);
        uint64_t now=1000000000ULL + (uint64_t)i*1000000000ULL/60 + jitter;
        feed(&old,now,0);feed(&new,now,1);
    }
    printf("strict:    accepted=%u short=%u long=%u range=%.3f..%.3f ms\n",old.n,old.shorts,old.longs,old.min/1e6,old.max/1e6);
    printf("tolerant:  accepted=%u short=%u long=%u range=%.3f..%.3f ms\n",new.n,new.shorts,new.longs,new.min/1e6,new.max/1e6);
    assert(new.n==300&&new.shorts==0&&new.longs==0&&old.shorts>0&&old.longs>0);
    Result native={0};for(unsigned i=0;i<300;i++)feed(&native,1000000000ULL+(uint64_t)i*1000000000ULL/30,1);
    assert(native.n==300&&native.shorts==0&&native.longs==0);
    Result burst={0};for(unsigned i=0;i<1200;i++)feed(&burst,1000000000ULL+(uint64_t)i*1000000000ULL/120,1);
    printf("120 Hz: accepted=%u short=%u long=%u range=%.3f..%.3f ms\n",burst.n,burst.shorts,burst.longs,burst.min/1e6,burst.max/1e6); assert(burst.n==300&&burst.shorts==0&&burst.longs==0);
    puts("30 Hz and 120 Hz input controls passed");
    return 0;
}
