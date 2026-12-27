/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Exercise actual switch helpers and stop code with mock IOKit/CoreMedia. */
#include <assert.h>
#define access test_access
#include "../src/h6isp_mediacapture.c"
#undef access

uint32_t mach_task_self_=1;
static bool flag_drain,flag_fast,flag_ring,flag_warm;
int test_access(const char *path,int mode) {
    (void)mode;
    extern int strcmp(const char *,const char *);
    if(!strcmp(path,SWITCH_DRAIN_FLAG))return flag_drain?0:-1;
    if(!strcmp(path,SWITCH_FAST_FLAG))return flag_fast?0:-1;
    if(!strcmp(path,META_RING_ARM))return flag_ring?0:-1;
    if(!strcmp(path,META_WARM_ARM))return flag_warm?0:-1;
    return -1;
}
int sysctlbyname(const char *name,void *out,size_t *n,void *in,size_t len){(void)name;(void)out;(void)n;(void)in;(void)len;return -1;}
uint64_t mach_absolute_time(void) {
    static uint64_t n=1000000;
    return n+=1000000;
}
static int64_t clock_ns(uint64_t v){return (int64_t)v;}
static void *storage(CMBaseObjectRef p){return p;}
static H6Stream *mock_complete_on_stop;
static unsigned steps[128], nstep, released, fail_close, submits, powered_state, fail_query, fail_open;
static void mark(unsigned n){assert(nstep<128);steps[nstep++]=n;}
static kern_return_t command(io_connect_t conn,uint32_t sel,const uint64_t *in,
                             uint32_t n,uint64_t *out,uint32_t *outn) {
    (void)in;(void)n;(void)out;(void)outn;
    assert(conn==99);
    mark(sel);
    if(sel==9 && mock_complete_on_stop) {
        H6Stream *st=mock_complete_on_stop;
        mock_complete_on_stop=NULL;
        if(st->session->ring_active) {
            void *args[]={NULL,NULL,(void*)(uintptr_t)st->slots[0].sid,
                          (void*)(uintptr_t)st->session->ring[0].sid};
            on_frame_done(&st->session->tickets[0],0,args,4);
        } else on_frame_done(&st->session->tickets[0],0,NULL,0);
    }
    if(sel==4) {
        assert(out && outn && *outn==1);
        if(fail_query)return -1;
        *out=powered_state;
    }
    return 0;
}
static kern_return_t service_close(io_connect_t conn) {
    assert(conn==99);
    mark(100);
    return fail_close?-1:0;
}
static void release(CFTypeRef p) {
    assert(p);
    assert(nstep>=5 && steps[4]==100); /* before first CFRelease, full close */
    mark(101);released++;
}
static CFIndex retained(CFTypeRef p){assert(p);return 1;}
static void *matching(const char *name){assert(name);return (void *)1;}
static io_service_t service(mach_port_t port,void *dict){(void)port;assert(dict);return 1;}
static kern_return_t service_open(io_service_t svc,mach_port_t task,uint32_t type,io_connect_t *conn) {
    (void)task;(void)type;assert(svc==1);
    mark(102);
    if(fail_open)return -1;
    *conn=99;
    return 0;
}
static kern_return_t object_release(io_object_t svc){assert(svc==1);return 0;}
static mach_port_t mock_master=1;
static kern_return_t async_call(io_connect_t c,uint32_t sel,mach_port_t port,
                                uint64_t *a,uint32_t ac,const uint64_t *i,uint32_t ic,
                                const void *b,size_t z,uint64_t *o,uint32_t *oc,void *po,size_t *pz) {
    (void)c;(void)port;(void)a;(void)ac;(void)i;(void)ic;(void)o;(void)oc;(void)po;(void)pz;
    assert(sel==5 && z==sizeof(struct H6ISPSendBufferArgs));
    const struct H6ISPSendBufferArgs *arg=b;
    assert(arg->refcon);
    submits++;
    return (kern_return_t)0xe00002d6u;
}
static void reset(H6Device *dev,H6Stream *st) {
    memset(dev,0,sizeof(*dev));memset(st,0,sizeof(*st));
    pthread_mutex_init(&dev->transition_lock,NULL);
    pthread_mutex_init(&dev->isp_lock,NULL);
    pthread_mutex_init(&st->lock,NULL);
    dev->conn=99;dev->isp_opened=dev->isp_powered=1;
    st->dev=dev;st->channel=1;st->setfile_loaded=1;
    st->self_ref=st;dev->streams[1]=st;
    nstep=released=fail_close=submits=powered_state=fail_query=fail_open=0;flag_drain=flag_fast=flag_ring=flag_warm=false;mock_complete_on_stop=NULL;
}
static void finish(H6Device *dev,H6Stream *st) {
    while(dev->sessions){H6Session *p=dev->sessions;dev->sessions=p->next;free(p);}
    pthread_mutex_destroy(&st->lock);
    pthread_mutex_destroy(&dev->isp_lock);
    pthread_mutex_destroy(&dev->transition_lock);
}
int main(void) {
    g_log_fd=open("/dev/null",O_WRONLY);
    p_FigHostTimeToNanoseconds=clock_ns;p_CMBaseObjectGetDerivedStorage=storage;
    p_IOConnectCallScalarMethod=command;p_IOServiceClose=service_close;
    p_CFRelease=release;p_CFGetRetainCount=retained;p_IOConnectCallAsyncMethod=async_call;
    p_IOServiceMatching=matching;p_IOServiceGetMatchingService=service;p_IOServiceOpen=service_open;
    p_IOObjectRelease=object_release;p_kIOMasterPortDefault=&mock_master;
    uint8_t uv[16*8]={0};
    assert(!switch_uv_ready(uv,16,8,16,16));
    memset(uv,128,sizeof(uv));assert(switch_uv_ready(uv,16,8,16,16));
    assert(!switch_uv_ready(uv,15,8,16,16));
    assert(!switch_uv_ready(uv,16,7,16,16));
    assert(!switch_uv_ready(NULL,16,8,16,16));

    H6Device dev;H6Stream st;
    reset(&dev,&st);assert(switch_new_session(&st));
    H6Session *old=st.session;assert(switch_new_session(&st));
    H6Session *now=st.session;assert(old!=now && now->id==2);
    st.slots[0].in_isp=1;
    on_frame_done(&old->tickets[0],0,NULL,0);
    assert(st.slots[0].in_isp==1 && dev.late_callbacks==1);
    /* Nonrunning current callback returns ownership without publishing. */
    on_frame_done(&now->tickets[0],0,NULL,0);
    assert(st.slots[0].in_isp==0);
    /* A draining current callback returns ownership but cannot publish,
     * request focus, recycle, or enter the normal conversion path. */
    st.running=1;st.draining=true;st.slots[1].in_isp=1;
    assert(switch_pending_mask_locked(&st)==2u);
    on_frame_done(&now->tickets[1],0,NULL,0);
    assert(st.slots[1].in_isp==0 && st.frame_count==0 && !submits && !nstep);
    st.running=0;st.draining=false;
    dev.sessions_created=H6_SESSION_LIMIT;
    assert(!switch_new_session(&st) && st.session==now);
    finish(&dev,&st);

    reset(&dev,&st);assert(switch_new_session(&st));
    st.running=1;dev.active_stream_count=1;
    st.slots[0].pb=st.slots[0].surf=(void *)1;st.slots[0].in_isp=1;
    st.slots[1].pb=st.slots[1].surf=(void *)2;st.slots[1].in_isp=1;
    assert(h6_stream_stop(st.self_ref)==0);
    assert(nstep==7 && steps[0]==9 && steps[1]==21 && steps[2]==11 && steps[3]==1 && steps[4]==100);
    assert(released==2 && !st.slots[0].pb && !st.session && !dev.conn && !st.setfile_loaded);
    assert(!dev.active_stream_count && !st.running);
    finish(&dev,&st);

    reset(&dev,&st);assert(switch_new_session(&st));
    st.running=1;dev.active_stream_count=1;fail_close=1;
    st.slots[0].pb=st.slots[0].surf=(void *)1;st.slots[0].in_isp=1;
    assert(h6_stream_stop(st.self_ref)!=0);
    assert(nstep==5 && !released && st.slots[0].pb && dev.transition_fault);
    assert(h6_stream_start(st.self_ref)!=0); /* no further submissions */
    finish(&dev,&st);

    reset(&dev,&st);assert(switch_new_session(&st));
    st.running=1;st.slots[0].pb=st.slots[0].surf=(void *)1;
    recycle_free_slots_locked(&st);
    assert(submits==1 && st.slots[0].in_isp==1);
    recycle_free_slots_locked(&st);
    assert(submits==1);
    finish(&dev,&st);

    assert(SWITCH_DRAIN_TARGET==1 && SWITCH_DRAIN_SAFE_MAX==2 && SWITCH_DRAIN_LIMIT_MS==280);
    assert(switch_can_hold(true,true,0,0,true,0));
    assert(!switch_can_hold(false,true,0,0,true,0));
    assert(!switch_can_hold(true,false,0,0,true,0));
    assert(!switch_can_hold(true,true,-1,0,true,0));
    assert(!switch_can_hold(true,true,0,1,true,0));
    assert(!switch_can_hold(true,true,0,0,false,0));
    assert(!switch_can_hold(true,true,0,0,true,1));
    /* Actual stop path with all DMA ownership already returned. */
    reset(&dev,&st);assert(switch_new_session(&st));
    st.channel=0;st.trial_yuv_photo=true;flag_fast=true;
    st.running=1;dev.active_stream_count=1;
    st.slots[0].pb=st.slots[0].surf=(void *)1;
    st.draining=true;
    recycle_free_slots_locked(&st);
    assert(!submits);
    assert(h6_stream_stop(st.self_ref)==0 && dev.held_sensor);
    assert(nstep==1 && steps[0]==9 && !released);
    assert(dev.held_dma[0] && !st.slots[0].pb && !st.session);
    /* Bound the idle hold: only then turn off and close, then release. */
    dev.hold_deadline_ns=0;
    switch_expire_hold(&dev);
    assert(!dev.held_sensor && !dev.conn && !dev.held_dma[0] && released==1);
    assert(nstep==6 && steps[1]==21 && steps[2]==11 && steps[3]==1 && steps[4]==100);
    finish(&dev,&st);

    /* One buffer at the StopCamera boundary; a real current-session
     * callback during the mocked stop returns ownership, permitting hold. */
    reset(&dev,&st);assert(switch_new_session(&st));
    st.channel=0;st.trial_yuv_video=true;flag_fast=true;
    st.running=1;dev.active_stream_count=1;
    st.slots[0].pb=st.slots[0].surf=(void *)1;st.slots[0].in_isp=1;
    mock_complete_on_stop=&st;
    assert(h6_stream_stop(st.self_ref)==0 && dev.held_sensor && !st.draining);
    assert(nstep==1 && steps[0]==9 && !released && dev.held_dma[0]);
    dev.hold_deadline_ns=0;switch_expire_hold(&dev);
    assert(released==1 && !dev.conn);
    finish(&dev,&st);

    reset(&dev,&st);assert(switch_new_session(&st));
    st.channel=0;st.trial_yuv_video=true;flag_fast=true;
    st.running=1;dev.active_stream_count=1;
    st.slots[0].pb=st.slots[0].surf=(void *)1;st.slots[0].in_isp=1;
    assert(h6_stream_stop(st.self_ref)==0 && !dev.held_sensor);
    assert(nstep==6 && steps[0]==9 && steps[1]==21 && steps[2]==11 && steps[3]==1 && steps[4]==100);
    assert(released==1 && !dev.conn);
    finish(&dev,&st);

    reset(&dev,&st);assert(switch_new_session(&st));
    st.channel=0;st.trial_yuv_photo=true;flag_drain=true;
    st.running=1;dev.active_stream_count=1;
    st.slots[0].pb=st.slots[0].surf=(void *)1;
    assert(h6_stream_stop(st.self_ref)==0 && !dev.held_sensor);
    assert(nstep==6 && released==1); /* drain-only always closes */
    finish(&dev,&st);

    /* Continuous-ring stop requires the metadata pool's own ownership
     * proof, not simply the ordinary image queue's zero-pending report. */
    reset(&dev,&st);assert(switch_new_session(&st));
    st.channel=0;st.trial_yuv_photo=true;flag_fast=flag_ring=flag_warm=true;
    st.running=1;dev.active_stream_count=1;
    st.slots[0].pb=st.slots[0].surf=(void *)1;st.slots[0].sid=10;st.slots[0].in_isp=1;
    H6Session *ring=st.session;
    ring->ring_active=true;ring->ring_allocated=META_RING_DEPTH;
    ring->ring_submitted=META_RING_DEPTH;ring->ring_returned=META_RING_DEPTH-1;
    for(unsigned i=0;i<META_RING_DEPTH;i++){
        ring->ring[i].surface=(void*)(uintptr_t)(20+i);
        ring->ring[i].sid=30+i;
    }
    ring->ring[0].pending=true;dev.ring_callback_session=ring;
    assert(!meta_ring_can_hold(ring));
    mock_complete_on_stop=&st;
    assert(h6_stream_stop(st.self_ref)==0 && dev.held_sensor && dev.held_meta_warm);
    assert(nstep==1 && !released && !dev.ring_callback_session);
    assert(ring->ring_returned==ring->ring_submitted && !meta_ring_pending(ring));
    for(unsigned i=0;i<META_RING_DEPTH;i++)assert(dev.held_metadata[i] && !ring->ring[i].surface);
    assert(dev.held_dma[0] && switch_has_held_dma(&dev));
    /* Expiry/disarm retires both pools only after full cold close. */
    flag_warm=false;switch_expire_hold(&dev);
    assert(!dev.held_sensor && !dev.conn && !switch_has_held_dma(&dev));
    assert(released==1+META_RING_DEPTH);
    finish(&dev,&st);

    /* During the stop an image can drain while a metadata surface is still
     * outstanding. Never allow a warm hold in that situation, or on a
     * receiver fault/counter inconsistency. */
    for(unsigned reason=0;reason<4;reason++){
        reset(&dev,&st);assert(switch_new_session(&st));
        st.channel=0;st.trial_yuv_photo=true;flag_fast=flag_ring=flag_warm=true;
        st.running=1;dev.active_stream_count=1;
        st.slots[0].pb=st.slots[0].surf=(void *)1;
        ring=st.session;ring->ring_active=true;ring->ring_allocated=META_RING_DEPTH;
        ring->ring_submitted=ring->ring_returned=META_RING_DEPTH;
        for(unsigned i=0;i<META_RING_DEPTH;i++){
            ring->ring[i].surface=(void*)(uintptr_t)(20+i);
            ring->ring[i].sid=30+i;
        }
        if(reason==0){ring->ring[0].pending=true;--ring->ring_returned;}
        if(reason==1)ring->ring_fault=true;
        if(reason==2)--ring->ring_returned;
        if(reason==3)flag_warm=false;
        assert(h6_stream_stop(st.self_ref)==0 && !dev.held_sensor && !dev.conn);
        assert(released==1+META_RING_DEPTH && !switch_has_held_dma(&dev));
        finish(&dev,&st);
    }

    /* Video hasn't submitted any metadata. Opt-in permits its ordinary
     * v4 fast stop before starting a fresh verified photo metadata ring. */
    reset(&dev,&st);assert(switch_new_session(&st));
    st.channel=0;st.trial_yuv_video=true;flag_fast=flag_ring=flag_warm=true;
    st.running=1;dev.active_stream_count=1;
    st.slots[0].pb=st.slots[0].surf=(void *)1;
    assert(h6_stream_stop(st.self_ref)==0 && dev.held_sensor && dev.held_meta_warm);
    assert(nstep==1 && !released);
    flag_ring=false;switch_expire_hold(&dev);
    assert(released==1 && !dev.conn);
    finish(&dev,&st);
    close(g_log_fd);
    return 0;
}
