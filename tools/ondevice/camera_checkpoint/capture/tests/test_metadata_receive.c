/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#define access test_access
#define unlink test_unlink
#include "../src/h6isp_mediacapture.c"
#undef access
#undef unlink
extern int strcmp(const char*,const char*);
static uint64_t test_clock=1000000;
uint64_t mach_absolute_time(void){return test_clock;}
int sysctlbyname(const char *name,void *oldp,size_t *oldlenp,void *newp,size_t newlen){(void)name;(void)oldp;(void)oldlenp;(void)newp;(void)newlen;return -1;}
static bool ring_arm,hdr_arm;
static bool alloc_arm,receive_arm,still_arm,probe_arm,dense_arm,tight_arm,sustain_arm,duplex_arm,rolling_arm,gain_arm,blocked,stale;
static unsigned queries,submits,releases,locks,consumes,recycles,still_consumes,still_enqueued,probe_consumes,dense_consumes,tight_consumes,sustain_consumes,duplex_consumes,rolling_consumes,gain_consumes,iso_queries;
static unsigned iso_reply_mode;
static uint8_t buffers[1024][META_ALLOC];
static uint8_t *buf;
static unsigned allocs;
static bool recycle_fail,submit_fail,hold_image,queue_fail;
static unsigned enqueued;
static uint8_t source[4032u*3024u*3u/2u], destination[sizeof(source)];
static CMTime invalid_time;
static H6Session *expected;
static CFStringRef key=(CFStringRef)1, exposure_key=(CFStringRef)11, iso_key=(CFStringRef)12, attachment_key=(CFStringRef)13;
typedef struct {int32_t type; double f64; int32_t i32;} MockNumber;
static MockNumber temporary,exposure_value,iso_value,still_exposure_value,still_iso_value;
static bool dict_in_use,still_dict_in_use;
static CFTypeRef attached_dict;
static uint32_t expected_still_exposure=33000;
static double expected_still_iso=0, expected_preview_iso=0;
static bool attachment_fail,attached;
static uint32_t expected_exposure_us=33000;
int test_access(const char *p,int mode) {
    (void)mode;
    if(!strcmp(p,META_RING_ARM))return ring_arm?0:-1;
    if(!strcmp(p,META_HDR_ARM))return hdr_arm?0:-1;
    if(!strcmp(p,META_ALLOC_ARM))return alloc_arm?0:-1;
    if(!strcmp(p,META_RECEIVE_ARM))return receive_arm?0:-1;
    if(!strcmp(p,META_GAIN_ARM))return gain_arm?0:-1;
    if(!strcmp(p,META_ROLLING_ARM))return rolling_arm?0:-1;
    if(!strcmp(p,META_DUPLEX_ARM))return duplex_arm?0:-1;
    if(!strcmp(p,META_SUSTAIN_ARM))return sustain_arm?0:-1;
    if(!strcmp(p,META_TIGHT_ARM))return tight_arm?0:-1;
    if(!strcmp(p,META_DENSE_ARM))return dense_arm?0:-1;
    if(!strcmp(p,META_PROBE_ARM))return probe_arm?0:-1;
    if(!strcmp(p,META_STILL_ARM))return still_arm?0:-1;
    if(!strcmp(p,AE_COMPARE_ARM))return 0;
    if(!strcmp(p,NB_ARM))return blocked?0:-1;
    return -1;
}
int test_unlink(const char *p) {
    if(!strcmp(p,META_GAIN_ARM)){++gain_consumes;if(!gain_arm || stale)return -1;gain_arm=false;return 0;}
    if(!strcmp(p,META_ROLLING_ARM)){++rolling_consumes;if(!rolling_arm || stale)return -1;rolling_arm=false;return 0;}
    if(!strcmp(p,META_DUPLEX_ARM)){++duplex_consumes;if(!duplex_arm || stale)return -1;duplex_arm=false;return 0;}
    if(!strcmp(p,META_SUSTAIN_ARM)){++sustain_consumes;if(!sustain_arm || stale)return -1;sustain_arm=false;return 0;}
    if(!strcmp(p,META_TIGHT_ARM)){++tight_consumes;if(!tight_arm || stale)return -1;tight_arm=false;return 0;}
    if(!strcmp(p,META_DENSE_ARM)){++dense_consumes;if(!dense_arm || stale)return -1;dense_arm=false;return 0;}
    if(!strcmp(p,META_PROBE_ARM)){++probe_consumes;if(!probe_arm || stale)return -1;probe_arm=false;return 0;}
    if(!strcmp(p,META_STILL_ARM)){++still_consumes;if(!still_arm || stale)return -1;still_arm=false;return 0;}
    assert(!strcmp(p,META_RECEIVE_ARM)); ++consumes;
    if(!receive_arm || stale)return -1;
    receive_arm=false;return 0;
}
static kern_return_t mock_query(io_connect_t c,uint32_t sel,const uint64_t *in,uint32_t n,uint64_t *out,uint32_t *outn) {
    assert(c==99 && sel==9 && n==4 && in[2]==0 && in[3]==0xffffffffULL && !out && !outn);
    if(in[1]==24) {
        MetaISOQuery *q=(MetaISOQuery *)(uintptr_t)in[0];
        assert(q->reserved==0 && q->opcode==0x011d && q->channel==0 && q->index==0 && q->words[0]==0 && q->words[1]==0);
        assert(expected->metadata_gain && expected->metadata_attempts==0 && !expected->metadata_submitted);
        ++iso_queries;
        if(iso_reply_mode==1)return -1;
        if(iso_reply_mode==2)q->index=1;
        q->words[0]=100;q->words[1]=256;return 0; /* arbitrary mock values, not calibration */
    }
    assert(in[1]==256);
    MetaPoolQuery *q=(MetaPoolQuery *)(uintptr_t)in[0];
    assert(q->reserved==0 && q->opcode==0x116 && q->channel==0 && q->count==15);
    ++queries;q->count=3;
    q->records[0]=(MetaPoolRecord){0,1,64,1,META_BYTES,0,16};
    q->records[1]=(MetaPoolRecord){1,2,64,64,0,0,16};
    q->records[2]=(MetaPoolRecord){8,9,64,1,META_BYTES,0,16};
    return 0;
}
static kern_return_t mock_submit(io_connect_t c,uint32_t sel,mach_port_t wake,uint64_t *ref,uint32_t nr,const uint64_t *in,uint32_t ni,const void *bytes,size_t len,uint64_t *out,uint32_t *no,void *ob,size_t *ol) {
    assert(c==99 && sel==5 && wake==88 && ref && nr==8 && !in && !ni && len%40==0 && len<=META_RING_DEPTH*40 && !out && !no && !ob && !ol);
    const struct H6ISPSendBufferArgs *a=bytes;
    if(a->channel==2) {
        assert(a->callback==(uintptr_t)on_frame_done &&
               a->refcon==(uintptr_t)&expected->tickets[0] &&
               a->surfaceID==42 && a->width==4032 && a->height==3024);
        ++recycles;return recycle_fail?-1:0;
    }
    if(a->callback==(uintptr_t)meta_ring_done) {
        for(unsigned j=0;j<len/40;j++) {
            H6RingSlot *r=NULL;
            for(unsigned k=0;k<META_RING_DEPTH;k++)
                if(expected->ring[k].cookie==a[j].refcon)r=&expected->ring[k];
            assert(r);
            assert(r->pending && r->session==expected && r->sid==a[j].surfaceID &&
                   a[j].callback==(uintptr_t)meta_ring_done && a[j].channel==1 &&
                   a[j].width==64 && a[j].height==177);
            for(unsigned i=0;i<META_ALLOC;i++)assert(((uint8_t*)r->surface)[i]==META_FILL);
            ++submits;
        }
        return submit_fail?-1:0;
    }
    assert(a->callback==(uintptr_t)meta_done && a->refcon==(uintptr_t)&expected->metadata_tickets[expected->metadata_attempts-1] && a->surfaceID==76+allocs);
    assert(a->width==64 && a->height==177 && a->format==0 && a->channel==1);
    for(unsigned i=0;i<META_ALLOC;i++) assert(buf[i]==META_FILL);
    assert(!receive_arm);++submits;return submit_fail?-1:0;
}
static CFMutableDictionaryRef mock_dict(CFAllocatorRef a,CFIndex n,const void *k,const void *v){
    (void)a;(void)n;(void)k;(void)v;
    if(!dict_in_use){dict_in_use=true;exposure_value.type=0;iso_value.type=0;return (void*)2;}
    assert(!still_dict_in_use);still_dict_in_use=true;still_exposure_value.type=0;still_iso_value.type=0;return (void*)14;
}
static CFNumberRef mock_num(CFAllocatorRef a,int32_t n,const void *v){
    (void)a;temporary.type=n;
    if(n==kCFNumberFloat64Type)temporary.f64=*(const double*)v;
    else if(n==kCFNumberSInt32Type)temporary.i32=*(const int32_t*)v;
    else assert(0);
    return &temporary;
}
static void mock_set(CFMutableDictionaryRef d,const void*k,const void*v){
    assert((d==(void*)2 || d==(void*)14) && v==&temporary);
    if(k==exposure_key)*(d==(void*)2?&exposure_value:&still_exposure_value)=temporary;
    else if(k==iso_key)*(d==(void*)2?&iso_value:&still_iso_value)=temporary;
    else assert(k==key);
}
static const void *mock_get(CFDictionaryRef d,const void *k){
    assert(d==(void*)2 || d==(void*)14);
    MockNumber *e=d==(void*)2?&exposure_value:&still_exposure_value;
    MockNumber *i=d==(void*)2?&iso_value:&still_iso_value;
    if(k==exposure_key && e->type)return e;
    if(k==iso_key && i->type)return i;
    return NULL;
}
static CFTypeID mock_type(CFTypeRef p){
    if(p==(void*)2 || p==(void*)14)return 1;
    assert(p==&temporary || p==&exposure_value || p==&iso_value || p==&still_exposure_value || p==&still_iso_value);return 2;
}
static CFTypeID mock_dict_type(void){return 1;}
static CFTypeID mock_num_type(void){return 2;}
static bool mock_num_get(CFNumberRef ref,int32_t t,void *out){
    const MockNumber *n=ref;
    if(n->type!=t)return false;
    if(t==kCFNumberFloat64Type)*(double*)out=n->f64;
    else if(t==kCFNumberSInt32Type)*(int32_t*)out=n->i32;
    else assert(0);
    return true;
}
static void mock_attach(CFTypeRef sb,CFStringRef k,CFTypeRef dict,uint32_t mode){
    assert(sb==(void*)9 && k==attachment_key && (dict==(void*)2 || dict==(void*)14) && mode==kCMAttachmentMode_ShouldPropagate);
    attached=true;attached_dict=dict;
}
static CFTypeRef mock_get_attachment(CFTypeRef sb,CFStringRef k,uint32_t *mode){
    assert(sb==(void*)9 && k==attachment_key && mode && attached);
    *mode=attachment_fail?0:kCMAttachmentMode_ShouldPropagate;
    return attached_dict;
}
static bool is_meta(const void *s){return (uintptr_t)s>=(uintptr_t)buffers && (uintptr_t)s<(uintptr_t)buffers+sizeof(buffers) && ((uintptr_t)s-(uintptr_t)buffers)%META_ALLOC==0;}
static void mock_release(CFTypeRef v){if(is_meta(v))++releases;else if(v==(void*)2){assert(dict_in_use);dict_in_use=false;}else if(v==(void*)14){assert(still_dict_in_use);still_dict_in_use=false;}}
static IOSurfaceRef mock_create(CFDictionaryRef d){assert(d==(void*)2 && allocs<1024);buf=buffers[allocs++];return buf;}
#define GEOM(name,val) static size_t name(IOSurfaceRef s){assert(is_meta(s));return val;}
GEOM(size,META_ALLOC) GEOM(width,64) GEOM(height,177) GEOM(stride,64) GEOM(element,1) GEOM(planes,0)
static uint32_t sid(IOSurfaceRef s){assert(is_meta(s));return 77u+(unsigned)(((uint8_t*)s-(uint8_t*)buffers)/META_ALLOC);}
static uint32_t fmt(IOSurfaceRef s){assert(is_meta(s));return 0;}
static void *base(IOSurfaceRef s){assert(is_meta(s));return s;}
static kern_return_t lock(IOSurfaceRef s,uint32_t flags,uint32_t *seed){
    assert((is_meta(s) || s==(void*)5 || s==(void*)8) && flags<=1 && !seed);
    if(is_meta(s))++locks;return 0;
}
static kern_return_t unlock(IOSurfaceRef s,uint32_t flags,uint32_t *seed){assert((is_meta(s) || s==(void*)5 || s==(void*)8) && flags<=1 && !seed);return 0;}
static CFIndex mock_retain_count(CFTypeRef p){assert(p==(void*)4 || p==(void*)7);return p==(void*)4 && hold_image?2:1;}
static int64_t mock_ns(uint64_t t){return (int64_t)t;}
static void *mock_plane(IOSurfaceRef s,size_t plane){
    assert((s==(void*)5 || s==(void*)8) && plane<2);
    return (s==(void*)5?source:destination)+(plane?4032u*3024u:0);
}
static size_t mock_plane_stride(IOSurfaceRef s,size_t plane){assert((s==(void*)5||s==(void*)8)&&plane<2);return 4032;}
static size_t mock_plane_h(IOSurfaceRef s,size_t plane){assert((s==(void*)5||s==(void*)8)&&plane<2);return plane?1512:3024;}
static CFStringRef mock_string(CFAllocatorRef a,const char*b,uint32_t c){(void)a;(void)b;(void)c;return NULL;}
static CFIndex mock_qcount(CMBufferQueueRef q){(void)q;return 0;}
static CMTime mock_time(int64_t v,int32_t scale){CMTime t={0};t.value=v;t.timescale=scale;return t;}
static OSStatus mock_sample(CFAllocatorRef a,CVPixelBufferRef pb,bool ready,void *cb,void *ref,CMVideoFormatDescriptionRef fmt,const CMSampleTimingInfo *t,CMSampleBufferRef *out){
    assert(!a && pb==(void*)7 && ready && !cb && !ref && fmt==(void*)6 && t->presentationTimeStamp.timescale==1000000000);
    /* N69 180-degree copy, including preserved U/V ordering. */
    assert(destination[4032u*3024u-1]==source[0]);
    assert(destination[sizeof(destination)-2]==source[4032u*3024u] && destination[sizeof(destination)-1]==source[4032u*3024u+1]);
    attached=false;*out=(void*)9;return 0;
}
static OSStatus mock_enqueue(CMBufferQueueRef q,CFTypeRef sb){
    assert((q==(void*)10 || q==(void*)15) && sb==(void*)9 && attached);
    const MockNumber *e=mock_get(attached_dict,exposure_key),*i=mock_get(attached_dict,iso_key);
    assert(e && e->type==kCFNumberFloat64Type &&
           (uint32_t)(e->f64*1000000.0+0.5)==(q==(void*)10?expected_exposure_us:expected_still_exposure));
    assert(i);
    double want_iso=q==(void*)15?expected_still_iso:expected_preview_iso;
    if(want_iso!=0.0)
        assert(i->type==kCFNumberFloat64Type && i->f64==want_iso);
    else assert(i->type==kCFNumberSInt32Type && i->i32==100);
    if(queue_fail)return -1;
    if(q==(void*)10)++enqueued;else ++still_enqueued;
    return 0;
}
static void put16(unsigned off,uint16_t val){buf[off]=(uint8_t)val;buf[off+1]=(uint8_t)(val>>8);}
static void put32(unsigned off,uint32_t val){put16(off,(uint16_t)val);put16(off+2,(uint16_t)(val>>16));}
static void fill_ae(uint32_t frame,uint32_t exp,uint16_t b) {
    put16(0,0x032c);put16(2,1);put32(0xc,frame);put32(0x10,25);
    put32(0x18,640);put32(0x1c,0x12ac);put32(0x20,0x1980);
    put32(0x12ac,exp);put16(0x12b0,2048);put16(0x12b2,b);put16(0x12b4,256);
}
int main(int argc,char **argv) {
    H6Device d={0};H6Stream st={0};H6Session s={0};MetaPoolQuery q={0};
    g_log_fd=open("/dev/null",O_WRONLY);assert(g_log_fd>=0);
    pthread_mutex_init(&d.isp_lock,NULL);pthread_mutex_init(&st.lock,NULL);
    d.conn=99;d.wake_port=88;st.dev=&d;st.session=&s;s.stream=&st;s.id=1;expected=&s;
    st.running=1;st.trial_full_photo=true;st.trial_yuv_photo=true;st.out_w=4032;st.out_h=3024;st.out_pixfmt=PIXFMT_420F;
    st.first_published=true;st.startup_good=4;st.ae_enabled=1;st.pool_id=2;
    p_IOConnectCallScalarMethod=mock_query;p_IOConnectCallAsyncMethod=mock_submit;p_CFGetRetainCount=mock_retain_count;
    p_CFDictionaryCreateMutable=mock_dict;p_CFNumberCreate=mock_num;p_CFDictionarySetValue=mock_set;p_CFRelease=mock_release;
    p_CFDictionaryGetValue=mock_get;p_CFGetTypeID=mock_type;p_CFDictionaryGetTypeID=mock_dict_type;
    p_CFNumberGetTypeID=mock_num_type;p_CFNumberGetValue=mock_num_get;
    p_CMSetAttachment=mock_attach;p_CMGetAttachment=mock_get_attachment;
    p_kFigCaptureStreamMetadata_ExposureTime=&exposure_key;
    p_kFigCaptureStreamMetadata_ISOSpeedRating=&iso_key;
    p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary=&attachment_key;
    p_kIOSurfaceWidth=p_kIOSurfaceHeight=p_kIOSurfaceBytesPerRow=p_kIOSurfaceBytesPerElement=p_kIOSurfaceAllocSize=&key;
    p_IOSurfaceCreate=mock_create;p_IOSurfaceGetAllocSize=size;p_IOSurfaceGetWidth=width;p_IOSurfaceGetHeight=height;
    p_IOSurfaceGetBytesPerRow=stride;p_IOSurfaceGetBytesPerElement=element;p_IOSurfaceGetPlaneCount=planes;
    p_IOSurfaceGetID=sid;p_IOSurfaceGetPixelFormat=fmt;p_IOSurfaceGetBaseAddress=base;p_IOSurfaceLock=lock;p_IOSurfaceUnlock=unlock;
    p_FigHostTimeToNanoseconds=mock_ns;p_IOSurfaceGetBaseAddressOfPlane=mock_plane;
    p_IOSurfaceGetBytesPerRowOfPlane=mock_plane_stride;p_IOSurfaceGetHeightOfPlane=mock_plane_h;
    p_CFStringCreateWithCString=mock_string;p_CMBufferQueueGetBufferCount=mock_qcount;
    p_CMTimeMake=mock_time;p_kCMTimeInvalid=&invalid_time;
    p_CMSampleBufferCreateForImageBuffer=mock_sample;p_CMBufferQueueEnqueue=mock_enqueue;
    st.active_fmt_desc=(void*)6;st.preview_queue=(void*)10;
    source[0]=73;source[4032u*3024u]=36;source[4032u*3024u+1]=151;
    q.count=16;assert(!meta_catalogue_matches(&q,2));
    metadata_receive_tick(&st);assert(!queries && !submits);
    alloc_arm=true;blocked=true;metadata_receive_tick(&st);assert(!queries);blocked=false;
    receive_arm=true;metadata_receive_tick(&st);assert(!queries);receive_arm=false;
    metadata_receive_tick(&st);assert(queries==1 && !submits && releases==1 && locks==1);
    metadata_receive_tick(&st);assert(queries==1);
    /* Simulate explicit host restart and arm. */
    meta_process_attempted=0;d.metadata_receive_used=false;alloc_arm=false;receive_arm=true;
    st.frame_count=60;
    metadata_receive_tick(&st);assert(queries==2 && submits==1 && releases==1 && consumes==1 && s.metadata_submitted && !receive_arm);
    void *args[4]={0,0,(void*)(uintptr_t)s.metadata_sid,(void*)42};
    assert(!meta_callback_matches(&s,0,(void**)1,2));
    assert(meta_callback_matches(&s,0,args,4));
    args[3]=args[2];assert(!meta_callback_matches(&s,0,args,4));args[3]=(void*)42;
    assert(!meta_callback_matches(&s,0,args,5));
    assert(!meta_callback_matches(&s,-1,args,4));
    fill_ae(62,49997,291);
    MetaAE decoded={0};
    assert(meta_decode_ae(buf,META_BYTES,&decoded));
    assert(decoded.frame==62 && decoded.section==0x12ac && decoded.exposure_us==49997 &&
           decoded.gain_a==2048 && decoded.gain_b==291 && decoded.gain_c==256);
    put32(0x1c,0xffffffff);assert(!meta_decode_ae(buf,META_BYTES,&decoded));
    fill_ae(62,66663,983);assert(meta_decode_ae(buf,META_BYTES,&decoded));
    fill_ae(62,66663,2730);assert(meta_decode_ae(buf,META_BYTES,&decoded));
    st.slots[0].sid=42;st.slots[0].in_isp=1;st.slots[0].pb=(void*)4;st.slots[0].surf=(void*)5;st.slots[0].bgra_pb=(void*)7;st.slots[0].bgra_surf=(void*)8;
    s.tickets[0].session=&s;s.tickets[0].index=0;
    assert(!meta_match_peer(&s,(uint32_t[]){0,0,42,s.metadata_sid},4,&decoded));
    for(unsigned i=0;i<META_BURST_LIMIT;i++) {
        assert(s.metadata_attempts==i+1 && submits==i+1 && s.metadata_pairs==i);
        H6MetadataTicket *ticket=&s.metadata_tickets[i];
        assert(ticket->surface==buf && ticket->sid==s.metadata_sid);
        for(unsigned j=0;j<i;j++) {
            assert(s.metadata_tickets[j].surface!=ticket->surface && s.metadata_tickets[j].sid!=ticket->sid);
            unsigned before=locks;
            void *oldargs[]={0,0,(void*)(uintptr_t)s.metadata_tickets[j].sid,(void*)42};
            meta_done(&s.metadata_tickets[j],0,oldargs,4);
            assert(!s.metadata_completed && !s.metadata_fault && locks==before);
        }
        unsigned submit_frame=60+i*30;
        st.frame_count=submit_frame+1;
        const uint32_t us[]={66663,49997,8000,1234,25000,66663};
        expected_exposure_us=us[i];
        fill_ae(st.frame_count+1,expected_exposure_us,900+i);
        args[2]=(void*)(uintptr_t)s.metadata_sid;
        unsigned before=locks;
        /* Simulate both normal enqueue and ordinary pacing. Keep the image
         * retained until after the callback to exercise deferred recycle. */
        bool paced=i==2;
        st.trial_pace=paced;st.trial_next_ns=paced?2000000:0;
        hold_image=true;
        unsigned pubs=enqueued;
        meta_done(ticket,0,args,4);
        assert(st.frame_count==submit_frame+2 && s.metadata_processed==i+1);
        assert(enqueued==pubs+!paced);
        assert(s.metadata_completed && locks==before+1 && !s.metadata_fault &&
               st.slots[0].in_isp==0 && s.metadata_peer_sid==42 && s.metadata_pairs==i+1);
        meta_done(ticket,0,args,4);assert(locks==before+1 && !s.metadata_fault);
        st.frame_count=submit_frame+30;
        metadata_receive_tick(&st);assert(submits==i+1); /* not yet recycled */
        hold_image=false;st.trial_pace=false;st.trial_next_ns=0;
        recycle_free_slots_locked(&st);
        assert(recycles==i+1 && st.slots[0].in_isp==1 && s.metadata_peer_recycled);
        recycle_free_slots_locked(&st);assert(recycles==i+1);
        st.frame_count=submit_frame+29;
        metadata_receive_tick(&st);assert(submits==i+1); /* spacing */
        st.frame_count=submit_frame+30;
        metadata_receive_tick(&st);
    }
    assert(submits==META_BURST_LIMIT && queries==META_BURST_LIMIT+1 && consumes==1 && releases==1);
    assert(s.metadata_pairs==META_BURST_LIMIT && s.metadata_peer_recycled && s.metadata_processed==6 && s.metadata_published==5 && s.metadata_paced==1 && s.metadata_exposure_verified==5 && enqueued==5);
    /* Ordinary image callback still enters the same worker and does not
     * change metadata counters. */
    unsigned old_frame=st.frame_count, old_recycles=recycles;
    expected_exposure_us=33000;
    on_frame_done(&s.tickets[0],0,NULL,0);
    assert(st.frame_count==old_frame+1 && recycles==old_recycles+1 && enqueued==6 &&
           s.metadata_pairs==6 && s.metadata_processed==6 && s.metadata_published==5 && s.metadata_exposure_verified==5);
    expected_exposure_us=66663;
    /* Stale flag consumption must not authorize a second process attempt. */
    H6Session bad={0};bad.stream=&st;bad.id=2;st.session=&bad;expected=&bad;
    bad.tickets[0].session=&bad;bad.tickets[0].index=0;
    d.metadata_receive_used=false;receive_arm=true;metadata_receive_tick(&st);assert(submits==6);
    meta_process_attempted=0;d.metadata_receive_used=false;stale=true;
    metadata_receive_tick(&st);assert(submits==6 && consumes==2);
    /* Invalid firmware frame: stop, preserve image ownership, no retry. */
    stale=false;meta_process_attempted=0;d.metadata_receive_used=false;
    st.frame_count=60;metadata_receive_tick(&st);assert(submits==7);
    fill_ae(63,66663,983);
    args[2]=(void*)(uintptr_t)bad.metadata_sid;
    st.frame_count=61;
    meta_done(&bad.metadata_tickets[0],0,args,4);
    assert(bad.metadata_completed && bad.metadata_fault && !bad.metadata_pairs && st.slots[0].in_isp==1);
    st.frame_count=120;metadata_receive_tick(&st);assert(submits==7);
    /* Recycle failure must never authorize another submission. */
    H6Session failed={0};failed.stream=&st;failed.id=3;st.session=&failed;expected=&failed;
    failed.tickets[0].session=&failed;failed.tickets[0].index=0;
    meta_process_attempted=0;d.metadata_receive_used=false;receive_arm=true;
    st.frame_count=60;metadata_receive_tick(&st);assert(submits==8);
    fill_ae(62,66663,983);st.frame_count=61;args[2]=(void*)(uintptr_t)failed.metadata_sid;
    recycle_fail=true;meta_done(&failed.metadata_tickets[0],0,args,4);assert(failed.metadata_pairs==1 && failed.metadata_processed==1);
    assert(failed.metadata_fault && !failed.metadata_peer_recycled && failed.metadata_peer_recycle_attempted);
    st.frame_count=120;metadata_receive_tick(&st);assert(submits==8);
    /* Async submission error stays quarantined, even if a callback follows. */
    H6Session error={0};error.stream=&st;error.id=4;st.session=&error;expected=&error;
    meta_process_attempted=0;d.metadata_receive_used=false;receive_arm=true;submit_fail=true;
    st.frame_count=60;metadata_receive_tick(&st);assert(submits==9 && error.metadata_fault && error.metadata_submitted);
    fill_ae(62,66663,983);st.frame_count=61;args[2]=(void*)(uintptr_t)error.metadata_sid;
    meta_done(&error.metadata_tickets[0],0,args,4);
    assert(!error.metadata_pairs && st.slots[0].in_isp==1);
    st.frame_count=120;metadata_receive_tick(&st);assert(submits==9);
    H6Session qbad={0};qbad.stream=&st;qbad.id=5;st.session=&qbad;expected=&qbad;
    qbad.tickets[0].session=&qbad;qbad.tickets[0].index=0;
    meta_process_attempted=0;d.metadata_receive_used=false;receive_arm=true;submit_fail=false;recycle_fail=false;queue_fail=true;
    st.frame_count=60;metadata_receive_tick(&st);assert(submits==10);
    fill_ae(62,66663,983);st.frame_count=61;args[2]=(void*)(uintptr_t)qbad.metadata_sid;
    meta_done(&qbad.metadata_tickets[0],0,args,4);
    assert(qbad.metadata_pairs==1 && qbad.metadata_processed==1 && !qbad.metadata_published && qbad.metadata_fault && qbad.metadata_peer_recycled);
    st.frame_count=120;metadata_receive_tick(&st);assert(submits==10);
    H6Session ab={0};ab.stream=&st;ab.id=6;st.session=&ab;expected=&ab;
    ab.tickets[0].session=&ab;ab.tickets[0].index=0;
    meta_process_attempted=0;d.metadata_receive_used=false;receive_arm=true;queue_fail=false;attachment_fail=true;
    st.frame_count=60;metadata_receive_tick(&st);assert(submits==11);
    fill_ae(62,66663,983);st.frame_count=61;args[2]=(void*)(uintptr_t)ab.metadata_sid;
    unsigned n=enqueued;
    meta_done(&ab.metadata_tickets[0],0,args,4);
    assert(ab.metadata_processed==1 && !ab.metadata_exposure_verified && !ab.metadata_published &&
        ab.metadata_fault && ab.metadata_peer_recycled && enqueued==n);
    st.frame_count=120;metadata_receive_tick(&st);assert(submits==11);
    H6Session missing={0};missing.stream=&st;missing.id=7;st.session=&missing;expected=&missing;
    meta_process_attempted=0;d.metadata_receive_used=false;receive_arm=true;p_CMGetAttachment=NULL;
    st.frame_count=60;metadata_receive_tick(&st);assert(submits==11 && missing.metadata_fault && !receive_arm && !missing.metadata_submitted);
    /* Ordinary shutter tests: exact still, timeout with late valid peer,
     * failed attachment fallback, duplicate request, ineligible capture. */
    p_CMGetAttachment=mock_get_attachment;
    st.still_queue=(void*)15;
    expected_exposure_us=33000;
    attachment_fail=false;
    unsigned base_submits=submits;
    for(unsigned mode=0;mode<5;mode++) {
        H6Session capture={0};capture.stream=&st;capture.id=8+mode;st.session=&capture;expected=&capture;
        capture.tickets[0].session=&capture;capture.tickets[0].index=0;
        meta_process_attempted=0;d.metadata_receive_used=false;still_arm=true;
        st.still_pending=0;st.still_count=0;st.frame_count=70;st.focus_frames=st.settle_frames=0;
        st.slots[0].in_isp=1;
        unsigned photos=still_enqueued, prior_submits=submits;
        expected_still_exposure=mode==0?49997:33000;
        /* Preview-only tick must never consume the still arm. */
        metadata_receive_tick(&st);assert(still_arm && submits==prior_submits);
        meta_note_still_request(&st,true);
        assert(!still_arm && capture.metadata_still_intent && !capture.metadata_still_trial);
        st.still_pending=1;
        blocked=mode==4;
        on_frame_done(&capture.tickets[0],0,NULL,0);
        blocked=false;
        if(mode==4) {
            assert(still_enqueued==photos+1 && !st.still_pending && submits==prior_submits &&
                !capture.metadata_still_intent && !capture.metadata_still_wait);
            continue;
        }
        assert(capture.metadata_still_trial && capture.metadata_still_wait && submits==prior_submits+1 &&
               still_enqueued==photos && st.still_pending && st.frame_count==71);
        if(mode==1) {
            /* Four normal callbacks exhaust the bounded wait; capture with
             * baseline exposure. A later valid metadata frame only previews. */
            for(unsigned j=0;j<META_STILL_LIMIT_FRAMES;j++)on_frame_done(&capture.tickets[0],0,NULL,0);
            assert(!st.still_pending && !capture.metadata_still_wait && still_enqueued==photos+1);
        } else if(mode==3) {
            meta_note_still_request(&st,true); /* duplicate during outstanding wait */
            on_frame_done(&capture.tickets[0],0,NULL,0);
            assert(!st.still_pending && !capture.metadata_still_wait && still_enqueued==photos+1);
        } else {
            on_frame_done(&capture.tickets[0],0,NULL,0);
            assert(st.still_pending && capture.metadata_still_wait && still_enqueued==photos);
        }
        attachment_fail=mode==2;
        fill_ae(st.frame_count+1,49997,983);
        /* Stock calibration on exact (or late/failing) frame; only mode 0 publishes it. */
        put32(0x14,0x78);put32(0x78+0x168,23);put32(0x78+0x16c,185466);put16(0x78+0x184,273);
        if(mode==0)expected_still_iso=23.0*8.0*(983.0/256.0)/(273.0/256.0);
        args[2]=(void*)(uintptr_t)capture.metadata_sid;
        meta_done(&capture.metadata_tickets[0],0,args,4);
        attachment_fail=false;
        assert(still_enqueued==photos+1 && !st.still_pending && !capture.metadata_still_wait &&
            capture.metadata_pairs==1 && capture.metadata_processed==1 && capture.metadata_peer_recycled);
        assert(capture.metadata_still_verified==(mode==0) &&
               capture.metadata_still_published==(mode==0) && capture.metadata_fault==(mode==2));
        assert(submits==prior_submits+1 && !capture.metadata_exposure_verified);
        /* No measurement is carried into another ordinary still. */
        expected_still_exposure=33000;expected_still_iso=0;st.still_pending=1;
        on_frame_done(&capture.tickets[0],0,NULL,0);
        assert(still_enqueued==photos+2 && capture.metadata_still_published==(mode==0) && submits==prior_submits+1);
    }
    assert(submits==base_submits+4 && still_consumes==5);
    /* Synthetic preview propagation: success, bounded count/time, failed
       attachment fallback, conflicting capture state and missing symbols.
       The metadata query, submit and allocation counters must not move. */
    unsigned before_probes=queries,probe_submits=submits,probe_allocs=allocs;
    for(unsigned mode=0;mode<6;mode++){
        H6Session probe={0};probe.stream=&st;probe.id=20+mode;st.session=&probe;expected=&probe;
        probe.tickets[0].session=&probe;probe.tickets[0].index=0;
        meta_process_attempted=0;d.metadata_receive_used=false;probe_arm=true;
        st.still_pending=0;st.still_count=0;st.frame_count=89;st.focus_frames=st.settle_frames=0;
        st.slots[0].in_isp=1;
        unsigned prior_enqueued=enqueued;
        expected_exposure_us=(mode==3 || mode==5)?33000:META_PROBE_EXPOSURE_US;
        attachment_fail=mode==3;
        if(mode==5)p_CMGetAttachment=NULL;
        on_frame_done(&probe.tickets[0],0,NULL,0);
        attachment_fail=false;p_CMGetAttachment=mock_get_attachment;
        assert(enqueued==prior_enqueued+1);
        if(mode==5){
            assert(probe_arm && !probe.metadata_probe_started);
            probe_arm=false;
            continue;
        }
        assert(!probe_arm && probe.metadata_probe_started && probe.metadata_probe_attempts==1);
        assert(probe.metadata_probe_verified==(mode!=3) && probe.metadata_probe_published==(mode!=3));
        assert(probe.metadata_probe_active==(mode!=3));
        if(mode==0){
            on_frame_done(&probe.tickets[0],0,NULL,0);
            assert(probe.metadata_probe_attempts==2 && probe.metadata_probe_verified==2 && probe.metadata_probe_published==2);
            /* Simulate a shutter route unexpectedly using the dedicated queue.
               It must stop the probe and never receive synthetic exposure. */
            st.still_pending=1;expected_still_exposure=33000;
        } else if(mode==1)probe.metadata_probe_attempts=META_PROBE_LIMIT_FRAMES;
        else if(mode==2)test_clock+=META_PROBE_LIMIT_NS;
        else if(mode==4)blocked=true;
        expected_exposure_us=33000;
        on_frame_done(&probe.tickets[0],0,NULL,0);
        assert(!probe.metadata_probe_active);
        blocked=false;
        unsigned final_count=probe.metadata_probe_attempts;
        on_frame_done(&probe.tickets[0],0,NULL,0);
        assert(probe.metadata_probe_attempts==final_count);
    }
    assert(queries==before_probes && submits==probe_submits && allocs==probe_allocs && probe_consumes==5);
    /* Exact same cap and ownership, fivefold tighter spacing. Run the
       real callback worker, including intervening ordinary frames. */
    H6Session dense={0};dense.stream=&st;dense.id=30;st.session=&dense;expected=&dense;
    dense.tickets[0].session=&dense;dense.tickets[0].index=0;
    meta_process_attempted=0;d.metadata_receive_used=false;dense_arm=true;
    st.still_pending=0;st.still_count=0;st.frame_count=59;st.focus_frames=st.settle_frames=0;
    st.slots[0].in_isp=1;expected_exposure_us=33000;
    unsigned dense_submits=submits,dense_queries=queries,dense_allocs=allocs;
    /* Incompatible dual arm must not perform a query or submission. */
    probe_arm=true;metadata_receive_tick(&st);
    assert(submits==dense_submits && queries==dense_queries && dense_arm);
    probe_arm=false;
    on_frame_done(&dense.tickets[0],0,NULL,0);
    assert(!dense_arm && dense.metadata_dense && dense.metadata_batch_armed && dense_consumes==1);
    for(unsigned i=0;i<META_BURST_LIMIT;i++){
        unsigned submission=60+i*META_DENSE_SPACING;
        assert(st.frame_count==submission && dense.metadata_last_submit_frame==submission &&
               submits==dense_submits+i+1 && dense.metadata_attempts==i+1);
        /* A callback still outstanding must preclude another submit even
           after the nominal spacing has elapsed. */
        st.frame_count=submission+META_DENSE_SPACING;
        metadata_receive_tick(&st);
        assert(submits==dense_submits+i+1);
        st.frame_count=submission;
        on_frame_done(&dense.tickets[0],0,NULL,0);
        assert(st.frame_count==submission+1);
        expected_exposure_us=66663-i*3000;
        fill_ae(st.frame_count+1,expected_exposure_us,983+i);
        args[2]=(void*)(uintptr_t)dense.metadata_sid;
        meta_done(&dense.metadata_tickets[i],0,args,4);
        assert(dense.metadata_pairs==i+1 && dense.metadata_processed==i+1 &&
               dense.metadata_peer_recycled && !dense.metadata_fault && dense.metadata_exposure_verified==i+1);
        expected_exposure_us=33000;
        for(unsigned j=2;j<META_DENSE_SPACING;j++){
            on_frame_done(&dense.tickets[0],0,NULL,0);
            assert(submits==dense_submits+i+1+(j==META_DENSE_SPACING-1 && i+1<META_BURST_LIMIT));
        }
    }
    assert(submits==dense_submits+META_BURST_LIMIT && queries==dense_queries+META_BURST_LIMIT &&
           allocs==dense_allocs+META_BURST_LIMIT && dense.metadata_published==META_BURST_LIMIT);
    for(unsigned j=0;j<8;j++)on_frame_done(&dense.tickets[0],0,NULL,0);
    assert(dense.metadata_attempts==META_BURST_LIMIT && submits==dense_submits+META_BURST_LIMIT);
    /* Tight cadence: request the next metadata only after the previous
       completion finishes normal publication and image recycling. */
    H6Session tight={0};tight.stream=&st;tight.id=31;st.session=&tight;expected=&tight;
    tight.tickets[0].session=&tight;tight.tickets[0].index=0;
    meta_process_attempted=0;d.metadata_receive_used=false;tight_arm=true;
    st.still_pending=0;st.still_count=0;st.frame_count=59;st.focus_frames=st.settle_frames=0;
    st.slots[0].in_isp=1;expected_exposure_us=33000;
    unsigned tight_submits=submits,tight_queries=queries,tight_allocs=allocs;
    dense_arm=true;metadata_receive_tick(&st);
    assert(submits==tight_submits && queries==tight_queries && tight_arm);
    dense_arm=false;
    on_frame_done(&tight.tickets[0],0,NULL,0);
    assert(!tight_arm && tight.metadata_tight && tight.metadata_batch_armed && tight_consumes==1);
    for(unsigned i=0;i<META_BURST_LIMIT;i++){
        unsigned submission=60+i*META_TIGHT_SPACING+(i>=3?1:0);
        assert(st.frame_count==submission && tight.metadata_last_submit_frame==submission &&
               submits==tight_submits+i+1 && tight.metadata_attempts==i+1);
        for(unsigned j=0;j<i;j++){
            assert(tight.metadata_tickets[j].sid!=tight.metadata_sid);
            void *oldargs[]={0,0,(void*)(uintptr_t)tight.metadata_tickets[j].sid,(void*)42};
            unsigned oldlocks=locks;
            meta_done(&tight.metadata_tickets[j],0,oldargs,4);
            assert(locks==oldlocks && tight.metadata_attempts==i+1 && !tight.metadata_fault);
        }
        expected_exposure_us=33000;
        on_frame_done(&tight.tickets[0],0,NULL,0);
        assert(st.frame_count==submission+1 && submits==tight_submits+i+1);
        expected_exposure_us=66663-i*3000;
        fill_ae(st.frame_count+1,expected_exposure_us,983+i);
        args[2]=(void*)(uintptr_t)tight.metadata_sid;
        hold_image=i==2;
        meta_done(&tight.metadata_tickets[i],0,args,4);
        assert(tight.metadata_pairs==i+1 && tight.metadata_processed==i+1 &&
               !tight.metadata_fault && tight.metadata_exposure_verified==i+1);
        if(i==2){
            assert(submits==tight_submits+i+1 && !tight.metadata_peer_recycled);
            /* Neither the callback nor an explicit tick can submit while held. */
            metadata_receive_tick(&st);assert(submits==tight_submits+i+1);
            hold_image=false;recycle_free_slots_locked(&st);
            assert(tight.metadata_peer_recycled);
            expected_exposure_us=33000;
            on_frame_done(&tight.tickets[0],0,NULL,0);
        }
        assert(submits==tight_submits+i+1+(i+1<META_BURST_LIMIT));
    }
    assert(submits==tight_submits+META_BURST_LIMIT && queries==tight_queries+META_BURST_LIMIT &&
           allocs==tight_allocs+META_BURST_LIMIT && tight.metadata_published==META_BURST_LIMIT &&
           tight.metadata_peer_recycled);
    expected_exposure_us=33000;
    for(unsigned j=0;j<8;j++)on_frame_done(&tight.tickets[0],0,NULL,0);
    assert(tight.metadata_attempts==META_BURST_LIMIT && submits==tight_submits+META_BURST_LIMIT);
    /* Sustained mode is the already-tested tight scheduler with a higher
       explicit finite ticket/surface cap. All normal modes remain at six. */
    H6Session sustained={0};sustained.stream=&st;sustained.id=32;st.session=&sustained;expected=&sustained;
    sustained.tickets[0].session=&sustained;sustained.tickets[0].index=0;
    meta_process_attempted=0;d.metadata_receive_used=false;sustain_arm=true;
    st.still_pending=0;st.still_count=0;st.frame_count=59;st.focus_frames=st.settle_frames=0;
    st.slots[0].in_isp=1;expected_exposure_us=33000;
    unsigned sustained_submits=submits,sustained_queries=queries,sustained_allocs=allocs;
    tight_arm=true;metadata_receive_tick(&st);
    assert(submits==sustained_submits && queries==sustained_queries && sustain_arm);
    tight_arm=false;
    assert(meta_request_cap(&sustained)==META_BURST_LIMIT);
    on_frame_done(&sustained.tickets[0],0,NULL,0);
    assert(!sustain_arm && sustained.metadata_tight && sustained.metadata_sustain &&
           sustained.metadata_batch_armed && sustain_consumes==1 && meta_request_cap(&sustained)==META_SUSTAIN_LIMIT);
    for(unsigned i=0;i<META_SUSTAIN_LIMIT;i++){
        unsigned submission=60+i*META_TIGHT_SPACING;
        assert(st.frame_count==submission && sustained.metadata_last_submit_frame==submission &&
               submits==sustained_submits+i+1 && sustained.metadata_attempts==i+1);
        for(unsigned j=0;j<i;j++){
            assert(sustained.metadata_tickets[j].sid!=sustained.metadata_sid);
            assert(sustained.metadata_tickets[j].surface!=sustained.metadata_surface);
        }
        expected_exposure_us=33000;expected_preview_iso=0.0;
        on_frame_done(&sustained.tickets[0],0,NULL,0);
        assert(st.frame_count==submission+1 && submits==sustained_submits+i+1);
        expected_exposure_us=66663-(i%12)*3000;
        fill_ae(st.frame_count+1,expected_exposure_us,983+i);
        put32(0x14,0x78);put32(0x78+0x168,23);put32(0x78+0x16c,185466);
        put16(0x78+0x184,i==7?0:273);
        /* A bad calibration leaves that frame exposure-only. All other
         * exact frames get their own ISO, never the preceding frame's. */
        expected_preview_iso=i==7?0.0:23.0*8.0*((983.0+i)/256.0)/(273.0/256.0);
        args[2]=(void*)(uintptr_t)sustained.metadata_sid;
        meta_done(&sustained.metadata_tickets[i],0,args,4);
        assert(sustained.metadata_pairs==i+1 && sustained.metadata_processed==i+1 &&
               !sustained.metadata_fault && sustained.metadata_exposure_verified==i+1);
        assert(submits==sustained_submits+i+1+(i+1<META_SUSTAIN_LIMIT));
    }
    assert(submits==sustained_submits+META_SUSTAIN_LIMIT && queries==sustained_queries+META_SUSTAIN_LIMIT &&
           allocs==sustained_allocs+META_SUSTAIN_LIMIT && sustained.metadata_published==META_SUSTAIN_LIMIT &&
           sustained.metadata_peer_recycled && sustained.metadata_completed);
    expected_exposure_us=33000;expected_preview_iso=0.0;
    for(unsigned j=0;j<8;j++)on_frame_done(&sustained.tickets[0],0,NULL,0);
    assert(sustained.metadata_attempts==META_SUSTAIN_LIMIT && submits==sustained_submits+META_SUSTAIN_LIMIT);
    /* A second request while the first is outstanding. Both tickets must
       stay distinct; callbacks must match exact consecutive host frames. */
    for(unsigned scenario=0;scenario<4;scenario++) {
        H6Session duplex={0};duplex.stream=&st;duplex.id=40+scenario;st.session=&duplex;expected=&duplex;
        duplex.tickets[0].session=&duplex;duplex.tickets[0].index=0;
        meta_process_attempted=0;d.metadata_receive_used=false;duplex_arm=true;
        st.still_pending=0;st.still_count=0;st.frame_count=59;st.focus_frames=st.settle_frames=0;
        st.slots[0].in_isp=1;expected_exposure_us=33000;
        unsigned start_submits=submits,start_queries=queries,start_enqueued=enqueued;
        on_frame_done(&duplex.tickets[0],0,NULL,0);
        assert(!duplex_arm && duplex.metadata_duplex && duplex.metadata_attempts==1 &&
               duplex.metadata_active_ordinal==1 && submits==start_submits+1);
        if(scenario==3) {
            /* Early completion is not an overlap. Never retry later. */
            fill_ae(61,49997,291);args[2]=(void*)(uintptr_t)duplex.metadata_sid;
            expected_exposure_us=49997;
            meta_done(&duplex.metadata_tickets[0],0,args,4);
            assert(duplex.metadata_pairs==1 && !duplex.metadata_fault);
            expected_exposure_us=33000;
            for(unsigned j=0;j<35;j++)on_frame_done(&duplex.tickets[0],0,NULL,0);
            assert(submits==start_submits+1 && !duplex.metadata_duplex_overlap);
            continue;
        }
        on_frame_done(&duplex.tickets[0],0,NULL,0);
        assert(st.frame_count==61 && duplex.metadata_attempts==2 && duplex.metadata_duplex_overlap &&
               submits==start_submits+2 && queries==start_queries+1 &&
               duplex.metadata_active_ordinal==1 &&
               duplex.metadata_surface==duplex.metadata_tickets[0].surface &&
               duplex.metadata_tickets[1].surface!=duplex.metadata_tickets[0].surface &&
               duplex.metadata_tickets[1].sid!=duplex.metadata_tickets[0].sid);
        if(scenario!=1) {
            buf=(uint8_t*)duplex.metadata_tickets[0].surface;
            fill_ae(62,49997,291);args[2]=(void*)(uintptr_t)duplex.metadata_tickets[0].sid;
            expected_exposure_us=49997;hold_image=scenario==2;
            meta_done(&duplex.metadata_tickets[0],0,args,4);
            assert(duplex.metadata_pairs==1 && duplex.metadata_processed==1 &&
                   duplex.metadata_peer_recycled==(scenario!=2) && !duplex.metadata_fault);
        }
        buf=(uint8_t*)duplex.metadata_tickets[1].surface;
        fill_ae(scenario==1?62:63,66663,983);args[2]=(void*)(uintptr_t)duplex.metadata_tickets[1].sid;
        expected_exposure_us=66663;
        unsigned oldlocks=locks,old_enqueued=enqueued;
        meta_done(&duplex.metadata_tickets[1],0,args,4);
        if(scenario==0) {
            assert(duplex.metadata_pairs==2 && duplex.metadata_processed==2 &&
                   duplex.metadata_published==2 && duplex.metadata_exposure_verified==2 &&
                   duplex.metadata_peer_recycled && !duplex.metadata_fault && st.frame_count==63 &&
                   enqueued==start_enqueued+4);
            oldlocks=locks;old_enqueued=enqueued;
            void *dup[]={0,0,(void*)(uintptr_t)duplex.metadata_tickets[0].sid,(void*)42};
            meta_done(&duplex.metadata_tickets[0],0,dup,4);
            meta_done(&duplex.metadata_tickets[1],0,args,4);
            assert(locks==oldlocks && enqueued==old_enqueued && !duplex.metadata_fault);
        } else {
            assert(duplex.metadata_fault && locks==oldlocks && enqueued==old_enqueued &&
                   duplex.metadata_pairs==(scenario==1?0u:1u));
        }
        hold_image=false;
        if(!st.slots[0].in_isp)recycle_free_slots_locked(&st);
        expected_exposure_us=33000;
        for(unsigned j=0;j<35;j++)on_frame_done(&duplex.tickets[0],0,NULL,0);
        assert(duplex.metadata_attempts==2 && submits==start_submits+2);
    }
    assert(duplex_consumes==4);
    /* Exercise rolling refill through 32 real worker calls. Each refill
       must preserve the pending ticket, submit one new surface only after
       recycle, and stop forever at the cap. Negative scenarios: deferred
       recycle, missed cadence, and failed refill. */
    for(unsigned scenario=0;scenario<4;scenario++) {
        H6Session roll={0};roll.stream=&st;roll.id=50+scenario;st.session=&roll;expected=&roll;
        roll.tickets[0].session=&roll;roll.tickets[0].index=0;
        meta_process_attempted=0;d.metadata_receive_used=false;rolling_arm=true;
        st.still_pending=0;st.still_count=0;st.frame_count=59;st.focus_frames=st.settle_frames=0;
        st.slots[0].in_isp=1;expected_exposure_us=33000;
        unsigned start_submits=submits,start_queries=queries,start_enqueued=enqueued,start_allocs=allocs;
        duplex_arm=true;metadata_receive_tick(&st);
        assert(rolling_arm && duplex_arm && submits==start_submits);
        duplex_arm=false;
        on_frame_done(&roll.tickets[0],0,NULL,0);
        assert(!rolling_arm && roll.metadata_rolling && roll.metadata_duplex && meta_request_cap(&roll)==META_ROLLING_LIMIT);
        on_frame_done(&roll.tickets[0],0,NULL,0);
        assert(roll.metadata_attempts==2 && roll.metadata_duplex_overlap && st.frame_count==61);
        if(scenario==0) {
            for(unsigned i=0;i<META_ROLLING_LIMIT;i++) {
                assert(roll.metadata_attempts==((i+2<META_ROLLING_LIMIT)?i+2:META_ROLLING_LIMIT));
                assert(roll.metadata_attempts-roll.metadata_pairs<=2u);
                H6MetadataTicket *mt=&roll.metadata_tickets[i];
                for(unsigned j=0;j<i;j++) {
                    assert(mt->sid!=roll.metadata_tickets[j].sid && mt->surface!=roll.metadata_tickets[j].surface);
                    unsigned oldlocks=locks;
                    void *dup[]={0,0,(void*)(uintptr_t)roll.metadata_tickets[j].sid,(void*)42};
                    meta_done(&roll.metadata_tickets[j],0,dup,4);
                    assert(locks==oldlocks && !roll.metadata_fault);
                }
                buf=(uint8_t*)mt->surface;
                expected_exposure_us=66663-(i%10)*2000;
                fill_ae(62+i,expected_exposure_us,983+i);args[2]=(void*)(uintptr_t)mt->sid;
                put32(0x14,0x78);put32(0x78+0x168,23);put32(0x78+0x16c,185466);put16(0x78+0x184,273);
                expected_preview_iso=23.0*8.0*((983.0+i)/256.0)/(273.0/256.0);
                meta_done(mt,0,args,4);
                expected_preview_iso=0.0;
                assert(roll.metadata_pairs==i+1 && roll.metadata_processed==i+1 &&
                       roll.metadata_published==i+1 && roll.metadata_exposure_verified==i+1 &&
                       roll.metadata_peer_recycled && !roll.metadata_fault && !roll.metadata_rolling_gap &&
                       roll.metadata_rolling_last_frame==62+i && st.frame_count==62+i);
            }
            assert(submits==start_submits+META_ROLLING_LIMIT && queries==start_queries+1 &&
                   allocs==start_allocs+META_ROLLING_LIMIT && enqueued==start_enqueued+META_ROLLING_LIMIT+2);
        } else {
            buf=(uint8_t*)roll.metadata_tickets[0].surface;
            expected_exposure_us=49997;fill_ae(62,49997,291);
            args[2]=(void*)(uintptr_t)roll.metadata_tickets[0].sid;
            hold_image=scenario==1;submit_fail=scenario==3;
            meta_done(&roll.metadata_tickets[0],0,args,4);
            assert(roll.metadata_pairs==1 && roll.metadata_processed==1);
            if(scenario==1) {
                assert(roll.metadata_attempts==2 && !roll.metadata_peer_recycled && !roll.metadata_fault);
                buf=(uint8_t*)roll.metadata_tickets[1].surface;
                fill_ae(63,66663,983);args[2]=(void*)(uintptr_t)roll.metadata_tickets[1].sid;
                unsigned oldlocks=locks;
                meta_done(&roll.metadata_tickets[1],0,args,4);
                assert(roll.metadata_fault && roll.metadata_pairs==1 && locks==oldlocks);
            } else if(scenario==2) {
                assert(roll.metadata_attempts==3 && roll.metadata_peer_recycled && !roll.metadata_fault);
                expected_exposure_us=33000;
                on_frame_done(&roll.tickets[0],0,NULL,0);
                for(unsigned i=1;i<3;i++) {
                    buf=(uint8_t*)roll.metadata_tickets[i].surface;
                    expected_exposure_us=66663;fill_ae(63+i,66663,983);
                    args[2]=(void*)(uintptr_t)roll.metadata_tickets[i].sid;
                    meta_done(&roll.metadata_tickets[i],0,args,4);
                    assert(roll.metadata_pairs==i+1 && roll.metadata_rolling_gap && !roll.metadata_fault);
                }
                /* After the final exact pending pair, transition only after
                 * every old request is drained and published. Fresh ticket
                 * number four is issued via the tight scheduler. */
                assert(!roll.metadata_rolling && !roll.metadata_duplex && roll.metadata_sustain &&
                       roll.metadata_tight && roll.metadata_attempts==4 && roll.metadata_pairs==3);
                for(unsigned i=3;i<META_ROLLING_LIMIT;i++) {
                    assert(roll.metadata_attempts==i+1 && roll.metadata_pairs==i);
                    expected_exposure_us=33000;expected_preview_iso=0.0;
                    on_frame_done(&roll.tickets[0],0,NULL,0);
                    H6MetadataTicket *mt=&roll.metadata_tickets[i];
                    buf=(uint8_t*)mt->surface;
                    expected_exposure_us=66663;
                    fill_ae(st.frame_count+1,expected_exposure_us,983+i);
                    put32(0x14,0x78);put32(0x78+0x168,23);put32(0x78+0x16c,185466);put16(0x78+0x184,273);
                    expected_preview_iso=23.0*8.0*((983.0+i)/256.0)/(273.0/256.0);
                    args[2]=(void*)(uintptr_t)mt->sid;
                    meta_done(mt,0,args,4);
                    expected_preview_iso=0.0;
                    assert(roll.metadata_pairs==i+1 && !roll.metadata_fault);
                }
                assert(roll.metadata_attempts==META_ROLLING_LIMIT && roll.metadata_published==META_ROLLING_LIMIT);
            } else {
                assert(roll.metadata_attempts==3 && roll.metadata_fault);
            }
            hold_image=false;submit_fail=false;
            if(!st.slots[0].in_isp)recycle_free_slots_locked(&st);
        }
        unsigned terminal_attempts=roll.metadata_attempts;
        expected_exposure_us=33000;
        for(unsigned j=0;j<35;j++)on_frame_done(&roll.tickets[0],0,NULL,0);
        assert(roll.metadata_attempts==terminal_attempts && submits==start_submits+terminal_attempts);
    }
    assert(rolling_consumes==4);
    /* Gain trial uses precisely one readback before the first DMA, never
       during rolling refills. No metadata submissions on rejected response. */
    for(unsigned scenario=0;scenario<3;scenario++) {
        H6Session gain={0};gain.stream=&st;gain.id=60+scenario;st.session=&gain;expected=&gain;
        gain.tickets[0].session=&gain;gain.tickets[0].index=0;
        meta_process_attempted=0;d.metadata_receive_used=false;gain_arm=true;iso_reply_mode=scenario;
        st.still_pending=0;st.still_count=0;st.frame_count=59;st.focus_frames=st.settle_frames=0;
        st.slots[0].in_isp=1;expected_exposure_us=33000;
        unsigned start_iso=iso_queries,start_submits=submits,start_queries=queries;
        rolling_arm=true;metadata_receive_tick(&st);
        assert(gain_arm && rolling_arm && iso_queries==start_iso);
        rolling_arm=false;
        on_frame_done(&gain.tickets[0],0,NULL,0);
        assert(!gain_arm && gain.metadata_gain && gain.metadata_rolling && iso_queries==start_iso+1 && queries==start_queries+1);
        if(scenario==0) {
            on_frame_done(&gain.tickets[0],0,NULL,0);
            assert(gain.metadata_attempts==2 && !gain.metadata_fault);
            for(unsigned i=0;i<META_GAIN_LIMIT;i++) {
                H6MetadataTicket *mt=&gain.metadata_tickets[i];
                buf=(uint8_t*)mt->surface;
                expected_exposure_us=66663-(i%10)*2000;
                fill_ae(62+i,expected_exposure_us,983+i);args[2]=(void*)(uintptr_t)mt->sid;
                meta_done(mt,0,args,4);
                assert(gain.metadata_pairs==i+1 && gain.metadata_published==i+1 &&
                       gain.metadata_exposure_verified==i+1 && !gain.metadata_fault &&
                       iso_queries==start_iso+1 && queries==start_queries+1);
            }
            assert(submits==start_submits+META_GAIN_LIMIT);
        } else {
            assert(gain.metadata_fault && gain.metadata_attempts==0 && submits==start_submits);
            for(unsigned j=0;j<35;j++)on_frame_done(&gain.tickets[0],0,NULL,0);
            assert(iso_queries==start_iso+1 && submits==start_submits);
        }
    }
    assert(gain_consumes==3);
    /* Continuous pool: no per-frame allocations, no finite sample cap.
       Repeated nonsequential buffer return order and ordinary image gap.
       Pace most samples to keep host test lightweight. */
    H6Session ring={0};ring.stream=&st;ring.id=100;st.session=&ring;expected=&ring;
    ring.tickets[0].session=&ring;ring.tickets[0].index=0;
    assert(meta_ring_bind_context(&d));
    ring_arm=true;gain_arm=false;test_clock=1000000;st.frame_count=0;st.still_pending=0;st.still_count=0;
    st.still_queue=(void*)15;st.focus_frames=st.settle_frames=0;st.startup_good=4;
    st.slots[0].in_isp=1;st.running=0;st.draining=false;st.trial_pace=false;
    unsigned old_allocs=allocs,old_submits=submits,old_queries=queries;
    assert(meta_ring_start(&st));st.running=1;
    assert(ring.ring_active && ring.ring_allocated==4 && meta_ring_pending(&ring)==4);
    assert(allocs==old_allocs+4 && queries==old_queries+1 && submits==old_submits+4);
    unsigned pubs=enqueued,still_before=still_enqueued,fw_frame=0;
    for(unsigned i=0;i<1200;i++) {
        H6RingSlot *r=&ring.ring[(i*3)%4];buf=r->surface;
        if(i==300) {
            void *ordinary[]={0,0,(void*)42};
            unsigned before=enqueued;
            on_frame_done(&ring.tickets[0],0,ordinary,3);
            assert(ring.ring_missing==1 && enqueued==before && st.slots[0].in_isp);
            ++fw_frame; /* image-only callback consumed one firmware frame */
        }
        expected_exposure_us=5000+i%100;expected_preview_iso=23.0*8.0*((983.0+i%10)/256.0)/(273.0/256.0);
        /* Reproduce all five observed forward skips without refusing a
           valid paired return. Host callback count and firmware sequence
           intentionally diverge for the rest of the session. */
        if(i==9 || i==27 || i==150 || i==224 || i==342)++fw_frame;
        fill_ae(++fw_frame,expected_exposure_us,983+i%10);
        put32(0x14,0x78);put32(0x78+0x168,23);put32(0x78+0x16c,185466);put16(0x78+0x184,273);
        void *pair[]={0,0,(void*)(uintptr_t)r->sid,(void*)42};
        bool publish=i%40==0;
        st.trial_pace=!publish;st.trial_next_ns=publish?0:2000000;
        if(i==400){st.still_pending=1;expected_still_exposure=expected_exposure_us;expected_still_iso=expected_preview_iso;}
        if(i%2)meta_ring_done((void*)(uintptr_t)(r)->cookie,0,pair,4);
        else on_frame_done(&ring.tickets[0],0,pair,4);
        assert(!ring.ring_fault && ring.ring_pairs==i+1 && meta_ring_pending(&ring)==4 &&
               ring.ring_submitted==i+5 && allocs==old_allocs+4 && st.slots[0].in_isp);
    }
    extern int printf(const char*,...);
    printf("continuous published=%u expected_delta=%u verified=%u stills=%u still_delta=%u paced=%u\n",ring.ring_published,enqueued-pubs,ring.ring_verified,ring.ring_stills,still_enqueued-still_before,ring.ring_paced);
    assert(ring.ring_gap_events==6 && ring.ring_fw_skipped==6 && ring.ring_last_fw==1206 && st.frame_count==1201);
    assert(ring.ring_published==30 && enqueued==pubs+30 && ring.ring_verified==30 &&
           ring.ring_stills==1 && still_enqueued==still_before+1 && ring.ring_paced==1170);
    /* Standalone return with valid current token means ownership returned,
       not a matched frame. Exercise unwritten, written, and delayed duplicate. */
    H6RingSlot *solo=&ring.ring[1];buf=solo->surface;
    uint32_t old_cookie=solo->cookie;
    void *only[]={0,0,(void*)(uintptr_t)solo->sid};
    unsigned solo_submits=submits,solo_pubs=enqueued;
    meta_ring_done((void*)(uintptr_t)old_cookie,0,only,3);
    assert(!ring.ring_fault && ring.ring_unpaired_meta==1 && ring.ring_unpaired_empty==1 &&
           submits==solo_submits+1 && enqueued==solo_pubs && meta_ring_pending(&ring)==4 && solo->cookie!=old_cookie);
    meta_ring_done((void*)(uintptr_t)old_cookie,0,only,3);
    assert(!ring.ring_fault && ring.ring_stale_cookie==1 && submits==solo_submits+1);
    buf=solo->surface;fill_ae(++fw_frame,5000,983);
    meta_ring_done((void*)(uintptr_t)solo->cookie,0,only,3);
    assert(!ring.ring_fault && ring.ring_unpaired_meta==2 && ring.ring_unpaired_empty==1 &&
           submits==solo_submits+2 && enqueued==solo_pubs);
    /* The next honest pair still publishes with its own measurements. */
    buf=solo->surface;fill_ae(++fw_frame,7000,983);
    put32(0x14,0x78);put32(0x78+0x168,23);put32(0x78+0x16c,185466);put16(0x78+0x184,273);
    expected_exposure_us=7000;expected_preview_iso=23.0*8.0*(983.0/256.0)/(273.0/256.0);
    st.trial_pace=false;
    void *pair_after_solo[]={0,0,(void*)(uintptr_t)solo->sid,(void*)42};
    meta_ring_done((void*)(uintptr_t)solo->cookie,0,pair_after_solo,4);
    assert(!ring.ring_fault && enqueued==solo_pubs+1 && ring.ring_pairs==1201);
    /* Multiple explicit returns, ambiguous pairing. Discard only those
       images instead of pretending one metadata payload matches them. */
    H6RingSlot *r1=&ring.ring[1],*r2=&ring.ring[2];
    void *mixed[]={0,0,(void*)(uintptr_t)r1->sid,(void*)(uintptr_t)r2->sid,(void*)42};
    unsigned pre_mixed=enqueued;
    meta_ring_done((void*)(uintptr_t)r1->cookie,0,mixed,5);
    assert(!ring.ring_fault && ring.ring_unpaired_batch==1 && ring.ring_unpaired_image==1 &&
           enqueued==pre_mixed && meta_ring_pending(&ring)==4 && st.slots[0].in_isp);
    /* A replay carrying a newer sequence than this slot but equal to the
       latest accepted frame on another slot cannot be attached or recycled. */
    H6RingSlot *replay=&ring.ring[0];buf=replay->surface;
    assert(replay->last_frame<ring.ring_last_fw);
    fill_ae(ring.ring_last_fw,5000,983);
    put32(0x14,0x78);put32(0x78+0x168,23);put32(0x78+0x16c,185466);put16(0x78+0x184,273);
    void *duplicate[]={0,0,(void*)(uintptr_t)replay->sid,(void*)42};
    unsigned reject_submits=submits,reject_pubs=enqueued;
    meta_ring_done((void*)(uintptr_t)(replay)->cookie,0,duplicate,4);
    assert(!ring.ring_fault && submits==reject_submits+1 && enqueued==reject_pubs && ring.ring_invalid==1);
    /* Stop returns never submit nor publish. A late callback after session
       detach cannot access a released ring surface. */
    st.running=0;st.draining=true;
    unsigned before_stop=submits;
    for(unsigned i=0;i<4;i++){
        H6RingSlot *r=&ring.ring[i];void *returns[]={0,0,(void*)(uintptr_t)r->sid};
        meta_ring_done((void*)(uintptr_t)(r)->cookie,0,returns,3);
    }
    assert(meta_ring_pending(&ring)==0 && submits==before_stop);
    st.session=NULL;meta_ring_release(&ring);
    void *late[]={0,0,(void*)(uintptr_t)ring.ring[0].sid};
    meta_ring_done((void*)(uintptr_t)(&ring.ring[0])->cookie,0,late,3);
    assert(submits==before_stop);
    /* A repeated stale completion with a freshly sentinel-filled surface
       cannot be mistaken for a new frame, and never resubmits. */
    H6Session ringbad={0};ringbad.stream=&st;ringbad.id=101;st.session=&ringbad;expected=&ringbad;
    ringbad.tickets[0].session=&ringbad;ringbad.tickets[0].index=0;
    st.frame_count=0;st.running=0;st.draining=false;st.slots[0].in_isp=1;
    assert(meta_ring_start(&st));st.running=1;
    H6RingSlot *r0=&ringbad.ring[0];buf=r0->surface;
    void *badpair[]={0,0,(void*)(uintptr_t)r0->sid,(void*)42};
    unsigned before_bad=submits;
    meta_ring_done((void*)(uintptr_t)(r0)->cookie,0,badpair,4);
    assert(!ringbad.ring_fault && ringbad.ring_pairs==0 && submits==before_bad+1 && ringbad.ring_invalid==1);
    st.running=0;st.session=NULL;meta_ring_release(&ringbad);ring_arm=false;
    /* Valid frame with missing ISO calibration is withheld; later recovery. */
    H6Session recover={0};recover.stream=&st;recover.id=102;st.session=&recover;expected=&recover;
    recover.tickets[0].session=&recover;recover.tickets[0].index=0;
    ring_arm=true;st.frame_count=0;st.running=0;st.draining=false;st.slots[0].in_isp=1;
    st.trial_pace=false;st.still_pending=1;
    assert(meta_ring_start(&st));st.running=1;
    H6RingSlot *rs=&recover.ring[0];buf=rs->surface;
    void *rp[]={0,0,(void*)(uintptr_t)rs->sid,(void*)42};
    unsigned prior_pub=enqueued,prior_still=still_enqueued;
    fill_ae(1,5000,983);
    meta_ring_done((void*)(uintptr_t)(rs)->cookie,0,rp,4);
    assert(!recover.ring_fault && recover.ring_invalid==1 && recover.ring_pairs==0 &&
           st.still_pending && enqueued==prior_pub && still_enqueued==prior_still);
    for(unsigned i=2;i<=3;i++){
        fill_ae(i,5000,983);
        put32(0x14,0x78);put32(0x78+0x168,23);put32(0x78+0x16c,185466);put16(0x78+0x184,273);
        expected_exposure_us=expected_still_exposure=5000;
        expected_preview_iso=expected_still_iso=23.0*8.0*(983.0/256.0)/(273.0/256.0);
        queue_fail=i==2;
        meta_ring_done((void*)(uintptr_t)(rs)->cookie,0,rp,4);
        assert(!recover.ring_fault && meta_ring_pending(&recover)==4);
        assert(st.still_pending==(i==2));
    }
    assert(recover.ring_stills==1 && enqueued==prior_pub+1 && still_enqueued==prior_still+1);
    /* Ambiguous refill is never retried. */
    fill_ae(4,5000,983);put32(0x14,0x78);put32(0x78+0x168,23);put32(0x78+0x16c,185466);put16(0x78+0x184,273);
    submit_fail=true;
    unsigned q_before=enqueued;
    meta_ring_done((void*)(uintptr_t)(rs)->cookie,0,rp,4);
    assert(recover.ring_fault && enqueued==q_before);
    unsigned n_before=submits;
    meta_ring_done((void*)(uintptr_t)(rs)->cookie,0,rp,4);
    assert(submits==n_before);
    submit_fail=false;st.running=0;st.session=NULL;meta_ring_release(&recover);ring_arm=false;st.trial_pace=false;
    /* Legacy HDR and the ordinary ring remain mutually exclusive. A
     * dedicated measured HDR arm permits only the verified receiver. */
    H6Session hdrbypass={0};hdrbypass.stream=&st;hdrbypass.id=103;st.session=&hdrbypass;
    expected=&hdrbypass;ring_arm=true;blocked=true;
    unsigned bypass_submits=submits,bypass_allocs=allocs;
    assert(meta_ring_start(&st) && !hdrbypass.ring_active && submits==bypass_submits && allocs==bypass_allocs);
    hdr_arm=true;
    H6Session hdr={0};hdr.stream=&st;hdr.id=105;st.session=&hdr;expected=&hdr;
    hdr.tickets[0].session=&hdr;hdr.tickets[0].index=0;
    st.running=0;st.draining=false;st.frame_count=0;st.slots[0].in_isp=1;
    st.still_pending=0;st.focus_frames=st.settle_frames=0;st.startup_good=4;
    st.ae_enabled=1;st.ae_locked=0;st.trial_pace=false;
    assert(meta_ring_start(&st)&&hdr.ring_active&&hdr.ring_hdr);
    st.running=1;
    /* A settling bracket (not yet ready to publish a still) must not
     * withhold its preview. Real worker uses its exact exposure/ISO. */
    st.native_bracket.active=1;st.native_bracket.measured=1;st.native_bracket.step=1;
    st.native_bracket.started_ns=st.native_bracket.command_ns=trial_now_ns();
    H6RingSlot *hdrslot=&hdr.ring[0];buf=hdrslot->surface;
    expected_exposure_us=25000;expected_preview_iso=23.0*8.0*(983.0/256.0)/(273.0/256.0);
    fill_ae(1,expected_exposure_us,983);
    put32(0x14,0x78);put32(0x78+0x168,23);put32(0x78+0x16c,185466);put16(0x78+0x184,273);
    void *hp[]={0,0,(void*)(uintptr_t)hdrslot->sid,(void*)42};
    unsigned hdr_pubs=enqueued;
    meta_ring_done((void*)(uintptr_t)hdrslot->cookie,0,hp,4);
    assert(hdr.ring_pairs==1&&hdr.ring_published==1&&hdr.ring_verified==1&&enqueued==hdr_pubs+1&&!hdr.ring_fault);
    assert(st.native_bracket.active&&st.native_bracket.step==1);
    memset(&st.native_bracket,0,sizeof(st.native_bracket));
    st.running=0;st.session=NULL;meta_ring_release(&hdr);
    blocked=false;hdr_arm=false;
    H6Session guardbad={0};guardbad.stream=&st;guardbad.id=104;st.session=&guardbad;expected=&guardbad;
    guardbad.tickets[0].session=&guardbad;guardbad.tickets[0].index=0;
    st.running=0;st.draining=false;st.frame_count=0;st.slots[0].in_isp=1;
    assert(meta_ring_start(&st));st.running=1;
    H6RingSlot *guard_slot=&guardbad.ring[0];buf=guard_slot->surface;
    void *guard_args[]={0,0,(void*)(uintptr_t)guard_slot->sid};
    unsigned guard_submits=submits;
    meta_ring_done((void*)(uintptr_t)old_cookie,0,guard_args,3);
    assert(!guardbad.ring_fault && guardbad.ring_stale_cookie==1 && submits==guard_submits);
    buf[META_BYTES]=0; /* guard overwritten: genuine unsafe DMA condition */
    meta_ring_done((void*)(uintptr_t)guard_slot->cookie,0,guard_args,3);
    assert(guardbad.ring_fault && submits==guard_submits);
    st.running=0;st.session=NULL;meta_ring_release(&guardbad);ring_arm=false;
    st.trial_pace=false;
    for(int i=1;i<argc;i++){
        int fd=open(argv[i],O_RDONLY);assert(fd>=0);
        assert(read(fd,buf,META_BYTES)==META_BYTES);close(fd);
        assert(meta_decode_ae(buf,META_BYTES,&decoded));
        assert(decoded.frame==62 && decoded.gain_a==2048 && decoded.gain_c==256);
        MetaISO cal={0};
        assert(meta_decode_iso(buf,META_BYTES,&decoded,&cal));
        assert(cal.base_iso==23 && cal.dn_per_lux_sec==185466 && cal.range_q8==273);
        assert(cal.iso==23.0*8.0*((double)decoded.gain_b/256.0)/(273.0/256.0));
        put16(0x78+0x184,0);assert(!meta_decode_iso(buf,META_BYTES,&decoded,&cal));
        put16(0x78+0x184,273);put32(0x14,0xfffffffc);assert(!meta_decode_iso(buf,META_BYTES,&decoded,&cal));
        if(i==1)assert(decoded.exposure_us==49997 && decoded.gain_b==291);
        if(i==2)assert(decoded.exposure_us==66663 && decoded.gain_b==983);
        if(i==3)assert(decoded.exposure_us==66663 && decoded.gain_b==2730);
    }
    close(g_log_fd);pthread_mutex_destroy(&d.isp_lock);pthread_mutex_destroy(&st.lock);
}
